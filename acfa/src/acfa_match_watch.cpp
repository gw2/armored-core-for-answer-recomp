// Armored Core For Answer - cheat detection in the match: gives match_watch.h what this copy sees of the other pilots.
//
// Another player's AC is an object of the game's that takes that player's messages (sub_8267AA80, every frame): +0x4C the AC, +0xCB0 the
// reader of the messages, which has the player's place in the match and the last message's clock, and gives its AP and position. The match's
// places are the same on every copy; its slots are not (every copy has its own pilot first), and the match has a table from one to the other.
// This copy sees its own shots hit the other ACs, and what they would take (sub_8228D8B0, asked for every hit, before the game leaves out
// those on other players' ACs); the AP itself is for the other game to say. With a blade it is the attacker's game that says it hit (sub_82679EC0).

#include "acfa_match_watch.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>

#include "acfa_keep_registers.h"
#include "match_watch.h"
#ifdef ACFA_NET_FUZZ
#include "acfa_cheat_test.h"
#endif

REX_EXTERN(__imp__sub_8267AA80);
REX_EXTERN(__imp__sub_8228D8B0);  // what a hit takes (AC, hit)
#ifdef ACFA_NET_FUZZ
REX_EXTERN(__imp__sub_8228FF58);  // ... and takes it (AC, amount, only shown)
#endif
REX_EXTERN(__imp__sub_82679EC0);
REX_EXTERN(__imp__sub_8267F2E8);  // the versus match: all is well with its session (every frame)
REX_EXTERN(__imp__sub_8265D878);  // Match::ReceiveState(match, type, place, to, size)
REX_EXTERN(sub_82658568);         // the reader: the AP the last message says
REX_EXTERN(sub_82658B68);         // ... the position (to, reader)

namespace {

constexpr uint32_t kMostPlaces = 8;
constexpr uint32_t kSlots = 0xDC, kOwnPlace = 0xF9E4, kHostPlace = 0xF9E8;  // of the match: the slot of each place, ...
constexpr uint32_t kAcObject = 0x4C, kAcs = 0xC90, kReader = 0xCB0;        // of another player's AC (kAcs: the highest place, then for each place its AC and a word)
constexpr uint32_t kReaderFresh = 0x10, kReaderClock = 0x18, kReaderPlace = 0x19C;
constexpr uint32_t kApNow = 0x2EC, kApFull = 0x2F0;                        // of an AC (the larger one is the most it has)
#ifdef ACFA_NET_FUZZ
constexpr uint32_t kAmount = 0x08;                                         // of a hit
#endif
constexpr uint32_t kApMethod = 0x5C, kPosition = 0x40;                     // of an AC: a virtual method, and where it is
constexpr match_watch::Limits kLimits{.most_speed = 1700, .blade_reach = 1000, .respawns = true};

struct Watch {
  std::map<uint32_t, match_watch::Pilot> pilots;  // by place
  std::map<uint32_t, uint32_t> place_of;          // by AC
  uint32_t match = 0;
  int own_ap = -1;
  bool came_back = false;  // this copy's pilot was destroyed, and flies again
  bool over = false;
  double touched = -1e9;
} g_watch;
std::mutex g_mutex;
uint32_t g_versus = 0;  // the versus match (its session is at +8)

uint32_t Load32(const uint8_t* base, uint32_t a) { return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3]; }
float LoadFloat(const uint8_t* base, uint32_t a) { return std::bit_cast<float>(Load32(base, a)); }
double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// A pause this long is the way from one match to the next. After a result nothing counts until then.
bool Watching(double now) {
  if (now - g_watch.touched > 5) {
    const uint32_t match = g_watch.match;
    g_watch = {};
    g_watch.match = match;
  }
  g_watch.touched = now;
  return !g_watch.over;
}

struct Point {
  double x, y, z;
};
Point SaidPosition(PPCContext& ctx, uint8_t* base, uint32_t reader) {
  static const uint32_t to = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x20);
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = to;
  ctx.r4.u64 = reader;
  sub_82658B68(ctx, base);
  return {LoadFloat(base, to), LoadFloat(base, to + 4), LoadFloat(base, to + 8)};
}

match_watch::Pilot& PilotAt(uint32_t place) { return g_watch.pilots.try_emplace(place, kLimits).first->second; }

}  // namespace

REX_HOOK_RAW(sub_8265D878) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_watch.match = ctx.r3.u32;
  }
  __imp__sub_8265D878(ctx, base);
}

REX_HOOK_RAW(sub_8267F2E8) {
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_versus = ctx.r3.u32;
  }
  __imp__sub_8267F2E8(ctx, base);
  if (!ctx.r3.u32) REXLOG_INFO("[acfa] watch: the game ends the match itself: the connection to the others or to the host is gone");
}

REX_HOOK_RAW(sub_8267AA80) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_8267AA80(ctx, base);
  const uint32_t reader = Load32(base, self + kReader), ac = Load32(base, self + kAcObject);
  if (!reader || !ac || !Load32(base, reader + kReaderFresh)) return;
  const uint32_t place = Load32(base, reader + kReaderPlace);
  if (place >= kMostPlaces) return;
  int ap;
  {
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.u64 = reader;
    sub_82658568(ctx, base);
    ap = int(ctx.r3.u32 & 0xFFFF);
  }
  const Point at = SaidPosition(ctx, base, reader);
  const double now = Now();
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!Watching(now)) return;
  g_watch.place_of[ac] = place;
  PilotAt(place).Said(now, Load32(base, reader + kReaderClock), ap, std::max(LoadFloat(base, ac + kApNow), LoadFloat(base, ac + kApFull)), at.x, at.y, at.z);
}

REX_HOOK_RAW(sub_8228D8B0) {
  const uint32_t ac = ctx.r3.u32;
  __imp__sub_8228D8B0(ctx, base);
  const double now = Now();
  std::lock_guard<std::mutex> lock(g_mutex);
  if (const auto it = g_watch.place_of.find(ac); it != g_watch.place_of.end() && Watching(now)) PilotAt(it->second).Hit(now, ctx.f1.f64);
}

#ifdef ACFA_NET_FUZZ
REX_HOOK_RAW(sub_8228FF58) {
  if (!ctx.r5.u32 && AcfaCheatNoDamage()) {  // (the other pilots' ACs: what their games say, comes this way too)
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_watch.place_of.contains(ctx.r3.u32)) std::fill_n(base + ctx.r4.u32 + kAmount, 4, uint8_t(0));
  }
  __imp__sub_8228FF58(ctx, base);
}
#endif

// Blade hits: every copy is told of every pilot's, and works each out on the AC that was hit, its own or another's (the place in r4). So the
// distance is the one to that AC, as the game itself takes it.
REX_HOOK_RAW(sub_82679EC0) {
  const uint32_t self = ctx.r3.u32, reader = Load32(base, self + kReader), acs = Load32(base, self + kAcs);
  const int32_t hit = ctx.r4.s32;
  if (const uint32_t place = reader ? Load32(base, reader + kReaderPlace) : kMostPlaces; place < kMostPlaces && acs && hit >= 0 && hit <= int32_t(Load32(base, acs))) {
    const Point at = SaidPosition(ctx, base, reader);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (const uint32_t ac = Load32(base, acs + 4 + 8 * hit); ac && Watching(Now()) && PilotAt(place).heard()) {
      const double away = std::hypot(at.x - LoadFloat(base, ac + kPosition), at.y - LoadFloat(base, ac + kPosition + 4), at.z - LoadFloat(base, ac + kPosition + 8));
      if (std::isfinite(away)) PilotAt(place).Blade(away);
      if (away > 100) {  // (farther than a blade reaches: where the two were, and with what AP, tells why)
        REXLOG_INFO("[acfa] watch: blade hit by the pilot at {} on number {} from {:.0f} m: they say {:.0f} {:.0f} {:.0f}, the AC hit is at {:.0f} {:.0f} {:.0f} with AP {:.0f}", place, hit,
                    away, at.x, at.y, at.z, LoadFloat(base, ac + kPosition), LoadFloat(base, ac + kPosition + 4), LoadFloat(base, ac + kPosition + 8), LoadFloat(base, ac + kApNow));
      }
    }
  }
  __imp__sub_82679EC0(ctx, base);
}

void AcfaWatchMatch(PPCContext& ctx, uint8_t* base, uint32_t judge) {
  const uint32_t pilots = Load32(base, judge + 0x5C), own = Load32(base, judge + 0x0C);
  if (pilots < 2 || pilots > kMostPlaces || own < 0x40000000u || own >= 0xE0000000u) return;
  const uint32_t table = Load32(base, own);
  if (table < 0x82000000u || table >= 0x83000000u) return;
  const uint32_t method = Load32(base, table + kApMethod);
  PPCFunc* const ap_left = method >= 0x82000000u && method < 0x83000000u ? REX_KERNEL_STATE()->function_dispatcher()->GetFunction(method) : nullptr;
  if (!ap_left) return;
  int ap;
  {
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.u64 = own;
    ap_left(ctx, base);
    ap = std::max(ctx.r3.s32, 0);
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!Watching(Now())) return;
  if (g_watch.own_ap == 0 && ap > 0) g_watch.came_back = true;
  g_watch.own_ap = ap;
}

std::vector<uint32_t> AcfaWatchSlots(const uint8_t* base, uint32_t pilots, uint32_t* own_place) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_watch.match) return {};
  std::vector<uint32_t> slots;
  uint32_t seen = 0;
  for (uint32_t place = 0; place < pilots; ++place) {
    const uint32_t slot = Load32(base, g_watch.match + kSlots + 4 * place);
    if (slot >= pilots || seen >> slot & 1) return {};
    seen |= 1u << slot;
    slots.push_back(slot);
  }
  *own_place = Load32(base, g_watch.match + kOwnPlace);
  return slots;
}

AcfaWatched AcfaWatchOver(uint8_t* base, const std::vector<AcfaWatchedResult>& results, uint32_t seconds, uint32_t match, uint32_t own_slot) {
  constexpr uint32_t kRecords = 0x24C, kRecordSize = 0x1EC8, kNoAc = 0x80, kTuning = 0xA0 + 0x4E, kTuningSize = 32;  // of the match's data
  AcfaWatched out;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_watch.match || g_watch.pilots.empty() || g_watch.over) return out;
  g_watch.over = true;
  const uint32_t players = uint32_t(results.size()), own = Load32(base, g_watch.match + kOwnPlace), host = Load32(base, g_watch.match + kHostPlace);
  const bool duel = players == 2;
  auto slot_of = [&](uint32_t place) { return Load32(base, g_watch.match + kSlots + 4 * place); };
  if (own < players && slot_of(own) == own_slot) out.place = int(own);

  bool host_lies = false;
  for (auto& [place, pilot] : g_watch.pilots) {
    const uint32_t slot = slot_of(place);
    if (place >= players || slot >= players || slot == own_slot || !pilot.heard()) continue;
    const uint32_t record = match + kRecords + slot * kRecordSize;
    if (!base[record + kNoAc]) pilot.Tuning(*std::max_element(base + record + kTuning, base + record + kTuning + kTuningSize));
    pilot.Over(duel);
    host_lies = host_lies || pilot.MoreThanSaid(results[slot].ap);
    const AcfaWatchedResult& mine = results[own_slot];
    if (g_watch.own_ap >= 0 && (duel || place == host))
      host_lies = host_lies || match_watch::HostLies(mine.outcome == 0 ? match_watch::Outcome::kWin : mine.outcome == 2 ? match_watch::Outcome::kDraw : match_watch::Outcome::kLoss,
                                                     mine.ap, seconds, g_watch.own_ap, g_watch.came_back, duel, pilot);
  }
  // (the game ended the match itself, as after a lost connection: these results are nobody's, and no host has said them)
  constexpr uint32_t kSession = 0x08, kNoResult = 0x1F428;
  if (g_versus && g_versus + kSession == g_watch.match && Load32(base, g_versus + kNoResult)) host_lies = false;
  if (const auto it = g_watch.pilots.find(host); host_lies && it != g_watch.pilots.end()) it->second.Found(match_watch::Cheat::kResult);

  REXLOG_INFO("[acfa] watch: place {} of {}, the host is {}, own AP {}", out.place, players, host, g_watch.own_ap);
  for (const auto& [place, pilot] : g_watch.pilots) {
    std::string names;
    for (const auto cheat : pilot.found()) {
      names += std::string(names.empty() ? "" : ", ") + match_watch::Name(cheat);
      out.caught.push_back({int(place), match_watch::Name(cheat)});
    }
    REXLOG_INFO("[acfa] watch: the pilot at {}: {}: {}", place, names.empty() ? "nothing wrong" : "CHEATING (" + names + ")", pilot.Measured());
  }
  return out;
}
