// Tests for relay_core.h with tunnel_core.h on top, on a network made of a queue with routers of several kinds between the players, and a
// stand-in for server/ac4_relay.py (test_relay.py has the real one). No sockets, no game. tools\test_tunnel.bat builds and runs it.

#include <cstdio>
#include <functional>
#include <cstring>
#include <deque>
#include <memory>
#include <random>
#include <set>

#include "relay_core.h"

using namespace tunnel;

namespace {

int g_failed = 0;
#define CHECK(x) ((x) ? void() : (++g_failed, void(std::printf("  %s:%d: %s\n", __FILE__, __LINE__, #x))))

std::mt19937 g_rng(1);
void Random(uint8_t* p, size_t n) {
  while (n--) *p++ = uint8_t(g_rng());
}

struct Datagram {
  Endpoint from, to;
  std::vector<uint8_t> data;
};

// What a player's router does with UDP.
enum class Router {
  kNone,      // no router: reachable from everywhere
  kCone,      // one outside port for everything; lets in only answers to where something was sent (most homes)
  kSymmetric, // another outside port for every destination, and answers only (some mobile and company networks)
  kBlocked,   // the server only: nothing between players gets through
};

const Endpoint kServer{0xC6336401, 443};
const std::array<uint8_t, 6> kRoom{1, 2, 3, 4, 5, 6};
// What the server gives over HTTPS: the host the room's key, the player the match's key (HMAC of the room's key and the player's id).
const crypto::Key kRoomKey = [] { crypto::Key k; k.fill(0x5A); return k; }();
const std::array<uint8_t, 16> kPlayerId = [] { std::array<uint8_t, 16> k; k.fill(0x1D); return k; }();
crypto::Key MatchKey() { return crypto::Hmac(kRoomKey.data(), kRoomKey.size(), kPlayerId.data(), kPlayerId.size()); }

struct Net {
  uint64_t now = 100000;
  std::deque<Datagram> wire;
  struct Box {
    Router kind;
    uint32_t outside;
    Endpoint inside;
    std::map<Endpoint, uint16_t> ports;       // destination (or {} for all) -> outside port
    std::set<std::pair<uint16_t, Endpoint>> open;  // (outside port, who may answer)
    std::function<void(const Datagram&)> in;
  };
  std::vector<std::unique_ptr<Box>> boxes;
  std::function<void(const Datagram&)> server;
  uint16_t next_port = 50000;
  int lose = 0;
  size_t between = 0, through = 0;  // datagrams that arrived directly, and at the server
  bool cut = false;                 // the direct way stops working

  void Out(Box& b, const Endpoint& to, const uint8_t* p, size_t n) {
    if (b.kind == Router::kBlocked && !(to == kServer)) return;
    Endpoint from = b.inside;
    if (b.kind != Router::kNone) {
      uint16_t& port = b.ports[b.kind == Router::kSymmetric ? to : Endpoint{}];
      if (!port) port = next_port++;
      b.open.insert({port, to});
      from = {b.outside, port};
    }
    wire.push_back({from, to, {p, p + n}});
  }
  void Deliver() {
    for (int guard = 0; !wire.empty() && guard < 100000; ++guard) {
      const Datagram d = wire.front();
      wire.pop_front();
      if (int(g_rng() % 100) < lose) continue;
      if (d.to == kServer) {
        ++through;
        server(d);
        continue;
      }
      for (auto& b : boxes) {
        if (b->kind == Router::kNone ? !(d.to == b->inside) : d.to.ip != b->outside) continue;
        if (b->kind != Router::kNone && !b->open.contains({d.to.port, d.from})) continue;
        if (!(d.from == kServer)) {
          if (cut) continue;
          ++between;
        }
        b->in(d);
      }
    }
  }
};

void Put32(std::vector<uint8_t>& d, uint32_t v) {
  for (int i = 3; i >= 0; --i) d.push_back(uint8_t(v >> (8 * i)));
}
void PutAt(std::vector<uint8_t>& d, const Endpoint& e) {
  Put32(d, e.ip);
  d.push_back(uint8_t(e.port >> 8));
  d.push_back(uint8_t(e.port));
}

// Does what ac4_relay.py does, for one room: token {1...} is the host's, {2...} the player's.
struct Server {
  Net& net;
  Endpoint at[2];  // 0 the player, 1 the host
  bool relays = true, up = true;
  std::vector<uint8_t> key[2] = {std::vector<uint8_t>(16, 0xA0), std::vector<uint8_t>(16, 0xA1)};

  void Send(uint8_t type, const std::vector<uint8_t>& body, const Endpoint& to) {
    std::vector<uint8_t> d{'A', 'C', 'N', '2', type};
    d.insert(d.end(), body.begin(), body.end());
    net.wire.push_back({kServer, to, d});
  }
  void Tell(int side) {
    if (!at[0].ip || !at[1].ip) return;
    std::vector<uint8_t> d(16, side == 0 ? 2 : 1);
    d.insert(d.end(), kRoom.begin(), kRoom.end());
    Put32(d, 7);
    d.insert(d.end(), key[side].begin(), key[side].end());
    if (side == 1) d.insert(d.end(), kPlayerId.begin(), kPlayerId.end());
    else d.insert(d.end(), 16, 0);
    d.push_back(uint8_t(side));
    PutAt(d, at[1 - side]);
    PutAt(d, {});
    Send(5, d, at[side]);
  }
  void In(const Datagram& d) {
    if (!up || d.data.size() < 21) return;
    const uint8_t type = d.data[4];
    const int side = d.data[5] == 2 ? 0 : 1;
    if (type == 1) {
      CHECK(d.data.size() == 64);
      std::vector<uint8_t> body(d.data.begin() + 21, d.data.begin() + 29);
      if (d.data[29] != 0xCC) {
        body.insert(body.end(), 8, 0xCC);
        return Send(2, body, d.from);
      }
      at[side] = d.from;
      PutAt(body, d.from);
      Send(3, body, d.from);
    } else if (type == 4) {
      if (!at[1].ip) {
        std::vector<uint8_t> body(d.data.begin() + 5, d.data.begin() + 27);
        body.push_back(3);
        return Send(7, body, d.from);
      }
      Tell(0);
      Tell(1);
    } else if (type == 6 && relays) {
      const int from = std::equal(key[0].begin(), key[0].end(), d.data.begin() + 5) ? 0 : 1;
      if (!(d.from == at[from])) return;
      std::vector<uint8_t> body = key[1 - from];
      body.insert(body.end(), d.data.begin() + 21, d.data.end());
      Send(6, body, at[1 - from]);
    }
  }
};

const Game kGame{{'T', 'S', 'T', '2'}, {5001, 5003, 6001}, true};

struct Player {
  Net& net;
  Net::Box* box;
  std::unique_ptr<Paths> paths;
  std::unique_ptr<Core> core;

  Player(Net& n, Router kind, uint32_t outside, bool hosting) : net(n) {
    net.boxes.push_back(std::make_unique<Net::Box>());
    box = net.boxes.back().get();
    box->kind = kind;
    box->outside = outside;
    box->inside = kind == Router::kNone ? Endpoint{outside, 5003} : Endpoint{0x0A000005, 5003};
    auto out = [this](const Endpoint& to, const uint8_t* p, size_t size) { net.Out(*box, to, p, size); };
    paths = std::make_unique<Paths>(out, Random, [](const std::string&) {});
    core = std::make_unique<Core>(kGame, hosting, Core::RandomAddress(Random),
                                  [this, out](const Endpoint& to, const uint8_t* p, size_t size) {
                                    if (Paths::IsStandIn(to)) paths->Send(to, p, size, net.now);
                                    else out(to, p, size);
                                  },
                                  Random, [](const std::string&) {});
    core->SetSureAlso([this](const Endpoint& to, const uint8_t* p, size_t size) {
      if (Paths::IsStandIn(to)) paths->SendThroughServer(to, p, size, net.now);
    });
    core->SetKeys([this](const Endpoint& at) -> Core::Trust {
      const auto key = paths->KeyOf(at);
      return {key.has_value(), key, paths->PlayerAt(at), paths->Came(at)};
    });
    box->in = [this](const Datagram& d) {
      Endpoint from;
      const uint8_t* inner;
      size_t size;
      if (!paths->Arrived(d.data.data(), d.data.size(), d.from, net.now, &from, &inner, &size)) core->Arrived(d.data.data(), d.data.size(), d.from, net.now);
      else if (inner) core->Arrived(inner, size, from, net.now);
    };
    Paths::Token token;
    token.fill(hosting ? 1 : 2);
    paths->UseServer(kServer, token, box->inside, net.now, hosting ? std::optional<crypto::Key>(kRoomKey) : std::nullopt);
  }
};

struct Match {
  Net net;
  Server server{net, {}};
  Player host, player;
  Endpoint room;

  Match(Router h, Router p, int lose = 0) : host(net, h, 0xCB007101, true), player(net, p, 0xCB007202, false) {
    net.lose = lose;
    net.server = [this](const Datagram& d) { server.In(d); };
    Run(300);
    room = player.paths->Call({{kRoom, MatchKey()}}, net.now)[0];
    player.core->SetHosts({room}, net.now);
  }
  void Run(uint64_t ms) {
    for (const uint64_t end = net.now + ms; net.now < end;) {
      net.now += 100;
      for (Player* p : {&host, &player}) {
        p->paths->Tick(net.now);
        p->core->Tick(net.now);
      }
      net.Deliver();
    }
  }
  // `text` each way between the two games.
  bool Talks() {
    bool good = true;
    for (int way = 0; way < 2; ++way) {
      Player &a = way ? host : player, &b = way ? player : host;
      const uint8_t text[3] = {'h', 'i', uint8_t(way)};
      a.core->SendData(6001, b.core->address(), 6001, text, 3, net.now);
      net.Deliver();
      Packet got;
      bool ok = false;
      while (b.core->Receive(6001, &got)) ok |= got.from == a.core->address() && got.data.size() == 3 && got.data[2] == way;
      good &= ok;
    }
    return good;
  }
  bool Direct() { return player.paths->IsDirect(room, net.now); }
};

void TestRouters() {
  std::printf("every pair of routers: the match always works, directly where it can\n");
  using enum Router;
  for (Router h : {kNone, kCone, kSymmetric, kBlocked})
    for (Router p : {kNone, kCone, kSymmetric, kBlocked}) {
      Match m(h, p);
      m.Run(1500);
      CHECK(m.host.core->sessions() == 1 && m.player.core->sessions() == 1);
      CHECK(m.Talks());
      m.Run(3000);
      const bool can = h != kBlocked && p != kBlocked && !(h == kSymmetric && p != kNone) && !(p == kSymmetric && h != kNone);
      if (m.Direct() != can) std::printf("  routers %d and %d: direct %d\n", int(h), int(p), int(m.Direct()));
      CHECK(m.Direct() == can);
      CHECK(m.Talks());
      // a direct match does not go through the server
      const size_t before = m.net.through;
      for (int i = 0; i < 50; ++i) CHECK(m.Talks());
      CHECK(can ? m.net.through == before : m.net.through == before + 100);
    }
}

void TestDirectWayLost() {
  std::printf("the direct way stops working: through the server again, in the same session\n");
  Match m(Router::kCone, Router::kCone);
  m.Run(3000);
  CHECK(m.Direct());
  m.net.cut = true;
  m.Run(3000);
  CHECK(!m.Direct() && m.Talks());
  CHECK(m.host.core->sessions() == 1 && m.player.core->sessions() == 1);
  m.net.cut = false;
  m.Run(6000);
  CHECK(m.Direct() && m.Talks());
}

void TestLoss() {
  std::printf("a third of everything lost: the players still find each other\n");
  for (Router r : {Router::kCone, Router::kBlocked}) {
    Match m(r, r, 33);
    m.Run(8000);
    m.net.lose = 0;
    CHECK(m.host.core->sessions() == 1 && m.player.core->sessions() == 1);
    CHECK(m.Talks());
  }
}

void TestServerGone() {
  std::printf("the server stops during a direct match: the match goes on\n");
  Match m(Router::kCone, Router::kCone);
  m.Run(3000);
  CHECK(m.Direct());
  m.server.up = false;
  m.Run(120000);
  CHECK(m.Direct() && m.Talks());
}

void TestHostLate() {
  std::printf("a room whose host is not there yet is called again\n");
  Match m(Router::kCone, Router::kCone);
  Net net;
  (void)net;
  m.server.at[1] = {};
  m.Run(200);
  m.Run(6000);  // (its next HERE)
  CHECK(m.Talks());
}

void TestStrangers() {
  std::printf("strangers get nothing out of a player, and cannot take the path over\n");
  Match m(Router::kNone, Router::kNone);
  m.Run(3000);
  CHECK(m.Direct());
  const Endpoint evil{0xC0000207, 666};
  size_t answers = 0;
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> d{'A', 'C', 'N', '2', uint8_t(g_rng() % 11)};
    const size_t size = g_rng() % 120;
    for (size_t k = 0; k < size; ++k) d.push_back(uint8_t(g_rng()));
    const size_t before = m.net.wire.size();
    m.host.box->in({evil, m.host.box->inside, d});
    answers += m.net.wire.size() - before;
    // and what only the server may say, with its address but without the secrets
    m.player.box->in({kServer, m.player.box->inside, d});
  }
  CHECK(answers == 0);
  m.net.wire.clear();
  m.Run(500);
  CHECK(m.Direct() && m.Talks());
  // an answer to a PUNCH that was never asked, with the right key (a traffic log of an old match): the number is wrong
  std::vector<uint8_t> d{'A', 'C', 'N', '2', 8};
  {
    const char what[] = "ONLINE punch";
    const crypto::Key mk = MatchKey(), punch = crypto::Hmac(mk.data(), mk.size(), reinterpret_cast<const uint8_t*>(what), sizeof what - 1);
    d.insert(d.end(), punch.begin(), punch.begin() + 16);
  }
  d.insert(d.end(), {0, 1, 0xFF, 0, 0, 0});
  m.host.box->in({evil, m.host.box->inside, d});
  CHECK(m.Talks());
}

// The server passes the match on but cannot read it, nor change it, nor play a third side in it.
void TestServerCannotRead() {
  std::printf("the server passes the match on and cannot read or change it\n");
  Match m(Router::kBlocked, Router::kBlocked);
  m.Run(1500);
  std::vector<std::vector<uint8_t>> passed;
  m.net.server = [&](const Datagram& d) {
    if (d.data.size() > 21 && d.data[4] == 6) passed.push_back(d.data);
    m.server.In(d);
  };
  const char* secret_text = "orders for the second wave";
  m.player.core->SendData(6001, m.host.core->address(), 6001, reinterpret_cast<const uint8_t*>(secret_text), std::strlen(secret_text), m.net.now);
  m.net.Deliver();
  Packet got;
  CHECK(m.host.core->Receive(6001, &got) && got.data.size() == std::strlen(secret_text));
  CHECK(!passed.empty());
  for (const auto& d : passed)
    for (size_t i = 0; i + 6 <= d.size(); ++i) CHECK(std::memcmp(d.data() + i, "orders", 6) != 0);
  // a server that changes what it passes on: nothing arrives
  m.net.server = [&](const Datagram& d) {
    Datagram changed = d;
    if (changed.data.size() > 60 && changed.data[4] == 6) changed.data[50] ^= 4;
    m.server.In(changed);
  };
  m.player.core->SendData(6001, m.host.core->address(), 6001, reinterpret_cast<const uint8_t*>("x"), 1, m.net.now);
  m.net.Deliver();
  CHECK(!m.host.core->Receive(6001, &got));
}

// A player without the right key for the room (an old list, a made-up one) does not get into the match.
void TestWrongKey() {
  std::printf("a player with a wrong key gets no session\n");
  Net net;
  Server server{net, {}};
  net.server = [&](const Datagram& d) { server.In(d); };
  Player host(net, Router::kNone, 0xCB007101, true), player(net, Router::kNone, 0xCB007202, false);
  crypto::Key wrong = MatchKey();
  wrong[0] ^= 1;
  const Endpoint room = player.paths->Call({{kRoom, wrong}}, net.now)[0];
  player.core->SetHosts({room}, net.now);
  for (int i = 0; i < 60; ++i) {
    net.now += 100;
    for (Player* p : {&host, &player}) {
      p->paths->Tick(net.now);
      p->core->Tick(net.now);
    }
    const uint8_t q[1] = {'?'};
    if (i % 10 == 0) player.core->SendData(5003, kBroadcast, 5003, q, 1, net.now);
    net.Deliver();
  }
  // (the host cannot tell at JOIN: its WELCOME's proof is what fails, at the player's. Nothing the player sends opens at the host.)
  Packet got;
  CHECK(player.core->sessions() == 0 && !host.core->Receive(5003, &got));
  for (int i = 0; i < 400; ++i) {
    net.now += 100;
    host.core->Tick(net.now);
  }
  CHECK(host.core->sessions() == 0);
}

void TestIds() {
  {  // (the host knows the player by the server's id: what it tells the server of a match's pilots)
    Match m(Router::kNone, Router::kNone);
    m.Run(1500);
    std::string id;
    for (const uint8_t b : kPlayerId) {
      char hex[3];
      std::snprintf(hex, sizeof hex, "%02x", b);
      id += hex;
    }
    CHECK(m.host.paths->PlayerAt(m.host.core->Where(m.player.core->address())) == id);
    CHECK(m.player.paths->PlayerAt(m.room).empty() && m.host.paths->PlayerAt(kServer).empty());
  }
  CHECK(!Paths::KeyFrom(std::string(63, 'a')) && Paths::KeyFrom(std::string(64, 'a')));
  CHECK(!Paths::TokenFrom("") && !Paths::TokenFrom(std::string(32, 'g')) && Paths::TokenFrom(std::string(32, 'a')));
  CHECK(!Paths::MatchFrom("0102030405") && Paths::MatchFrom("0102030405ff"));
  CHECK(Paths::IsStandIn({1, 1}) && !Paths::IsStandIn({0, 1}) && !Paths::IsStandIn({0x7F000001, 1}));
}

}  // namespace

void TestLaterClock() {
  std::printf("a send that read the clock a moment later than the tick after it: the channel stays\n");
  // (the tunnel's sends read the clock themselves, inside work that began with an earlier reading: 2026-12-17, the match's channel
  // through the server looked unused for ages and was dropped at random)
  Match m(Router::kBlocked, Router::kBlocked);
  m.Run(1500);
  CHECK(m.host.core->sessions() == 1 && m.player.core->sessions() == 1 && m.Talks());
  const uint8_t junk[3] = {1, 2, 3};
  m.player.paths->Send(m.room, junk, sizeof junk, m.net.now + 5);
  m.player.paths->Tick(m.net.now);
  m.net.Deliver();
  CHECK(m.Talks());
}

void TestCutAsItOpens() {
  std::printf("the direct way stops just as a connection opens: its first datagram still gets there, through the server\n");
  // (the game sends a connection's handshake once and gives up after 2 s, before the tunnel would notice the direct way is gone: a
  // match started as the direct way dropped ended at once as a 0:00 draw, 2026-12-15)
  Match m(Router::kCone, Router::kCone);
  m.Run(3000);
  CHECK(m.Direct() && m.Talks());
  m.net.cut = true;
  const uint8_t open[4] = {'o', 'p', 'e', 'n'};
  m.player.core->SendData(5001, m.host.core->address(), 5001, open, sizeof open, m.net.now);  // (a new pair of ports: a connection opens)
  m.Run(1500);  // (less than the 2 s after which the direct way counts as gone)
  Packet got;
  bool there = false;
  while (m.host.core->Receive(5001, &got)) there |= got.from == m.player.core->address() && got.data.size() == sizeof open;
  CHECK(there);
  m.net.cut = false;
}

int main() {
  TestIds();
  TestRouters();
  TestDirectWayLost();
  TestLoss();
  TestServerGone();
  TestHostLate();
  TestStrangers();
  TestServerCannotRead();
  TestWrongKey();
  TestLaterClock();
  TestCutAsItOpens();
  // (one result line for the whole program, as tools\\run_tests.ps1 counts it: test_core gives one per case)
  if (g_failed) std::printf("FAILED: the relay's cases, %d checks failed\n", g_failed); else std::printf("ok    : the relay's cases\n");
  return g_failed ? 1 : 0;
}
