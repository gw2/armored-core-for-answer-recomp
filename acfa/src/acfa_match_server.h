// Armored Core For Answer - the matchmaking and leaderboard server's client. See acfa_match_server.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "acfa_keyboard.h"

// All of these wait for the server: never call them on a game thread. `server` is "http://host:port" or just "host:port".
// Each returns "" or what went wrong, in words for the player.

// The pilot's name in the game: what the server is told when acfa_online_name is empty.
void AcfaServerPilotName(const std::string& name);

struct AcfaListedMatch {
  std::string id, host;  // host: its address as the server saw it
  int port = 0;
};
std::string AcfaServerMatches(const std::string& server, std::vector<AcfaListedMatch>* out);
std::string AcfaServerBoard(const std::string& server, std::vector<AcfaBoardRow>* out);
std::string AcfaServerPilot(const std::string& server, const std::string& name, AcfaPilotStats* out);

// A hosted room on the server's list, from Start to Stop. `look` says how the room is now; it is asked twice a second.
struct AcfaRoomState {
  int players = 1, max_players = 2;
  bool open = true;
};
void AcfaServerListRoom(const std::string& server, int port, std::function<AcfaRoomState()> look);
void AcfaServerUnlistRoom();

// This copy joins the room with this id (so that its results can be reported).
void AcfaServerJoinRoom(const std::string& server, const std::string& id);
// The room this copy hosts or joined is over: later results belong to none.
void AcfaServerLeaveRoom();

struct AcfaMatchResult {
  std::string outcome;  // "win", "loss", "draw"
  uint32_t kills = 0, deaths = 0, seconds = 0, ap = 0, players = 2;
};
// Sends this copy's result, if its room is one the server knows.
void AcfaServerReport(const AcfaMatchResult& result);
