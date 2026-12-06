// Armored Core For Answer - the port's own settings screens (VIDEO OPTIONS,
// KEYBOARD / MOUSE, KEY CONFIGURATION).
//
// They share one dialog in the System menu's layout ("@VideoOptionDlg",
// acfa_menu_patch.cpp: a title, eleven rows of name and value, OK, DEFAULT and
// a help line) and one script (acfa_scripts.cpp), which shows a "page" at a
// time. A page says what its rows are and what OK, DEFAULT and back do; the
// script asks for everything by number through AcfaPortMenuRequest.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

inline constexpr int kAcfaMenuRowCount = 11;
// Control ids in the layout (the game's own in this file end at 0x2382).
inline constexpr uint32_t kAcfaMenuRowButtonBase = 0x2410;  // row i's button id is base + i
inline constexpr uint32_t kAcfaMenuOkButtonId = 0x2430, kAcfaMenuDefaultButtonId = 0x2431;

// The pages.
inline constexpr int kAcfaPageVideo = 0, kAcfaPageInput = 1, kAcfaPageKeys = 2, kAcfaPageNetwork = 3, kAcfaPageCount = 4;

struct AcfaMenuRow {
  std::string label;                  // as shown, plain ASCII
  std::function<std::string()> value; // as shown
  std::string help;                   // one line, about 95 characters fit
  std::function<void(int)> step;      // left (-1) or right (+1); empty = nothing to step
  // A on the row. Returns the page to go to, or -1 to stay. Empty = nothing.
  std::function<int()> press;
  bool slow = false;                  // stepping it rebuilds the window: ignore repeats for a second
};

struct AcfaMenuPage {
  std::string title;
  std::string buttons_help;           // shown while OK or DEFAULT is highlighted
  int parent = -1;                    // the page OK and back return to; -1 = the System menu
  std::function<void()> open;         // the page opens fresh (not when coming back from a child page)
  std::function<std::vector<AcfaMenuRow>()> rows;  // asked again after every change
  std::function<bool()> ok;           // keep and save; true if the game should restart
  std::function<void()> defaults;
  std::function<void()> revert;       // leave without keeping
  std::function<bool()> changed;      // anything to lose by leaving?
  std::function<bool()> poll;         // optional: true once when the rows changed by themselves
  std::function<std::string()> help_override;  // optional: non-empty replaces the help line
};

// The pages themselves (acfa_video_menu.cpp, acfa_input_menu.cpp).
AcfaMenuPage AcfaVideoPage();
AcfaMenuPage AcfaInputPage();
AcfaMenuPage AcfaKeysPage();
AcfaMenuPage AcfaNetworkPage();

// What the script asks for: request = operation * 1000 + argument. The answer
// is a text; *flag is the yes / no answer where one is asked for.
inline constexpr uint32_t kAcfaMenuOpOpen = 0;     // + page: show it fresh; answer: its title
inline constexpr uint32_t kAcfaMenuOpLabel = 1;    // + row: its name
inline constexpr uint32_t kAcfaMenuOpValue = 2;    // + row: its value as shown
inline constexpr uint32_t kAcfaMenuOpHelp = 3;     // + row: its description (row 999: the buttons')
inline constexpr uint32_t kAcfaMenuOpLeft = 4;     // + row: step the value down
inline constexpr uint32_t kAcfaMenuOpRight = 5;    // + row: step the value up
inline constexpr uint32_t kAcfaMenuOpAction = 6;   // + one of the actions below
inline constexpr uint32_t kAcfaMenuOpUsed = 7;     // + row: flag = the page has this row
inline constexpr uint32_t kAcfaMenuOpTitle = 8;    // the current page's title
inline constexpr uint32_t kAcfaMenuOpPress = 9;    // + row: A pressed on it
inline constexpr uint32_t kAcfaMenuOpPoll = 10;    // flag = the rows changed by themselves: show them again
inline constexpr uint32_t kAcfaMenuActionOk = 0;       // keep and save; flag = a restart is needed
inline constexpr uint32_t kAcfaMenuActionDefault = 1;  // standard values
inline constexpr uint32_t kAcfaMenuActionRevert = 2;   // leave without keeping
inline constexpr uint32_t kAcfaMenuActionChanged = 3;  // flag = something differs from when the page opened
inline constexpr uint32_t kAcfaMenuActionRestart = 4;  // restart the game now
inline constexpr uint32_t kAcfaMenuActionLeave = 5;    // after OK or revert: flag = stay open (on the parent page)
std::string AcfaPortMenuRequest(uint32_t request, bool* flag);
