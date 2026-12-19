// Armored Core For Answer - controller mapping list. See acfa_controllers.cpp.

#pragma once

#include <filesystem>
#include <memory>

namespace rex::input {
class DeviceAssignment;
}

// Where the mapping list is kept: <user_root>/gamecontrollerdb.txt.
inline std::filesystem::path AcfaControllerDbPath(const std::filesystem::path& user_root) {
  return user_root / "gamecontrollerdb.txt";
}

// The mapping list has an entry for the vJoy virtual joystick driver. With it,
// vJoy becomes a usable "controller", takes player slot 1 ahead of the real
// pad, and the real pad becomes player 2: not signed in, no saves. Tell SDL to
// leave vJoy alone. Must run before input starts.
void AcfaIgnoreVirtualControllers();

// Which devices feed which player. Same as the SDK's default (device N feeds player N, the
// keyboard feeds player 1), but with a switch: while it is on, only the keyboard and mouse
// feed player 1 and pads are ignored (INPUT DEVICE: KEYBOARD). Install once at start-up;
// the switch can be flipped any time.
std::unique_ptr<rex::input::DeviceAssignment> AcfaMakeDeviceAssignment();
void AcfaSetKeyboardOnly(bool on);
// While true, reads of a controller on this thread leave the keyboard emulation out (the on-screen keyboard and the ONLINE forms
// read the PC keyboard themselves: acfa_hooks.cpp, XamInputGetState).
void AcfaSetKeyboardAside(bool aside);

// True if the list should be fetched: automatic download is on and the file
// is not there yet. Local check only.
bool AcfaControllerDbWanted(const std::filesystem::path& db_file);

// Downloads the list to `db_file` if it is missing. Blocks on the network for
// up to acfa_regulations_timeout seconds, so call it off the UI thread. Returns
// true if the file was installed by this call. Failure is only logged: the
// game runs without the file, and the download is tried again next launch.
bool AcfaEnsureControllerDb(const std::filesystem::path& db_file);
