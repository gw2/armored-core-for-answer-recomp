// Armored Core For Answer - the VIDEO OPTIONS screen. See acfa_video_menu.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <rex/ppc.h>

// The screen is a dialog added to the System menu layout by
// acfa_menu_patch.cpp: a copy of the game's Regulations dialog with one
// selector row per setting. These values tie the layout to the code.
inline constexpr char kAcfaVideoDialogName[] = "VideoOption";  // dialog name in the layout
inline constexpr uint32_t kAcfaVideoDialogId = 0x389;          // the game's own end at 0x388
inline constexpr uint32_t kAcfaVideoRowButtonBase = 0x2410;    // row i's button id is base + i
inline constexpr int kAcfaVideoRowCount = 11;

// Row labels, in order. The layout patch writes them into the dialog.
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

// Tells the screen whether the patched layout (with the dialog in it) was
// installed. Without it the screen is never created.
void AcfaVideoMenuSetAvailable(bool available);

// Called from the menu command hook (sub_824DBE60). Returns true if the
// command was for this screen and has been dealt with.
bool AcfaVideoMenuOnCommand(PPCContext& ctx, uint8_t* base, uint32_t control_id, uint32_t code);

// The player confirmed leaving VIDEO OPTIONS without keeping their changes.
void AcfaVideoMenuLeaveConfirmed(PPCContext& ctx, uint8_t* base);
