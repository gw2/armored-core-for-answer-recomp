// Testing only, see acfa_net_fuzz.cpp.
#pragma once

#include <cstdint>

#include <rex/ppc.h>

// A message another player sent, unpacked, on its way to its reader: damages some of them, and remembers it.
void AcfaFuzzReceived(uint8_t* message, uint32_t size, uint32_t type, uint32_t port, uint32_t reader);
// Puts a message nobody sent into a stream (bytes: the std::string of what was received), made of one that was.
void AcfaFuzzForge(PPCContext& ctx, uint8_t* base, uint32_t bytes, uint32_t port);
