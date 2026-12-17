// Armored Core: For Answer - a test copy's own mouse and keyboard (testing only, acfa_test_input).
#pragma once
#include <functional>

namespace rex::ui { class Window; }

// Starts the test input if acfa_test_input names a folder: from then on this copy ignores the real mouse and keyboard and takes
// its mouse and keys from that folder only. Call on the UI thread once the window exists; run_in_ui_thread hands a function to
// the UI thread (the app context's CallInUIThread).
bool AcfaTestInputOn();  // (the test input is on: this copy's mouse and keyboard are the test's)
void AcfaTestInputStart(rex::ui::Window* window, std::function<void(std::function<void()>)> run_in_ui_thread);
// Whether a key (VK_SHIFT, VK_CONTROL, VK_MENU) is held: the test's keys with the test input on, else the real keyboard.
bool AcfaKeyHeld(int vk);
