// Armored Core For Answer - mouse look.
//
// The SDK's keyboard and mouse emulation turns mouse movement into the right stick with one formula:
//     stick = movement per poll x mnk_sensitivity x 200, each axis cut off at full.
// That has three problems for this game:
//   - the movement per poll depends on the frame rate, so 120 fps turns half as fast as 60;
//   - small movements fall inside the game's stick dead zone and do nothing at all, which makes the
//     mouse feel very slow however high the setting;
//   - each axis is cut off on its own, so a fast flick loses its angle and snaps toward the diagonal.
// This is a second device that does it properly. The SDK still handles the keys and the mouse capture;
// its own mouse stick is switched off by setting mnk_sensitivity to 0.

#include "acfa_mouse_look.h"
#include "acfa_test_input.h"

#include "acfa_mouse_menu.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_driver.h>
#include <rex/input/input_system.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

REXCVAR_DECLARE(bool, mnk_mode);
REXCVAR_DECLARE(bool, mnk_mouse);
REXCVAR_DECLARE(bool, acfa_mouse_look);

REXCVAR_DEFINE_DOUBLE(acfa_mouse_speed, 12.0, "ACFA",
                      "Mouse look speed (horizontal; see acfa_mouse_vertical). 1 is slow, 12 is a fair start, "
                      "1000 turns at full speed on any movement. Set on KEYBOARD / MOUSE > MOUSE SPEED");
REXCVAR_DEFINE_DOUBLE(acfa_mouse_vertical, 1.0, "ACFA",
                      "Vertical mouse speed as a multiple of the horizontal one. Set on KEYBOARD / MOUSE > VERTICAL SPEED");
REXCVAR_DEFINE_DOUBLE(acfa_mouse_deadzone, 0.27, "ACFA",
                      "How much of the stick range the game ignores, added back to any mouse movement so slow "
                      "movements still turn the camera (0 to 0.6). Set on KEYBOARD / MOUSE > DEAD ZONE FIX");

REXCVAR_DEFINE_BOOL(acfa_log_mouse, false, "ACFA", "Log the mouse look stick values (for testing)");

namespace rex::input::acfa {

namespace {

constexpr DeviceId kMouseDevice = static_cast<DeviceId>(0xAC4A0001);
constexpr double kStickMax = 32767.0;

class MouseLookDriver final : public InputDriver, public rex::ui::WindowInputListener {
 public:
  MouseLookDriver() : InputDriver(nullptr, 0) {}

  X_STATUS Setup() override { return X_STATUS_SUCCESS; }

  void OnWindowAvailable(rex::ui::Window* window) override {
    if (window_) return;
    window_ = window;
    window_->AddInputListener(this, 900);
  }

  // The device exists only while the mouse looks around; otherwise it takes no player slot.
  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    if (!Enabled()) return;
    DeviceInfo info;
    info.id = kMouseDevice;
    info.name = "Mouse look";
    info.subtype = XINPUT_DEVSUBTYPE_GAMEPAD;
    info.synthetic = true;
    out.push_back(info);
  }

  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t, X_INPUT_CAPABILITIES* out_caps) override {
    if (id != kMouseDevice || !Enabled()) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (out_caps) {
      std::memset(out_caps, 0, sizeof(*out_caps));
      out_caps->type = XINPUT_DEVTYPE_GAMEPAD;
      out_caps->sub_type = XINPUT_DEVSUBTYPE_GAMEPAD;
      out_caps->gamepad.thumb_lx = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_ly = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_rx = static_cast<int16_t>(0x7FFF);
      out_caps->gamepad.thumb_ry = static_cast<int16_t>(0x7FFF);
    }
    return X_ERROR_SUCCESS;
  }

  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) override {
    if (id != kMouseDevice || !Enabled()) return X_ERROR_DEVICE_NOT_CONNECTED;
    using clock = std::chrono::steady_clock;
    const auto now = clock::now();
    std::lock_guard lock(mutex_);
    const double since = std::chrono::duration<double>(now - last_poll_).count();
    // The game and the menus may both ask within one frame: the second asker gets the same answer.
    if (since >= 0.0015) {
      Compute(std::clamp(since, 0.002, 0.05));
      last_poll_ = now;
    }
    if (out_state) {
      std::memset(out_state, 0, sizeof(*out_state));
      out_state->packet_number = packet_;
      // On DECAL's APPLY DECAL screen, with Shift held, the movement is the
      // left stick (it moves the part) and not the right one (which turns it).
      if (to_left_) {
        out_state->gamepad.thumb_lx = rx_;
        out_state->gamepad.thumb_ly = ry_;
      } else {
        out_state->gamepad.thumb_rx = rx_;
        out_state->gamepad.thumb_ry = ry_;
      }
    }
    return X_ERROR_SUCCESS;
  }

  X_RESULT SetDeviceVibration(DeviceId, X_INPUT_VIBRATION*) override { return X_ERROR_SUCCESS; }
  X_RESULT GetDeviceKeystroke(DeviceId, uint32_t, X_INPUT_KEYSTROKE*) override { return X_ERROR_EMPTY; }

  void OnMouseMove(rex::ui::MouseEvent& e) override {
    if (!Enabled() || !window_ || !window_->HasFocus()) return;
    std::lock_guard lock(mutex_);
    dx_ += e.dx();
    dy_ += e.dy();
  }

 private:
  // The SDK's emulation must be on and capturing the mouse, and mouse look switched on.
  static bool Enabled() {
    return REXCVAR_GET(mnk_mode) && REXCVAR_GET(mnk_mouse) && REXCVAR_GET(acfa_mouse_look) &&
           rex::input::mnk::IsMouseLookActive();
  }

  // The movement since the last poll becomes a stick position. `dt` is the time it took, in seconds.
  void Compute(double dt) {
    // Movement counted in 60 Hz frames, so the speed does not depend on the frame rate.
    const double per_frame = (1.0 / 60.0) / dt;
    const double speed = std::clamp(REXCVAR_GET(acfa_mouse_speed), 0.0, 5000.0);
    const double vertical = std::clamp(REXCVAR_GET(acfa_mouse_vertical), 0.05, 20.0);
    // 200 is the SDK's own scale, so the same setting turns about as fast as it did.
    const float dx_log = dx_, dy_log = dy_;
    double x = dx_ * per_frame * speed * 200.0;
    double y = -dy_ * per_frame * speed * vertical * 200.0;
    dx_ = 0.0f;
    dy_ = 0.0f;

    double length = std::hypot(x, y);
    int16_t ox = 0, oy = 0;
    if (length > 1e-6) {
      // The vector is cut off at full length (a circle), so its angle survives a hard flick.
      const double dead = std::clamp(REXCVAR_GET(acfa_mouse_deadzone), 0.0, 0.6) * kStickMax;
      const double used = std::min(length, kStickMax);
      // Any movement starts above the game's dead zone and reaches full at full.
      const double out = dead + (kStickMax - dead) * (used / kStickMax);
      const double scale = out / length;
      ox = static_cast<int16_t>(std::lround(std::clamp(x * scale, -kStickMax, kStickMax)));
      oy = static_cast<int16_t>(std::lround(std::clamp(y * scale, -kStickMax, kStickMax)));
    }
    if (REXCVAR_GET(acfa_log_mouse) && (ox != 0 || oy != 0)) {
      REXLOG_INFO("[acfa] mouse look: moved {:.1f},{:.1f} in {:.1f} ms -> stick {},{}", dx_log, dy_log, dt * 1000.0, ox, oy);
    }
#ifdef _WIN32
    const bool to_left = AcfaMouseMenuApplyDecal() && AcfaKeyHeld(VK_SHIFT);
#else
    const bool to_left = false;
#endif
    if (ox != rx_ || oy != ry_ || to_left != to_left_) ++packet_;
    to_left_ = to_left;
    rx_ = ox;
    ry_ = oy;
  }

  rex::ui::Window* window_ = nullptr;
  std::mutex mutex_;
  float dx_ = 0.0f, dy_ = 0.0f;  // movement since the last poll
  std::chrono::steady_clock::time_point last_poll_{};
  int16_t rx_ = 0, ry_ = 0;
  bool to_left_ = false;  // the stick position is the left stick's (see GetDeviceState)
  uint32_t packet_ = 1;
};

}  // namespace

}  // namespace rex::input::acfa

void AcfaInstallMouseLook(rex::input::InputSystem* input, rex::ui::Window* window) {
  if (!input) return;
  // The SDK's own mouse stick is switched off; this device replaces it.
  rex::cvar::SetFlagByName("mnk_sensitivity", "0");
  auto driver = std::make_unique<rex::input::acfa::MouseLookDriver>();
  rex::input::acfa::MouseLookDriver* raw = driver.get();
  input->AddDriver(std::move(driver));
  if (window) raw->OnWindowAvailable(window);  // the input system attached its window before this driver existed
  REXLOG_INFO("[acfa] mouse look: installed (the SDK's own mouse stick is off)");
}
