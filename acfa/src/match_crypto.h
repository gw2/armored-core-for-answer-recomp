// What keeps ONLINE's match traffic private and whole (tunnel_core.h, relay_core.h): Windows' own cryptography (bcrypt), so nothing of
// ours does the mathematics. The same file serves the Armored Core 4 port and the For Answer port.
//   - AES-256-GCM seals every datagram between two copies: nobody without the key reads it, and a changed or made-up one is refused.
//   - ECDH on P-256 gives two copies a secret that nobody who only watches can work out.
//   - HMAC-SHA256 (and HKDF, RFC 5869, made of it) turns secrets into keys.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace tunnel::crypto {

using Key = std::array<uint8_t, 32>;
using Share = std::array<uint8_t, 64>;  // a public key of P-256: x and y, big-endian
constexpr size_t kTagSize = 16;

Key Hmac(const uint8_t* key, size_t key_size, const uint8_t* data, size_t size);
inline Key Hmac(const Key& key, const std::vector<uint8_t>& data) { return Hmac(key.data(), key.size(), data.data(), data.size()); }
// HKDF-SHA256: `out_size` bytes (at most 255 * 32) from a secret, with a salt and what they are for.
std::vector<uint8_t> Hkdf(const Key& salt, const uint8_t* secret, size_t secret_size, const std::vector<uint8_t>& info, size_t out_size);
// Do two secrets match? (in a time that does not tell where they differ)
bool Same(const uint8_t* a, const uint8_t* b, size_t size);

// One side of a key exchange: a fresh key pair, used once.
class Exchange {
 public:
  Exchange();
  ~Exchange();
  Exchange(const Exchange&) = delete;
  Exchange& operator=(const Exchange&) = delete;
  bool ok() const { return key_ != nullptr; }
  const Share& share() const { return share_; }
  // The secret both sides come to (nothing if the other's share is not a point of the curve).
  std::optional<Key> Agree(const uint8_t* other) const;

 private:
  void* key_ = nullptr;
  Share share_{};
};

// A key of AES-256-GCM, for one direction. The number of each datagram makes its nonce: never the same number twice with one key.
class Aead {
 public:
  explicit Aead(const Key& key);
  ~Aead();
  Aead(const Aead&) = delete;
  Aead& operator=(const Aead&) = delete;
  bool ok() const { return key_ != nullptr; }
  // out: size + kTagSize bytes. extra: what is checked along with it but not hidden.
  bool Seal(uint64_t number, const uint8_t* extra, size_t extra_size, const uint8_t* data, size_t size, uint8_t* out) const;
  // data: size bytes, the tag at their end. out: size - kTagSize bytes. False: not sealed with this key, or changed.
  bool Open(uint64_t number, const uint8_t* extra, size_t extra_size, const uint8_t* data, size_t size, uint8_t* out) const;

 private:
  void* key_ = nullptr;
};

// The numbers already taken: a datagram that comes again, or is too old to tell, is refused.
class Replay {
 public:
  static constexpr uint64_t kWindow = 1024;
  bool Fresh(uint64_t number) const;
  void Take(uint64_t number);  // (only once it has been opened)

 private:
  uint64_t top_ = 0;  // the highest taken (0: none; the numbers start at 1)
  std::array<uint64_t, kWindow / 64> seen_{};
};

}  // namespace tunnel::crypto
