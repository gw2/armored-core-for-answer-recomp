// Armored Core: For Answer - a test copy's private controller (testing only).
//
// --acfa_test_pad=<n> with n from 10 up (and --acfa_test_pad2 for player 2): the copy's controller is not one of Windows' but a small piece of
// shared memory that a test script writes (tools\testpad.ps1, tools\pads.ps1). Windows has no controller then, so no other program can
// hear the test's presses: Windows lets any Xbox controller, a virtual one too, drive its own apps (Snipping Tool, Settings) while they
// are in front. Numbers 0 to 3 stay what they were, Windows' own controller slots.
//
// The memory, "Local\ac_test_pad_<n>" (the same in Armored Core 4), little-endian: +0 "TPAD", +8 the controller as XINPUT_GAMEPAD has it
// (buttons u16, triggers 2 x u8, left stick x y and right stick x y as s16), +24 the writer's clock (GetTickCount64, refreshed all the
// time). A writer that is gone leaves an idle controller, never a held button.
#include "acfa_test_pad.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/input_driver.h>
#include <rex/logging.h>
#include <rex/system/xtypes.h>
#include <rex/ui/virtual_key.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

REXCVAR_DECLARE(int32_t, acfa_test_pad);
REXCVAR_DECLARE(int32_t, acfa_test_pad2);

namespace {
using namespace rex;
using namespace rex::input;

struct Pad {
  uint16_t buttons = 0;
  uint8_t lt = 0, rt = 0;
  int16_t lx = 0, ly = 0, rx = 0, ry = 0;
  bool operator==(const Pad&) const = default;
};
static_assert(sizeof(Pad) == 12);

class TestPadDriver final : public InputDriver {
 public:
  explicit TestPadDriver(rex::ui::Window* window) : InputDriver(window, 0) {
    for (const int32_t n : {REXCVAR_GET(acfa_test_pad), REXCVAR_GET(acfa_test_pad2)})
      if (n >= kAcfaPrivatePad) pads_.push_back(One{.number = n});
  }
  X_STATUS Setup() override { return X_STATUS_SUCCESS; }
  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    for (const One& p : pads_) out.push_back({.id = AcfaTestPadId(p.number), .name = "Test pad " + std::to_string(p.number), .guid = "testpad"});
  }
  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out) override {
    std::lock_guard<std::mutex> lock(mutex_);
    One* p = Find(id);
    if (!p) return X_ERROR_DEVICE_NOT_CONNECTED;
    const Pad now = Read(*p);
    if (now != p->last) { p->last = now; ++p->packet; }
    if (out) {
      out->packet_number = p->packet;
      out->gamepad.buttons = now.buttons;
      out->gamepad.left_trigger = now.lt;
      out->gamepad.right_trigger = now.rt;
      out->gamepad.thumb_lx = now.lx;
      out->gamepad.thumb_ly = now.ly;
      out->gamepad.thumb_rx = now.rx;
      out->gamepad.thumb_ry = now.ry;
    }
    return X_ERROR_SUCCESS;
  }
  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t, X_INPUT_CAPABILITIES* out) override {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!Find(id)) return X_ERROR_DEVICE_NOT_CONNECTED;
    if (out) {
      std::memset(out, 0, sizeof(*out));
      out->type = XINPUT_DEVTYPE_GAMEPAD;
      out->sub_type = XINPUT_DEVSUBTYPE_GAMEPAD;
      out->gamepad.buttons = 0xF3FF;
      out->gamepad.left_trigger = out->gamepad.right_trigger = 0xFF;
      out->gamepad.thumb_lx = out->gamepad.thumb_ly = out->gamepad.thumb_rx = out->gamepad.thumb_ry = int16_t(0x7FFF);
      out->vibration.left_motor_speed = out->vibration.right_motor_speed = 0xFFFF;
    }
    return X_ERROR_SUCCESS;
  }
  X_RESULT SetDeviceVibration(DeviceId id, X_INPUT_VIBRATION*) override {
    std::lock_guard<std::mutex> lock(mutex_);
    return Find(id) ? X_ERROR_SUCCESS : X_ERROR_DEVICE_NOT_CONNECTED;
  }
  // As XInput gives them: a press and a release for each button, and a held one again after 400 ms, then every 100 ms.
  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t, X_INPUT_KEYSTROKE* out) override {
    std::lock_guard<std::mutex> lock(mutex_);
    One* p = Find(id);
    if (!p) return X_ERROR_DEVICE_NOT_CONNECTED;
    const uint32_t now = Keys(Read(*p)), changed = now ^ p->keys;
    const uint64_t t = Ticks();
    for (uint32_t i = 0; i < kKeys.size(); ++i) {
      const uint32_t bit = 1u << i;
      if (changed & bit) {
        p->strokes.push_back({kKeys[i], uint16_t(now & bit ? X_INPUT_KEYSTROKE_KEYDOWN : X_INPUT_KEYSTROKE_KEYUP)});
        p->repeat_at[i] = t + 400;
      } else if ((now & bit) && t >= p->repeat_at[i]) {
        p->strokes.push_back({kKeys[i], uint16_t(X_INPUT_KEYSTROKE_KEYDOWN | X_INPUT_KEYSTROKE_REPEAT)});
        p->repeat_at[i] = t + 100;
      }
    }
    p->keys = now;
    while (p->strokes.size() > 64) p->strokes.pop_front();
    if (p->strokes.empty()) return X_ERROR_EMPTY;
    if (out) {
      std::memset(out, 0, sizeof(*out));
      out->virtual_key = uint16_t(p->strokes.front().key);
      out->flags = p->strokes.front().flags;
    }
    p->strokes.pop_front();
    return X_ERROR_SUCCESS;
  }

 private:
  using VK = rex::ui::VirtualKey;
  static constexpr std::array<VK, 24> kKeys = {
      VK::kXInputPadDpadUp, VK::kXInputPadDpadDown, VK::kXInputPadDpadLeft, VK::kXInputPadDpadRight, VK::kXInputPadStart, VK::kXInputPadBack,
      VK::kXInputPadLThumbPress, VK::kXInputPadRThumbPress, VK::kXInputPadLShoulder, VK::kXInputPadRShoulder, VK::kXInputPadA, VK::kXInputPadB,
      VK::kXInputPadX, VK::kXInputPadY, VK::kXInputPadLTrigger, VK::kXInputPadRTrigger, VK::kXInputPadLThumbUp, VK::kXInputPadLThumbDown,
      VK::kXInputPadLThumbLeft, VK::kXInputPadLThumbRight, VK::kXInputPadRThumbUp, VK::kXInputPadRThumbDown, VK::kXInputPadRThumbLeft, VK::kXInputPadRThumbRight};
  struct Stroke { VK key; uint16_t flags; };
  struct One {
    int32_t number = 0;
    const uint8_t* memory = nullptr;
    uint64_t next_try = 0;
    Pad last;
    uint32_t packet = 1, keys = 0;
    std::array<uint64_t, 24> repeat_at{};
    std::deque<Stroke> strokes;
  };

  static uint32_t Keys(const Pad& p) {
    static constexpr std::array<uint16_t, 14> masks = {0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080, 0x0100, 0x0200, 0x1000, 0x2000, 0x4000, 0x8000};
    uint32_t k = 0;
    for (uint32_t i = 0; i < masks.size(); ++i) if (p.buttons & masks[i]) k |= 1u << i;
    if (p.lt > X_INPUT_GAMEPAD_TRIGGER_THRESHOLD) k |= 1u << 14;
    if (p.rt > X_INPUT_GAMEPAD_TRIGGER_THRESHOLD) k |= 1u << 15;
    constexpr int on = 16000;
    const std::array<bool, 8> sticks = {p.ly > on, p.ly < -on, p.lx < -on, p.lx > on, p.ry > on, p.ry < -on, p.rx < -on, p.rx > on};
    for (uint32_t i = 0; i < sticks.size(); ++i) if (sticks[i]) k |= 1u << (16 + i);
    return k;
  }
  One* Find(DeviceId id) {
    for (One& p : pads_) if (AcfaTestPadId(p.number) == id) return &p;
    return nullptr;
  }
#ifdef _WIN32
  static uint64_t Ticks() { return GetTickCount64(); }
  // The controller now; an idle one while its writer is not there yet, or has gone (its clock stands still for 2 s).
  Pad Read(One& p) {
    const uint64_t t = Ticks();
    auto clock = [&] { uint64_t v; std::memcpy(&v, p.memory + 24, 8); return v; };
    if ((!p.memory || t > clock() + 2000) && t >= p.next_try) {
      p.next_try = t + 250;
      if (p.memory) { UnmapViewOfFile(p.memory); p.memory = nullptr; }
      if (HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, ("Local\\ac_test_pad_" + std::to_string(p.number)).c_str())) {
        p.memory = static_cast<const uint8_t*>(MapViewOfFile(h, FILE_MAP_READ, 0, 0, 64));
        CloseHandle(h);
        if (p.memory && std::memcmp(p.memory, "TPAD", 4) != 0) { UnmapViewOfFile(p.memory); p.memory = nullptr; }
      }
    }
    if (!p.memory || t > clock() + 2000) return {};
    Pad pad;
    std::memcpy(&pad, p.memory + 8, sizeof(pad));
    return pad;
  }
#else
  static uint64_t Ticks() { return 0; }
  Pad Read(One&) { return {}; }
#endif

  std::mutex mutex_;
  std::vector<One> pads_;
};
}  // namespace

rex::input::DeviceId AcfaTestPadId(int32_t number) { return static_cast<rex::input::DeviceId>(0x5450'0000u + uint32_t(number)); }  // ("TP", then the number)

void AcfaInstallTestPad(rex::input::InputSystem* input, rex::ui::Window* window) {
  if (REXCVAR_GET(acfa_test_pad) < kAcfaPrivatePad && REXCVAR_GET(acfa_test_pad2) < kAcfaPrivatePad) return;
  input->AddDriver(std::make_unique<TestPadDriver>(window));
  REXLOG_INFO("[acfa] test pad: this copy's controller is private ({}, {}); Windows' controllers are ignored", REXCVAR_GET(acfa_test_pad), REXCVAR_GET(acfa_test_pad2));
}
