// Armored Core: For Answer - what the frame rate log adds about a frame, and
// the game's frame limiter sleep handed to the port (see FRAME RATE in
// acfa_hooks.cpp).
//
// With --acfa_log_fps=true the game logs once a second its frame rate and,
// from here, the time step its main loop last handed on (which follows the
// real frame time, so the game's speed does not depend on the rate) and what
// the frame limiter last asked to sleep; how much time went by in the game
// since the last such line (the steps added up: about as much as on the clock,
// or the game runs too fast or too slowly); and the picture's shape now.
//
// How the 60-a-second limit was found, for whoever looks next: timers around
// the main loop's steps showed almost nothing in them; timing each of the
// game's wrappers around the system's waits, for the thread that swaps only,
// showed one sleep of about 12 ms a frame, from 0x823F7038.

#include <atomic>
#include <cstdint>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc.h>

// (acfa_hooks.cpp) The frame limiter's sleep with a higher FRAME RATE: true when the port did the waiting.
bool AcfaFrameLimiterSleep(uint32_t lr, uint32_t microseconds);

REXCVAR_DECLARE(int32_t, video_mode_width);
REXCVAR_DECLARE(int32_t, video_mode_height);

namespace {
std::atomic<float> g_step{0};
std::atomic<double> g_ran{0};
std::atomic<uint32_t> g_sleep_us{0};
}  // namespace

// The main loop hands the frame's time step on (object, seconds).
REX_EXTERN(__imp__sub_821D3C30);
REX_HOOK_RAW(sub_821D3C30) {
  g_step.store(float(ctx.f1.f64), std::memory_order_relaxed);
  g_ran.fetch_add(ctx.f1.f64, std::memory_order_relaxed);
  __imp__sub_821D3C30(ctx, base);
}

// The game's sleep (microseconds; it rounds up to whole milliseconds).
REX_EXTERN(__imp__sub_82887EC0);
REX_HOOK_RAW(sub_82887EC0) {
  constexpr uint32_t kFrameLimiterSleep = 0x823F7038;
  if (uint32_t(ctx.lr) == kFrameLimiterSleep) {
    g_sleep_us.store(ctx.r3.u32, std::memory_order_relaxed);
    if (AcfaFrameLimiterSleep(uint32_t(ctx.lr), ctx.r3.u32)) return;
  }
  __imp__sub_82887EC0(ctx, base);
}

std::string AcfaFrameProfile() {
  return fmt::format(" step {:.5f}, the limiter's last sleep {} us, the game went on {:.3f} s, picture {}x{}", g_step.load(), g_sleep_us.load(), g_ran.exchange(0),
                     REXCVAR_GET(video_mode_width), REXCVAR_GET(video_mode_height));
}
