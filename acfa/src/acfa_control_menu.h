// Armored Core For Answer - keyboard and mouse rows on the CONTROL OPTIONS screen.
// See acfa_control_menu.cpp.

#pragma once

#include <cstdint>

#include <rex/ppc.h>

// The rows are added to the game's CONTROL OPTIONS dialog ("GameOption" in the
// System layout) by acfa_menu_patch.cpp, below the auto-assist rows. These
// values tie the layout to the code.
inline constexpr uint32_t kAcfaControlDialogId = 0x386;      // the dialog's id in the game
inline constexpr uint32_t kAcfaControlDialogVtable = 0x82048FE8;  // the dialog's class
inline constexpr uint32_t kAcfaControlRowButtonBase = 0x2430;     // row i's button id is base + i
inline constexpr int kAcfaControlRowCount = 2;
// Names of the objects the code sets: the INPUT DEVICE value text, and the
// MOUSE SENSITIVITY slider's bar and the frame the bar fills.
inline constexpr char16_t kAcfaControlDeviceValueName[] = u"InputDeviceValue";
inline constexpr const char16_t* kAcfaControlRowLabels[kAcfaControlRowCount] = {u"INPUT DEVICE",
                                                                              u"MOUSE SPEED"};

// The dialog was opened (called from the dialog list hook).
void AcfaControlMenuOnDialogOpen(PPCContext& ctx, uint8_t* base, uint32_t dialog);

// The MOUSE SPEED bar clicked or dragged: set the step nearest to t (0: the bar's left end, 1: its right).
void AcfaControlMenuSetSpeed(PPCContext& ctx, uint8_t* base, uint32_t dialog, double t);

// Forget the dialog (the System screen is being torn down).
void AcfaControlMenuReset();

// Called from the menu command hook (sub_824DBE60) for OK, DEFAULT and the
// back command while the dialog is open. Never consumes the command: the
// game's own handling still runs.
// Returns true when the command is answered here and the game must not see it (DEFAULT, see the .cpp).
bool AcfaControlMenuOnCommand(PPCContext& ctx, uint8_t* base, uint32_t control_id, uint32_t code);
