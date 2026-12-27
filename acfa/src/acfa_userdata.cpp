// Armored Core For Answer - where the player's own files live. See acfa_userdata.h.

#include "acfa_userdata.h"

#include <rex/cvar.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <knownfolders.h>
#include <objbase.h>
#include <shlobj.h>
#endif

#include <cctype>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

REXCVAR_DEFINE_BOOL(acfa_list_settings, false, "ACFA",
                    "Developer aid: write every available setting to settings_list.txt in the "
                    "player data folder at start-up");

REXCVAR_DECLARE(std::string, user_data_root);
REXCVAR_DEFINE_STRING(acfa_test_saved_games, "", "ACFA",
                      "Testing: this folder instead of Windows' Saved Games, so that the default place of the player's files can be tried "
                      "without touching the player's own");

namespace {

// "C:\..." or "\\server\..."
bool LooksLikeWindowsPath(const std::string& value) {
  if (value.size() >= 3 && std::isalpha(static_cast<unsigned char>(value[0])) && value[1] == ':' &&
      value[2] == '\\') {
    return true;
  }
  return value.size() >= 3 && value[0] == '\\' && value[1] == '\\';
}

// Every run of backslashes becomes one forward slash (so both "C:\a" and the
// correctly escaped "C:\\a" end up as "C:/a"); a network path keeps its
// leading double slash.
std::string WithForwardSlashes(const std::string& value) {
  std::string out;
  const bool network = value.size() >= 2 && value[0] == '\\' && value[1] == '\\';
  size_t i = 0;
  if (network) {
    out = "//";
    while (i < value.size() && value[i] == '\\') {
      ++i;
    }
  }
  for (; i < value.size(); ++i) {
    if (value[i] == '\\') {
      out.push_back('/');
      while (i + 1 < value.size() && value[i + 1] == '\\') {
        ++i;
      }
    } else {
      out.push_back(value[i]);
    }
  }
  return out;
}

}  // namespace

bool AcfaRepairConfigPaths(const std::filesystem::path& config_file) {
  std::ifstream in(config_file, std::ios::binary);
  if (!in) {
    return false;
  }
  std::stringstream buffer;
  buffer << in.rdbuf();
  in.close();
  const std::string text = buffer.str();

  std::string fixed;
  fixed.reserve(text.size());
  size_t pos = 0;
  while (pos < text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string::npos) {
      eol = text.size();
    }
    std::string line = text.substr(pos, eol - pos);
    // key = "value": take the text between the first quote after '=' and the
    // last quote on the line.
    const size_t eq = line.find('=');
    const size_t hash = line.find('#');
    if (eq != std::string::npos && (hash == std::string::npos || hash > eq)) {
      const size_t open = line.find_first_not_of(" \t", eq + 1);
      const size_t close = line.rfind('"');
      if (open != std::string::npos && line[open] == '"' && close > open) {
        const std::string value = line.substr(open + 1, close - open - 1);
        if (LooksLikeWindowsPath(value)) {
          line = line.substr(0, open + 1) + WithForwardSlashes(value) + line.substr(close);
        }
      }
    }
    fixed += line;
    if (eol < text.size()) {
      fixed.push_back('\n');
    }
    pos = eol + 1;
  }

  if (fixed == text) {
    return false;
  }
  std::ofstream out(config_file, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  out << fixed;
  return out.good();
}

bool AcfaUpdateConfigValues(const std::filesystem::path& config_file,
                           const std::vector<std::pair<std::string, std::string>>& values) {
  std::string text;
  {
    std::ifstream in(config_file, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    text = buffer.str();
  }
  std::vector<std::string> lines;
  for (size_t pos = 0; pos < text.size();) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string::npos) eol = text.size();
    std::string line = text.substr(pos, eol - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(std::move(line));
    pos = eol + 1;
  }
  for (const auto& [key, value] : values) {
    bool found = false;
    for (std::string& line : lines) {
      // A line that is exactly "key", optional spaces, "=".
      const size_t start = line.find_first_not_of(" \t");
      if (start == std::string::npos || line.compare(start, key.size(), key) != 0) continue;
      const size_t after = line.find_first_not_of(" \t", start + key.size());
      if (after == std::string::npos || line[after] != '=') continue;
      line = key + " = " + value;
      found = true;
      break;
    }
    if (!found) lines.push_back(key + " = " + value);
  }
  std::ofstream out(config_file, std::ios::binary | std::ios::trunc);
  if (!out) {
    return false;
  }
  for (const std::string& line : lines) out << line << '\n';
  return out.good();
}

bool AcfaAddConfigDefaults(const std::filesystem::path& config_file,
                           const std::vector<std::pair<std::string, std::string>>& values) {
  std::string text;
  {
    std::ifstream in(config_file, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    text = buffer.str();
  }
  std::vector<std::pair<std::string, std::string>> missing;
  for (const auto& [key, value] : values) {
    bool found = false;
    for (size_t pos = 0; pos < text.size() && !found;) {
      size_t eol = text.find('\n', pos);
      if (eol == std::string::npos) eol = text.size();
      // A line that is exactly "key", optional spaces, "=".
      const size_t start = text.find_first_not_of(" \t", pos);
      if (start != std::string::npos && start < eol && text.compare(start, key.size(), key) == 0) {
        const size_t after = text.find_first_not_of(" \t", start + key.size());
        found = after != std::string::npos && after < eol && text[after] == '=';
      }
      pos = eol + 1;
    }
    if (!found) missing.emplace_back(key, value);
  }
  if (missing.empty()) return true;
  return AcfaUpdateConfigValues(config_file, missing);
}

std::filesystem::path AcfaWindowsSavedGames() {
#ifdef _WIN32
  PWSTR raw = nullptr;
  std::filesystem::path result;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_SavedGames, KF_FLAG_CREATE, nullptr, &raw)) && raw) result = raw;
  CoTaskMemFree(raw);
  return result;
#else
  return {};
#endif
}

std::filesystem::path AcfaUserDataRoot() {
  const std::string test = REXCVAR_GET(acfa_test_saved_games);
  const std::filesystem::path saved_games = test.empty() ? AcfaWindowsSavedGames() : std::filesystem::path(test);
  return saved_games.empty() ? saved_games : saved_games / "Armored Core For Answer";
}

std::filesystem::path AcfaPlayerFolder() {
  const std::string given = REXCVAR_GET(user_data_root);
  return given.empty() ? AcfaUserDataRoot() : std::filesystem::path(given);
}
