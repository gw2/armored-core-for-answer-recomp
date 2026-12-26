// The protocol of ONLINE's one-port connection. See tunnel_core.h.

#include "tunnel_core.h"

#include <algorithm>
#include <cstring>

namespace tunnel {
namespace {

enum Type : uint8_t { kHello = 1, kChallenge, kJoin, kWelcome, kRefused, kSealed };
enum Inner : uint8_t { kData = 6, kName, kRoom, kAlive, kBye, kSure, kSureAck, kPing, kPong, kScore, kOrder, kHostNow, kHostOver };
enum Reason : uint8_t { kFull = 1, kAddressTaken };
constexpr uint8_t kPartnerFlag = 1;

constexpr size_t kStart = 5;                       // letters, type
constexpr size_t kNonceAt = kStart, kCookieAt = kNonceAt + 8;
constexpr size_t kChallengeSize = kCookieAt + 16, kRefusedSize = kCookieAt + 1;
constexpr size_t kAddressAt = kChallengeSize, kShareAt = kAddressAt + 4, kProofAt = kShareAt + 64, kWelcomeSize = kProofAt + 16;
constexpr size_t kSecretAt = kStart, kBody = kSecretAt + 16;
constexpr size_t kNumberAt = kBody, kSealedHeader = kNumberAt + 8, kSmallestSealed = kSealedHeader + 1 + crypto::kTagSize;
// (what is opened is laid out as if it had come so: the letters, the inner type, the session, and what it carries from kBody on)
constexpr size_t kDataHeader = kBody + 13, kNameHeader = kBody + 5, kRoomSize = kBody + 1;
constexpr size_t kSureHeader = kBody + 4;  // (SURE: its number, then what DATA carries from kBody on; SURE ACK: the number)
static_assert(kChallengeSize < kHelloSize && kWelcomeSize <= kJoinSize && kShareAt + 64 <= kJoinSize);

uint64_t Get64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 0; i < 8; ++i) v = v << 8 | p[i];
  return v;
}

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
    Put32(&d[kAddressAt], address_);
    std::copy(call.exchange->share().begin(), call.exchange->share().end(), d.begin() + kShareAt);
  } else {
    d.resize(kHelloSize);
  }
  send_(at, d.data(), d.size());
}

std::optional<std::pair<crypto::Key, crypto::Key>> Core::Keys(const crypto::Exchange& mine, const uint8_t* theirs, const Trust& trust,
                                                              const Nonce& nonce, const uint8_t* joiner_share, const uint8_t* host_share,
                                                              uint32_t joiner, uint32_t host, const Secret& secret) const {
  const std::optional<crypto::Key> shared = mine.Agree(theirs);
  if (!shared) return std::nullopt;
  static constexpr char kWhat[] = "ONLINE keys";
  std::vector<uint8_t> info(kWhat, kWhat + sizeof kWhat - 1);
  info.insert(info.end(), game_.letters.begin(), game_.letters.end());
  info.insert(info.end(), nonce.begin(), nonce.end());
  info.insert(info.end(), joiner_share, joiner_share + 64);
  info.insert(info.end(), host_share, host_share + 64);
  for (uint32_t a : {joiner, host})
    for (int i = 0; i < 4; ++i) info.push_back(uint8_t(a >> (24 - 8 * i)));
  info.insert(info.end(), secret.begin(), secret.end());
  const std::vector<uint8_t> k = crypto::Hkdf(trust.key.value_or(crypto::Key{}), shared->data(), shared->size(), info, 64);
  std::pair<crypto::Key, crypto::Key> out;
  std::copy(k.begin(), k.begin() + 32, out.first.begin());
  std::copy(k.begin() + 32, k.end(), out.second.begin());
  return out;
}

void Core::OnHello(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  if (size != kHelloSize) return;
  if (!hosting_ && !(game_.meets && keys_ && keys_(at).comes)) return;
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
  if (size != kJoinSize || (!hosting_ && !(game_.meets && keys_ && keys_(at).comes))) return;
  Nonce nonce;
  std::memcpy(nonce.data(), p + kNonceAt, nonce.size());
  if (!CookieIsGood(at, nonce, p + kCookieAt, now)) return;
  const Trust trust = keys_ ? keys_(at) : Trust{};
  if (!trust.allowed) return;
  const uint32_t address = Get32(p + kAddressAt);
  if (!IsAddress(address)) return;
  if (address == address_) return Refuse(at, nonce, kAddressTaken);
  if (const auto it = ByAddress(address); it != sessions_.end()) {
    if (it->second.at == at && it->second.nonce == nonce && crypto::Same(it->second.share.data(), p + kShareAt, 64))
      return Welcome(it->first, it->second);  // (the first WELCOME was lost)
    // (the same player on another way: they left the room, came again, and their goodbye was lost)
    const bool same_player = !trust.player.empty() && trust.player == it->second.player && (hosting_ || Away(it->second, now));
    if (it->second.at.ip != at.ip && !same_player) return Refuse(at, nonce, kAddressTaken);
    sessions_.erase(it);  // the same player again, whose goodbye was lost
  }
  if (!hosting_ && !trust.player.empty()) {  // (two players who call each other at the same time: one of the calls is enough)
    const auto mine = std::find_if(calls_.begin(), calls_.end(), [&](const auto& c) { return c.second.member && keys_(c.first).player == trust.player; });
    if (mine != calls_.end()) {
      if (address_ < address) return;
      calls_.erase(mine);
    }
  }
  const auto same = std::count_if(sessions_.begin(), sessions_.end(), [&](const auto& s) { return s.second.at.ip == at.ip; });
  if (sessions_.size() >= kMostSessions || size_t(same) >= kMostSessionsPerIp) return Refuse(at, nonce, kFull);
  const crypto::Exchange mine;
  Secret secret;
  random_(secret.data(), secret.size());
  if (!mine.ok() || sessions_.contains(secret)) return;
  const auto keys = Keys(mine, p + kShareAt, trust, nonce, p + kShareAt, mine.share().data(), address, address_, secret);
  if (!keys) return;  // (not a point of the curve)
  auto out = std::make_unique<crypto::Aead>(keys->second), in = std::make_unique<crypto::Aead>(keys->first);
  std::vector<uint8_t> welcome = Start(kWelcome);
  welcome.insert(welcome.end(), nonce.begin(), nonce.end());
  welcome.insert(welcome.end(), secret.begin(), secret.end());
  welcome.resize(kWelcomeSize);
  Put32(&welcome[kAddressAt], address_);
  std::copy(mine.share().begin(), mine.share().end(), welcome.begin() + kShareAt);
  if (!out->ok() || !in->ok() || !out->Seal(0, welcome.data(), kProofAt, nullptr, 0, &welcome[kProofAt])) return;
  Session& s = sessions_[secret];
  s.at = at;
  s.nonce = nonce;
  s.address = address;
  s.heard = s.told = s.since = now;
  s.player = trust.player;
  s.member = !hosting_;
  s.out = std::move(out);
  s.in = std::move(in);
  std::memcpy(s.share.data(), p + kShareAt, 64);
  s.welcome = std::move(welcome);
  log_(AddressText(address) + " is at " + Text(at) + (trust.key ? " (keys through the server)" : " (keys of its own)"));
  Welcome(secret, s);
}

void Core::Welcome(const Secret&, const Session& s) { send_(s.at, s.welcome.data(), s.welcome.size()); }

void Core::Refuse(const Endpoint& at, const Nonce& nonce, uint8_t reason) {
  std::vector<uint8_t> d = Start(kRefused);
  d.insert(d.end(), nonce.begin(), nonce.end());
  d.push_back(reason);
  send_(at, d.data(), d.size());
}

void Core::OnWelcome(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now) {
  const auto it = calls_.find(at);
  if (size != kWelcomeSize || it == calls_.end() || !it->second.challenged || std::memcmp(it->second.nonce.data(), p + kNonceAt, 8) != 0) return;
  const uint32_t address = Get32(p + kAddressAt);
  if (!IsAddress(address) || address == address_) return;
  if (ByAddress(address) != sessions_.end()) {
    if (it->second.member) calls_.erase(it);  // (they have met already)
    return;
  }
  const Trust trust = keys_ ? keys_(at) : Trust{};
  if (!trust.allowed) return;
  Secret secret;
  std::memcpy(secret.data(), p + kCookieAt, secret.size());
  if (sessions_.contains(secret)) return;
  const crypto::Exchange& mine = *it->second.exchange;
  const auto keys = Keys(mine, p + kShareAt, trust, it->second.nonce, mine.share().data(), p + kShareAt, address_, address, secret);
  if (!keys) return;
  auto out = std::make_unique<crypto::Aead>(keys->first), in = std::make_unique<crypto::Aead>(keys->second);
  // (who does not have the keys cannot make the proof: a WELCOME made up on the way, or by the middle of a server's match, is no answer)
  if (!in->Open(0, p, kProofAt, p + kProofAt, crypto::kTagSize, nullptr) || !out->ok()) {
    log_(Text(at) + " answered without the right keys");
    return;
  }
  Session& s = sessions_[secret];
  s = {};
  s.at = at;
  s.nonce = it->second.nonce;
  s.address = address;
  s.heard = s.since = now;
  s.player = trust.player;
  s.member = it->second.member && !hosting_;
  s.proved = true;
  s.out = std::move(out);
  s.in = std::move(in);
  const std::vector<uint8_t> search = std::move(it->second.search);
  calls_.erase(it);
  log_("connected to " + AddressText(address) + " at " + Text(at) + (trust.key ? " (keys through the server)" : " (keys of its own)"));
  TellNames(secret, s, now);
  if (!search.empty()) Tell(secret, s, search, now);
}

void Core::OnRefused(const uint8_t* p, size_t size, const Endpoint& at) {
  const auto it = calls_.find(at);
  if (size != kRefusedSize || it == calls_.end() || !it->second.challenged || std::memcmp(it->second.nonce.data(), p + kNonceAt, 8) != 0) return;
  log_(Text(at) + (p[kCookieAt] == kFull ? " has no room for another connection" : " knows another copy by this one's address"));
  if (it->second.member) {  // (they may still know this copy from the last time: tried again)
    it->second.challenged = false;
    return;
  }
  calls_.erase(it);
}

// --- between copies that know each other --------------------------------------------------------------------------------------------

std::vector<uint8_t> Core::Seal(const Secret& secret, Session& s, const std::vector<uint8_t>& d) {
  // d is laid out as an opened one: sealed, it is the letters, SEALED, the session, the number, and its type and body under the key
  std::vector<uint8_t> out(d.begin(), d.begin() + kStart);
  out[4] = kSealed;
  out.insert(out.end(), secret.begin(), secret.end());
  out.resize(kSealedHeader);
  const uint64_t number = ++s.sent;
  for (int i = 0; i < 8; ++i) out[kNumberAt + i] = uint8_t(number >> (56 - 8 * i));
  std::vector<uint8_t> plain(1, d[4]);
  plain.insert(plain.end(), d.begin() + kBody, d.end());
  out.resize(kSealedHeader + plain.size() + crypto::kTagSize);
  if (!s.out || !s.out->Seal(number, out.data(), kSealedHeader, plain.data(), plain.size(), &out[kSealedHeader])) return {};
  return out;
}

void Core::Tell(const Secret& secret, Session& s, std::vector<uint8_t> d, uint64_t now) {
  const std::vector<uint8_t> out = Seal(secret, s, d);
  if (out.empty()) return;
  s.told = now;
  send_(s.at, out.data(), out.size());
}

std::vector<uint8_t> Core::SealedFor(uint32_t address, uint8_t type, const std::vector<uint8_t>& body, uint64_t) {
  const auto it = ByAddress(address);
  if (it == sessions_.end()) return {};
  std::vector<uint8_t> d = Start(type);
  d.resize(kBody);
  d.insert(d.end(), body.begin(), body.end());
  return Seal(it->first, it->second, d);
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
  if (hosting_ || from.member ? source != from.address : source == address_ || !IsAddress(source)) return;
  if (from.member && to != address_) return;
  if (!hosting_ && source != from.address) {  // the host passes it on: not for a copy this one hears itself
    const auto known = ByAddress(source);
    if (known != sessions_.end() &&
        !(known->second.member && (!known->second.proved || Since(now, known->second.since) < kSettleMs || Away(known->second, now)))) return;
  }
  if (!hosting_) from.data_heard = now;  // (an answer: its search is not sent to it again)
  if (to != kBroadcast) {  // (a connection's: see kSureForMs)
    const uint32_t key = uint32_t(to_port) << 16 | from_port;
    if (from.conns.contains(key) || from.conns.size() < kMostConns) {
      Session::Conn& c = from.conns[key];
      if (Since(now, std::max(c.heard, c.sent)) > kConnQuietMs || (c.heard == 0 && c.sent == 0)) c.started = now;
      c.heard = now;
    }
  }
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
    if (hosting_ || from.member || address == address_ || !IsAddress(address) || ByAddress(address) != sessions_.end()) return;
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
  if (p[4] != kSealed || size < kSmallestSealed || size > kSealedHeader + 1 + kSureHeader - kBody + kDataHeader - kBody + kMostData + crypto::kTagSize) return;
  Secret secret;
  std::memcpy(secret.data(), p + kSecretAt, secret.size());
  const auto it = sessions_.find(secret);
  if (it == sessions_.end()) return;
  Session& s = it->second;
  const uint64_t number = Get64(p + kNumberAt);
  std::array<uint8_t, 1 + kSureHeader - kBody + kDataHeader - kBody + kMostData> plain;
  if (!s.in || !s.replay.Fresh(number) ||  // (sent again, or too old to tell)
      !s.in->Open(number, p, kSealedHeader, p + kSealedHeader, size - kSealedHeader, plain.data())) {  // changed, or not theirs
    ++refused_;
    return;
  }
  s.replay.Take(number);
  std::vector<uint8_t> opened(kBody + size - kSmallestSealed);
  std::memcpy(opened.data(), p, kStart);
  opened[4] = plain[0];
  std::memcpy(&opened[kSecretAt], secret.data(), secret.size());
  std::memcpy(opened.data() + kBody, plain.data() + 1, opened.size() - kBody);
  p = opened.data();
  size = opened.size();
  if (s.second != now / 1000) {
    s.second = now / 1000;
    s.count = 0;
  }
  if (++s.count > kMostPerSecond) return;
  s.heard = now;
  s.proved = true;
  if (!(s.at == at)) {  // (a router gave the player another port or address: only the player can know the secret)
    log_(AddressText(s.address) + " is now at " + Text(at));
    if (hub_ == s.at) hub_ = at;
    s.at = at;
  }
  switch (p[4]) {
    case kData: return OnData(s, p, size, now);
    case kSure: {  // (a connection's early datagram: answered, and given to the game once; see kSureForMs)
      if (size <= kSureHeader + kDataHeader - kBody) return;
      const uint32_t number = Get32(p + kBody);
      std::vector<uint8_t> ack = Start(kSureAck);
      ack.resize(kSureHeader);
      Put32(&ack[kBody], number);
      Tell(it->first, s, std::move(ack), now);
      if (std::find(s.sure_taken.begin(), s.sure_taken.end(), number) != s.sure_taken.end()) return;
      s.sure_taken.push_back(number);
      if (s.sure_taken.size() > kSureSeen) s.sure_taken.pop_front();
      std::vector<uint8_t> data(p, p + kBody);
      data[4] = kData;
      data.insert(data.end(), p + kSureHeader, p + size);
      return OnData(s, data.data(), data.size(), now);
    }
    case kSureAck:
      if (size == kSureHeader) s.sure.erase(Get32(p + kBody));
      return;
    case kName: return OnName(s, p, size, now);
    case kRoom:
      if (!hosting_ && !s.member && size == kRoomSize) s.pilots = p[kBody];
      return;
    case kPing: return TellShort(it->first, s, kPong, now);
    case kPong: return;  // (heard: that is all)
    case kScore: {
      if (!hosting_ || size != kBody + 2) return;
      const uint16_t server = Get16(p + kBody);
      s.to_server = server == 0xFFFF ? std::nullopt : std::optional<uint32_t>(server);
      return;
    }
    case kOrder: return OnOrder(s, p, size, now);
    case kHostOver:
      if (hosting_ || !(s.at == hub_)) return;
      if (!s.over) log_("the host " + AddressText(s.address) + " has left the room");
      s.over = true;
      return;
    case kHostNow:  // (while the host is there, nobody else is)
      if (hosting_ || !s.member || !HostIsGone(now)) return;
      log_(AddressText(s.address) + " is the host now");
      hub_ = s.at;
      s.member = false;
      gone_since_ = 0;
      return;
    case kBye:
      log_(AddressText(s.address) + " is gone");
      sessions_.erase(it);
      return;
    default: return;  // ALIVE (and what means nothing yet)
  }
}

// --- a room whose players know each other ----------------------------------------------------------------------------------------------

bool Core::HostIsGone(uint64_t now) const {
  if (hosting_ || hub_.ip == 0) return false;
  const auto it = std::find_if(sessions_.begin(), sessions_.end(), [this](const auto& s) { return s.second.at == hub_; });
  return it == sessions_.end() || it->second.over || Away(it->second, now);
}

void Core::TellShort(const Secret& secret, Session& s, uint8_t type, uint64_t now) {
  std::vector<uint8_t> d = Start(type);
  d.resize(kBody);
  Tell(secret, s, std::move(d), now);
}

void Core::TellOrder(const Secret& secret, Session& s, uint64_t now) {
  if (order_.empty()) return;
  std::vector<uint8_t> d = Start(kOrder);
  d.resize(kBody + 5 + order_.size() * 4);
  Put32(&d[kBody], order_number_);
  d[kBody + 4] = uint8_t(order_.size());
  for (size_t i = 0; i < order_.size(); ++i) Put32(&d[kBody + 5 + i * 4], order_[i]);
  Tell(secret, s, std::move(d), now);
}

void Core::OnOrder(Session& from, const uint8_t* p, size_t size, uint64_t now) {
  if (hosting_ || size < kBody + 5) return;
  const size_t count = p[kBody + 4];
  if (count > kMostSessions || size != kBody + 5 + count * 4) return;
  const uint32_t number = Get32(p + kBody);
  // The host's word counts. When it is gone the players tell each other what they heard last, so that all of them go by the same list.
  if (from.member ? !HostIsGone(now) || number <= order_number_ : !(from.at == hub_)) return;
  order_number_ = number;
  std::vector<uint32_t> order;
  for (size_t i = 0; i < count; ++i) order.push_back(Get32(p + kBody + 5 + i * 4));
  if (order == order_) return;
  order_ = std::move(order);
  std::string text;
  for (const uint32_t a : order_) text += " " + AddressText(a) + (a == address_ ? " (this copy)" : "");
  log_("who hosts next:" + text);
}

// (a host's) The best ping to the server first: the number the lists of rooms show for a host. Who has not said theirs comes last.
void Core::OrderNext(uint64_t now) {
  std::vector<const Session*> there;
  for (const auto& [secret, s] : sessions_)
    if (!s.over && !Away(s, now)) there.push_back(&s);
  std::sort(there.begin(), there.end(), [](const Session* a, const Session* b) {
    return std::pair(a->to_server.value_or(0xFFFF), a->address) < std::pair(b->to_server.value_or(0xFFFF), b->address);
  });
  std::vector<uint32_t> order;
  std::string text;
  for (const Session* s : there) {
    order.push_back(s->address);
    text += " " + AddressText(s->address) + " (" + (s->to_server ? std::to_string(*s->to_server) : std::string("?")) + " ms)";
  }
  if (order != order_) {
    order_ = std::move(order);
    ++order_number_;
    if (!order_.empty()) log_("who hosts next:" + text);
  }
  for (auto& [secret, s] : sessions_) TellOrder(secret, s, now);
}

uint32_t Core::RankOf(uint32_t address, uint64_t now) const {
  if (const auto s = ByAddress(address); !hosting_ && s != sessions_.end() && s->second.at == hub_ && !HostIsGone(now)) return 0;
  const auto it = std::find(order_.begin(), order_.end(), address);
  return it == order_.end() ? kNoRank : uint32_t(it - order_.begin()) + 1;
}

bool Core::Meets(uint32_t address) const {
  const auto it = ByAddress(address);
  return it != sessions_.end() && it->second.member && it->second.proved;
}

void Core::Meet(const std::vector<Endpoint>& members, uint64_t now) {
  if (!game_.meets || hosting_) return;
  for (const Endpoint& at : members) {
    if (at.ip == 0 || calls_.contains(at) || calls_.size() >= kMostSessions) continue;
    const std::string player = keys_ ? keys_(at).player : std::string();
    if (std::any_of(sessions_.begin(), sessions_.end(), [&](const auto& s) {
          return s.second.member && (s.second.at == at || (!player.empty() && s.second.player == player));
        })) continue;
    auto exchange = std::make_shared<crypto::Exchange>();
    if (!exchange->ok()) return;
    Call& call = calls_[at];
    call.exchange = std::move(exchange);
    call.member = true;
    random_(call.nonce.data(), call.nonce.size());
    call.wanted = now;
    Try(at, call, now);
  }
}

void Core::Leave(uint64_t now) {
  for (auto& [secret, s] : sessions_) s.over = false;  // (a host that left its room may have another one by now)
  const size_t calls = std::erase_if(calls_, [](const auto& c) { return c.second.member; });
  size_t met = 0;
  for (auto it = sessions_.begin(); it != sessions_.end();) {
    if (!it->second.member) {
      ++it;
      continue;
    }
    TellShort(it->first, it->second, kBye, now);
    it = sessions_.erase(it);
    ++met;
  }
  if (calls + met == 0) return;
  log_("left the other players of the last room (" + std::to_string(met) + ")");
  hub_ = {};
  order_.clear();
  order_number_ = 0;
  gone_since_ = 0;
}

void Core::HostNow(uint64_t now) {
  if (!game_.meets) return;
  if (hosting_) {  // (another room of its own, after the last one)
    over_since_ = 0;
    return;
  }
  log_("this copy is the host now, with " + std::to_string(std::count_if(sessions_.begin(), sessions_.end(), [](const auto& s) { return s.second.member; })) +
       " other player(s) connected");
  hosting_ = true;
  std::erase_if(calls_, [](const auto& c) { return !c.second.member; });
  for (auto it = sessions_.begin(); it != sessions_.end();) {  // (the hosts found by the search, and the one that left)
    if (it->second.member) {
      it->second.member = false;
      ++it;
      continue;
    }
    TellShort(it->first, it->second, kBye, now);
    it = sessions_.erase(it);
  }
  hub_ = {};
  hosts_.clear();
  search_.clear();
  order_.clear();
  host_since_ = now;
  gone_since_ = ordered_ = room_told_ = 0;
  for (auto& [secret, s] : sessions_) {
    TellShort(secret, s, kHostNow, now);
    TellNames(secret, s, now);
  }
}

void Core::HostOver(uint64_t now) {
  if (!game_.meets || !hosting_) return;
  over_since_ = now;
  for (auto& [secret, s] : sessions_) TellShort(secret, s, kHostOver, now);
}

void Core::TickRoom(uint64_t now) {
  for (auto& [secret, s] : sessions_) {
    if (!(hosting_ || s.member || s.at == hub_) || Since(now, s.pinged) < kPingEveryMs) continue;
    s.pinged = now;
    TellShort(secret, s, kPing, now);
    if (hosting_ || s.member) continue;
    std::vector<uint8_t> d = Start(kScore);
    d.resize(kBody + 2);
    Put16(&d[kBody], server_ping_ ? uint16_t(std::min<uint32_t>(*server_ping_, 0xFFFE)) : 0xFFFF);
    Tell(secret, s, std::move(d), now);
  }
  if (hosting_ && !over_since_ && Since(now, ordered_) >= kPingEveryMs) {
    ordered_ = now;
    OrderNext(now);
  }
  if (!HostIsGone(now)) gone_since_ = 0;
  else if (!gone_since_) gone_since_ = now;
  // What must not be lost, often for a while: who hosts now, that the host has left, and who was to host next.
  constexpr uint64_t kOften = 500, kForMs = 30000;
  if (Since(now, room_told_) < kOften) return;
  room_told_ = now;
  for (auto& [secret, s] : sessions_) {
    if (over_since_ && Since(now, over_since_) < kForMs) TellShort(secret, s, kHostOver, now);
    else if (host_since_ && !over_since_ && Since(now, host_since_) < kForMs) TellShort(secret, s, kHostNow, now);
    else if (gone_since_ && s.member && Since(now, gone_since_) < kForMs) TellOrder(secret, s, now);
  }
}

void Core::Tick(uint64_t now) {
  if (game_.meets) TickRoom(now);
  if (refused_ != refused_told_ && Since(now, refused_at_) >= 10000) {
    log_(std::to_string(refused_ - refused_told_) + " sealed datagrams refused (changed on the way, sent again, or without the keys), " +
         std::to_string(refused_) + " in all");
    refused_told_ = refused_;
    refused_at_ = now;
  }
  for (auto it = sessions_.begin(); it != sessions_.end();) {
    if (Since(now, it->second.heard) > kQuietMs) {
      log_(AddressText(it->second.address) + " is no longer heard from");
      it = sessions_.erase(it);
      continue;
    }
    if (Since(now, it->second.told) > kAliveMs) {
      std::vector<uint8_t> d = Start(kAlive);
      d.resize(kBody);
      Tell(it->first, it->second, std::move(d), now);
    }
    if (Since(now, it->second.told_names) > kAliveMs) TellNames(it->first, it->second, now);  // (a lost one is made good)
    for (auto s = it->second.sure.begin(); s != it->second.sure.end();) {  // (SUREs not answered: see kSureForMs)
      if (Since(now, s->second.first) > kSureForMs) {
        s = it->second.sure.erase(s);
        continue;
      }
      if (Since(now, s->second.again) >= kSureAgainMs) {
        s->second.again = now;
        const std::vector<uint8_t> out = Seal(it->first, it->second, s->second.datagram);  // (one sealing for both ways: the copy that
        if (!out.empty()) {                                                                  // gets both takes the first, refuses the other)
          it->second.told = now;
          send_(it->second.at, out.data(), out.size());
          if (sure_also_) sure_also_(it->second.at, out.data(), out.size());
        }
      }
      ++s;
    }
    ++it;
  }
  // (a player's: the latest search again, to the hosts that have not answered it; see kSearchAgainMs)
  if (!hosting_ && !search_.empty() && Since(now, search_at_) < kSearchAgainForMs && Since(now, search_again_) >= kSearchAgainMs) {
    search_again_ = now;
    for (auto& [secret, s] : sessions_)
      if (s.data_heard < search_at_ && std::find(hosts_.begin(), hosts_.end(), s.at) != hosts_.end()) Tell(secret, s, search_, now);
  }
  for (auto it = calls_.begin(); it != calls_.end();) {
    if (Since(now, it->second.wanted) > (it->second.member ? kMeetForMs : kSearchMs)) {
      it = calls_.erase(it);
      continue;
    }
    if (Since(now, it->second.tried) >= kRetryMs) {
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
  std::erase_if(calls_, [&](const auto& c) { return !c.second.member && std::find(hosts.begin(), hosts.end(), c.first) == hosts.end(); });
  for (const Endpoint& at : hosts) {
    if (at.ip == 0 || at.port == 0 || calls_.contains(at)) continue;
    if (std::any_of(sessions_.begin(), sessions_.end(), [&](const auto& s) { return s.second.at == at; })) continue;
    if (calls_.size() >= kMostSessions) break;
    auto exchange = std::make_shared<crypto::Exchange>();
    if (!exchange->ok()) break;
    Call& call = calls_[at];
    call.exchange = std::move(exchange);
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
  if (it == sessions_.end() || it->second.member || hub_ == it->second.at) return;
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
    Leave(now);
    search_ = d;
    search_at_ = search_again_ = now;
    SetHosts(std::vector<Endpoint>(hosts_), now);  // (calls those that did not answer, or are gone, again)
    for (auto& [at, call] : calls_) {
      call.wanted = now;
      call.search = d;
    }
    return;
  }
  auto it = ByAddress(to);
  if (!hosting_ && (it == sessions_.end() || (it->second.member && (!it->second.proved || Away(it->second, now))))) {  // through the host
    const auto hub = std::find_if(sessions_.begin(), sessions_.end(), [this](const auto& s) { return s.second.at == hub_; });
    if (hub != sessions_.end()) it = hub;
  }
  if (it == sessions_.end()) return;
  Session& s = it->second;
  if (to_port == kBattlePort) {
    if (const uint64_t second = now / 1000; second != s.battle_second) {
      s.battle_before = second == s.battle_second + 1 ? s.battle_count : 0;
      s.battle_second = second;
      s.battle_count = 0;
    }
    ++s.battle_count;
  }
  const uint32_t key = uint32_t(from_port) << 16 | to_port;
  if (!s.conns.contains(key) && s.conns.size() >= kMostConns) s.conns.erase(s.conns.begin());
  Session::Conn& c = s.conns[key];
  if (Since(now, std::max(c.heard, c.sent)) > kConnQuietMs || (c.heard == 0 && c.sent == 0)) c.started = now;  // (a new connection)
  c.sent = now;
  if (Since(now, c.started) >= kSureForMs || s.sure.size() >= kMostSure) return Tell(it->first, s, std::move(d), now);
  // (a connection's first kSureForMs: as SURE, sent again until answered)
  std::vector<uint8_t> sure = Start(kSure);
  sure.resize(kSureHeader);
  const uint32_t number = ++s.sure_number;
  Put32(&sure[kBody], number);
  sure.insert(sure.end(), d.begin() + kBody, d.end());
  s.sure[number] = {sure, now, now};
  Tell(it->first, s, std::move(sure), now);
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

std::vector<Endpoint> Core::InBattle(uint64_t now) const {
  std::vector<Endpoint> out;
  for (const auto& [secret, s] : sessions_) {
    const uint64_t second = now / 1000;
    const uint32_t sent = second == s.battle_second ? s.battle_before : second == s.battle_second + 1 ? s.battle_count : 0;
    if (sent >= kBattlePerSecond) out.push_back(s.at);
  }
  return out;
}

uint32_t Core::PilotsOf(uint32_t address) const {
  const auto it = ByAddress(address);
  return it == sessions_.end() ? 0 : it->second.pilots;
}

}  // namespace tunnel
