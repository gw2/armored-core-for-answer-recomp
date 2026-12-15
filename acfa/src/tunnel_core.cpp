// The protocol of ONLINE's one-port connection. See tunnel_core.h.

#include "tunnel_core.h"

#include <algorithm>
#include <cstring>

namespace tunnel {
namespace {

enum Type : uint8_t { kHello = 1, kChallenge, kJoin, kWelcome, kRefused, kData, kName, kRoom, kAlive, kBye };
enum Reason : uint8_t { kFull = 1, kAddressTaken };
constexpr uint8_t kPartnerFlag = 1;

constexpr size_t kStart = 5;                       // letters, type
constexpr size_t kNonceAt = kStart, kCookieAt = kNonceAt + 8;
constexpr size_t kChallengeSize = kCookieAt + 16, kJoinSize = kChallengeSize + 4, kWelcomeSize = kJoinSize, kRefusedSize = kCookieAt + 1;
constexpr size_t kSecretAt = kStart, kBody = kSecretAt + 16;
constexpr size_t kDataHeader = kBody + 13, kNameHeader = kBody + 5, kRoomSize = kBody + 1;
static_assert(kChallengeSize < kHelloSize && kWelcomeSize <= kJoinSize);

uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint16_t Get16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
void Put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (24 - 8 * i));
}
void Put16(uint8_t* p, uint16_t v) {
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}

// SipHash-2-4 of up to 64 bytes: short messages, a secret key, an answer that cannot be guessed.
uint64_t SipHash(uint64_t k0, uint64_t k1, const uint8_t* data, size_t size) {
  auto rotl = [](uint64_t x, int b) { return (x << b) | (x >> (64 - b)); };
  uint64_t v0 = k0 ^ 0x736f6d6570736575ull, v1 = k1 ^ 0x646f72616e646f6dull, v2 = k0 ^ 0x6c7967656e657261ull, v3 = k1 ^ 0x7465646279746573ull;
  auto round = [&] {
    v0 += v1; v1 = rotl(v1, 13); v1 ^= v0; v0 = rotl(v0, 32);
    v2 += v3; v3 = rotl(v3, 16); v3 ^= v2;
    v0 += v3; v3 = rotl(v3, 21); v3 ^= v0;
    v2 += v1; v1 = rotl(v1, 17); v1 ^= v2; v2 = rotl(v2, 32);
  };
  for (size_t i = 0;; i += 8) {
    uint64_t m = 0;
    const size_t n = std::min<size_t>(8, size - i);
    for (size_t j = 0; j < n; ++j) m |= uint64_t(data[i + j]) << (8 * j);
    if (n < 8) m |= uint64_t(size & 0xFF) << 56;
    v3 ^= m;
    round(); round();
    v0 ^= m;
    if (n < 8) break;
  }
  v2 ^= 0xFF;
  round(); round(); round(); round();
  return v0 ^ v1 ^ v2 ^ v3;
}

// A name as it may reach the game: no control characters, no halves of pairs.
std::u16string Clean(const std::u16string& name) {
  std::u16string out;
  for (char16_t c : name)
    if (c >= 0x20 && !(c >= 0x7F && c < 0xA0) && !(c >= 0xD800 && c < 0xE000) && c < 0xFFFE && out.size() < kMostLetters) out.push_back(c);
  return out;
}

}  // namespace

std::string AddressText(uint32_t a) {
  return std::to_string(a >> 24) + "." + std::to_string((a >> 16) & 255) + "." + std::to_string((a >> 8) & 255) + "." + std::to_string(a & 255);
}
std::string Text(const Endpoint& e) { return AddressText(e.ip) + ":" + std::to_string(e.port); }

Core::Core(Game game, bool hosting, uint32_t address, Send send, Random random, Log log)
    : game_(std::move(game)), hosting_(hosting), address_(address), send_(std::move(send)), random_(std::move(random)), log_(std::move(log)) {
  random_(reinterpret_cast<uint8_t*>(cookie_key_.data()), sizeof cookie_key_);
}

bool Core::IsAddress(uint32_t a) { return (a >> 22) == (0x64400000u >> 22) && (a & 0xFF) != 0 && (a & 0xFF) != 0xFF; }

uint32_t Core::RandomAddress(const Random& random) {
  for (;;) {
    uint8_t b[4];
    random(b, sizeof b);
    const uint32_t a = 0x64400000u | (Get32(b) & 0x003FFFFFu);
    if (IsAddress(a)) return a;
  }
}

std::vector<uint8_t> Core::Start(uint8_t type) const {
  std::vector<uint8_t> d(game_.letters.begin(), game_.letters.end());
  d.push_back(type);
  return d;
}

bool Core::IsGamePort(uint16_t port) const { return std::find(game_.ports.begin(), game_.ports.end(), port) != game_.ports.end(); }

std::map<Core::Secret, Core::Session>::iterator Core::ByAddress(uint32_t address) {
  return std::find_if(sessions_.begin(), sessions_.end(), [address](const auto& s) { return s.second.address == address; });
}
std::map<Core::Secret, Core::Session>::const_iterator Core::ByAddress(uint32_t address) const {
  return std::find_if(sessions_.begin(), sessions_.end(), [address](const auto& s) { return s.second.address == address; });
}

// --- getting to know each other ---------------------------------------------------------------------------------------------------

Core::Secret Core::Cookie(const Endpoint& at, const Nonce& nonce, uint64_t period) const {
  uint8_t m[22];
  Put32(m, at.ip);
  Put16(m + 4, at.port);
  std::memcpy(m + 6, nonce.data(), nonce.size());
  for (int i = 0; i < 8; ++i) m[14 + i] = uint8_t(period >> (8 * i));
  const uint64_t h[2] = {SipHash(cookie_key_[0], cookie_key_[1], m, sizeof m), SipHash(cookie_key_[2], cookie_key_[3], m, sizeof m)};
  Secret out;
  std::memcpy(out.data(), h, sizeof h);
  return out;
}

bool Core::CookieIsGood(const Endpoint& at, const Nonce& nonce, const uint8_t* cookie, uint64_t now) const {
  const uint64_t period = now / kCookieMs;
  bool good = false;
  for (uint64_t p : {period, period - 1}) {
    const Secret right = Cookie(at, nonce, p);
    uint8_t different = 0;
    for (size_t i = 0; i < right.size(); ++i) different |= uint8_t(right[i] ^ cookie[i]);
    good |= different == 0;
  }
  return good;
}

void Core::Try(const Endpoint& at, Call& call, uint64_t now) {
  call.tried = now;
  std::vector<uint8_t> d = Start(call.challenged ? kJoin : kHello);
  d.insert(d.end(), call.nonce.begin(), call.nonce.end());
  if (call.challenged) {
    d.insert(d.end(), call.cookie.begin(), call.cookie.end());
    d.resize(kJoinSize);
    Put32(&d[kChallengeSize], address_);
  } else {
    d.resize(kHelloSize);
  }
  send_(at, d.data(), d.size());
}

void Core::OnHello(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  if (!hosting_ || size != kHelloSize) return;
  Nonce nonce;
  std::memcpy(nonce.data(), p + kNonceAt, nonce.size());
  const Secret cookie = Cookie(at, nonce, now / kCookieMs);
  std::vector<uint8_t> d = Start(kChallenge);
  d.insert(d.end(), nonce.begin(), nonce.end());
  d.insert(d.end(), cookie.begin(), cookie.end());
  send_(at, d.data(), d.size());
}

void Core::OnChallenge(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  const auto it = calls_.find(at);
  if (size != kChallengeSize || it == calls_.end() || std::memcmp(it->second.nonce.data(), p + kNonceAt, 8) != 0) return;
  std::memcpy(it->second.cookie.data(), p + kCookieAt, 16);
  it->second.challenged = true;
  Try(at, it->second, now);
}

void Core::OnJoin(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  if (!hosting_ || size != kJoinSize) return;
  Nonce nonce;
  std::memcpy(nonce.data(), p + kNonceAt, nonce.size());
  if (!CookieIsGood(at, nonce, p + kCookieAt, now)) return;
  const uint32_t address = Get32(p + kChallengeSize);
  if (!IsAddress(address)) return;
  if (address == address_) return Refuse(at, nonce, kAddressTaken);
  if (const auto it = ByAddress(address); it != sessions_.end()) {
    if (it->second.at == at && it->second.nonce == nonce) return Welcome(it->first, it->second);  // (the first WELCOME was lost)
    if (it->second.at.ip != at.ip) return Refuse(at, nonce, kAddressTaken);
    sessions_.erase(it);  // the same player again, whose goodbye was lost
  }
  const auto same = std::count_if(sessions_.begin(), sessions_.end(), [&](const auto& s) { return s.second.at.ip == at.ip; });
  if (sessions_.size() >= kMostSessions || size_t(same) >= kMostSessionsPerIp) return Refuse(at, nonce, kFull);
  Secret secret;
  random_(secret.data(), secret.size());
  Session& s = sessions_[secret];
  s.at = at;
  s.nonce = nonce;
  s.address = address;
  s.heard = s.told = now;
  log_(AddressText(address) + " is at " + Text(at));
  Welcome(secret, s);
}

void Core::Welcome(const Secret& secret, const Session& s) {
  std::vector<uint8_t> d = Start(kWelcome);
  d.insert(d.end(), s.nonce.begin(), s.nonce.end());
  d.insert(d.end(), secret.begin(), secret.end());
  d.resize(kWelcomeSize);
  Put32(&d[kChallengeSize], address_);
  send_(s.at, d.data(), d.size());
}

void Core::Refuse(const Endpoint& at, const Nonce& nonce, uint8_t reason) {
  std::vector<uint8_t> d = Start(kRefused);
  d.insert(d.end(), nonce.begin(), nonce.end());
  d.push_back(reason);
  send_(at, d.data(), d.size());
}

void Core::OnWelcome(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  const auto it = calls_.find(at);
  if (size != kWelcomeSize || it == calls_.end() || !it->second.challenged || std::memcmp(it->second.nonce.data(), p + kNonceAt, 8) != 0) return;
  const uint32_t address = Get32(p + kChallengeSize);
  if (!IsAddress(address) || address == address_ || ByAddress(address) != sessions_.end()) return;
  Secret secret;
  std::memcpy(secret.data(), p + kCookieAt, secret.size());
  Session& s = sessions_[secret];
  s = {};
  s.at = at;
  s.nonce = it->second.nonce;
  s.address = address;
  s.heard = now;
  const std::vector<uint8_t> search = std::move(it->second.search);
  calls_.erase(it);
  log_("connected to " + AddressText(address) + " at " + Text(at));
  TellNames(secret, s, now);
  if (!search.empty()) Tell(secret, s, search, now);
}

void Core::OnRefused(const uint8_t* p, size_t size, const Endpoint& at) {
  const auto it = calls_.find(at);
  if (size != kRefusedSize || it == calls_.end() || !it->second.challenged || std::memcmp(it->second.nonce.data(), p + kNonceAt, 8) != 0) return;
  log_(Text(at) + (p[kCookieAt] == kFull ? " has no room for another connection" : " knows another copy by this one's address"));
  calls_.erase(it);
}

// --- between copies that know each other --------------------------------------------------------------------------------------------

void Core::Tell(const Secret& secret, Session& s, std::vector<uint8_t> d, uint64_t now) {
  std::copy(secret.begin(), secret.end(), d.begin() + kSecretAt);
  s.told = now;
  send_(s.at, d.data(), d.size());
}

void Core::TellName(const Secret& secret, Session& s, uint32_t address, const std::u16string& name, uint64_t now) {
  if (name.empty()) return;
  std::vector<uint8_t> d = Start(kName);
  d.resize(kNameHeader + name.size() * 2);
  Put32(&d[kBody], address);
  d[kBody + 4] = uint8_t(name.size());
  for (size_t i = 0; i < name.size(); ++i) Put16(&d[kNameHeader + i * 2], uint16_t(name[i]));
  Tell(secret, s, std::move(d), now);
}

// Every name this copy can speak for: its own, and a host's those of the others.
void Core::TellNames(const Secret& secret, Session& s, uint64_t now) {
  s.told_names = now;
  TellName(secret, s, address_, name_, now);
  if (!hosting_) return;
  for (const auto& [other, o] : sessions_)
    if (other != secret) TellName(secret, s, o.address, o.name, now);
}

void Core::TellRoom(const Secret& secret, Session& s, uint64_t now) {
  if (!hosting_ || !room_) return;
  std::vector<uint8_t> d = Start(kRoom);
  d.resize(kRoomSize);
  d[kBody] = uint8_t(std::min<uint32_t>(room_(), 255));
  Tell(secret, s, std::move(d), now);
}

void Core::Queue(uint32_t from, uint16_t from_port, uint16_t to_port, const uint8_t* data, size_t size) {
  auto& queue = waiting_[to_port];  // (only ever a game port)
  if (queue.size() >= kMostWaiting) queue.pop_front();
  queue.push_back({from, from_port, std::vector<uint8_t>(data, data + size)});
}

void Core::OnData(Session& from, const uint8_t* p, size_t size, uint64_t now) {
  // (the game sends no empty datagrams, and takes one for a connection that ended: from an address it does not know, that is a fatal error)
  if (size <= kDataHeader || size > kDataHeader + kMostData) return;
  const uint32_t source = Get32(p + kBody + 1), to = Get32(p + kBody + 5);
  const uint16_t from_port = Get16(p + kBody + 9), to_port = Get16(p + kBody + 11);
  if (!IsGamePort(from_port) || !IsGamePort(to_port)) return;
  if (hosting_ ? source != from.address : source == address_ || !IsAddress(source)) return;
  if (!hosting_ && source != from.address && ByAddress(source) != sessions_.end()) return;  // another host's address
  if (to == kBroadcast) {
    if (hosting_) {  // a search
      if (((p[kBody] & kPartnerFlag) != 0) != partner_) return;  // for a room of the other kind
      const auto self = ByAddress(from.address);
      TellRoom(self->first, from, now);
      TellNames(self->first, from, now);
    }
  } else if (to != address_) {  // for another player: the host passes it on
    if (!hosting_) return;
    if (const auto it = ByAddress(to); it != sessions_.end() && &it->second != &from) Tell(it->first, it->second, std::vector<uint8_t>(p, p + size), now);
    return;
  }
  Queue(source, from_port, to_port, p + kDataHeader, size - kDataHeader);
}

void Core::OnName(Session& from, const uint8_t* p, size_t size, uint64_t now) {
  if (size < kNameHeader) return;
  const uint32_t address = Get32(p + kBody);
  const size_t letters = p[kBody + 4];
  if (letters > kMostLetters || size != kNameHeader + letters * 2) return;
  std::u16string name;
  for (size_t i = 0; i < letters; ++i) name.push_back(char16_t(Get16(p + kNameHeader + i * 2)));
  name = Clean(name);
  if (address != from.address) {  // a host speaks for the others in its room too
    if (hosting_ || address == address_ || !IsAddress(address) || ByAddress(address) != sessions_.end()) return;
    if (from.others.size() < kMostSessions || from.others.contains(address)) from.others[address] = name;
    return;
  }
  if (from.name == name) return;
  from.name = name;
  if (!hosting_) return;
  for (auto& [other, o] : sessions_)
    if (&o != &from) TellName(other, o, address, name, now);
}

void Core::Arrived(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  if (size < kStart || std::memcmp(p, game_.letters.data(), 4) != 0) return;
  switch (p[4]) {
    case kHello: return OnHello(p, size, at, now);
    case kChallenge: return OnChallenge(p, size, at, now);
    case kJoin: return OnJoin(p, size, at, now);
    case kWelcome: return OnWelcome(p, size, at, now);
    case kRefused: return OnRefused(p, size, at);
    default: break;
  }
  if (size < kBody) return;
  Secret secret;
  std::memcpy(secret.data(), p + kSecretAt, secret.size());
  const auto it = sessions_.find(secret);
  if (it == sessions_.end()) return;
  Session& s = it->second;
  if (s.second != now / 1000) {
    s.second = now / 1000;
    s.count = 0;
  }
  if (++s.count > kMostPerSecond) return;
  s.heard = now;
  if (!(s.at == at)) {  // (a router gave the player another port or address: only the player can know the secret)
    log_(AddressText(s.address) + " is now at " + Text(at));
    if (hub_ == s.at) hub_ = at;
    s.at = at;
  }
  switch (p[4]) {
    case kData: return OnData(s, p, size, now);
    case kName: return OnName(s, p, size, now);
    case kRoom:
      if (!hosting_ && size == kRoomSize) s.pilots = p[kBody];
      return;
    case kBye:
      log_(AddressText(s.address) + " is gone");
      sessions_.erase(it);
      return;
    default: return;  // ALIVE
  }
}

void Core::Tick(uint64_t now) {
  for (auto it = sessions_.begin(); it != sessions_.end();) {
    if (now - it->second.heard > kQuietMs) {
      log_(AddressText(it->second.address) + " is no longer heard from");
      it = sessions_.erase(it);
      continue;
    }
    if (now - it->second.told > kAliveMs) {
      std::vector<uint8_t> d = Start(kAlive);
      d.resize(kBody);
      Tell(it->first, it->second, std::move(d), now);
    }
    if (now - it->second.told_names > kAliveMs) TellNames(it->first, it->second, now);  // (a lost one is made good)
    ++it;
  }
  for (auto it = calls_.begin(); it != calls_.end();) {
    if (now - it->second.wanted > kSearchMs) {
      it = calls_.erase(it);
      continue;
    }
    if (now - it->second.tried >= kRetryMs) {
      // (a cookie goes stale: after a while without an answer, start over)
      if (it->second.challenged && now / kCookieMs != (now - kRetryMs) / kCookieMs) it->second.challenged = false;
      Try(it->first, it->second, now);
    }
    ++it;
  }
}

void Core::Close() {
  for (auto& [secret, s] : sessions_) {
    std::vector<uint8_t> d = Start(kBye);
    d.resize(kBody);
    Tell(secret, s, std::move(d), s.told);
  }
  sessions_.clear();
  calls_.clear();
  waiting_.clear();
}

// --- the game's side ------------------------------------------------------------------------------------------------------------------

void Core::SetHosts(std::vector<Endpoint> hosts, uint64_t now) {
  if (hosting_) return;
  std::erase_if(calls_, [&](const auto& c) { return std::find(hosts.begin(), hosts.end(), c.first) == hosts.end(); });
  for (const Endpoint& at : hosts) {
    if (at.ip == 0 || at.port == 0 || calls_.contains(at)) continue;
    if (std::any_of(sessions_.begin(), sessions_.end(), [&](const auto& s) { return s.second.at == at; })) continue;
    if (calls_.size() >= kMostSessions) break;
    Call& call = calls_[at];
    random_(call.nonce.data(), call.nonce.size());
    call.wanted = now;
    Try(at, call, now);
  }
  hosts_ = std::move(hosts);
}

void Core::SetName(const std::u16string& name, uint64_t now) {
  const std::u16string clean = Clean(name);
  if (clean == name_) return;
  name_ = clean;
  for (auto& [secret, s] : sessions_) TellName(secret, s, address_, name_, now);
}

void Core::Join(uint32_t address) {
  if (hosting_) return;
  // (in a room the game asks for the other players' addresses too: those are behind the host)
  const auto it = ByAddress(address);
  if (it == sessions_.end() || hub_ == it->second.at) return;
  hub_ = it->second.at;
  log_("joining " + AddressText(address) + " at " + Text(hub_));
}

void Core::SendData(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, size_t size, uint64_t now) {
  if (size == 0 || size > kMostData || !IsGamePort(from_port) || !IsGamePort(to_port)) return;
  if (to == address_) return Queue(address_, from_port, to_port, data, size);  // (the game talking to itself)
  std::vector<uint8_t> d = Start(kData);
  d.resize(kDataHeader);
  d[kBody] = partner_ ? kPartnerFlag : 0;
  Put32(&d[kBody + 1], address_);
  Put32(&d[kBody + 5], to);
  Put16(&d[kBody + 9], from_port);
  Put16(&d[kBody + 11], to_port);
  d.insert(d.end(), data, data + size);
  if (to == kBroadcast) {
    if (hosting_ && !game_.host_answers_by_broadcast) return;
    for (auto& [secret, s] : sessions_)
      if (hosting_ || std::find(hosts_.begin(), hosts_.end(), s.at) != hosts_.end()) Tell(secret, s, d, now);
    if (hosting_) return;
    SetHosts(std::vector<Endpoint>(hosts_), now);  // (calls those that did not answer, or are gone, again)
    for (auto& [at, call] : calls_) {
      call.wanted = now;
      call.search = d;
    }
    return;
  }
  auto it = ByAddress(to);
  if (it == sessions_.end() && !hosting_) it = std::find_if(sessions_.begin(), sessions_.end(), [this](const auto& s) { return s.second.at == hub_; });
  if (it != sessions_.end()) Tell(it->first, it->second, std::move(d), now);
}

bool Core::Receive(uint16_t port, Packet* out) {
  const auto it = waiting_.find(port);
  if (it == waiting_.end() || it->second.empty()) return false;
  *out = std::move(it->second.front());
  it->second.pop_front();
  return true;
}

Endpoint Core::Where(uint32_t address) const {
  const auto it = ByAddress(address);
  return it == sessions_.end() ? Endpoint{} : it->second.at;
}

std::u16string Core::NameOf(uint32_t address) const {
  if (address == address_) return name_;
  if (const auto it = ByAddress(address); it != sessions_.end()) return it->second.name;
  for (const auto& [secret, s] : sessions_)
    if (s.at == hub_)
      if (const auto o = s.others.find(address); o != s.others.end()) return o->second;
  return {};
}

uint32_t Core::PilotsOf(uint32_t address) const {
  const auto it = ByAddress(address);
  return it == sessions_.end() ? 0 : it->second.pilots;
}

}  // namespace tunnel
