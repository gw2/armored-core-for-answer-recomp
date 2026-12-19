// Armored Core For Answer - controller mapping list.
//
// SDL recognises common pads by itself. For the rest it needs a mapping line
// per device, and the community keeps a list of several thousand of them
// (SDL_GameControllerDB). The SDK reads that list from the file named by
// hid_mappings_file when input starts, and warns when it is missing. Fetch it
// once into the player's data folder so less common pads work.
//
// Input starts before a first-launch download can finish, so a freshly
// downloaded list takes effect from the next launch.

#include "acfa_controllers.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/device_assignment.h>
#include <rex/logging.h>

#include "acfa_regulations.h"
#include "acfa_test_input.h"
#include "acfa_test_pad.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

REXCVAR_DECLARE(int32_t, acfa_regulations_timeout);

REXCVAR_DEFINE_BOOL(acfa_background_input, true, "ACFA",
                    "Keep reading the controller when the game window is not the active window. "
                    "Needs input_backend = xinput (Xbox-style pads): the SDL driver clears its pad "
                    "when the window loses focus no matter what");

REXCVAR_DEFINE_BOOL(acfa_keyboard_only, false, "ACFA",
                    "Ignore controllers: only the keyboard and mouse control the game (needs mnk_mode). "
                    "Set by KEYBOARD / MOUSE > INPUT DEVICE > KEYBOARD");

REXCVAR_DEFINE_INT32(acfa_test_pad, -1, "ACFA",
                     "Testing: this copy of the game listens to this Xbox controller only (0 to 3), as player 1. Two copies on one PC then have "
                     "a controller each (-1: off, every controller is a player). From 10 up: a private controller that only this copy "
                     "hears (tools\\testpad.ps1)");
REXCVAR_DEFINE_INT32(acfa_test_pad2, -1, "ACFA",
                     "Testing, with acfa_test_pad: the controller (0 to 3, or a private one, 10 and up) that is player 2, for split screen (-1: none)");

REXCVAR_DEFINE_BOOL(acfa_auto_controller_db, true, "ACFA",
                    "Download the community controller mapping list (gamecontrollerdb.txt) at "
                    "startup when it is missing");

REXCVAR_DEFINE_STRING(
    acfa_controller_db_url,
    "https://raw.githubusercontent.com/mdqinc/SDL_GameControllerDB/master/gamecontrollerdb.txt",
    "ACFA", "Where to download the controller mapping list from");

namespace {

std::atomic<bool> g_keyboard_only{false};
thread_local bool t_keyboard_aside = false;  // (AcfaSetKeyboardAside)

class AcfaDeviceAssignment final : public rex::input::DeviceAssignment {
 public:
  void OnDevicesChanged(const std::vector<rex::input::DeviceInfo>& devices) override {
    slots_.OnDevicesChanged(devices);
    synthetic_.clear();
    for (const auto& device : devices) {
      if (device.synthetic) synthetic_.push_back(device.id);
      REXLOG_INFO("[acfa] controllers: {} ({}, id {:X}, guid '{}'{})", device.name, device.ordinal, uint64_t(device.id), device.guid,
                  device.synthetic ? ", keyboard and mouse" : "");
    }
  }
  void DevicesForUser(uint32_t user_index, std::vector<rex::input::DeviceId>& out) const override {
    AllDevicesForUser(user_index, out);
    if (t_keyboard_aside)
      std::erase_if(out, [&](rex::input::DeviceId id) { return std::find(synthetic_.begin(), synthetic_.end(), id) != synthetic_.end(); });
  }

 private:
  void AllDevicesForUser(uint32_t user_index, std::vector<rex::input::DeviceId>& out) const {
    if (const int32_t pad = REXCVAR_GET(acfa_test_pad); pad >= 0) {
      constexpr uint32_t kXInput = 0x58490000;  // ("XI", then the slot)
      out.clear();
      // (INPUT DEVICE on KEYBOARD ignores controllers: the test's pad too)
      const bool pads = !g_keyboard_only.load(std::memory_order_relaxed);
      if (user_index == 0 && pads) out.push_back(pad >= kAcfaPrivatePad ? AcfaTestPadId(pad) : static_cast<rex::input::DeviceId>(kXInput + uint32_t(pad)));
      if (const int32_t pad2 = REXCVAR_GET(acfa_test_pad2); user_index == 1 && pad2 >= 0 && pads)
        out.push_back(pad2 >= kAcfaPrivatePad ? AcfaTestPadId(pad2) : static_cast<rex::input::DeviceId>(kXInput + uint32_t(pad2)));
      // (a copy with its own test mouse and keyboard, acfa_test_input, has the keyboard emulation as player 1 too: the real keyboard
      // never reaches it, only the test's)
      if (user_index == 0 && AcfaTestInputOn()) out.insert(out.end(), synthetic_.begin(), synthetic_.end());
      return;
    }
    if (!g_keyboard_only.load(std::memory_order_relaxed)) {
      slots_.DevicesForUser(user_index, out);
      return;
    }
    out.clear();
    if (user_index == 0) out = synthetic_;
  }

  rex::input::SlotAssignment slots_;
  std::vector<rex::input::DeviceId> synthetic_;  // the keyboard and mouse (and the stand-in device)
};

// The list is a few hundred kilobytes of text.
constexpr uintmax_t kMinSize = 50 * 1024;
constexpr uintmax_t kMaxSize = 8 * 1024 * 1024;

// A real list is plain text with one mapping per line, each tagged with its
// platform. Anything else (an error page, a truncated body) is rejected.
bool LooksLikeMappingList(const std::filesystem::path& file) {
  std::error_code ec;
  const uintmax_t size = std::filesystem::file_size(file, ec);
  if (ec || size < kMinSize || size > kMaxSize) {
    return false;
  }
  std::ifstream in(file, std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (text.find('\0') != std::string::npos || text.find("<html") != std::string::npos) {
    return false;
  }
  return text.find("platform:Windows") != std::string::npos;
}

}  // namespace

void AcfaSetKeyboardAside(bool aside) { t_keyboard_aside = aside; }

void AcfaIgnoreVirtualControllers() {
#ifdef _WIN32
  // SDL reads its hints from the environment when it starts. Leave a value
  // the player has set themselves alone.
  constexpr char kHint[] = "SDL_GAMECONTROLLER_IGNORE_DEVICES";
  if (GetEnvironmentVariableA(kHint, nullptr, 0) == 0) {
    SetEnvironmentVariableA(kHint, "0x1234/0xBEAD");  // vJoy virtual joystick
  }
#endif
}

bool AcfaControllerDbWanted(const std::filesystem::path& db_file) {
  std::error_code ec;
  return REXCVAR_GET(acfa_auto_controller_db) && !db_file.empty() &&
         !std::filesystem::exists(db_file, ec);
}

bool AcfaEnsureControllerDb(const std::filesystem::path& db_file) {
  if (!AcfaControllerDbWanted(db_file)) {
    return false;
  }
  std::error_code ec;
  auto temp = db_file;
  temp += ".download";
  std::filesystem::remove(temp, ec);

  REXLOG_INFO("[acfa] controllers: no mapping list installed. Downloading it.");
  const int timeout = std::clamp(REXCVAR_GET(acfa_regulations_timeout), 3, 120);
  if (std::string why = AcfaDownload(REXCVAR_GET(acfa_controller_db_url), temp, timeout, kMaxSize);
      !why.empty()) {
    std::filesystem::remove(temp, ec);
    REXLOG_WARN("[acfa] controllers: could not download the mapping list ({}).", why);
    return false;
  }
  if (!LooksLikeMappingList(temp)) {
    std::filesystem::remove(temp, ec);
    REXLOG_WARN("[acfa] controllers: the downloaded mapping list failed verification and was "
                "discarded.");
    return false;
  }
  std::filesystem::rename(temp, db_file, ec);
  if (ec) {
    std::filesystem::remove(temp, ec);
    REXLOG_WARN("[acfa] controllers: could not install the mapping list.");
    return false;
  }
  REXLOG_INFO("[acfa] controllers: downloaded and installed the mapping list (used from the next "
              "launch).");
  return true;
}

std::unique_ptr<rex::input::DeviceAssignment> AcfaMakeDeviceAssignment() {
  return std::make_unique<AcfaDeviceAssignment>();
}

void AcfaSetKeyboardOnly(bool on) { g_keyboard_only.store(on, std::memory_order_relaxed); }
