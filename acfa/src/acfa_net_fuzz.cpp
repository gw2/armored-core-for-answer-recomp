// Armored Core: For Answer - a test of the game's network code, from the inside: what other players send is damaged after it was unpacked, so
// that the damage reaches the code that uses the messages, which tests/tunnel/fuzz_proxy.py seldom does. Only in a build configured with
// -DACFA_NET_FUZZ=ON, never in one for playing.

#include "acfa_net_fuzz.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

REXCVAR_DEFINE_STRING(acfa_net_fuzz, "", "ACFA",
                      "Damage what other players send (testing): a text file with the share of messages to damage, e.g. 0.05, a seed, and how many "
                      "messages a second to make up for each stream. It is read every second, so they can change while the game runs");

REX_EXTERN(sub_82670388);  // std::string::append(bytes, count)

namespace {

using Clock = std::chrono::steady_clock;

struct Message {
  uint32_t type;
  std::vector<uint8_t> data;
};

std::mutex g_mutex;  // everything below
std::mt19937 g_random;
double g_share = 0, g_made_up = 0;
uint32_t g_seed = 0;
Clock::time_point g_looked{};
std::map<uint32_t, std::vector<Message>> g_seen;        // by port
std::map<uint32_t, Clock::time_point> g_next;           // by stream

void Look() {
  const auto now = Clock::now();
  if (now - g_looked < std::chrono::seconds(1)) return;
  g_looked = now;
  double share = 0, made_up = 0;
  uint32_t seed = 0;
  std::ifstream f(REXCVAR_GET(acfa_net_fuzz));
  if (!(f >> share >> seed)) return;
  f >> made_up;
  if (seed != g_seed) g_random.seed(seed);
  g_seed = seed;
  g_share = share;
  g_made_up = made_up;
}

std::string Damage(uint8_t* p, uint32_t size) {
  static constexpr uint32_t kNumbers[] = {0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0, 0xFFFF, 0x7FFF, 0x100, 64, 8};
  auto& r = g_random;
  std::string what;
  for (unsigned n = 1 + r() % 3; size && n--;) {
    uint32_t at = r() % size;
    uint32_t before = 0, after = 0, length = 1;
    if (r() % 8 == 0) {  // (a text without an end)
      length = std::min<uint32_t>(1 + r() % 200, size - at);
      before = p[at];
      after = 0x21;
      std::fill_n(p + at, length, uint8_t(after));
    } else if (r() % 3 == 0) {
      before = p[at];
      after = p[at] ^= uint8_t(1u << (r() % 8));
    } else {
      const uint32_t v = kNumbers[r() % std::size(kNumbers)];
      if (r() % 2) at &= ~3u;  // (most numbers are words)
      length = std::min<uint32_t>(r() % 3 ? 4 : 2, size - at);
      for (uint32_t i = 0; i < length; ++i) {
        before = before << 8 | p[at + i];
        p[at + i] = uint8_t(v >> (8 * (length - 1 - i)));
        after = after << 8 | p[at + i];
      }
    }
    char b[48];
    std::snprintf(b, sizeof b, " @%u/%u %X>%X", at, length, before, after);
    what += b;
  }
  return what;
}

}  // namespace

void AcfaFuzzReceived(uint8_t* message, uint32_t size, uint32_t type, uint32_t port, uint32_t reader) {
  if (REXCVAR_GET(acfa_net_fuzz).empty()) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  Look();
  auto& seen = g_seen[port];
  const auto same = std::find_if(seen.begin(), seen.end(), [&](const Message& m) { return m.type == type; });
  if (same != seen.end()) same->data.assign(message, message + size);
  else {
    seen.push_back({type, {message, message + size}});
    char name[32];  // (each kind once, for looking at)
    std::snprintf(name, sizeof name, ".%X_%02X.bin", port, type);
    std::ofstream(REXCVAR_GET(acfa_net_fuzz) + name, std::ios::binary).write(reinterpret_cast<const char*>(message), size);
  }
  if (std::uniform_real_distribution<>()(g_random) >= g_share) return;
  const std::string what = Damage(message, size);
  REXLOG_INFO("[acfa] fuzz: port {:X} type {:X}, {} bytes, for {:08X}:{}", port, type, size, reader, what);
}

void AcfaFuzzForge(PPCContext& ctx, uint8_t* base, uint32_t bytes, uint32_t port) {
  if (REXCVAR_GET(acfa_net_fuzz).empty()) return;
  static uint32_t memory = 0;
  uint32_t length = 0;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    Look();
    auto& seen = g_seen[port];
    const auto now = Clock::now();
    if (g_made_up <= 0 || seen.empty() || now < g_next[bytes]) return;
    g_next[bytes] = now + std::chrono::microseconds(int64_t(1e6 / g_made_up));
    if (!memory) memory = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x10000);
    Message m = seen[g_random() % seen.size()];
    if (g_random() % 3 == 0) m.type = g_random() % 2 ? g_random() % 0x20 : 0x80 + g_random() % 8;  // (the types there are)
    if (g_random() % 4 == 0) m.data.resize(g_random() % 2 ? g_random() % (m.data.size() + 1) : g_random() % 2000, uint8_t(g_random()));
    m.data.resize(std::min<size_t>(m.data.size(), 0xFF00));
    const std::string what = Damage(m.data.data(), uint32_t(m.data.size()));
    length = uint32_t(m.data.size()) + 4;
    uint8_t* p = base + memory;
    p[0] = uint8_t(m.type >> 8), p[1] = uint8_t(m.type), p[2] = uint8_t(length >> 8), p[3] = uint8_t(length);
    std::copy(m.data.begin(), m.data.end(), p + 4);
    REXLOG_INFO("[acfa] fuzz: made up port {:X} type {:X}, {} bytes:{}", port, m.type, length - 4, what);
  }
  ctx.r3.u64 = bytes;
  ctx.r4.u64 = memory;
  ctx.r5.u64 = length;
  sub_82670388(ctx, base);
}
