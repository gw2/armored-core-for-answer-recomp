// Windows' cryptography for ONLINE's match traffic. See match_crypto.h.

#include "match_crypto.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstring>
#include <exception>

namespace tunnel::crypto {
namespace {

// The algorithms, opened once (the handles may be used by any thread).
struct Algorithms {
  BCRYPT_ALG_HANDLE hmac = nullptr, aes = nullptr, ecdh = nullptr;
  Algorithms() {
    if (BCryptOpenAlgorithmProvider(&hmac, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) != 0) hmac = nullptr;
    if (BCryptOpenAlgorithmProvider(&aes, BCRYPT_AES_ALGORITHM, nullptr, 0) != 0 ||
        BCryptSetProperty(aes, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                          sizeof(BCRYPT_CHAIN_MODE_GCM), 0) != 0)
      aes = nullptr;
    if (BCryptOpenAlgorithmProvider(&ecdh, BCRYPT_ECDH_P256_ALGORITHM, nullptr, 0) != 0) ecdh = nullptr;
  }
};
const Algorithms& Get() {
  static const Algorithms a;
  return a;
}

// The nonce of datagram `number`: four zeros and the number (a key serves one direction only).
std::array<uint8_t, 12> Nonce(uint64_t number) {
  std::array<uint8_t, 12> n{};
  for (int i = 0; i < 8; ++i) n[4 + i] = uint8_t(number >> (56 - 8 * i));
  return n;
}

}  // namespace

Key Hmac(const uint8_t* key, size_t key_size, const uint8_t* data, size_t size) {
  Key out{};
  BCRYPT_HASH_HANDLE h = nullptr;
  // (an empty key is turned down by bcrypt: HMAC takes it as a block of zeros, as one byte of zero is)
  const uint8_t zero = 0;
  if (key_size == 0) {
    key = &zero;
    key_size = 1;
  }
  if (!Get().hmac || BCryptCreateHash(Get().hmac, &h, nullptr, 0, const_cast<PUCHAR>(key), ULONG(key_size), 0) != 0) std::terminate();
  const bool ok = BCryptHashData(h, const_cast<PUCHAR>(data), ULONG(size), 0) == 0 && BCryptFinishHash(h, out.data(), ULONG(out.size()), 0) == 0;
  BCryptDestroyHash(h);
  if (!ok) std::terminate();  // (keys made of nothing would be worse than no game)
  return out;
}

std::vector<uint8_t> Hkdf(const Key& salt, const uint8_t* secret, size_t secret_size, const std::vector<uint8_t>& info, size_t out_size) {
  const Key prk = Hmac(salt.data(), salt.size(), secret, secret_size);
  std::vector<uint8_t> out, t;
  for (uint8_t i = 1; out.size() < out_size; ++i) {
    std::vector<uint8_t> m = t;
    m.insert(m.end(), info.begin(), info.end());
    m.push_back(i);
    const Key block = Hmac(prk, m);
    t.assign(block.begin(), block.end());
    out.insert(out.end(), block.begin(), block.end());
  }
  out.resize(out_size);
  return out;
}

bool Same(const uint8_t* a, const uint8_t* b, size_t size) {
  uint8_t different = 0;
  for (size_t i = 0; i < size; ++i) different |= uint8_t(a[i] ^ b[i]);
  return different == 0;
}

// --- the key exchange ---------------------------------------------------------------------------------------------------------------

Exchange::Exchange() {
  BCRYPT_KEY_HANDLE k = nullptr;
  if (!Get().ecdh || BCryptGenerateKeyPair(Get().ecdh, &k, 256, 0) != 0) return;
  std::array<uint8_t, sizeof(BCRYPT_ECCKEY_BLOB) + 64> blob{};
  ULONG got = 0;
  if (BCryptFinalizeKeyPair(k, 0) != 0 || BCryptExportKey(k, nullptr, BCRYPT_ECCPUBLIC_BLOB, blob.data(), ULONG(blob.size()), &got, 0) != 0 ||
      got != blob.size()) {
    BCryptDestroyKey(k);
    return;
  }
  std::memcpy(share_.data(), blob.data() + sizeof(BCRYPT_ECCKEY_BLOB), share_.size());
  key_ = k;
}

Exchange::~Exchange() {
  if (key_) BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key_));
}

std::optional<Key> Exchange::Agree(const uint8_t* other) const {
  if (!key_) return std::nullopt;
  std::array<uint8_t, sizeof(BCRYPT_ECCKEY_BLOB) + 64> blob{};
  BCRYPT_ECCKEY_BLOB head{BCRYPT_ECDH_PUBLIC_P256_MAGIC, 32};
  std::memcpy(blob.data(), &head, sizeof head);
  std::memcpy(blob.data() + sizeof head, other, 64);
  // (bcrypt checks that the point is on the curve: a made-up one is refused here)
  BCRYPT_KEY_HANDLE theirs = nullptr;
  if (BCryptImportKeyPair(Get().ecdh, nullptr, BCRYPT_ECCPUBLIC_BLOB, &theirs, blob.data(), ULONG(blob.size()), 0) != 0) return std::nullopt;
  BCRYPT_SECRET_HANDLE secret = nullptr;
  Key out{};
  ULONG got = 0;
  const bool ok = BCryptSecretAgreement(static_cast<BCRYPT_KEY_HANDLE>(key_), theirs, &secret, 0) == 0 &&
                  BCryptDeriveKey(secret, BCRYPT_KDF_RAW_SECRET, nullptr, out.data(), ULONG(out.size()), &got, 0) == 0 && got == out.size();
  if (secret) BCryptDestroySecret(secret);
  BCryptDestroyKey(theirs);
  if (!ok) return std::nullopt;
  std::reverse(out.begin(), out.end());  // (bcrypt gives the raw secret little-endian)
  const Key zero{};
  if (Same(out.data(), zero.data(), out.size())) return std::nullopt;
  return out;
}

// --- sealing ------------------------------------------------------------------------------------------------------------------------

Aead::Aead(const Key& key) {
  BCRYPT_KEY_HANDLE k = nullptr;
  if (Get().aes && BCryptGenerateSymmetricKey(Get().aes, &k, nullptr, 0, const_cast<PUCHAR>(key.data()), ULONG(key.size()), 0) == 0) key_ = k;
}

Aead::~Aead() {
  if (key_) BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(key_));
}

bool Aead::Seal(uint64_t number, const uint8_t* extra, size_t extra_size, const uint8_t* data, size_t size, uint8_t* out) const {
  if (!key_) return false;
  std::array<uint8_t, 12> nonce = Nonce(number);
  BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
  BCRYPT_INIT_AUTH_MODE_INFO(info);
  info.pbNonce = nonce.data();
  info.cbNonce = ULONG(nonce.size());
  info.pbAuthData = const_cast<PUCHAR>(extra);
  info.cbAuthData = ULONG(extra_size);
  info.pbTag = out + size;
  info.cbTag = ULONG(kTagSize);
  ULONG got = 0;
  // (an output of nullptr only asks bcrypt how large it would be, and nothing is sealed: never pass it, not even for nothing)
  uint8_t nothing[1] = {0}, none[1];
  return BCryptEncrypt(static_cast<BCRYPT_KEY_HANDLE>(key_), const_cast<PUCHAR>(size ? data : nothing), ULONG(size), &info, nullptr, 0,
                       size ? out : none, ULONG(size), &got, 0) == 0 &&
         got == size;
}

bool Aead::Open(uint64_t number, const uint8_t* extra, size_t extra_size, const uint8_t* data, size_t size, uint8_t* out) const {
  if (!key_ || size < kTagSize) return false;
  const size_t plain = size - kTagSize;
  std::array<uint8_t, 12> nonce = Nonce(number);
  std::array<uint8_t, kTagSize> tag;
  std::memcpy(tag.data(), data + plain, kTagSize);
  BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
  BCRYPT_INIT_AUTH_MODE_INFO(info);
  info.pbNonce = nonce.data();
  info.cbNonce = ULONG(nonce.size());
  info.pbAuthData = const_cast<PUCHAR>(extra);
  info.cbAuthData = ULONG(extra_size);
  info.pbTag = tag.data();
  info.cbTag = ULONG(kTagSize);
  ULONG got = 0;
  uint8_t nothing[1] = {0}, none[1];
  return BCryptDecrypt(static_cast<BCRYPT_KEY_HANDLE>(key_), const_cast<PUCHAR>(plain ? data : nothing), ULONG(plain), &info, nullptr, 0,
                       plain ? out : none, ULONG(plain), &got, 0) == 0 &&
         got == plain;
}

// --- replays ------------------------------------------------------------------------------------------------------------------------

bool Replay::Fresh(uint64_t n) const {
  if (n == 0) return false;
  if (n > top_) return true;
  if (top_ - n >= kWindow) return false;
  return (seen_[(n % kWindow) / 64] >> (n % 64) & 1) == 0;
}

void Replay::Take(uint64_t n) {
  if (!Fresh(n)) return;
  if (n > top_) {
    if (n - top_ >= kWindow) seen_ = {};
    else
      for (uint64_t m = top_ + 1; m < n; ++m) seen_[(m % kWindow) / 64] &= ~(uint64_t(1) << (m % 64));
    top_ = n;
  }
  seen_[(n % kWindow) / 64] |= uint64_t(1) << (n % 64);
}

}  // namespace tunnel::crypto
