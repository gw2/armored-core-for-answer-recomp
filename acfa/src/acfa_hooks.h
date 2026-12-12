// Armored Core For Answer - game-specific hooks. See acfa_hooks.cpp.

#pragma once

#include <utility>
#include <vector>

#include <cstdint>
#include <functional>

#include <rex/ppc.h>

// Control ids of the buttons added to the System menu layout (see
// acfa_menu_patch.cpp). The game's own buttons there are 0x2328-0x2331 and
// 0x2346.
inline constexpr uint32_t kAcfaQuitToDesktopButtonId = 0x2400;
inline constexpr uint32_t kAcfaVideoOptionsButtonId = 0x2401;
inline constexpr uint32_t kAcfaInputOptionsButtonId = 0x2402;  // KEYBOARD / MOUSE
inline constexpr uint32_t kAcfaNetworkButtonId = 0x2403;       // NETWORK
// The tag of the "leave without keeping changes?" prompt. Its answer is left
// for the screen's script to act on. (The game's own tags are message ids,
// 0x4B1 and up.)
inline constexpr uint32_t kAcfaAbandonPromptTag = 0x7E03;

// What selecting QUIT TO DESKTOP does. Called on a game thread.
void AcfaSetQuitToDesktopHandler(std::function<void()> handler);

// What answering YES to "restart the game now?" does (see AcfaAskRestart).
void AcfaSetRestartHandler(std::function<void()> handler);
// Starts the game again and closes this copy (what the handler above does).
void AcfaRestartNow();
// Raises the game's yes/no prompt asking whether to restart now. Call from a
// game thread, from a handler running inside the menu system.
void AcfaAskRestart(PPCContext& ctx, uint8_t* base);

// The dialog on top of the dialog list the menus last changed, or 0 if none is open.
uint32_t AcfaTopDialog(const uint8_t* base);
// A dialog that is given its highlight. If it is its scene's own dialog (see AcfaTopDialog) it is remembered, so
// that it can be found while it is up.
void AcfaNoteDialog(const uint8_t* base, uint32_t dialog);
// The dialogs of the list the top dialog is on, bottom first.
std::vector<uint32_t> AcfaTopDialogs(const uint8_t* base);
// Whether the dialog has been closed and not opened again.
bool AcfaDialogClosed(uint32_t dialog);
void AcfaDialogInUse(uint32_t dialog);  // takes the closed mark off
// Raises the yes/no prompt asking whether to leave VIDEO OPTIONS and abandon
// the changes made on it. Answering yes calls AcfaVideoMenuLeaveConfirmed.
void AcfaAskAbandonChanges(PPCContext& ctx, uint8_t* base);
// Raises "Returning to the desktop ... Continue?"; YES closes the game.
void AcfaAskQuitToDesktop(PPCContext& ctx, uint8_t* base);

// The picture is shown 16:9 in menus and movies and at the configured width
// in gameplay (see acfa_hooks.cpp). video_mode_width therefore changes while
// the game runs; these give the configured gameplay width instead.
int AcfaGameplayWidth();
void AcfaSetGameplayWidth(int width);
// Puts the right shape in place for the current state. Call once at start-up.
void AcfaApplyPictureShape();
// Forget which dialogs are open (the System screen is being torn down).
void AcfaResetDialogTracking();

// Every dialog the menus have opened and not closed, as (list, dialog) pairs (testing).
std::vector<std::pair<uint32_t, uint32_t>> AcfaAllDialogs();

// A full-screen movie (the intro, cutscenes) is playing.
bool AcfaMovieActive();
// ... and it is one of a briefing's or chapter's parts, which A or B ends (the others end with START).
bool AcfaMovieIsBriefing();
// A mission, arena match or versus round is running (the player's HUD exists; pausing keeps it).
bool AcfaInGameplay();
