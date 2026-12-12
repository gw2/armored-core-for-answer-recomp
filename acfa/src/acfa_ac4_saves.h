// Armored Core: For Answer - Armored Core 4's schematics and paint data.

#pragma once

#include <cstdint>

// Called before the game opens or lists "publisher" content (the kind titles of
// one publisher share). Writes the conversion data that
// SYSTEM > IMPORT DATA reads from the Armored Core 4 port's saves of the same
// profile, if there are any and they changed since the last time.
void AcfaPublishAc4Saves(uint64_t xuid);
