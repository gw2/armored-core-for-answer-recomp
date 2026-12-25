#pragma once
// Armored Core For Answer - what happens in a mission, in the log, for the co-op tests (acfa_log_state). Only read, and only with the setting.
#include <cstdint>

#include <rex/ppc.h>

// From the read of player 1's controller, every frame.
void AcfaMissionLogTick(PPCContext& ctx, uint8_t* base);
