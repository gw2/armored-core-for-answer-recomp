// Armored Core For Answer - on-screen keyboard in the game's own style. See acfa_keyboard.cpp.
//
// On the console the game asks the dashboard for a keyboard (XamShowKeyboardUI) whenever a name is typed (AC NAME, player
// names). The SDK answers with a small text box that takes the PC keyboard only. This replaces that call with a keyboard
// drawn like the game's own screens, driven by the controller, the mouse and the PC keyboard.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>

// Creates the overlay; call once from OnCreateDialogs.
void AcfaCreateKeyboardOverlay(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer);

// True while the keyboard is up. The menus' mouse handling and pad injection stand down meanwhile.
bool AcfaKeyboardActive();

// True only while it is open (not for the moment after, until the closing button is let go). The overlay then reads the PC keyboard
// and mouse itself, so their emulation of the pad must not press buttons in it as well.
bool AcfaKeyboardOpen();

// Called from the pad read (XamInputGetState): while the keyboard is up, the pad's buttons go to it and the game sees none.
// `state` is the guest XINPUT_STATE (wButtons at +4, big-endian).
void AcfaKeyboardFilterPad(uint8_t* base, uint32_t user, uint32_t state);

// Opens the keyboard for the port's own use (the ONLINE address, see acfa_online.cpp). `done(accepted, text)` runs on a game thread
// when the keyboard closes. False if a keyboard is already up. The text is limited to max_chars - 1 characters.
// numeric: starts on the numpad (digits and dots, the dots put in by themselves, for an IP address); a switch key changes between
// the numpad and the full keyboard.
bool AcfaKeyboardRequest(const std::u16string& title, const std::u16string& description, const std::u16string& initial,
                        uint32_t max_chars, std::function<void(bool, const std::u16string&)> done, bool numeric = false);

// The ONLINE connect form (game-style, like the keyboard): SERVER, the matchmaking server (a name or an IP address; every match goes
// through it), then CONNECT, CANCEL and SERVER LIST. Hosting: SERVER and PORT (the port this copy listens on), then HOST and CANCEL; the room is always
// listed on the server. The keyboard only comes up when a row is chosen (the numpad for the port). `done(accepted, result)` runs on a game
// thread.
struct AcfaConnectResult {
  int port = 5003;
  std::string server;      // the matchmaking server (a name or an address, :port, and #fingerprint if its host gave one)
  std::string error;       // shown at the top of the form
  int pilots = 0;          // RANKED MATCH's form (SERVER, MATCH, then SEARCH and CANCEL): how many the match is for, 2, 4 or 8. 0: another form
  bool list = false;       // SERVER LIST was pressed: the player wants to choose a server
};
// A message with CANCEL that stays until the player cancels (`done(-1)`) or AcfaWaitDone closes it (`done(0)`); how long it has been up
// is shown below it. `done` runs on a game thread. False if a screen is already up.
bool AcfaWaitRequest(const std::string& title, const std::string& text, std::function<void(int)> done);
void AcfaWaitDone();
// A list to choose from (the servers; which leaderboard). `done(index)` runs on a game thread: the chosen row (0 or more), -1 for BACK,
// -2 for REFRESH. False if a screen is already up.
struct AcfaListRow {
  std::string name, middle, right;  // (left, in the middle, and at the right end of the row)
};
struct AcfaListScreen {
  std::string title, about, nothing;  // about: beside the title; nothing: said when there are no rows
  std::vector<AcfaListRow> rows;
  bool refresh = true;
};
bool AcfaListRequest(AcfaListScreen screen, std::function<void(int)> done);
// The leaderboard of the matchmaking server (the Xbox Live menu's LEADERBOARDS): same screen, whose rows are pilots.
// `done(-2)` for REFRESH, `done(-1)` for BACK.
struct AcfaBoardRow {
  int rank = 0, rating = 0, battles = 0, wins = 0, losses = 0, draws = 0, kills = 0, deaths = 0, seconds = 0, best_ap = 0;
  std::string name;
};
// `done(n >= 0)`: the pilot on row n was chosen (A, START or a click); `select` is the row to start on.
bool AcfaBoardRequest(std::vector<AcfaBoardRow> rows, const std::string& note, std::function<void(int)> done, int select = 0);

// One pilot's page (a leaderboard row chosen): the totals and the most recent matches. `done(-1)` when it is closed.
struct AcfaPilotMatch {
  std::string opponent, outcome;
  int kills = 0, deaths = 0, seconds = 0, ap = 0;
};
struct AcfaUsed {
  std::string name;
  int count = 0;
};
struct AcfaPilotStats {
  AcfaBoardRow total;
  std::vector<AcfaPilotMatch> recent;
  int rating_multi = 0;                    // (the leaderboard of matches with more than two pilots)
  int shots = 0, average_ap = 0;           // STATISTICS: shots fired, the AP left on an average win,
  std::vector<AcfaUsed> parts, schematics;  // what was flown most
  std::string mute;                        // a pilot in this player's room: the page has MUTE for them (empty: it has not)
};
bool AcfaPilotRequest(AcfaPilotStats stats, const std::string& note, std::function<void(int)> done);

// A server with a certificate of its own, which no authority knows: shows its fingerprint and asks whether to trust it.
// `done(0)`: yes; anything else: no. False if a screen is already up.
bool AcfaTrustRequest(const std::string& server, const std::string& fingerprint, std::function<void(int)> done);

bool AcfaConnectRequest(bool host, const AcfaConnectResult& initial, const std::string& error, std::function<void(bool, const AcfaConnectResult&)> done);
