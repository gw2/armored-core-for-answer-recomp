// Armored Core For Answer - ONLINE: the game's Xbox Live menus over the internet, without Xbox Live. See acfa_online.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <rex/ppc.h>

// Called from the pad read, on the game's main thread: goes on with what the player chose once the connect form is closed.
void AcfaOnlineTick(PPCContext& ctx, uint8_t* base);
// The game is about to connect to the copy with this address (from acfa_netlog.cpp, on a network thread).
void AcfaOnlineJoining(uint32_t address);

// The address in the match's connection of the player whose record of the matching library `player` refers to (0: this copy's own, or none).
uint32_t AcfaOnlineAddressOf(const uint8_t* base, uint32_t player);
// The pilot's name of the player whose record of the matching library `player` refers to (empty: this copy's own, or not heard).
std::string AcfaOnlinePilotOf(const uint8_t* base, uint32_t player);

// A word to the player in the corner of the screen (from any thread). The app sets how it is shown, before the game starts.
void AcfaOnlineSetNotice(std::function<void(const std::string&)> show);
void AcfaOnlineNotice(const std::string& news);
// The results after the fight, about to be sent to all: by the pilots' places, when the host is not the one the match began with.
void AcfaResultsByPlaces(PPCContext& ctx, uint8_t* base);
