// Armored Core For Answer - ONLINE's connection: all of the game's network traffic through one UDP port. See acfa_tunnel.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// An address on the real network (host order, a.b.c.d = 0xAABBCCDD).
struct AcfaEndpoint {
  uint32_t ip = 0;
  uint16_t port = 0;
  bool operator==(const AcfaEndpoint&) const = default;
};

// Opens the connection. port: the one to listen on (a host), or 0 for any free one (a player who joins).
// While it is open the game's own sockets carry nothing. False, with the reason, if the port cannot be had.
bool AcfaTunnelOpen(uint16_t port, std::string* error);
void AcfaTunnelClose();
bool AcfaTunnelIsOpen();

// The address the game is given for this copy while the connection is open (and that the others know it by).
uint32_t AcfaTunnelLocalAddress();
// Where the game's broadcasts (its search for rooms) go.
void AcfaTunnelSetHosts(std::vector<AcfaEndpoint> hosts);
// The game is about to connect to the copy with this address: what cannot be sent to a player directly goes through it from now on.
void AcfaTunnelJoin(uint32_t address);
// Where a copy known by `address` is (ip 0: not heard from).
AcfaEndpoint AcfaTunnelWhere(uint32_t address);

// What this copy looks for or hosts: a match, or a partner for a mission. SYSTEM LINK knows matches only, so the game's search does not
// tell the two apart (and joins a room of the wrong kind, and crashes): a host is not given a search for the other kind.
void AcfaTunnelSetPartner(bool partner);
// The pilot's name of this copy, which the others are told, and of the copy known by `address` (empty: not heard).
void AcfaTunnelSetName(const std::u16string& name);
std::u16string AcfaTunnelNameOf(uint32_t address);

// A host's: how many pilots are in its room, asked whenever somebody searches (on the connection's own thread).
void AcfaTunnelSetRoom(std::function<uint32_t()> pilots);
// What the copy known by `address` said of its room (0: nothing).
uint32_t AcfaTunnelPilotsOf(uint32_t address);

// The game's datagrams (addresses in host order). Receive returns the size, or -1 when nothing is waiting for that port.
void AcfaTunnelSend(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, uint32_t size);
int AcfaTunnelReceive(uint16_t port, uint8_t* data, uint32_t size, uint32_t* from, uint16_t* from_port);
