// Tests for the protocol of ONLINE's connection (tunnel_core.h), on a network made of a queue: no sockets, no game.
// tools\test_tunnel.bat builds and runs it.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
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
  std::function<bool(Datagram&)> middle;  // (somebody on the way: may change a datagram, or keep it: false)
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
      if (middle && !middle(const_cast<Datagram&>(d))) continue;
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
  Copy(Net& net, Endpoint at, bool hosting, Game game = kGame, uint32_t address = 0, Core::KeyFor keys = nullptr) {
    core = std::make_unique<Core>(game, hosting, address ? address : Core::RandomAddress(Random), net.Out(at), Random, [](const std::string&) {});
    if (keys) core->SetKeys(std::move(keys));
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
    for (size_t size : {size_t(5), size_t(12), size_t(29), size_t(33), size_t(34), size_t(46), size_t(64), size_t(100), size_t(113), size_t(1400)}) {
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
  const crypto::Exchange mine;
  join.insert(join.end(), mine.share().begin(), mine.share().end());
  join.resize(kJoinSize);
  host->Arrived(join.data(), join.size(), {kEvilAt.ip + 1, kEvilAt.port}, net.now);
  host->Arrived(join.data(), join.size(), {kEvilAt.ip, 667}, net.now);
  host->Arrived(join.data(), join.size(), kEvilAt, net.now + 3 * kCookieMs);
  CHECK(host->sessions() == 1);
  host->Arrived(join.data(), join.size(), kEvilAt, net.now);
  CHECK(host->sessions() == 2);  // (as a player would)
}

// What a player with a right session could send if their copy were changed (they have the keys of their own session).
std::vector<uint8_t> Forge(Net& net, Copy& from, uint32_t to, uint8_t type, std::vector<uint8_t> body) {
  return from->SealedFor(to, type, body, net.now);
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
    const std::vector<uint8_t> d = Forge(net, b, host->address(), type, std::move(body));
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
  const std::vector<uint8_t> d = Forge(net, a, host->address(), 6, Body(a->address(), host->address(), 6001, 6001, 2));
  // (somebody else who sends something like it from elsewhere moves nothing: only what opens with the player's key)
  std::vector<uint8_t> fake = d;
  fake[40] ^= 1;
  host->Arrived(fake.data(), fake.size(), kEvilAt, net.now);
  CHECK(host->Where(a->address()) == kAt1);
  host->Arrived(d.data(), d.size(), {kAt1.ip, 55555}, net.now);
  CHECK(host->Where(a->address()) == (Endpoint{kAt1.ip, 55555}));
  // and the same datagram again, from yet another place, is a replay: nothing moves
  host->Arrived(d.data(), d.size(), kEvilAt, net.now);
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


// --- what the sealing has to hold (match_crypto.h) --------------------------------------------------------------------------------

bool Contains(const std::vector<uint8_t>& d, const char* text) {
  const size_t n = std::strlen(text);
  for (size_t i = 0; i + n <= d.size(); ++i)
    if (std::memcmp(d.data() + i, text, n) == 0) return true;
  return false;
}
bool ContainsName(const std::vector<uint8_t>& d, const char16_t* name) {
  std::vector<uint8_t> be;
  for (const char16_t* c = name; *c; ++c) be.insert(be.end(), {uint8_t(*c >> 8), uint8_t(*c)});
  for (size_t i = 0; i + be.size() <= d.size(); ++i)
    if (std::memcmp(d.data() + i, be.data(), be.size()) == 0) return true;
  return false;
}

Core::KeyFor ServerKey(uint8_t fill) {
  crypto::Key k;
  k.fill(fill);
  return [k](const Endpoint&) { return Core::Trust{true, k}; };
}

void Crypto() {
  // the primitives against published answers: RFC 4231 case 2 (HMAC-SHA256), RFC 5869 case 1 (HKDF), and a round trip of AES-GCM
  const char* jefe = "Jefe";
  const char* what = "what do ya want for nothing?";
  const crypto::Key mac = crypto::Hmac(reinterpret_cast<const uint8_t*>(jefe), 4, reinterpret_cast<const uint8_t*>(what), std::strlen(what));
  const uint8_t mac_right[32] = {0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e, 0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75, 0xc7,
                                 0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83, 0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43};
  CHECK(std::memcmp(mac.data(), mac_right, 32) == 0);
  std::vector<uint8_t> ikm(22, 0x0b), info;
  for (uint8_t i = 0xf0; i <= 0xf9; ++i) info.push_back(i);
  crypto::Key salt{};
  for (uint8_t i = 0; i < 13; ++i) salt[i] = i;
  // (HKDF takes the salt as HMAC's key: 13 bytes and 32 with zeros after them are the same key)
  const std::vector<uint8_t> okm = crypto::Hkdf(salt, ikm.data(), ikm.size(), info, 42);
  const uint8_t okm_right[42] = {0x3c, 0xb2, 0x5f, 0x25, 0xfa, 0xac, 0xd5, 0x7a, 0x90, 0x43, 0x4f, 0x64, 0xd0, 0x36, 0x2f, 0x2a, 0x2d, 0x2d, 0x0a, 0x90, 0xcf,
                                 0x1a, 0x5a, 0x4c, 0x5d, 0xb0, 0x2d, 0x56, 0xec, 0xc4, 0xc5, 0xbf, 0x34, 0x00, 0x72, 0x08, 0xd5, 0xb8, 0x87, 0x18, 0x58, 0x65};
  CHECK(okm.size() == 42 && std::memcmp(okm.data(), okm_right, 42) == 0);
  crypto::Key k{};
  k[0] = 1;
  const crypto::Aead aead(k);
  const uint8_t text[5] = {'h', 'e', 'l', 'l', 'o'}, extra[3] = {1, 2, 3};
  uint8_t sealed[5 + crypto::kTagSize], opened[5];
  CHECK(aead.Seal(7, extra, 3, text, 5, sealed) && std::memcmp(sealed, text, 5) != 0);
  CHECK(aead.Open(7, extra, 3, sealed, sizeof sealed, opened) && std::memcmp(opened, text, 5) == 0);
  CHECK(!aead.Open(8, extra, 3, sealed, sizeof sealed, opened));  // another number
  uint8_t other_extra[3] = {1, 2, 4};
  CHECK(!aead.Open(7, other_extra, 3, sealed, sizeof sealed, opened));
  for (size_t i = 0; i < sizeof sealed; ++i) {
    sealed[i] ^= 0x80;
    CHECK(!aead.Open(7, extra, 3, sealed, sizeof sealed, opened));
    sealed[i] ^= 0x80;
  }
  // nothing sealed is still sealed: the tag alone is checked
  uint8_t tag[crypto::kTagSize] = {};
  CHECK(aead.Seal(9, extra, 3, nullptr, 0, tag) && std::any_of(tag, tag + sizeof tag, [](uint8_t c) { return c != 0; }));
  CHECK(aead.Open(9, extra, 3, tag, sizeof tag, nullptr) && !aead.Open(10, extra, 3, tag, sizeof tag, nullptr));
  tag[0] ^= 1;
  CHECK(!aead.Open(9, extra, 3, tag, sizeof tag, nullptr));
  crypto::Key k2 = k;
  k2[31] = 1;
  CHECK(!crypto::Aead(k2).Open(7, extra, 3, sealed, sizeof sealed, opened));
  // the exchange: both come to the same secret; a share off the curve, or nothing, is refused
  const crypto::Exchange x, y;
  CHECK(x.ok() && y.ok() && x.Agree(y.share().data()) && x.Agree(y.share().data()) == y.Agree(x.share().data()));
  crypto::Share off = y.share();
  off[63] ^= 1;
  CHECK(!x.Agree(off.data()));
  const crypto::Share zero{};
  CHECK(!x.Agree(zero.data()));
  // replays
  crypto::Replay r;
  CHECK(!r.Fresh(0) && r.Fresh(1));
  r.Take(5);
  CHECK(!r.Fresh(5) && r.Fresh(4) && r.Fresh(6));
  r.Take(4);
  CHECK(!r.Fresh(4));
  r.Take(5 + crypto::Replay::kWindow);
  CHECK(!r.Fresh(5) && !r.Fresh(4) && r.Fresh(6 + 1) && !r.Fresh(5 + crypto::Replay::kWindow));
  r.Take(100000);
  CHECK(r.Fresh(99999) && !r.Fresh(100000 - crypto::Replay::kWindow) && r.Fresh(100000 - crypto::Replay::kWindow + 1));
}

// Nobody on the way reads the game's datagrams, nor the pilots' names.
void NothingToRead() {
  Net net;
  Copy host(net, kHostAt, true, kGame, 0, ServerKey(9)), a(net, kAt1, false, kGame, 0, ServerKey(9));
  host->SetName(u"Hostname", net.now);
  a->SetName(u"Alphaname", net.now);
  Connect(net, a);
  a->Join(host->address());
  Say(net, a, host->address(), "the plans of the attack");
  Say(net, host, a->address(), "the answer to them");
  net.Run(6000);
  CHECK(Says(host, 6001, "the plans of the attack", a->address()) && Says(a, 6001, "the answer to them", host->address()));
  CHECK(a->NameOf(host->address()) == u"Hostname");
  for (const Datagram& d : net.seen)
    CHECK(!Contains(d.data, "the plans") && !Contains(d.data, "the answer") && !ContainsName(d.data, u"Hostname") &&
          !ContainsName(d.data, u"Alphaname"));
}

// Every byte of a sealed datagram is checked: a change anywhere is refused, and so is the same datagram again.
void Tampering() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  a->Join(host->address());
  Packet p;
  while (host->Receive(5003, &p)) {}
  const std::vector<uint8_t> d = Forge(net, a, host->address(), 6, Body(a->address(), host->address(), 6001, 6001, 40));
  CHECK(!d.empty());
  for (size_t i = 0; i < d.size(); ++i)
    for (uint8_t bit : {uint8_t(1), uint8_t(0x80)}) {
      std::vector<uint8_t> changed = d;
      changed[i] ^= bit;
      host->Arrived(changed.data(), changed.size(), kAt1, net.now);
    }
  for (size_t cut = 0; cut < d.size(); ++cut) host->Arrived(d.data(), cut, kAt1, net.now);  // cut short
  std::vector<uint8_t> longer = d;
  longer.push_back(0);
  host->Arrived(longer.data(), longer.size(), kAt1, net.now);
  CHECK(!host->Receive(6001, &p));
  CHECK(host->refused() >= d.size() * 2);  // (cut short ones before the tag are not counted: nothing was opened)
  host->Arrived(d.data(), d.size(), kAt1, net.now);
  CHECK(host->Receive(6001, &p) && p.from == a->address() && p.data.size() == 40);
  host->Arrived(d.data(), d.size(), kAt1, net.now);  // again
  host->Arrived(d.data(), d.size(), kAt1, net.now + 5000);
  CHECK(!host->Receive(6001, &p));
  // what comes out of order but within reach is taken once; what is far older is not
  std::vector<std::vector<uint8_t>> later;
  for (int i = 0; i < 1100; ++i) later.push_back(Forge(net, a, host->address(), 6, Body(a->address(), host->address(), 6001, 6001, 3)));
  host->Arrived(later[1099].data(), later[1099].size(), kAt1, net.now);
  host->Arrived(later[1000].data(), later[1000].size(), kAt1, net.now);
  host->Arrived(later[1000].data(), later[1000].size(), kAt1, net.now);
  host->Arrived(later[10].data(), later[10].size(), kAt1, net.now);  // (more than the window behind)
  size_t got = 0;
  while (host->Receive(6001, &p)) ++got;
  CHECK(got == 2);
  // a datagram of one session does not open in another, even with its session's number written in
  Copy b(net, kAt2, false);
  Connect(net, b);
  std::vector<uint8_t> moved = Forge(net, a, host->address(), 6, Body(a->address(), host->address(), 6001, 6001, 3));
  const std::vector<uint8_t> of_b = Forge(net, b, host->address(), 9, {});
  std::copy(of_b.begin() + 5, of_b.begin() + 21, moved.begin() + 5);
  host->Arrived(moved.data(), moved.size(), kAt2, net.now);
  while (host->Receive(5003, &p)) {}
  CHECK(!host->Receive(6001, &p));
}

// Who only knows what crossed the wire makes nothing up: not data, not a goodbye, not a name, and moves nobody.
void Forgery() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  a->SetName(u"Alpha", net.now);
  Connect(net, a);
  a->Join(host->address());
  net.Run(1000);
  std::vector<uint8_t> seen;
  for (const Datagram& d : net.seen)
    if (d.from == kAt1 && d.data.size() > 46 && d.data[4] == 6) seen = d.data;
  CHECK(!seen.empty());
  Packet p;
  while (host->Receive(5003, &p)) {}
  for (int i = 0; i < 20000; ++i) {
    std::vector<uint8_t> d(seen.begin(), seen.begin() + 21);  // the letters, SEALED and the session: all an onlooker has
    d.resize(21 + 8 + 1 + (g_rng() % 60) + 16);
    Random(d.data() + 21, d.size() - 21);
    host->Arrived(d.data(), d.size(), g_rng() % 2 ? kAt1 : kEvilAt, net.now);
  }
  CHECK(!host->Receive(6001, &p) && !host->Receive(5003, &p));
  CHECK(host->sessions() == 1 && host->Where(a->address()) == kAt1 && host->NameOf(a->address()) == u"Alpha");
  // nor does a datagram of the old kind, with the session written as a secret
  std::vector<uint8_t> old(seen.begin(), seen.begin() + 21);
  old[4] = 10;  // BYE
  host->Arrived(old.data(), old.size(), kAt1, net.now);
  CHECK(host->sessions() == 1);
}

// Somebody in the middle who answers with keys of their own gets no session when the server gave both copies a key.
void ManInTheMiddle() {
  for (int side = 0; side < 2; ++side) {
    Net net;
    Copy host(net, kHostAt, true, kGame, 0, ServerKey(3)), a(net, kAt1, false, kGame, 0, ServerKey(3));
    const crypto::Exchange evil;
    int changed = 0;
    net.middle = [&](Datagram& d) {
      // side 0: the player's half of the exchange is swapped on the way to the host; side 1: the host's on the way back
      if (side == 0 && d.data.size() == kJoinSize && d.data[4] == 3) std::copy(evil.share().begin(), evil.share().end(), d.data.begin() + 33), ++changed;
      if (side == 1 && d.data.size() == kJoinSize && d.data[4] == 4) std::copy(evil.share().begin(), evil.share().end(), d.data.begin() + 33), ++changed;
      return true;
    };
    Connect(net, a);
    net.Run(3000);
    CHECK(changed > 0 && a->sessions() == 0);
    Packet p;
    CHECK(!host->Receive(5003, &p));
  }
  // a key that is not the same on both sides: no session either
  Net net;
  Copy host(net, kHostAt, true, kGame, 0, ServerKey(3)), a(net, kAt1, false, kGame, 0, ServerKey(4)), b(net, kAt2, false);
  Connect(net, a);
  Connect(net, b);
  CHECK(a->sessions() == 0 && b->sessions() == 0);
  // and who is not let in gets nothing
  Net net2;
  Copy shut(net2, kHostAt, true, kGame, 0, [](const Endpoint&) { return Core::Trust{.allowed = false}; }), c(net2, kAt1, false);
  Connect(net2, c);
  CHECK(c->sessions() == 0 && shut->sessions() == 0);
}

// A half of the exchange that is no point of the curve makes no session (bcrypt refuses it before anything is worked out with it).
void BadShares() {
  Net net;
  Copy host(net, kHostAt, true);
  for (int kind = 0; kind < 3; ++kind) {
    std::vector<uint8_t> hello(kHelloSize);
    std::memcpy(hello.data(), "TST2\1", 5);
    hello[5] = uint8_t(kind);
    host->Arrived(hello.data(), hello.size(), kEvilAt, net.now);
    std::vector<uint8_t> join = net.seen.back().data;
    join[4] = 3;
    join.resize(kJoinSize);
    join[29] = 100, join[30] = 64, join[31] = 1, join[32] = uint8_t(10 + kind);
    if (kind == 1) Random(join.data() + 33, 64);
    if (kind == 2) {
      const crypto::Exchange e;
      std::copy(e.share().begin(), e.share().end(), join.begin() + 33);
      join[33 + 63] ^= 1;
    }
    net.seen.clear();
    host->Arrived(join.data(), join.size(), kEvilAt, net.now);
    CHECK(host->sessions() == 0 && net.seen.empty());
  }
}

}  // namespace

// The game sends a search once: one lost or refused on the way, and its player saw "No rooms found". The search is sent again to a host
// that has not answered it, and no more once the host has.
int SearchesAt(Copy& host) {
  int n = 0;
  Packet p;
  while (host->Receive(5003, &p)) n += p.data.size() == 12;
  return n;
}
void LostSearch() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  SearchesAt(host);
  bool drop = true;  // (the search itself, the first datagram from the player after it)
  net.middle = [&](Datagram& d) {
    if (drop && d.from == kAt1) {
      drop = false;
      return false;
    }
    return true;
  };
  Search(net, a);
  net.Run(1000);
  CHECK(!drop && SearchesAt(host) >= 1);
  net.middle = nullptr;
  Search(net, a);
  net.Deliver();
  CHECK(SearchesAt(host) == 1);
  host->SendData(5003, a->address(), 5003, reinterpret_cast<const uint8_t*>("room"), 4, net.now);  // (the host's answer)
  net.Run(3000);
  CHECK(SearchesAt(host) == 0);
}

// The game opens a connection with a handshake each way and gives up after 2 s: it never sends any of it again. One lost on the way, and
// a join failed. In a connection's first 2 s every datagram is made sure: sent again until the other tunnel answers, and given to the
// game once. After that, a datagram goes once, as the game sent it.
int Count(Copy& c, uint16_t port, const char* text, uint32_t from) {
  int n = 0;
  Packet p;
  while (c->Receive(port, &p)) n += p.from == from && p.data.size() == std::strlen(text) && std::memcmp(p.data.data(), text, p.data.size()) == 0;
  return n;
}
void SureEarly() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false);
  Connect(net, a);
  a->Join(host->address());
  Packet p;
  while (host->Receive(6001, &p)) {}
  int drop_a = 1, drop_host = 1;  // (the next datagrams from each side lost on the way)
  net.middle = [&](Datagram& d) {
    if (d.from == kAt1 && drop_a > 0) return --drop_a, false;
    if (d.from == kHostAt && drop_host > 0) return --drop_host, false;
    return true;
  };
  Say(net, a, host->address(), "open");  // (lost, and its answer from the host's tunnel too: sent again, given once)
  net.Run(1000);
  CHECK(drop_a == 0 && Count(host, 6001, "open", a->address()) == 1);
  drop_host = 1;
  Say(net, host, a->address(), "opened");  // (the host's side of the handshake, lost once)
  net.Run(1000);
  CHECK(Count(a, 6001, "opened", host->address()) == 1);
  net.Run(3000);  // (the connection is no longer new)
  CHECK(Count(host, 6001, "open", a->address()) == 0);
  drop_a = 1;
  Say(net, a, host->address(), "late");  // (after the first 2 s: once, as the game sent it)
  net.Run(1000);
  CHECK(Count(host, 6001, "late", a->address()) == 0);
}
// Whom the host's game plays with is told by what the game itself sends, never by what comes in.
void WhoIsInBattle() {
  Net net;
  Copy host(net, kHostAt, true), a(net, kAt1, false), b(net, kAt2, false);
  Connect(net, a);
  Connect(net, b);
  CHECK(host->sessions() == 2 && host->InBattle(net.now).empty());
  auto play = [&](uint32_t ms, uint32_t every) {
    for (uint32_t t = 0; t < ms; t += every) {
      Say(net, host, a->address(), "where the host's pilot is");
      Say(net, b, host->address(), "let me in");  // (b's copy sends what it likes)
      net.Run(every);
    }
  };
  play(3000, 40);
  CHECK(host->InBattle(net.now) == std::vector<Endpoint>{kAt1});
  net.Run(3000);  // (the match is over)
  CHECK(host->InBattle(net.now).empty());
  play(3000, 500);  // (a word now and then is no match)
  CHECK(host->InBattle(net.now).empty());
}

// A room as the server makes one: every two copies have an address for each other there, and a key.
constexpr uint32_t kRoomIp = 0xCB007100;
struct RoomNet {
  Net net;
  Endpoint host_at{kRoomIp, 5003}, at[4] = {{kRoomIp + 1, 1}, {kRoomIp + 2, 1}, {kRoomIp + 3, 1}, {kRoomIp + 4, 1}};
  std::vector<std::unique_ptr<Copy>> copies;  // 0 the host, then the players
  Core::KeyFor Keys() {
    return [](const Endpoint& e) -> Core::Trust {
      crypto::Key key;
      key.fill(0x77);
      if ((e.ip & 0xFFFFFF00u) != kRoomIp) return {.allowed = false};
      return {true, key, "player" + std::to_string(e.ip & 255), true};
    };
  }
  explicit RoomNet(const std::vector<uint32_t>& pings) {
    Game game = kGame;
    game.meets = true;
    copies.push_back(std::make_unique<Copy>(net, host_at, true, game, 0, Keys()));
    (*copies[0])->SetName(u"Host", net.now);
    for (size_t i = 0; i < pings.size(); ++i) {
      copies.push_back(std::make_unique<Copy>(net, at[i], false, game, 0, Keys()));
      Copy& c = *copies.back();
      c->SetName(std::u16string(u"P") + char16_t(u'1' + i), net.now);
      if (pings[i]) c->SetServerPing(pings[i]);
      c->SetHosts({host_at}, net.now);
      Search(net, c);
      net.Run(500);
      c->Join((*copies[0])->address());
      c->Meet(std::vector<Endpoint>(at, at + i), net.now);
      net.Run(500);
    }
    net.Run(3000);
  }
  Copy& operator[](size_t i) { return *copies[i]; }
  void Gone(size_t i) { net.at.erase(i ? at[i - 1] : host_at); }  // (its PC is off: no goodbye)
  bool AllTalk(size_t from) {
    bool good = true;
    for (size_t a = from; a < copies.size(); ++a)
      for (size_t b = from; b < copies.size(); ++b) {
        if (a == b) continue;
        Say(net, *copies[a], (*copies[b])->address(), "still here");
        net.Run(100);
        const bool heard = Says(*copies[b], 6001, "still here", (*copies[a])->address());
        if (!heard) std::printf("  %zu does not hear %zu\n", b, a);
        good &= heard;
      }
    return good;
  }
};

void HostLeaves() {
  for (int how = 0; how < 3; ++how) {  // its game leaves the room; its copy is closed; its PC is off
    RoomNet r({40, 25, 60});
    CHECK(r[1]->Meets(r[2]->address()) && r[2]->Meets(r[1]->address()) && r[3]->Meets(r[1]->address()) && r[3]->Meets(r[2]->address()));
    CHECK(r.AllTalk(0));
    for (size_t i = 1; i <= 3; ++i) CHECK(r[i]->RankOf(r[2]->address(), r.net.now) == 1 && r[i]->RankOf(r[1]->address(), r.net.now) == 2 && r[i]->RankOf(r[3]->address(), r.net.now) == 3);
    if (how == 0) r[0]->HostOver(r.net.now);
    if (how == 1) r[0]->Close();
    if (how > 0) r.Gone(0);
    r.net.Run(how == 2 ? 6000 : 200);
    CHECK(r.AllTalk(1));
    r[2]->HostNow(r.net.now);
    r.net.Run(1000);
    CHECK(r.AllTalk(1));
    CHECK(r[1]->RankOf(r[2]->address(), r.net.now) == 0 && r[3]->RankOf(r[2]->address(), r.net.now) == 0);  // (a game that chooses late)
    CHECK(r[1]->NameOf(r[3]->address()) == u"P3" && r[1]->NameOf(r[2]->address()) == u"P2");
    // a newcomer reaches the new host, and through it the others
    Game game = kGame;
    game.meets = true;
    Copy late(r.net, {kRoomIp + 9, 1}, false, game, 0, r.Keys());
    late->SetHosts({r.at[1]}, r.net.now);
    Search(r.net, late);
    r.net.Run(500);
    late->Join(r[2]->address());
    Say(r.net, late, r[2]->address(), "hello host");
    Say(r.net, late, r[3]->address(), "hello there");
    r.net.Run(300);
    CHECK(Says(r[2], 6001, "hello host", late->address()));
    CHECK(Says(r[3], 6001, "hello there", late->address()));
    // and the next host leaves too: the list is the new host's by now
    r.net.Run(4000);
    CHECK(r[1]->RankOf(r[1]->address(), r.net.now) == 1 && r[3]->RankOf(r[1]->address(), r.net.now) == 1);
  }
}

void MeetingOnBadNetworks() {
  {  // the players cannot hear each other: through the host, as before
    RoomNet r({40, 25});
    CHECK(r[1]->Meets(r[2]->address()));
    r.net.middle = [&](Datagram& d) { return !((d.from == r.at[0] && d.to == r.at[1]) || (d.from == r.at[1] && d.to == r.at[0])); };
    r.net.Run(8000);
    CHECK(r.AllTalk(0));
  }
  {  // both call each other at once, with much lost
    RoomNet r({40, 25});
    r[1]->Close();
    r[2]->Close();
    r.net.lose = 30;
    for (size_t i : {1, 2}) {
      r[i]->SetHosts({r.host_at}, r.net.now);
      r[i]->Meet({r.at[2 - i]}, r.net.now);
    }
    r.net.Run(15000);
    r.net.lose = 0;
    r.net.Run(1000);
    CHECK(r[1]->Meets(r[2]->address()) && r[2]->Meets(r[1]->address()));
    CHECK(r.AllTalk(0));
  }
}

void NobodyElseHosts() {
  RoomNet r({40, 25, 60});
  // while the host is there, a player who says so is not the host, and speaks for nobody else
  const auto now = r[3]->SealedFor(r[1]->address(), 17, {}, r.net.now);
  CHECK(!now.empty());
  r.net.wire.push_back({r.at[2], r.at[0], now});
  std::vector<uint8_t> body(13, 0);
  const uint32_t from = r[2]->address(), to = r[1]->address();
  for (int i = 0; i < 4; ++i) body[1 + i] = uint8_t(from >> (24 - 8 * i)), body[5 + i] = uint8_t(to >> (24 - 8 * i));
  body[9] = body[11] = 6001 >> 8;
  body[10] = body[12] = 6001 & 255;
  body.insert(body.end(), {'l', 'i', 'e'});
  r.net.wire.push_back({r.at[2], r.at[0], r[3]->SealedFor(r[1]->address(), 6, body, r.net.now)});
  std::vector<uint8_t> order{0xFF, 0xFF, 0xFF, 0xFF, 1};
  for (int i = 0; i < 4; ++i) order.push_back(uint8_t(r[3]->address() >> (24 - 8 * i)));
  r.net.wire.push_back({r.at[2], r.at[0], r[3]->SealedFor(r[1]->address(), 16, order, r.net.now)});
  r.net.Run(100);
  CHECK(!Says(r[1], 6001, "lie", from));
  CHECK(r[1]->RankOf(r[2]->address(), r.net.now) == 1 && r[1]->Meets(r[3]->address()));
  // a stranger (no key from the server) gets no session with a player
  Copy evil(r.net, kEvilAt, false);
  evil->SetHosts({r.at[0]}, r.net.now);
  r.net.Run(2000);
  CHECK(evil->sessions() == 0);
  // who searches again has left the room: the others let go of them
  Search(r.net, r[3]);
  r.net.Run(300);
  CHECK(!r[1]->Meets(r[3]->address()) && !r[3]->Meets(r[1]->address()) && r[1]->Meets(r[2]->address()));
}

int main() {
  const struct {
    const char* name;
    void (*run)();
  } tests[] = {{"search and play", SearchAndPlay}, {"lossy network", LossyNetwork}, {"host started again", HostStartedAgain},
               {"strangers", Strangers}, {"another player's game", AnotherPlayersGame}, {"limits", Limits}, {"other kinds", OtherKinds},
               {"roaming", Roaming}, {"noise", Noise}, {"crypto", Crypto}, {"nothing to read", NothingToRead},
               {"tampering", Tampering}, {"forgery", Forgery}, {"man in the middle", ManInTheMiddle}, {"bad shares", BadShares},
               {"a lost search is sent again", LostSearch},
               {"a new connection's datagrams are made sure", SureEarly},
               {"who is in the battle", WhoIsInBattle},
               {"the host leaves: the others keep each other", HostLeaves},
               {"players who cannot hear each other, or call at once", MeetingOnBadNetworks},
               {"nobody else makes themselves the host", NobodyElseHosts}};
  for (const auto& t : tests) {
    const int before = g_failed;
    t.run();
    std::printf("%s: %s\n", g_failed == before ? "ok    " : "FAILED", t.name);
  }
  return g_failed != 0;
}
