// Armored Core: For Answer - the logos and the opening movie before the title screen.
//
// Each logo (FROM, the publishers', the rating's) is a scene with a time to live: its per-frame function (sub_823CA3B8) counts
// +0x90 up to +0x94 and then tells the boot sequence that the scene is done, which fades to the next one. Skipping a logo gives
// it its full time at once, so it ends the way it always does, and takes the fade away. (START or A also ends a logo, after its
// fade-in and with its fade-out, and the rating's takes no button at all.)
//
// The opening movie is a scene too. When its file cannot be opened the game goes on as if it had ended; acfa_skip_intro takes
// that way. (The scene is still drawn until the next one is there, and drawing a movie that was never opened crashes, so that
// is left out.) Both are by scene number, so the other scenes made from the same classes (chapter movies) are left alone.

#include "acfa_intro.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

REXCVAR_DEFINE_BOOL(acfa_skip_logos, true, "ACFA", "A click during the logos before the opening movie skips all of them (settings file only, not in the game's menus)");
REXCVAR_DEFINE_BOOL(acfa_skip_intro, false, "ACFA", "Start at the title screen: no logos and no opening movie (settings file only, not in the game's menus)");

REX_EXTERN(__imp__sub_823CA3B8);  // a logo: every frame (scene, seconds in f1)
REX_EXTERN(__imp__sub_82354938);  // a scene's parent: go to another scene (parent, scene, fade-out seconds in f1, fade-in seconds in f2)
REX_EXTERN(__imp__sub_823B7440);  // a movie's scene: open the movie (scene)
REX_EXTERN(__imp__sub_823B7508);  // a movie's scene: draw the movie (scene, where)
REX_EXTERN(sub_82354738);         // a scene: tell its parent it is done (scene, how)

namespace {

constexpr uint32_t kSceneNumber = 0x04, kElapsed = 0x90, kTimeToLive = 0x94, kMovieOpened = 0x148;
constexpr uint32_t kFirstLogo = 0x4B1, kLastLogo = 0x4B3, kOpeningMovie = 0x4B4;

using Clock = std::chrono::steady_clock;
std::atomic<Clock::rep> g_logo_seen{0};
std::atomic<bool> g_skip{false};     // skip this logo and the ones after it
std::atomic<bool> g_no_fade{false};  // the next change of scene is from a skipped logo

uint32_t Load32(const uint8_t* base, uint32_t a) {
  return (uint32_t(base[a]) << 24) | (uint32_t(base[a + 1]) << 16) | (uint32_t(base[a + 2]) << 8) | base[a + 3];
}

}  // namespace

bool AcfaLogosShowing() {
  const auto seen = Clock::time_point(Clock::duration(g_logo_seen.load()));
  return g_logo_seen.load() != 0 && Clock::now() - seen < std::chrono::milliseconds(500);
}

bool AcfaSkipLogos() {
  if (!REXCVAR_GET(acfa_skip_logos) || !AcfaLogosShowing()) return false;
  g_skip = true;
  return true;
}

REX_HOOK_RAW(sub_823CA3B8) {
  const uint32_t scene = ctx.r3.u32, number = Load32(base, scene + kSceneNumber);
  if (number >= kFirstLogo && number <= kLastLogo) {
    g_logo_seen = Clock::now().time_since_epoch().count();
    if (g_skip.load() || REXCVAR_GET(acfa_skip_intro)) {
      std::memcpy(base + scene + kElapsed, base + scene + kTimeToLive, 4);
      g_no_fade = true;
    }
  }
  __imp__sub_823CA3B8(ctx, base);
}

REX_HOOK_RAW(sub_82354938) {
  if (g_no_fade.exchange(false)) {
    ctx.f1.f64 = 0.0;
    ctx.f2.f64 = 0.0;
  }
  __imp__sub_82354938(ctx, base);
}

REX_HOOK_RAW(sub_823B7440) {
  g_skip = false;
  g_no_fade = false;
  if (REXCVAR_GET(acfa_skip_intro) && Load32(base, ctx.r3.u32 + kSceneNumber) == kOpeningMovie) {
    REXLOG_INFO("[acfa] intro: opening movie skipped");
    ctx.r4.u64 = 1;
    sub_82354738(ctx, base);
    return;
  }
  __imp__sub_823B7440(ctx, base);
}

REX_HOOK_RAW(sub_823B7508) {
  const uint32_t scene = ctx.r3.u32;
  if (Load32(base, scene + kSceneNumber) == kOpeningMovie && Load32(base, scene + kMovieOpened) != 1) return;
  __imp__sub_823B7508(ctx, base);
}
