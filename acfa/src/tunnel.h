// ONLINE's connection: all of the game's network traffic through one UDP port. What goes over the wire, and why, is in
// tunnel_core.h; this is the socket, the thread and the lock around it. The same file serves the Armored Core 4 port and the
// For Answer port.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "tunnel_core.h"

namespace tunnel {

// Opens the connection. port: the one to listen on, or 0 for any free one. host: this copy hosts (it answers those who come), or it joins
// a host. bind: the address to listen on (empty: all). While it is open the game's own sockets carry nothing. False, with the reason, if the port cannot be had.
bool Open(const Game& game, uint16_t port, bool host, const std::string& bind, std::string* error);
// The same for a host on the player's own port. With a matchmaking server everybody comes through it, so any port does: if the player's is taken,
// a free one is opened, and *port is that one. Without a server the others need the port they were told: then it is the reason that is given.
bool OpenHost(const Game& game, int* port, bool server, const std::string& bind, std::string* error);
void Close();
bool IsOpen();

// The address the game is given for this copy while the connection is open (and that the others know it by).
uint32_t LocalAddress();
// Where the game's broadcasts (its search for rooms) go.
void SetHosts(std::vector<Endpoint> hosts);
// Through the matchmaking server (relay_core.h): nobody has to forward a port. The connection has to be open. host: the server's name or
// address, with the port the player typed (or 443); token: what it gave for this; room_key: a host's, the key of its room that came with
// it (64 hex digits). False if it cannot be found or used.
bool UseServer(const std::string& base, const std::string& token, const std::string& room_key = "");
// Testing: what goes through the server never takes a direct way (set before Open).
void NeverDirect(bool never);
// The server has answered over UDP.
bool ServerAnswers();
// The rooms with these ids (from the server's list, with the key it gave for each) are the hosts now. Waits up to `wait_ms` for the server
// to bring them and this copy together: not on a game thread. Their addresses, in the same order, as Where gives them (ip 0: not an id,
// or no key).
std::vector<Endpoint> SetRooms(const std::vector<std::string>& ids, const std::vector<std::string>& keys, uint32_t wait_ms);

// The other players of the room this copy has joined, as the server named them (Game::meets): this copy and they stay connected when the
// host leaves. own_room and own_key: by which those who join later reach this copy. (Nothing waits here.)
struct Member {
  std::string room, key, player;
};
void Meet(const std::string& own_room, const std::string& own_key, const std::vector<Member>& members);
// The host has left, and the game has made this copy the host: the others hear it, and this copy answers those who come.
void HostNow();
// The room is this copy's on the server too: by this key newcomers reach it.
bool TakeRoom(const std::string& id, const std::string& room_key);
// This copy's game has left the room it hosted.
void HostOver();
// Which place the copy known by `address` has among those who host next, by their pings, from 1 (0: it is the host already; kNoRank: not known).
uint32_t RankOf(uint32_t address);
// This copy's ping to the matchmaking server, in milliseconds: the others' host is told it, and who has the best one hosts next.
void SetServerPing(uint32_t ms);

// The game is about to connect to the copy with this address: what cannot be sent to a player directly goes through it from now on.
void Join(uint32_t address);
// Where a copy known by `address` is (ip 0: there is no connection to it, or only through the host).
Endpoint Where(uint32_t address);

// What this copy looks for or hosts: a match, or a partner for a mission. SYSTEM LINK knows matches only, so the game's search does not
// tell the two apart (and joins a room of the wrong kind, and crashes): a host is not given a search for the other kind.
void SetPartner(bool partner);
// The pilot's name of this copy, which the others are told, and of the copy known by `address` (empty: not heard).
void SetName(const std::u16string& name);
std::u16string NameOf(uint32_t address);

// A host's: how many pilots are in its room, asked whenever somebody searches (on the connection's own thread).
void SetRoom(std::function<uint32_t()> pilots);
// A host's: the ids (the server's, relay_core.h) of the pilots its game is playing a match with at this moment. What the others' copies
// send does not come into it: only whom this copy's own game takes for a pilot of the match.
std::vector<std::string> PlayersInBattle();
// What the host known by `address` said of its room (0: nothing).
uint32_t PilotsOf(uint32_t address);

// The game's datagrams (addresses in host order). Receive returns the size, or -1 when nothing is waiting for that port.
void Send(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, uint32_t size);
int Receive(uint16_t port, uint8_t* data, uint32_t size, uint32_t* from, uint16_t* from_port);

}  // namespace tunnel
