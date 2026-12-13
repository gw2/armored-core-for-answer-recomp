// Armored Core For Answer - what the KEYBOARD / MOUSE and KEY CONFIGURATION pages (acfa_input_menu.cpp) need from the
// host application, and the standard keys. (The pages themselves are declared in acfa_port_menu.h.)

#pragma once

#include <functional>
#include <string>
#include <utility>
#include <vector>

struct AcfaKeysHost {
  // Asks for the next key the player presses. `done` is called on the UI thread with the key's name as the SDK writes it
  // ("Space", "L", "Up"), or an empty string if the capture was cancelled.
  std::function<void(std::function<void(std::string)> done)> capture_key;
  // Stops a capture that is still waiting.
  std::function<void()> cancel_capture;
  // Writes settings (name, value text as it goes after the equals sign) to acfa.toml.
  std::function<void(std::vector<std::pair<std::string, std::string>>)> save_settings;
};
void AcfaKeysSetHost(AcfaKeysHost host);

// Sets the standard keys for every key still on the SDK's own default, and lets Enter count as Start until the title
// screen has been passed. Call once at start-up.
void AcfaKeysApplyDefaultBindings();
// The title screen has been passed: Enter is Confirm from now on, not Start.
void AcfaKeysTitlePassed();
