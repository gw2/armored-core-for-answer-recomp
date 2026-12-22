// Armored Core For Answer - LEADERBOARDS: the game's own ranking screens, with the matchmaking server's ranking. See acfa_ranking.cpp.

#pragma once

#include <string>

// From now on the game's ranking is this server's (multi: that of matches with more than two pilots); until Close, its own (Xbox Live's, which there is none of).
void AcfaRankingOpen(const std::string& server, bool multi);
void AcfaRankingClose();
