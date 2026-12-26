// Armored Core For Answer - what happens in a mission, in the log, for the co-op tests (acfa_log_state). Only read, and only with the setting.
//
// The mission's script talks to an object of the game's (class 0x82009908): +0x08 the mission's events, +0x0C the world. The world's table of
// everything in it is at +0xC8; its list is at +4 of that (first +4, end +8 of the list). Of each thing in it: +0x04 its number (the players
// have 1000 and 1001), +0x08 its shape on the radar (100: what the mission is to destroy), +0x108 not 0 when it is gone, the virtual methods
// +0x48 its place (axes at +0x00 and +0x20, position +0x30) and +0x5C its AP (an AC has it; +0x24 says what kind of thing it is).
//
//   state: partnership mission <number> difficulty <n>   the room's mission, on the host as it makes it and on the partner as they enter it
//   state: mission begins                                 its script object is made
//   state: mission AP <player> <partner> targets <n>      -1: not there. On every change, at most twice a second
//   sight: <metres> <degrees> <metres above> <up> <x> <degrees> <z> <degrees>   the nearest target alive, its height counted, and how far it is over the ground (up: how many degrees this copy looks
//                                                         up; x, z: how far it is along the ground's two axes, and where that way lies), from this copy's own AC (tools\pad_duel.ps1 flies by it)
//   ... at <x> <y> <z>                                    and where in the world that AC is (metres; tests\fa_video_test.ps1 measures how fast it goes by it)
//   state: mission enemy AP <n>                          of the nearest target, when it is an AC. On every change, at most twice a second
//   state: mission result success | failure               the script has decided it
//   state: mission results: ...                           what the page after a mission won shows
//   state: partnership report: story | free, won | lost   PARTNERSHIP's page after it
//   state: mission failed page                            the page after a mission lost
//   state: money <COAM>                                the pilot's money, as SYSTEM's page shows it, each time it opens
//   state: AC '<name>'                                  the name of the pilot's AC, with the money
//   state: mission over                                   its script object is gone

#include "acfa_mission_log.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>

#include "acfa_keep_registers.h"

REXCVAR_DECLARE(bool, acfa_log_state);

REX_EXTERN(__imp__sub_821F9E78);  // the script's object: made (object, events, world, ...)
REX_EXTERN(__imp__sub_821F9DB0);  // ... done with (object)
REX_EXTERN(__imp__sub_821EA628);  // the mission's result (events + 0x14C, won, anyway)
REX_EXTERN(__imp__sub_823AE2F0);  // the page after a mission won opens (its numbers)
REX_EXTERN(__imp__sub_82363598);  // ... PARTNERSHIP's own such page (its scene)
REX_EXTERN(__imp__sub_82365A08);  // PARTNERSHIP: the scene after a mission begins (scene)
REX_EXTERN(__imp__sub_82645C68);  // a text of a page is written (page, its name, the text)
REX_EXTERN(__imp__sub_82450F00);  // a text of a page is written (page, its name, the text)
REX_EXTERN(__imp__sub_823AEDE8);  // the page after a mission lost opens (scene)
REX_EXTERN(__imp__sub_826907A0);  // PARTNERSHIP: the room's conditions are taken for the lobby (lobby's, room's)
REX_EXTERN(sub_821F71C0);         // the number of this copy's own player (the script's object)
REX_EXTERN(sub_821FC0B8);         // the thing with this number (world, pointer to the number)

namespace {

constexpr uint32_t kScriptClass = 0x82009908, kWorld = 0x0C, kThings = 0xC8, kFirst = 0x08, kEnd = 0x0C;
constexpr uint32_t kNumber = 0x04, kShape = 0x08, kGone = 0x108, kTarget = 100, kPlayer = 1000;
constexpr uint32_t kPlaceMethod = 0x48, kApMethod = 0x5C;

std::atomic<uint32_t> g_script{0};
std::atomic<uint32_t> g_begun{0};   // how many missions have begun

uint32_t Load32(const uint8_t* base, uint32_t a) { return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3]; }
float LoadFloat(const uint8_t* base, uint32_t a) { return std::bit_cast<float>(Load32(base, a)); }
bool Pointer(uint32_t p) { return p >= 0x40000000u && p < 0xE0000000u && (p & 3) == 0; }

std::string Text(const uint8_t* base, uint32_t a) {
  std::string out;
  for (uint32_t i = 0; a >= 0x40000000u && a < 0xE0000000u && i < 32 && base[a + i]; ++i) out.push_back(base[a + i] >= 32 && base[a + i] < 127 ? char(base[a + i]) : '?');
  return out;
}

// A virtual method of a thing with no arguments. False: it has none there.
bool Ask(PPCContext& ctx, uint8_t* base, const PPCContext& saved, uint32_t thing, uint32_t method, uint32_t* answer) {
  const uint32_t table = Load32(base, thing);
  if (table < 0x82000000u || table >= 0x83000000u) return false;
  const uint32_t at = Load32(base, table + method);
  PPCFunc* const f = at >= 0x82000000u && at < 0x83000000u ? REX_KERNEL_STATE()->function_dispatcher()->GetFunction(at) : nullptr;
  if (!f) return false;
  ctx = saved;
  ctx.r3.u64 = thing;
  f(ctx, base);
  *answer = ctx.r3.u32;
  return true;
}

// How many degrees an AC looks up: from the direction of its upper body (its +0x100, +0xD4 of that, +0x1A4 of that; axes at +0xB0, the third is where
// it looks away from).
float LookUp(const uint8_t* base, uint32_t ac) {
  constexpr uint32_t kBodyClass = 0x820141C4, kAimClass = 0x820295A4;
  const uint32_t parts = Load32(base, ac + 0x100), body = Pointer(parts) ? Load32(base, parts + 0xD4) : 0;
  if (!Pointer(body) || Load32(base, body) != kBodyClass) return 0.0f;
  const uint32_t aim = Load32(base, body + 0x1A4);
  if (!Pointer(aim) || Load32(base, aim) != kAimClass) return 0.0f;
  return std::asin(std::clamp(-LoadFloat(base, aim + 0xD4), -1.0f, 1.0f)) * 57.29578f;
}

uint32_t Thing(PPCContext& ctx, uint8_t* base, const PPCContext& saved, uint32_t world, uint32_t number) {
  static uint32_t s_number = 0;
  if (!s_number) s_number = REX_KERNEL_MEMORY()->SystemHeapAlloc(16);
  for (int i = 0; i < 4; ++i) base[s_number + i] = uint8_t(number >> (24 - 8 * i));
  ctx = saved;
  ctx.r3.u64 = world;
  ctx.r4.u64 = s_number;
  sub_821FC0B8(ctx, base);
  return Pointer(ctx.r3.u32) ? ctx.r3.u32 : 0;
}

}  // namespace

REX_HOOK_RAW(sub_821F9E78) {
  const uint32_t script = ctx.r3.u32;
  __imp__sub_821F9E78(ctx, base);
  g_script = script;
  ++g_begun;
  if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: mission begins (script {:08X}, world {:08X})", script, Load32(base, script + kWorld));
}

REX_HOOK_RAW(sub_821F9DB0) {
  uint32_t script = ctx.r3.u32;
  if (g_script.compare_exchange_strong(script, 0) && REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: mission over");
  __imp__sub_821F9DB0(ctx, base);
}

REX_HOOK_RAW(sub_821EA628) {
  if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: mission result {}", ctx.r4.u32 ? "success" : "failure");
  __imp__sub_821EA628(ctx, base);
}

REX_HOOK_RAW(sub_826907A0) {
  const uint32_t room = ctx.r4.u32;
  if (REXCVAR_GET(acfa_log_state) && Pointer(room))
    REXLOG_INFO("[acfa] state: partnership mission {} difficulty {}", int32_t(Load32(base, room + 0x0C)), int32_t(Load32(base, room + 0x68)));
  __imp__sub_826907A0(ctx, base);
}

// The page's numbers, at +0x14 of what is told about the mission. The story's page and PARTNERSHIP's are two scenes with the same numbers.
static void TellResults(const uint8_t* base, uint32_t page) {
  auto n = [&](uint32_t o) { return int32_t(Load32(base, page + o)); };
  REXLOG_INFO("[acfa] state: mission results: player '{}' partner '{}' rank {} basic {} special {} reward {} ammo {} + {} repair {} + {} cost {} total {} share {} partner's {} ({} %)",
              Text(base, Load32(base, page + 0x64)), Text(base, Load32(base, page + 0xB0)), n(0x58), n(0x14), n(0x18), n(0x1C), n(0x20), n(0x34), n(0x24), n(0x38), n(0x48), n(0x50),
              n(0x54), n(0x4C), n(0x5C));
}
REX_HOOK_RAW(sub_823AE2F0) {
  const uint32_t page = ctx.r3.u32;
  __imp__sub_823AE2F0(ctx, base);
  if (REXCVAR_GET(acfa_log_state)) TellResults(base, page);
}
REX_HOOK_RAW(sub_82363598) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82363598(ctx, base);
  if (REXCVAR_GET(acfa_log_state)) TellResults(base, scene + 0x138);
}

REX_HOOK_RAW(sub_823AEDE8) {
  __imp__sub_823AEDE8(ctx, base);
  if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: mission failed page");
}

// PARTNERSHIP's scene after a mission: +0x14 it was the story's (its rewards count), +0x15 it was won.
REX_HOOK_RAW(sub_82365A08) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82365A08(ctx, base);
  if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: partnership report: {}, {}", base[scene + 0x14] ? "story" : "free", base[scene + 0x15] ? "won" : "lost");
}

// A page writes one of its texts (page, the text's name, the text): SYSTEM's page has the pilot's money in the one it shows as COAM.
REX_HOOK_RAW(sub_82645C68) {
  if (REXCVAR_GET(acfa_log_state) && Text(base, ctx.r4.u32) == "@SysTxCoam") REXLOG_INFO("[acfa] state: money {}", Text(base, ctx.r5.u32));
  __imp__sub_82645C68(ctx, base);
}

// The same for a text the game keeps itself, in UTF-16 (page, the text's name, the game's string: its characters are where + 4 points).
REX_HOOK_RAW(sub_82450F00) {
  if (REXCVAR_GET(acfa_log_state) && Text(base, ctx.r4.u32) == "@SysTxAC") {
    std::string name;
    const uint32_t text = Load32(base, ctx.r5.u32 + 4);
    for (uint32_t i = 0; Pointer(text) && i < 64; i += 2) {
      const uint32_t c = uint32_t(base[text + i]) << 8 | base[text + i + 1];
      if (!c) break;
      name.push_back(c >= 32 && c < 127 ? char(c) : '?');
    }
    REXLOG_INFO("[acfa] state: AC '{}'", name);
  }
  __imp__sub_82450F00(ctx, base);
}

void AcfaMissionLogTick(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(acfa_log_state)) return;
  const uint32_t script = g_script.load();
  if (!script) return;
  static std::chrono::steady_clock::time_point s_looked{}, s_told{};
  const auto now = std::chrono::steady_clock::now();
  if (now - s_looked < std::chrono::milliseconds(100)) return;
  s_looked = now;
  if (Load32(base, script) != kScriptClass) return;
  const uint32_t world = Load32(base, script + kWorld);
  const uint32_t things = Pointer(world) ? Load32(base, world + kThings) : 0;
  if (!Pointer(things)) return;
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = script;
  sub_821F71C0(ctx, base);
  const uint32_t own_number = ctx.r3.u32;
  int32_t ap[2] = {-1, -1};
  uint32_t own = 0, own_place = 0;
  for (uint32_t i = 0; i < 2; ++i) {
    const uint32_t ac = Thing(ctx, base, keep.saved, world, kPlayer + i);
    uint32_t v = 0;
    if (ac && Ask(ctx, base, keep.saved, ac, kApMethod, &v)) ap[i] = int32_t(v);
    if (ac && own_number == kPlayer + i) own = ac;
  }
  if (own && (!Ask(ctx, base, keep.saved, own, kPlaceMethod, &own_place) || !Pointer(own_place))) own_place = 0;
  uint32_t targets = 0, enemy = 0;
  float nearest = 0.0f, straight = 0.0f, degrees = 0.0f, above = 0.0f, legs[4] = {};
  const uint32_t first = Load32(base, things + kFirst), end = Load32(base, things + kEnd);
  for (uint32_t a = first; Pointer(first) && Pointer(end) && a < end && a - first < 4 * 4096; a += 4) {
    const uint32_t thing = Load32(base, a);
    if (!Pointer(thing) || Load32(base, thing + kShape) != kTarget || int32_t(Load32(base, thing + kGone)) >= 1) continue;
    ++targets;
    uint32_t place = 0;
    if (!own_place || !Ask(ctx, base, keep.saved, thing, kPlaceMethod, &place) || !Pointer(place)) continue;
    const float dx = LoadFloat(base, place + 0x30) - LoadFloat(base, own_place + 0x30), dz = LoadFloat(base, place + 0x38) - LoadFloat(base, own_place + 0x38);
    const float away = std::sqrt(dx * dx + dz * dz);
    // (the nearest with its height: over the ground alone it was one two kilometres up a shaft, again and again)
    const float up = LoadFloat(base, place + 0x34) - LoadFloat(base, own_place + 0x34), far = std::hypot(away, up);
    if (nearest > 0.0f && far >= straight) continue;
    nearest = std::max(away, 0.1f), straight = far, above = up, enemy = thing;
    // (how far to the right of straight ahead a way over the ground lies)
    auto angle = [&](float x, float z) {
      return std::atan2(-(x * LoadFloat(base, own_place) + z * LoadFloat(base, own_place + 0x08)), -(x * LoadFloat(base, own_place + 0x20) + z * LoadFloat(base, own_place + 0x28))) * 57.29578f;
    };
    degrees = angle(dx, dz);
    legs[0] = std::abs(dx), legs[1] = angle(dx, 0.0f), legs[2] = std::abs(dz), legs[3] = angle(0.0f, dz);
  }
  if (nearest > 0.0f && own && (own_number == kPlayer ? ap[0] : ap[1]) > 0) REXLOG_INFO("[acfa] sight: {:.0f} {:.0f} {:.0f} {:.0f} {:.0f} {:.0f} {:.0f} {:.0f} at {:.2f} {:.2f} {:.2f}", nearest, degrees, above, LookUp(base, own), legs[0], legs[1], legs[2], legs[3],
                                                                                              own_place ? LoadFloat(base, own_place + 0x30) : 0.0f, own_place ? LoadFloat(base, own_place + 0x34) : 0.0f, own_place ? LoadFloat(base, own_place + 0x38) : 0.0f);
  // (only something that answers with the same method as the pilot's own AC has an AP to ask for)
  static int32_t s_enemy = -1;
  static std::string s_last;
  static uint32_t s_of = 0;
  if (s_of != g_begun.load()) s_of = g_begun.load(), s_enemy = -1, s_last.clear();   // (another mission: said again, also when it is the same as in the last one)
  static std::chrono::steady_clock::time_point s_enemy_told{};
  auto method = [&](uint32_t thing) { const uint32_t table = Load32(base, thing); return table >= 0x82000000u && table < 0x83000000u ? Load32(base, table + kApMethod) : 0; };
  if (uint32_t v = 0; enemy && own && method(enemy) == method(own) && Ask(ctx, base, keep.saved, enemy, kApMethod, &v) && int32_t(v) != s_enemy && now - s_enemy_told >= std::chrono::milliseconds(500)) {
    s_enemy = int32_t(v);
    s_enemy_told = now;
    REXLOG_INFO("[acfa] state: mission enemy AP {}", s_enemy);
  }
  const std::string line = fmt::format("{} {} targets {} (this copy flies {})", ap[0], ap[1], targets, own_number);
  if (line == s_last || now - s_told < std::chrono::milliseconds(500)) return;
  s_last = line;
  s_told = now;
  REXLOG_INFO("[acfa] state: mission AP {}", line);
}
