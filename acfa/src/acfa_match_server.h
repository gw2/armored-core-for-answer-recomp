// Armored Core For Answer - the matchmaking and leaderboard server's client. See acfa_match_server.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "acfa_keyboard.h"
#include "acfa_match_watch.h"
#include "tunnel_core.h"

// All of these wait for the server: never call them on a game thread. `server` is as the player typed it (server_http.h).
// Each returns "" or what went wrong, in words for the player.

// The pilot's name in the game: what the server is told when acfa_online_name is empty.
void AcfaServerPilotName(const std::string& name);

// Goes on to the server at `typed`, after asking the player if it has a certificate of its own that is new to them. `stop` gets the reason
// when they say no, or when it is another certificate than the one they accepted. (Any other trouble is found by `go`.)
void AcfaWithServer(const std::string& typed, std::function<void()> go, std::function<void(const std::string&)> stop);

struct AcfaListedMatch {
  std::string id;
  tunnel::Endpoint at;  // what its host is known by in tunnel.h, which goes through the server until there is a direct way
  int ping = -1;        // its host's to the server, in milliseconds (-1: the host's game or the server is too old to say)
};
// The rooms on the server's list, and this copy's way to their hosts (the connection has to be open).
// `locked`: the PRIVATE rooms there, which this copy has no way to yet.
struct AcfaLockedMatch {
  std::string id, host;  // (host: the pilot's name)
  int players = 1, max_players = 2;
  bool partner = false;  // COOPERATION's
  int ping = -1;         // (as above)
};
std::string AcfaServerMatches(const std::string& server, std::vector<AcfaListedMatch>* out, std::vector<AcfaLockedMatch>* locked);
// The password of a PRIVATE room, as its host gave it to the player: the right one opens the way to the room.
std::string AcfaServerUnlock(const std::string& server, const std::string& id, const std::string& password, AcfaListedMatch* out);
// RANKED MATCH: waits until the server has put this player together with as many others as the match is for. Then this copy hosts the match
// (`host`: list it with the ticket) or joins it (`match`). `stop` is asked twice a second; true: the player waits no longer ("" and no match).
struct AcfaRankedMatch {
  bool host = false;
  std::string ticket;
  AcfaListedMatch match;
};
std::string AcfaServerRanked(const std::string& server, int pilots, std::function<bool()> stop, AcfaRankedMatch* out);
// This copy was to host the match and cannot: the server is told, and the other pilots go on looking for one.
void AcfaServerRankedLeave(const std::string& server, const std::string& ticket);
// The leaderboard of ranked matches of two, or (multi) the one of those with more pilots.
std::string AcfaServerBoard(const std::string& server, bool multi, std::vector<AcfaBoardRow>* out);
// The servers a player can choose, from the one that keeps the list (the setting acfa_online_directory), the nearest first.
struct AcfaServerEntry {
  std::string name, address;  // (address: as a player would type it, with the fingerprint where it takes one)
  int ping = -1;              // milliseconds; -1: it does not answer
};
std::string AcfaServerServers(std::vector<AcfaServerEntry>* out);
std::string AcfaServerPilot(const std::string& server, const std::string& name, AcfaPilotStats* out);

// A hosted room on the server's list, from Start to Stop. `look` says how the room is now; it is asked twice a second.
struct AcfaRoomState {
  int players = 1, max_players = 2;
  bool open = true;
  int battles = 0;             // how many matches this copy has played since the game was started
  int battle = 0, pilots = 0;  // a match is being played: its number, from 1 (0: none is), and how many are in it
};
struct AcfaListing {
  std::string server;
  int port = 0;
  std::string ranked;     // the ticket of the ranked match this copy hosts ("": another room). It is on no list, and over after one match.
  bool locked = false;    // a PRIVATE room: the server makes a password for it, which the player is told
  bool partner = false;   // COOPERATION's
  bool take_over = false;    // the host has left the room this copy is in, and the game has made this copy its host: the listing goes on as this copy's
  bool ranked_room = false;  // ... which is a ranked match's
};
void AcfaServerListRoom(const AcfaListing& listing, std::function<AcfaRoomState()> look);
std::string AcfaServerRoomPassword();  // the password of the PRIVATE room this copy hosts ("": none)
void AcfaServerUnlistRoom();

// This copy joins the room with this id (so that its results can be reported).
void AcfaServerJoinRoom(const std::string& server, const std::string& id);
// The room this copy hosts or joined is over: later results belong to none.
void AcfaServerLeaveRoom();

struct AcfaMatchResult {
  std::string outcome;  // "win", "loss", "draw"
  uint32_t kills = 0, deaths = 0, seconds = 0, ap = 0, players = 2;
  std::vector<std::pair<std::string, uint32_t>> others;  // the other pilots as this copy saw them: outcome, AP left
  uint32_t shots = 0;                // for the statistics: rounds fired, and what was flown
  std::vector<std::string> parts;
  std::string schematic;
  AcfaWatched watched;  // cheating this copy saw
};
// Sends this copy's result, if its room is one the server knows. The player is told if it does not count because cheating was seen.
void AcfaServerReport(const AcfaMatchResult& result);
