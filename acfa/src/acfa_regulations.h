// Armored Core For Answer - regulation file bootstrap. See acfa_regulations.cpp.

#pragma once

#include <filesystem>
#include <string>

enum class AcfaRegulationStatus {
  kAlreadyInstalled,  // complete archive present; nothing done
  kInstalled,         // downloaded, verified and installed this launch
  kDisabled,          // auto-download turned off; left as found
  kFailed,            // tried and could not download / verify / install
  kSkipped,           // no game folder to work with
};

struct AcfaRegulationResult {
  AcfaRegulationStatus status = AcfaRegulationStatus::kSkipped;
  // One or two short lines suitable for showing to the player.
  std::string message;
};

// Downloads `url` to `dest`. Returns an empty string on success, otherwise a
// short reason ("timed out", "server answered 404", ...). Never takes longer
// than about `timeout_seconds` and refuses bodies larger than `max_bytes`.
// Blocks; call it off the UI thread.
std::string AcfaDownload(const std::string& url, const std::filesystem::path& dest,
                        int timeout_seconds, uintmax_t max_bytes);

// Quick local check, no network: true if <regulation_dir>/regulation.bin is
// already the complete archive.
bool AcfaRegulationsInstalled(const std::filesystem::path& regulation_dir);

// May block for up to acfa_regulations_timeout seconds on the network, so call
// it off the UI thread.
//
// Makes sure <regulation_dir>/regulation.bin is the complete 1.00 - 1.60
// archive, downloading and verifying it if it is not. <game_root> is only read,
// to report which version the disc provides as a fallback. Must run before the
// game starts. Never throws; on failure the game keeps using what it has.
AcfaRegulationResult AcfaEnsureRegulations(const std::filesystem::path& game_root,
                                         const std::filesystem::path& regulation_dir);
