// Armored Core: For Answer - the regulations the disc does not have. See acfa_regulations.cpp.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

enum class AcfaRegulationStatus {
  kAlreadyInstalled,  // all regulations present; nothing done
  kInstalled,         // downloaded, verified and installed this launch
  kDisabled,          // auto-download turned off; left as found
  kFailed,            // tried and could not download / verify / install
  kSkipped,           // no player data folder to work with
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

// Local check, no network: true if <regulation_dir>/REGU.DAT is there, whole. If only a player's saves have it (a console's
// copy put there with tools/fa_regulation.py), it is copied from them.
bool AcfaRegulationsInstalled(const std::filesystem::path& regulation_dir);

// May block for up to acfa_regulations_timeout seconds on the network, so call
// it off the UI thread.
//
// Makes sure <regulation_dir>/REGU.DAT, regulations 1.00 - 1.40, is there,
// downloading and verifying it if it is not. Never throws; on failure the game
// keeps using what it has.
AcfaRegulationResult AcfaEnsureRegulations(const std::filesystem::path& regulation_dir);

// Called before the game opens the regulations' save or lists a player's saves:
// puts REGU.DAT into that player's saves if it is not there, or is an older one.
void AcfaPublishRegulations(uint64_t xuid);

// The download ended while the game runs (acfa_hooks.cpp): the game uses it from the next time it loads the regulations.
void AcfaRegulationsLanded();
