// How two players reach each other without a port forwarded by either. See relay_core.h.

#include "relay_core.h"

#include <algorithm>
#include <cstring>

namespace tunnel {
namespace {

constexpr char kMagic[4] = {'A', 'C', 'N', '2'};  // (2: the match's keys come from the server over HTTPS)
enum Type : uint8_t { kHere = 1, kCookie, kSeen, kCall, kPeer, kPass, kNo, kPunch, kDirect };
constexpr size_t kStart = 5, kHereSize = 64, kCallSize = 96;
constexpr size_t kCookieSize = kStart + 16, kSeenSize = kStart + 14, kPeerSize = kStart + 71, kPassHeader = kStart + 16, kNoSize = kStart + 23;
constexpr size_t kPunchSize = kStart + 22, kDirectHeader = kStart + 17;

constexpr uint64_t kHereMs = 5000, kHereRetryMs = 400;  // (well within the half minute after which routers forget)
constexpr uint64_t kCallMs = 500, kCallForMs = 10000;   // (as long as tunnel_core.h tries a host)
constexpr uint64_t kPunchMs = 200, kPunchForMs = 10000; // while there is no direct way yet
constexpr uint64_t kPunchSlowMs = 5000;                 // and after that: routers change their minds
constexpr uint64_t kPingMs = 500, kDirectMs = 2000;     // a direct way that has not answered for this long is not used
constexpr uint64_t kForgetMs = 90000;
constexpr size_t kMostPaths = 128;
constexpr uint8_t kHostAway = 3;  // (a NO that can change at any moment: the host has only just listed its room)

uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
void Put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (24 - 8 * i));
}
Endpoint GetEndpoint(const uint8_t* p) { return {Get32(p), uint16_t((p[4] << 8) | p[5])}; }
void PutEndpoint(uint8_t* p, const Endpoint& e) {
  Put32(p, e.ip);
  p[4] = uint8_t(e.port >> 8);
  p[5] = uint8_t(e.port);
}
// Somewhere a player can be (the server is believed as little as anybody: not this PC itself, nobody, everybody or a group).
bool IsPlace(const Endpoint& e) {
  const uint32_t top = e.ip >> 24;
  return e.port != 0 && top != 0 && top != 127 && top < 224;
}

template <size_t N>
std::optional<std::array<uint8_t, N>> FromHex(const std::string& hex) {
  std::array<uint8_t, N> out{};
  if (hex.size() != N * 2) return std::nullopt;
  for (size_t i = 0; i < hex.size(); ++i) {
    const char c = hex[i];
    const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (v < 0) return std::nullopt;
    out[i / 2] = uint8_t(out[i / 2] << 4 | v);
  }
  return out;
}

}  // namespace

std::optional<Paths::Token> Paths::TokenFrom(const std::string& hex) { return FromHex<16>(hex); }
std::optional<Paths::Match> Paths::MatchFrom(const std::string& hex) { return FromHex<6>(hex); }
std::optional<crypto::Key> Paths::KeyFrom(const std::string& hex) { return FromHex<32>(hex); }

namespace {
Paths::Token PunchKey(const crypto::Key& match_key) {
  static constexpr char kWhat[] = "ONLINE punch";
  const crypto::Key k = crypto::Hmac(match_key.data(), match_key.size(), reinterpret_cast<const uint8_t*>(kWhat), sizeof kWhat - 1);
  Paths::Token out;
  std::copy(k.begin(), k.begin() + out.size(), out.begin());
  return out;
}
}  // namespace

std::optional<crypto::Key> Paths::KeyOf(const Endpoint& e) const {
  const auto it = paths_.find(e.ip);
  if (!IsStandIn(e) || it == paths_.end() || !it->second.keyed) return std::nullopt;
  return it->second.match_key;
}

void Paths::AddRoomKey(const Match& room, const crypto::Key& key) {
  if (more_keys_.size() >= 32) more_keys_.clear();  // (rooms of long ago)
  more_keys_[room] = key;
}

void Paths::SetPlayer(const Endpoint& e, const Token& player) {
  if (const auto it = paths_.find(e.ip); IsStandIn(e) && it != paths_.end() && it->second.called) it->second.player = player;
}

bool Paths::Came(const Endpoint& e) const {
  const auto it = paths_.find(e.ip);
  return IsStandIn(e) && it != paths_.end() && it->second.keyed && !it->second.called;
}

std::string Paths::PlayerAt(const Endpoint& e) const {
  const auto it = paths_.find(e.ip);
  if (!IsStandIn(e) || it == paths_.end() || !it->second.keyed || it->second.player == Token{}) return "";
  std::string out;
  for (const uint8_t b : it->second.player) {
    out += "0123456789abcdef"[b >> 4];
    out += "0123456789abcdef"[b & 15];
  }
  return out;
}

std::vector<uint8_t> Paths::Start(uint8_t type) const {
  std::vector<uint8_t> d(kMagic, kMagic + 4);
  d.push_back(type);
  return d;
}

uint32_t Paths::NewStandIn() {
  do last_ = last_ % 0xFFFFFF + 1;
  while (paths_.contains(last_));
  return last_;
}

void Paths::UseServer(const Endpoint& server, const Token& token, const Endpoint& local, uint64_t now, const std::optional<crypto::Key>& room_key) {
  room_key_ = room_key;
  if (server == server_ && token == token_) return;
  if (!(server == server_)) paths_.clear();  // (channels of another server)
  server_ = server;
  token_ = token;
  local_ = local;
  cookie_ = {};
  seen_at_ = 0;
  Here(now);
}

void Paths::Here(uint64_t now) {
  here_tried_ = now;
  random_(nonce_.data(), nonce_.size());
  std::vector<uint8_t> d = Start(kHere);
  d.insert(d.end(), token_.begin(), token_.end());
  d.insert(d.end(), nonce_.begin(), nonce_.end());
  d.insert(d.end(), cookie_.begin(), cookie_.end());
  d.resize(kHereSize);
  PutEndpoint(&d[kStart + 32], local_);
  send_(server_, d.data(), d.size());
}

std::vector<Endpoint> Paths::Call(const std::vector<std::pair<Match, crypto::Key>>& rooms, uint64_t now) {
  std::vector<Endpoint> out;
  for (const auto& [m, match_key] : rooms) {
    auto it = std::find_if(paths_.begin(), paths_.end(), [&](const auto& p) { return p.second.called && p.second.match == m; });
    if (it == paths_.end()) {
      if (paths_.size() >= kMostPaths) break;
      it = paths_.emplace(NewStandIn(), Path{}).first;
      it->second.match = m;
      it->second.called = true;
    }
    Path& path = it->second;
    if (!path.keyed || path.match_key != match_key) {  // (a list from a server started again: what was found with the old key is no more)
      path.peer = false;
      path.direct_heard = 0;
      path.passed = false;
    }
    path.match_key = match_key;
    path.keyed = true;
    path.punch = PunchKey(match_key);
    path.refused = false;
    path.used = now;
    out.push_back({it->first, 1});
  }
  Tick(now);
  return out;
}

size_t Paths::Waiting() const {
  return size_t(std::count_if(paths_.begin(), paths_.end(), [](const auto& p) { return p.second.called && !p.second.peer && !p.second.refused; }));
}

bool Paths::IsDirect(const Endpoint& e, uint64_t now) const {
  const auto it = paths_.find(e.ip);
  return it != paths_.end() && it->second.direct_heard != 0 && Since(now, it->second.direct_heard) < kDirectMs;
}

void Paths::OnPeer(const uint8_t* p, uint64_t now) {
  if (std::memcmp(p + kStart, token_.data(), 16) != 0) return;
  Match match;
  std::memcpy(match.data(), p + kStart + 16, match.size());
  Key key, player;
  std::memcpy(key.data(), p + kStart + 26, 16);
  std::memcpy(player.data(), p + kStart + 42, 16);  // (the player's id: a host's only)
  const uint32_t channel = Get32(p + kStart + 22);
  const uint8_t side = p[kStart + 58];
  const auto more = more_keys_.find(match);
  const std::optional<crypto::Key> room_key = more != more_keys_.end() ? std::optional(more->second) : room_key_;
  if (side > 1 || (side == 1 && !room_key)) return;
  // (side 0 called; the host, 1, hears of a player here for the first time)
  auto it = std::find_if(paths_.begin(), paths_.end(), [&](const auto& x) {
    return side == 0 ? x.second.called && x.second.match == match : !x.second.called && x.second.match == match && x.second.key == key;
  });
  if (it == paths_.end()) {
    if (side == 0 || paths_.size() >= kMostPaths) return;
    it = paths_.emplace(NewStandIn(), Path{}).first;
    it->second.match = match;
    it->second.used = now;
  }
  Path& path = it->second;
  if (side == 1) {
    path.match_key = crypto::Hmac(room_key->data(), room_key->size(), player.data(), player.size());
    std::copy(player.begin(), player.end(), path.player.begin());
    path.keyed = true;
  }
  if (!path.keyed) return;
  const Token punch = PunchKey(path.match_key);
  std::vector<Endpoint> tries;
  for (size_t at : {size_t(59), size_t(65)})
    if (const Endpoint e = GetEndpoint(p + kStart + at); IsPlace(e)) tries.push_back(e);
  const bool same = path.peer && path.key == key && path.told == tries;
  path.peer = true;
  path.refused = false;
  if (same) return;
  if (path.key != key) {  // another channel (the server was started again, or forgot the old one)
    path.direct_heard = 0;
    path.passed = false;
  }
  path.channel = channel;
  path.key = key;
  path.punch = punch;
  path.side = side;
  path.told = path.tries = std::move(tries);
  path.punching_since = now;
  Punch(path, now);
}

void Paths::Punch(Path& path, uint64_t now) {
  path.punched = now;
  std::vector<uint8_t> d = Start(kPunch);
  d.insert(d.end(), path.punch.begin(), path.punch.end());
  d.push_back(path.side);
  d.push_back(0);
  d.resize(kPunchSize);
  Put32(&d[kStart + 18], ++path.number);
  if (path.direct_heard && Since(now, path.direct_heard) < kDirectMs) return send_(path.direct, d.data(), d.size());
  for (const Endpoint& e : path.tries) send_(e, d.data(), d.size());
}

void Paths::OnPunch(const uint8_t* p, const Endpoint& at, uint64_t now) {
  for (auto& [address, path] : paths_) {
    if (!path.peer || std::memcmp(p + kStart, path.punch.data(), 16) != 0 || p[kStart + 16] == path.side) continue;
    if (p[kStart + 17] == 0) {  // answered to where it came from, whatever the server said
      std::vector<uint8_t> d(p, p + kPunchSize);
      d[kStart + 16] = path.side;
      d[kStart + 17] = 1;
      send_(at, d.data(), d.size());
      // (a router that gives every connection another port: the other side is here, and not where the server saw it)
      if (std::find(path.tries.begin(), path.tries.end(), at) == path.tries.end() && path.tries.size() < 6) {
        path.tries.push_back(at);
        Punch(path, now);
      }
      return;
    }
    if (path.number - Get32(p + kStart + 18) > 20) return;  // (an answer to something recent only)
    const bool was = path.direct_heard && Since(now, path.direct_heard) < kDirectMs;
    if (was && !(path.direct == at)) return;  // (one way at a time)
    if (!was) log_("player " + std::to_string(address) + " is reached directly at " + Text(at));
    path.direct = at;
    path.direct_heard = now;
    return;
  }
}

bool Paths::Arrived(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now, Endpoint* from, const uint8_t** inner, size_t* inner_size) {
  *inner = nullptr;
  *inner_size = 0;
  if (size < kStart || std::memcmp(p, kMagic, 4) != 0) return false;
  const uint8_t type = p[4];
  if (type == kPunch) {
    if (size == kPunchSize && !never_direct_) OnPunch(p, at, now);
    return true;
  }
  if (type == kDirect) {
    if (size <= kDirectHeader) return true;
    for (auto& [address, path] : paths_)
      if (path.peer && std::memcmp(p + kStart, path.punch.data(), 16) == 0 && p[kStart + 16] != path.side) {
        path.used = now;
        *from = {address, 1};
        *inner = p + kDirectHeader;
        *inner_size = size - kDirectHeader;
        break;
      }
    return true;
  }
  if (server_.ip == 0 || !(at == server_)) return true;
  switch (type) {
    case kCookie:
      if (size == kCookieSize && std::memcmp(p + kStart, nonce_.data(), 8) == 0) {
        std::memcpy(cookie_.data(), p + kStart + 8, 8);
        Here(now);
      }
      break;
    case kSeen:
      if (size == kSeenSize && std::memcmp(p + kStart, nonce_.data(), 8) == 0) {
        if (!seen_at_) log_("the server sees this copy at " + Text(GetEndpoint(p + kStart + 8)));
        seen_at_ = now;
        Tick(now);  // (calls waited for this)
      }
      break;
    case kPeer:
      if (size == kPeerSize) OnPeer(p, now);
      break;
    case kNo:
      if (size == kNoSize && p[kStart + 22] != kHostAway && std::memcmp(p + kStart, token_.data(), 16) == 0)
        for (auto& [address, path] : paths_)
          if (path.called && !path.peer && std::memcmp(p + kStart + 16, path.match.data(), 6) == 0) {
            if (!path.refused) log_("the server cannot connect room " + std::to_string(address) + " (reason " + std::to_string(p[kStart + 22]) + ")");
            path.refused = true;
          }
      break;
    case kPass:
      if (size <= kPassHeader) break;
      for (auto& [address, path] : paths_)
        if (path.peer && std::memcmp(p + kStart, path.key.data(), 16) == 0) {
          if (!path.passed) log_("player " + std::to_string(address) + " is heard through the server");
          path.passed = true;
          path.used = now;
          *from = {address, 1};
          *inner = p + kPassHeader;
          *inner_size = size - kPassHeader;
          break;
        }
      break;
    default: break;
  }
  return true;
}

void Paths::Send(const Endpoint& to, const uint8_t* data, size_t size, uint64_t now) {
  const auto it = paths_.find(to.ip);
  if (it == paths_.end()) return;
  Path& path = it->second;
  path.used = now;
  if (!path.peer) return;  // (not yet: tunnel_core.h tries again)
  std::vector<uint8_t> d;
  if (path.direct_heard && Since(now, path.direct_heard) < kDirectMs) {
    d = Start(kDirect);
    d.insert(d.end(), path.punch.begin(), path.punch.end());
    d.push_back(path.side);
    d.insert(d.end(), data, data + size);
    send_(path.direct, d.data(), d.size());
    return;
  }
  d = Start(kPass);
  d.insert(d.end(), path.key.begin(), path.key.end());
  d.insert(d.end(), data, data + size);
  send_(server_, d.data(), d.size());
}

void Paths::SendThroughServer(const Endpoint& to, const uint8_t* data, size_t size, uint64_t now) {
  const auto it = paths_.find(to.ip);
  if (it == paths_.end() || !it->second.peer || server_.ip == 0) return;
  it->second.used = now;
  std::vector<uint8_t> d = Start(kPass);
  d.insert(d.end(), it->second.key.begin(), it->second.key.end());
  d.insert(d.end(), data, data + size);
  send_(server_, d.data(), d.size());
}

void Paths::Tick(uint64_t now) {
  if (server_.ip == 0) return;
  if (Since(now, here_tried_) >= (seen_at_ && Since(now, seen_at_) < kHereMs + 1000 ? kHereMs : kHereRetryMs)) Here(now);
  for (auto it = paths_.begin(); it != paths_.end();) {
    Path& path = it->second;
    if (Since(now, path.used) > kForgetMs) {
      it = paths_.erase(it);
      continue;
    }
    // Asked again until the other side is heard (it may have missed being told), and once in a while, so that the channel stays.
    const bool heard = path.passed || path.direct_heard;
    const uint64_t often = heard ? 20000 : Since(now, path.used) < kCallForMs ? kCallMs : 20000;
    if (path.called && seen_at_ && !path.refused && Since(now, path.call_tried) >= often) {
      path.call_tried = now;
      std::vector<uint8_t> d = Start(kCall);
      d.insert(d.end(), token_.begin(), token_.end());
      d.insert(d.end(), path.match.begin(), path.match.end());
      d.resize(kCallSize);
      send_(server_, d.data(), d.size());
    }
    if (path.peer) {
      const bool direct = path.direct_heard && Since(now, path.direct_heard) < kDirectMs;
      if (!direct && path.direct_heard) {
        log_("player " + std::to_string(it->first) + " is not reached directly any more: through the server again");
        path.direct_heard = 0;
        path.punching_since = now;
      }
      const uint64_t every = direct ? kPingMs : Since(now, path.punching_since) < kPunchForMs ? kPunchMs : kPunchSlowMs;
      if (Since(now, path.punched) >= every) Punch(path, now);
    }
    ++it;
  }
}

}  // namespace tunnel
