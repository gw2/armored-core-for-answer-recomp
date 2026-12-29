// Cheat detection in the match. See match_watch.h (what is looked for) and acfa_match_watch.cpp (where the match has it).

#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <rex/ppc.h>

// Every frame of a versus match, from its judge.
void AcfaWatchMatch(PPCContext& ctx, uint8_t* base, uint32_t judge);

// The slot this copy has each place of the match in, by place, and this copy's own place (acfa_log_state's lines, for the tests): empty while it is not known.
std::vector<uint32_t> AcfaWatchSlots(const uint8_t* base, uint32_t pilots, uint32_t* own_place);

struct AcfaWatched {
  int place = -1;                                   // this copy's pilot's place in the match: the same number on every copy (-1: not known)
  std::vector<std::pair<int, std::string>> caught;  // the places of the pilots whose games did what no game can do, and what
};
// How the match ended for one pilot, by slot (every copy has its own pilot first).
struct AcfaWatchedResult {
  uint32_t outcome = 0;  // 0 win, 2 draw, else a loss
  int ap = 0;
};
AcfaWatched AcfaWatchOver(uint8_t* base, const std::vector<AcfaWatchedResult>& results, uint32_t seconds, uint32_t match, uint32_t own_slot);
