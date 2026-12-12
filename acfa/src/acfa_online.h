// Armored Core For Answer - ONLINE: the game's Xbox Live menus over the internet, without Xbox Live. See acfa_online.cpp.

#pragma once

#include <cstdint>

#include <rex/ppc.h>

// Called from the pad read, on the game's main thread: goes on with what the player chose once the connect form is closed.
void AcfaOnlineTick(PPCContext& ctx, uint8_t* base);
// The game is about to connect to the copy with this address (from acfa_netlog.cpp, on a network thread).
void AcfaOnlineJoining(uint32_t address);
