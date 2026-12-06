// Armored Core For Answer - the VIDEO OPTIONS screen. See acfa_video_menu.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

// The screen is a dialog added to the System menu layout by
// acfa_menu_patch.cpp ("@VideoOptionDlg": a copy of the game's GAME SETTINGS
// dialog with one row per setting) and driven by a script added to the System
// menu's own (acfa_scripts.cpp). These values tie the three together.
inline constexpr uint32_t kAcfaVideoRowButtonBase = 0x2410;  // row i's button id is base + i
inline constexpr uint32_t kAcfaVideoOkButtonId = 0x2430, kAcfaVideoDefaultButtonId = 0x2431;
inline constexpr int kAcfaVideoRowCount = 11;

// Row labels, in order. The layout patch writes them into the dialog.
inline constexpr const char16_t* kAcfaVideoRowLabels[kAcfaVideoRowCount] = {
    u"DISPLAY MODE",  u"RESOLUTION",        u"ASPECT RATIO", u"FIELD OF VIEW", u"RENDER SCALE",
    u"ANTI-ALIASING", u"TEXTURE FILTERING", u"VSYNC", u"FRAME RATE",        u"VARIABLE REFRESH",
    u"PERFORMANCE OVERLAY",
};

// What the script asks for: request = operation * 1000 + argument. The answer
// is a text.
inline constexpr uint32_t kAcfaVideoOpOpen = 0;    // the screen opens; answer: number of rows
inline constexpr uint32_t kAcfaVideoOpLabel = 1;   // + row: its name
inline constexpr uint32_t kAcfaVideoOpValue = 2;   // + row: its value as shown
inline constexpr uint32_t kAcfaVideoOpHelp = 3;    // + row: its description (row 999: the buttons')
inline constexpr uint32_t kAcfaVideoOpLeft = 4;    // + row: step the value down; answer: the new value
inline constexpr uint32_t kAcfaVideoOpRight = 5;   // + row: step the value up; answer: the new value
inline constexpr uint32_t kAcfaVideoOpAction = 6;  // + one of the actions below
inline constexpr uint32_t kAcfaVideoActionOk = 0;       // keep and save; answer "restart" if a restart is needed
inline constexpr uint32_t kAcfaVideoActionDefault = 1;  // standard values
inline constexpr uint32_t kAcfaVideoActionRevert = 2;   // leave: put back what was there when the screen opened
inline constexpr uint32_t kAcfaVideoActionChanged = 3;  // answer "1" if anything differs from when the screen opened
inline constexpr uint32_t kAcfaVideoActionRestart = 4;  // restart the game now
std::string AcfaVideoMenuRequest(uint32_t request);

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
