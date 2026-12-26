// Armored Core For Answer - where the player's own files live.

#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// Returns "<Saved Games>\Armored Core For Answer", using Windows' Saved Games known
// folder (so it follows the user if they relocate that folder). Empty if the
// folder cannot be resolved, in which case the SDK default is kept.
std::filesystem::path AcfaUserDataRoot();
// Windows' own Saved Games folder. (AcfaUserDataRoot has the one given with
// --acfa_test_saved_games in its place, when a test gives one.)
std::filesystem::path AcfaWindowsSavedGames();
// The folder this run keeps the player's files in: the one given with
// --user_data_root (the two-copy tests do), or the one above.
std::filesystem::path AcfaPlayerFolder();

// The settings overlay saves Windows paths with bare backslashes
// (log_file = "C:\Users\..."), which is not valid TOML: the whole file then
// fails to load and every setting silently falls back to its default. Rewrites
// such values with forward slashes before the file is loaded. Only quoted
// values that look like a Windows path are touched. Returns true if the file
// was changed.
bool AcfaRepairConfigPaths(const std::filesystem::path& config_file);

// Sets `key = value` lines in the settings file, replacing a key's existing
// line or adding one, and leaves every other line as it is. `value` is the
// text to put after the equals sign (already quoted if it is a string).
// Used instead of the SDK's own save, which rewrites the whole file from the
// running state: that drops comments and bakes in anything passed on the
// command line for this run only.
bool AcfaUpdateConfigValues(const std::filesystem::path& config_file,
                           const std::vector<std::pair<std::string, std::string>>& values);

// Adds `key = value` lines for the keys the settings file does not have yet
// (the file is created if it is not there) and leaves every other line alone.
// For settings that must be in place before the SDK reads the file.
bool AcfaAddConfigDefaults(const std::filesystem::path& config_file,
                           const std::vector<std::pair<std::string, std::string>>& values);

// Folder inside the user data root that holds regulation.bin.
inline std::filesystem::path AcfaRegulationDir(const std::filesystem::path& user_root) {
  return user_root / "regulations";
}
