// Armored Core For Answer - a test of the cheat detection: a copy that cheats. What it sends of its own match is falsified on the way out, as a changed
// game would, so everything after it (the other copy's game, the server) is the real thing. Only in the test's own build (ACFA_NET_FUZZ=ON,
// tools/fuzz_build.ps1), never in one for playing.
//
//   --acfa_cheat=ap|shield|speed|clock|result|tuning|blade      (result: the match's host decides it, so only the host can cheat there)

#include "acfa_cheat_test.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

REXCVAR_DEFINE_STRING(acfa_cheat, "", "ACFA", "Cheat in matches (testing the cheat detection): ap, shield, speed, clock, result, tuning or blade");

REX_EXTERN(__imp__sub_8265D6C8);   // Match::Send(match, type, place, data, size): how this pilot's AC is
REX_EXTERN(__imp__sub_8265D040);   // Match::SendToAll(match, type, data, size)
REX_EXTERN(__imp__sub_82694868);   // Lobby::Item: what it sends of itself

namespace {

constexpr uint32_t kState = 0, kStateSize = 32, kLongest = 0x80;  // (matches of two; with more pilots the form is another)
constexpr uint32_t kX = 9, kAp = 29;
constexpr double kFrom = 5;  // seconds into the match

uint32_t Get(const uint8_t* base, uint32_t a) { return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3]; }
void Put(uint8_t* base, uint32_t a, uint32_t v) {
  for (int i = 0; i < 4; ++i) base[a + i] = uint8_t(v >> (24 - 8 * i));
}
bool Is(const char* cheat) { return REXCVAR_GET(acfa_cheat) == cheat; }

struct Match {
  std::chrono::steady_clock::time_point began{}, last{};
  int ap = 0;
  uint8_t blade = 0;
  bool told = false;
} g_match;

// Changes a message about this pilot's AC (at `p`, of `size` bytes, with room behind it). Returns its new size.
uint32_t Falsify(uint8_t* p, uint32_t size) {
  const auto now = std::chrono::steady_clock::now();
  const int ap = p[kAp] << 8 | p[kAp + 1];
  if (now - g_match.last > std::chrono::seconds(5)) {
    g_match = {};
    g_match.began = now;
  }
  g_match.last = now;
  g_match.ap = std::max(g_match.ap, ap);
  auto say = [&](int said) { p[kAp] = uint8_t(said >> 8), p[kAp + 1] = uint8_t(said); };
  if (Is("shield") && ap > 0) say(g_match.ap);
  const double t = std::chrono::duration<double>(now - g_match.began).count();
  if (t < kFrom) return size;
  if (!g_match.told) REXLOG_INFO("[acfa] cheat: '{}' begins", REXCVAR_GET(acfa_cheat));
  g_match.told = true;
  if (Is("ap") && ap > 0) say(std::min(ap + 20000, 65535));
  if (Is("clock")) Put(p, 0, Get(p, 0) + uint32_t((t - kFrom) * 1000));  // (twice as fast)
  if ((Is("speed") && int(t) % 6 >= 3) || Is("blade")) Put(p, kX, std::bit_cast<uint32_t>(std::bit_cast<float>(Get(p, kX)) + 3000.0f));
  // (a hit with a blade: a flag, and at the end which one and eight numbers that go up. Behind it nothing else may be)
  if (Is("blade") && int(t * 10) % 10 == 0 && !(p[6] & 0xF8) && !(p[7] & 0x10)) {
    p[6] |= 0x20;
    ++g_match.blade;
    p[size++] = 0;
    for (int i = 0; i < 8; ++i) p[size++] = g_match.blade;
  }
  return size;
}

}  // namespace

bool AcfaCheatNoDamage() { return Is("shield"); }

REX_HOOK_RAW(sub_8265D6C8) {
  const uint32_t type = ctx.r4.u32, data = ctx.r6.u32, size = ctx.r7.u32;
  if (type == kState && size >= kStateSize && size < kLongest - 0x10 && !REXCVAR_GET(acfa_cheat).empty()) {
    static const uint32_t copy = REX_KERNEL_MEMORY()->SystemHeapAlloc(kLongest);
    std::memcpy(base + copy, base + data, size);
    ctx.r7.u64 = Falsify(base + copy, size);
    ctx.r6.u64 = copy;
  }
  __imp__sub_8265D6C8(ctx, base);
}

// The result, from the host: it wins, and everybody else is destroyed.
REX_HOOK_RAW(sub_8265D040) {
  constexpr uint32_t kResult = 0x83, kResultSize = 0x108, kFirst = 4, kEach = 32, kLeft = 8;
  const uint32_t data = ctx.r5.u32;
  if (ctx.r4.u32 == kResult && ctx.r6.u32 == kResultSize && Is("result")) {
    static const uint32_t copy = REX_KERNEL_MEMORY()->SystemHeapAlloc(kResultSize);
    std::memcpy(base + copy, base + data, kResultSize);
    const uint32_t pilots = std::min(Get(base, copy), 8u);
    for (uint32_t i = 0; i < pilots; ++i) {
      Put(base, copy + kFirst + i * kEach, i ? 1 : 0);
      Put(base, copy + kFirst + i * kEach + kLeft, i ? 0 : 30000);
    }
    ctx.r5.u64 = copy;
    REXLOG_INFO("[acfa] cheat: 'result' sent");
  }
  __imp__sub_8265D040(ctx, base);
}

REX_HOOK_RAW(sub_82694868) {
  constexpr uint32_t kAcItem = 5, kAcSize = 0x1E1C, kTuning = 0x4E;
  const uint32_t which = ctx.r4.u32, to = ctx.r5.u32, size = ctx.r6.u32;
  __imp__sub_82694868(ctx, base);
  if (which == kAcItem && Is("tuning") && ctx.r3.u32 && to && size && Get(base, size) == kAcSize) {
    base[to + kTuning] = 60;
    REXLOG_INFO("[acfa] cheat: 'tuning' begins");
  }
}
