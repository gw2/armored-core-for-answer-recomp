// Armored Core For Answer - the port's additions to the game's menu scripts.
// See acfa_scripts.cpp.

#pragma once

#include <cstdint>
#include <string>

// Sys_GetString( kAcfaScriptCategory, request ) in a script is a request to
// the port; the text it returns is the answer. Requests below 20000 are the
// settings screens' (acfa_port_menu.h); the ones here need to call into the
// game and are answered where the request arrives.
inline constexpr uint32_t kAcfaScriptCategory = 4500;
inline constexpr uint32_t kAcfaScriptAskLeaveVideo = 20001;  // raise "leave without keeping changes?"
inline constexpr uint32_t kAcfaScriptAskRestart = 20002;     // raise "restart now?"
inline constexpr uint32_t kAcfaScriptAskQuit = 20003;        // raise "return to the desktop?"
// ASSEMBLE and SHOP ask what the pointer picked (yes / no answers; see
// kAssembleScript in acfa_scripts.cpp and acfa_mouse_menu.cpp):
inline constexpr uint32_t kAcfaScriptAsmAny = 21000;        // is anything waiting?
inline constexpr uint32_t kAcfaScriptAsmNextPart = 21001;   // one more step to the next part?
inline constexpr uint32_t kAcfaScriptAsmPrevPart = 21002;
inline constexpr uint32_t kAcfaScriptAsmNextPlace = 21003;  // one more step to the next slot?
inline constexpr uint32_t kAcfaScriptAsmPrevPlace = 21004;
inline constexpr uint32_t kAcfaScriptAsmPress = 21005;      // was the selected part clicked?
inline constexpr uint32_t kAcfaScriptColSkip = 21006;       // COLORING: was the part group's name clicked?
inline constexpr uint32_t kAcfaScriptTuneTaken = 21007;     // TUNE: the bar has been set as asked
inline constexpr uint32_t kAcfaScriptTuneUp = 21100;        // TUNE, + a setting of the bar (0 to 50): should it be higher than this?
inline constexpr uint32_t kAcfaScriptTuneDown = 21200;      // the same, lower
// Told by the script for the test log, nothing is asked:
inline constexpr uint32_t kAcfaScriptAsmView = 21300;      // + the view Y has changed to (0 to 2)
inline constexpr uint32_t kAcfaScriptAsmSortFrom = 21400;  // + the selected part's place in the list, before a sort (0 to 399)
inline constexpr uint32_t kAcfaScriptAsmSortTo = 21800;    // + the same, after it
inline constexpr int kAcfaTuneMost = 50;

// Adds VIDEO OPTIONS to the text of SystemSetting\MenuSysSelectScene.lua.
// Returns false, leaving the text as it was, if the script is not the one
// this port knows.
// (<handlers> and <functions> leave a part out: a developer aid.)
bool AcfaPatchSystemMenuScript(std::string& script, bool handlers = true, bool functions = true);
// Adds the pointer's part of ASSEMBLE / SHOP to their script. False if the script is not the one this port knows.
bool AcfaPatchAssembleScript(std::string& script);
// Adds the pointer's part of PAINT's COLORING (the strip of parts) to Paint\ColoringScene.lua. False if the script is
// not the one this port knows.
bool AcfaPatchColoringScript(std::string& script);
// EDIT COLOR asks which of the six colours of the set being edited the pointer picked:
inline constexpr uint32_t kAcfaScriptEcAny = 21010;    // is one picked? (then its number is told by kAcfaScriptEcPlace)
inline constexpr uint32_t kAcfaScriptEcPlace = 21011;  // "one more?": yes as many times as the colour's number
inline constexpr uint32_t kAcfaScriptEcPress = 21012;  // was it clicked?
inline constexpr uint32_t kAcfaScriptEcAt = 21020;     // + the colour the script has selected now (told after a pick, for the log)
// Adds the pointer's part of PAINT's EDIT COLOR to Paint\EditColor\EditColorScene.lua. False if the script is not the
// one this port knows.
bool AcfaPatchEditColorScript(std::string& script);
