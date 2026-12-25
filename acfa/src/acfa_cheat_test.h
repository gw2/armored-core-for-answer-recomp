// Testing only, see acfa_cheat_test.cpp.
#pragma once

#include <cstdint>

// This copy's own AC takes no damage.
bool AcfaCheatNoDamage();
// What the lobby is about to send of this copy: may be falsified (sub_82694868, acfa_net_checks.cpp).
void AcfaCheatItem(uint8_t* item, uint32_t which, uint32_t size);
