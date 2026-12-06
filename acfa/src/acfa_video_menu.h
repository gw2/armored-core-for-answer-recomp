// Armored Core For Answer - the VIDEO OPTIONS screen. See acfa_video_menu.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// VIDEO OPTIONS is a page of the port's settings screen (acfa_port_menu.h).
inline constexpr int kAcfaVideoRowCount = 11;

// Row labels, in order.
inline constexpr const char16_t* kAcfaVideoRowLabels[kAcfaVideoRowCount] = {
    u"DISPLAY MODE",  u"RESOLUTION",        u"ASPECT RATIO", u"FIELD OF VIEW", u"RENDER SCALE",
    u"ANTI-ALIASING", u"TEXTURE FILTERING", u"VSYNC", u"FRAME RATE",        u"VARIABLE REFRESH",
    u"PERFORMANCE OVERLAY",
};

// What the screen needs from the host application.
// Writes `key = value` pairs to the settings file through the host. Other
// screens that have settings of their own use it too.
void AcfaSaveSettings(std::vector<std::pair<std::string, std::string>> values);

struct AcfaVideoHost {
  // Both may be called on a game thread.
  // Enter or leave fullscreen; `reapply` re-enters it if already there, so a
  // change of fullscreen kind or resolution takes hold.
  std::function<void(bool fullscreen, bool reapply)> set_fullscreen;
  // Window size in logical pixels; 0, 0 = the default size.
  std::function<void(int width, int height)> set_window_size;
  // Shows or hides the SDK's F3 debug overlay (a toggle).
  std::function<void()> toggle_debug_overlay;
  // Write these `key = value` pairs to the settings file. Values are in
  // settings-file syntax (strings already quoted).
  std::function<void(std::vector<std::pair<std::string, std::string>>)> save_settings;
};
void AcfaVideoMenuSetHost(AcfaVideoHost host);

// Tells the screen whether the patched layout and script were installed.
void AcfaVideoMenuSetAvailable(bool available);
bool AcfaVideoMenuAvailable();
