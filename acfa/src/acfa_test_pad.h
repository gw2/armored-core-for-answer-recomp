// Armored Core: For Answer - a test copy's private controller (testing only). See acfa_test_pad.cpp.
#pragma once
#include <cstdint>

#include <rex/input/device.h>
#include <rex/input/input_system.h>

// acfa_test_pad / acfa_test_pad2 from this number up name a private controller; below it, one of Windows' slots (0 to 3).
inline constexpr int32_t kAcfaPrivatePad = 10;
rex::input::DeviceId AcfaTestPadId(int32_t number);
// Adds the private controllers the settings name (nothing without them). Call before the device assignment is set.
void AcfaInstallTestPad(rex::input::InputSystem* input, rex::ui::Window* window);
