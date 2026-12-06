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

// Adds VIDEO OPTIONS to the text of SystemSetting\MenuSysSelectScene.lua.
// Returns false, leaving the text as it was, if the script is not the one
// this port knows.
// (<handlers> and <functions> leave a part out: a developer aid.)
bool AcfaPatchSystemMenuScript(std::string& script, bool handlers = true, bool functions = true);
