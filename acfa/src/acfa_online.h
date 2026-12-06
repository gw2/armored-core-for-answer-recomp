// Armored Core For Answer - ONLINE: connect to a match by IP address. See acfa_online.cpp.
//
// The MULTIPLAYER menu's "Xbox Live" button is ONLINE: it asks for the host's address with the on-screen keyboard and goes on to the
// SYSTEM LINK screen, whose session search then goes to that address instead of a LAN broadcast.

#pragma once

#include <cstdint>

#include <rex/ppc.h>

// True from pressing ONLINE until the player presses SYSTEM LINK itself.
bool AcfaOnlineActive();
// The address typed for ONLINE (host order, a.b.c.d = 0xAABBCCDD), or 0 when hosting or not in ONLINE.
uint32_t AcfaOnlineHostIp();
// Called from the pad read on a game thread (presses SYSTEM LINK once the keyboard is closed).
void AcfaOnlineTick(PPCContext& ctx, uint8_t* base);
// A button press on a dialog (dialog, id), from the mouse code: true when ONLINE took it (the game must not press it).
bool AcfaOnlineButton(uint8_t* base, uint32_t dialog, uint32_t id);
// ONLINE's port: how far the game's ports are moved from their usual numbers (the discovery port is 5003); 0 outside ONLINE.
int AcfaOnlinePortOffset();
