// Tests for the protocol of ONLINE's connection (tunnel_core.h), on a network made of a queue: no sockets, no game.
// tools\test_tunnel.bat builds and runs it.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <random>

#include "tunnel_core.h"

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

struct Net {
  uint64_t now = 100000;
  std::deque<Datagram> wire;
  std::vector<Datagram> seen;  // everything ever sent
  std::map<Endpoint, Core*> at;
  int lose = 0;  // percent

  Core::Send Out(Endpoint from) {
    return [this, from](const Endpoint& to, const uint8_t* p, size_t n) {
      wire.push_back({from, to, {p, p + n}});
      seen.push_back(wire.back());
    };
  }
  void Deliver() {
    for (int guard = 0; !wire.empty() && guard < 100000; ++guard) {
      const Datagram d = wire.front();
      wire.pop_front();
      if (int(g_rng() % 100) < lose) continue;
      if (const auto it = at.find(d.to); it != at.end()) it->second->Arrived(d.data.data(), d.data.size(), d.from, now);
    }
  }
  void Run(uint64_t ms) {
    for (uint64_t end = now + ms; now < end;) {
      now += 100;
      for (auto& [e, c] : at) c->Tick(now);
      Deliver();
    }
  }
};

const Endpoint kHostAt{0xC6336401, 5003}, kAt1{0xCB007101, 40001}, kAt2{0xCB007202, 40002}, kEvilAt{0xC0000207, 666};
const Game kGame{{'T', 'S', 'T', '2'}, {5001, 5003, 6001}, true};

struct Copy {
  std::unique_ptr<Core> core;
  Copy(Net& net, Endpoint at, bool hosting, Game game = kGame, uint32_t address = 0) {
    core = std::make_unique<Core>(game, hosting, address ? address : Core::RandomAddress(Random), net.Out(at), Random, [](const std::string&) {});
    net.at[at] = core.get();
  }
  Core* operator->() { return core.get(); }
};

void Search(Net& net, Copy& c) {
  const uint8_t q[12] = {'?'};
  c->SendData(5003, kBroadcast, 5003, q, sizeof q, net.now);
}
bool Says(Copy& c, uint16_t port, const char* text, uint32_t from) {
  Packet p;
  while (c->Receive(port, &p))
    if (p.from == from && p.data.size() == std::strlen(text) && std::memcmp(p.data.data(), text, p.data.size()) == 0) return true;
  return false;
}
void Say(Net& net, Copy& c, uint32_t to, const char* text) {
  c->SendData(6001, to, 6001, reinterpret_cast<const uint8_t*>(text), std::strlen(text), net.now);
}
void Connect(Net& net, Copy& c) {
  c->SetHosts({kHostAt}, net.now);
  Search(net, c);
  net.Run(500);
}

void SearchAndPlay() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false), b(net, kAt2, false);
  host->SetName(u"Host", net.now);
  a->SetName(u"Alpha", net.now);
  b->SetName(u"Bravo", net.now);
  host->SetRoom([] { return 2u; });
  Connect(net, a);
  Connect(net, b);
  Packet p;
  CHECK(host->Receive(5003, &p) && p.from == a->address() && p.from_port == 5003 && p.data.size() == 12);
  CHECK(a->PilotsOf(host->address()) == 2 || (Search(net, a), net.Run(200), a->PilotsOf(host->address()) == 2));
  CHECK(a->NameOf(host->address()) == u"Host" && host->NameOf(a->address()) == u"Alpha");
  a->Join(host->address());
  b->Join(host->address());
  CHECK(a->NameOf(b->address()) == u"Bravo");
  CHECK(a->Where(host->address()) == kHostAt);
  Say(net, a, host->address(), "to the host");
  Say(net, host, b->address(), "to b");
  Say(net, a, b->address(), "through the host");
  net.Deliver();
  CHECK(Says(host, 6001, "to the host", a->address()));
  Packet first;
  CHECK(b->Receive(6001, &first) && first.from == host->address());
  CHECK(Says(b, 6001, "through the host", a->address()));
  host->SendData(5003, kBroadcast, 5003, reinterpret_cast<const uint8_t*>("answer"), 6, net.now);
  net.Deliver();
  CHECK(Says(a, 5003, "answer", host->address()) && Says(b, 5003, "answer", host->address()));
  b->Close();
  net.Deliver();
  CHECK(host->sessions() == 1);
  net.Run(60000);  // (nothing but ALIVE keeps it)
  CHECK(host->sessions() == 1 && a->sessions() == 1);
  net.at.erase(kAt1);
  net.Run(40000);
  CHECK(host->sessions() == 0);
}

void LossyNetwork() {
  Net net;
  net.lose = 40;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  a->SetHosts({kHostAt}, net.now);
  for (int i = 0; i < 20 && a->sessions() == 0; ++i) {
    Search(net, a);
    net.Run(1000);
  }
  CHECK(a->sessions() == 1 && host->sessions() == 1);
  net.lose = 0;
  a->Join(host->address());
  Say(net, a, host->address(), "hello");
  net.Deliver();
  CHECK(Says(host, 6001, "hello", a->address()));
}

void HostStartedAgain() {
  Net net;
  auto host = std::make_unique<Copy>(net, kHostAt, true);
  Copy a(net, kAt1, false);
  Connect(net, a);
  host = std::make_unique<Copy>(net, kHostAt, true);  // (no goodbye)
  for (int i = 0; i < 50; ++i) {
    Search(net, a);
    net.Run(1000);
  }
  CHECK((*host)->sessions() == 1 && a->sessions() == 1);
  // the player's copy starts again behind the same router, with the same address: the old session gives way
  const uint32_t address = a->address();
  Copy again(net, {kAt1.ip, 50000}, false, kGame, address);
  Connect(net, again);
  CHECK((*host)->sessions() == 1 && (*host)->Where(address) == (Endpoint{kAt1.ip, 50000}));
}

// Nobody gets an answer larger than what they sent, and one that does not receive the answers gets no session.
void Strangers() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  net.seen.clear();
  auto send = [&](std::vector<uint8_t> d, Endpoint from) {
    const size_t before = net.seen.size();
    host->Arrived(d.data(), d.size(), from, net.now);
    size_t got = 0;
    for (size_t i = before; i < net.seen.size(); ++i) got += net.seen[i].data.size();
    CHECK(got <= d.size());
    net.wire.clear();
    return got;
  };
  for (int type = 0; type < 256; ++type)
    for (size_t size : {size_t(5), size_t(12), size_t(29), size_t(33), size_t(34), size_t(64), size_t(100), size_t(1400)}) {
      std::vector<uint8_t> d(size);
      Random(d.data(), d.size());
      std::memcpy(d.data(), "TST2", 4);
      d[4] = uint8_t(type);
      const size_t got = send(d, kEvilAt);
      CHECK(got == 0 || (type == 1 && size == kHelloSize));
    }
  CHECK(host->sessions() == 1);
  Packet p;
  while (host->Receive(5003, &p)) CHECK(p.from == a->address());
  CHECK(!host->Receive(6001, &p));
  // a cookie belongs to the address it was sent to, and goes stale
  std::vector<uint8_t> hello(kHelloSize);
  std::memcpy(hello.data(), "TST2\1nonce123", 13);
  host->Arrived(hello.data(), hello.size(), kEvilAt, net.now);
  std::vector<uint8_t> join = net.seen.back().data;
  CHECK(join.size() == 29);
  join[4] = 3;
  join.insert(join.end(), {100, 64, 1, 1});
  host->Arrived(join.data(), join.size(), {kEvilAt.ip + 1, kEvilAt.port}, net.now);
  host->Arrived(join.data(), join.size(), {kEvilAt.ip, 667}, net.now);
  host->Arrived(join.data(), join.size(), kEvilAt, net.now + 3 * kCookieMs);
  CHECK(host->sessions() == 1);
  host->Arrived(join.data(), join.size(), kEvilAt, net.now);
  CHECK(host->sessions() == 2);  // (as a player would)
}

// Builds what a player with a right session could send if their copy were changed.
std::vector<uint8_t> Forge(Net& net, Endpoint from, uint8_t type, std::vector<uint8_t> body) {
  for (auto it = net.seen.rbegin(); it != net.seen.rend(); ++it)
    if (it->from == from && it->data.size() >= 21 && it->data[4] >= 6) {
      std::vector<uint8_t> d(it->data.begin(), it->data.begin() + 21);
      d[4] = type;
      d.insert(d.end(), body.begin(), body.end());
      return d;
    }
  return {};
}
std::vector<uint8_t> Body(uint32_t from, uint32_t to, uint16_t from_port, uint16_t to_port, size_t size) {
  std::vector<uint8_t> b = {0, uint8_t(from >> 24), uint8_t(from >> 16), uint8_t(from >> 8), uint8_t(from), uint8_t(to >> 24), uint8_t(to >> 16),
                            uint8_t(to >> 8), uint8_t(to), uint8_t(from_port >> 8), uint8_t(from_port), uint8_t(to_port >> 8), uint8_t(to_port)};
  b.resize(b.size() + size, 'x');
  return b;
}

void AnotherPlayersGame() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false), b(net, kAt2, false);
  a->SetName(u"Alpha", net.now);
  b->SetName(u"Bravo", net.now);
  Connect(net, a);
  Connect(net, b);
  a->Join(host->address());
  Packet p;
  while (host->Receive(5003, &p)) {}
  auto from_b = [&](uint8_t type, std::vector<uint8_t> body) {
    const std::vector<uint8_t> d = Forge(net, kAt2, type, std::move(body));
    host->Arrived(d.data(), d.size(), kAt2, net.now);
    net.Deliver();
  };
  from_b(6, Body(a->address(), host->address(), 6001, 6001, 4));     // as another player
  from_b(6, Body(host->address(), a->address(), 6001, 6001, 4));     // as the host
  from_b(6, Body(b->address(), host->address(), 6001, 3074, 4));     // to a port that is not the game's
  from_b(6, Body(b->address(), host->address(), 6001, 6001, kMostData + 1));
  from_b(6, Body(b->address(), host->address(), 6001, 6001, 0));     // (the game stops at an empty one)
  CHECK(!host->Receive(6001, &p) && !host->Receive(3074, &p) && !a->Receive(6001, &p));
  from_b(6, Body(b->address(), host->address(), 6001, 6001, 4));     // (and as themselves it works)
  CHECK(host->Receive(6001, &p) && p.from == b->address());
  const uint32_t aa = a->address();
  from_b(7, {uint8_t(aa >> 24), uint8_t(aa >> 16), uint8_t(aa >> 8), uint8_t(aa), 1, 0, 'X'});
  CHECK(host->NameOf(aa) == u"Alpha");
  const uint32_t ba = b->address();
  from_b(7, {uint8_t(ba >> 24), uint8_t(ba >> 16), uint8_t(ba >> 8), uint8_t(ba), 3, 0, 7, 0xD8, 0, 0, 'B'});
  CHECK(host->NameOf(ba) == u"B" && a->NameOf(ba) == u"B");
  // a flood is cut at the session's share, and what waits has an end
  for (int i = 0; i < 5000; ++i) from_b(6, Body(b->address(), host->address(), 6001, 6001, 4));
  size_t waiting = 0;
  while (host->Receive(6001, &p)) ++waiting;
  CHECK(waiting <= kMostWaiting);
  Say(net, a, host->address(), "still here");
  net.Deliver();
  CHECK(Says(host, 6001, "still here", a->address()));
  // an address in use is not given away
  Copy thief(net, kEvilAt, false, kGame, a->address());
  Connect(net, thief);
  CHECK(thief->sessions() == 0 && host->Where(a->address()) == kAt1);
}

void Limits() {
  Net net;
  Copy host(net, kHostAt, true);
  std::vector<std::unique_ptr<Copy>> crowd;
  for (uint16_t i = 0; i < 12; ++i) {
    crowd.push_back(std::make_unique<Copy>(net, Endpoint{0x05050505, uint16_t(1000 + i)}, false));
    Connect(net, *crowd.back());
  }
  CHECK(host->sessions() == kMostSessionsPerIp);
  for (uint32_t i = 0; i < 80; ++i) {
    crowd.push_back(std::make_unique<Copy>(net, Endpoint{0x06000000 + i, 1000}, false));
    Connect(net, *crowd.back());
  }
  CHECK(host->sessions() == kMostSessions);
}

void OtherKinds() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Game other = kGame;
  other.letters = {'O', 'T', 'H', '2'};
  Copy foreign(net, kAt2, false, other);
  a->SetPartner(true);
  Connect(net, a);
  Connect(net, foreign);
  Packet p;
  CHECK(!host->Receive(5003, &p) && foreign->sessions() == 0);  // (a search for a partner does not find a match's room)
  a->SetPartner(false);
  Search(net, a);
  net.Deliver();
  CHECK(host->Receive(5003, &p));
}

// The router gives the player another port in the middle of a match.
void Roaming() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  a->Join(host->address());
  const std::vector<uint8_t> d = Forge(net, kAt1, 6, Body(a->address(), host->address(), 6001, 6001, 2));
  host->Arrived(d.data(), d.size(), {kAt1.ip, 55555}, net.now);
  CHECK(host->Where(a->address()) == (Endpoint{kAt1.ip, 55555}));
}

void Noise() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  a->Join(host->address());
  for (int i = 0; i < 300000; ++i) {
    std::vector<uint8_t> d = net.seen[g_rng() % net.seen.size()].data;
    for (unsigned n = g_rng() % 4; n--;) d[g_rng() % d.size()] = uint8_t(g_rng());
    if (g_rng() % 3 == 0) d.resize(g_rng() % 1500);
    Copy& to = g_rng() % 2 ? host : a;
    to->Arrived(d.data(), d.size(), g_rng() % 2 ? kAt1 : kHostAt, net.now + g_rng() % 2000);
    net.wire.clear();
    if (net.seen.size() > 2000) net.seen.resize(1000);
  }
}

}  // namespace

int main() {
  const struct {
    const char* name;
    void (*run)();
  } tests[] = {{"search and play", SearchAndPlay}, {"lossy network", LossyNetwork}, {"host started again", HostStartedAgain},
               {"strangers", Strangers}, {"another player's game", AnotherPlayersGame}, {"limits", Limits}, {"other kinds", OtherKinds},
               {"roaming", Roaming}, {"noise", Noise}};
  for (const auto& t : tests) {
    const int before = g_failed;
    t.run();
    std::printf("%s: %s\n", g_failed == before ? "ok    " : "FAILED", t.name);
  }
  return g_failed != 0;
}
