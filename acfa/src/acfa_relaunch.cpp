// Armored Core For Answer - starting the game again. See acfa_relaunch.h.

#include "acfa_relaunch.h"

#include <string>
#include <vector>

#include <rex/logging.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

bool AcfaRelaunchSelf() {
#ifdef _WIN32
  wchar_t exe[MAX_PATH * 2];
  const DWORD length = GetModuleFileNameW(nullptr, exe, DWORD(sizeof(exe) / sizeof(exe[0])));
  if (length == 0 || length >= sizeof(exe) / sizeof(exe[0])) {
    return false;
  }
  // Everything after the program name on the command line this copy was
  // started with (it begins with a space when there is anything).
  std::wstring args = GetCommandLineW();
  size_t after_name = 0;
  if (!args.empty() && args[0] == L'"') {
    const size_t close = args.find(L'"', 1);
    after_name = close == std::wstring::npos ? args.size() : close + 1;
  } else {
    const size_t space = args.find(L' ');
    after_name = space == std::wstring::npos ? args.size() : space;
  }
  args = args.substr(after_name);

  std::wstring folder = exe;
  folder.resize(folder.find_last_of(L'\\'));

  // cmd waits (about four seconds of pings) so the old copy has closed and let
  // go of its files, then starts the new one detached. /s keeps the quotes
  // around the whole command line as they are.
  std::wstring command = L"cmd.exe /d /s /c \"ping -n 5 127.0.0.1 >nul & start \"\" \"";
  command += exe;
  command += L"\"";
  command += args;
  command += L"\"";

  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  std::vector<wchar_t> line(command.begin(), command.end());
  line.push_back(0);
  if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS,
                      nullptr, folder.c_str(), &startup, &process)) {
    REXLOG_WARN("[acfa] restart: could not start the helper (error {})", GetLastError());
    return false;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  REXLOG_INFO("[acfa] restart: the game will start again in a few seconds");
  return true;
#else
  return false;
#endif
}
