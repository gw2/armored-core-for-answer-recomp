// Armored Core For Answer - on-screen performance readout. See acfa_perf_overlay.h.

#include "acfa_perf_overlay.h"

#include <atomic>
#include <chrono>
#include <cstdint>

#include <imgui.h>

#include "acfa_hooks.h"

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>

REXCVAR_DEFINE_INT32(acfa_perf_overlay, 0, "ACFA",
                     "On-screen performance readout: 0 = off, 1 = frame rate, 2 = detailed");

REXCVAR_DECLARE(int32_t, video_mode_height);

#include <string>
std::string AcfaFrameProfile();

REXCVAR_DEFINE_BOOL(acfa_log_fps, false, "ACFA",
                    "Log the game's frame rate once a second (for the test tools)");

namespace {

// Frames the game has presented. The game ends each frame in its Direct3D
// swap routine, sub_82753CC8, so counting its calls gives the game's own
// frame rate (which can differ from the display's).
std::atomic<uint64_t> g_guest_swaps{0};

class PerfOverlay : public rex::ui::ImGuiDialog {
 public:
  explicit PerfOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const int mode = REXCVAR_GET(acfa_perf_overlay);
    if (mode <= 0) {
      return;
    }
    // Game frame rate, measured over half-second windows.
    const auto now = std::chrono::steady_clock::now();
    const uint64_t swaps = g_guest_swaps.load(std::memory_order_relaxed);
    if (window_start_ == std::chrono::steady_clock::time_point{}) {
      window_start_ = now;
      window_swaps_ = swaps;
    }
    const double elapsed = std::chrono::duration<double>(now - window_start_).count();
    if (elapsed >= 0.5) {
      game_fps_ = double(swaps - window_swaps_) / elapsed;
      window_start_ = now;
      window_swaps_ = swaps;
    }

    ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.45f);
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##acfa_perf", nullptr, kFlags)) {
      ImGui::Text("%.0f FPS", game_fps_);
      if (mode >= 2) {
        const float display_fps = io.Framerate;
        ImGui::Text("Display  %.0f FPS", display_fps);
        ImGui::Text("Frame    %.1f ms", display_fps > 0.0f ? 1000.0f / display_fps : 0.0f);
        ImGui::Text("Picture  %d p", REXCVAR_GET(video_mode_height));
      }
    }
    ImGui::End();
  }

 private:
  std::chrono::steady_clock::time_point window_start_{};
  uint64_t window_swaps_ = 0;
  double game_fps_ = 0;
};

}  // namespace

REX_EXTERN(__imp__sub_82753CC8);

REX_HOOK_RAW(sub_82753CC8) {
  const uint64_t swaps = g_guest_swaps.fetch_add(1, std::memory_order_relaxed) + 1;
  if (REXCVAR_GET(acfa_log_fps)) {
    static std::chrono::steady_clock::time_point start{};
    static uint64_t start_swaps = 0;
    const auto now = std::chrono::steady_clock::now();
    const double elapsed = std::chrono::duration<double>(now - start).count();
    if (start == std::chrono::steady_clock::time_point{} || elapsed >= 1.0) {
      if (start != std::chrono::steady_clock::time_point{} && elapsed < 2.0) {
        REXLOG_INFO("[acfa] fps: {:.1f} ({}) in {:.3f} s{}", double(swaps - start_swaps) / elapsed, AcfaInGameplay() ? "mission" : "menu", elapsed,
                    AcfaFrameProfile());
      }
      start = now;
      start_swaps = swaps;
    }
  }
  __imp__sub_82753CC8(ctx, base);
}

void AcfaCreatePerfOverlay(rex::ui::ImGuiDrawer* drawer) {
  // Dialogs keep themselves alive and are drawn by the drawer.
  new PerfOverlay(drawer);
}
