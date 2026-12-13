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

// Opens the connection. port: the one to listen on (a host), or 0 for any free one (a player who joins). bind: the address to listen
// on (empty: all). While it is open the game's own sockets carry nothing. False, with the reason, if the port cannot be had.
bool Open(const Game& game, uint16_t port, const std::string& bind, std::string* error);
void Close();
bool IsOpen();

// The address the game is given for this copy while the connection is open (and that the others know it by).
uint32_t LocalAddress();
// Where the game's broadcasts (its search for rooms) go.
void SetHosts(std::vector<Endpoint> hosts);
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
// What the host known by `address` said of its room (0: nothing).
uint32_t PilotsOf(uint32_t address);

// The game's datagrams (addresses in host order). Receive returns the size, or -1 when nothing is waiting for that port.
void Send(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, uint32_t size);
int Receive(uint16_t port, uint8_t* data, uint32_t size, uint32_t* from, uint16_t* from_port);

}  // namespace tunnel
