// Armored Core For Answer - voice chat over ONLINE. See acfa_voice.cpp.
#pragma once

#include <cstdint>
#include <string>

// The settings changed (acfa_voice_mic, acfa_voice_button): the NETWORK page, once they are kept.
void AcfaVoiceApplySettings();
// What player 1's controller gives the game (the keyboard as a controller included), at every read: PUSH TO TALK's button. buttons: as XINPUT_STATE's.
// Returns what the game is to get.
uint16_t AcfaVoicePad(uint16_t buttons);
// The pilots this player has muted, by name: neither hears the other. Kept in a file from one start of the game to the next.
bool AcfaVoiceMuted(const std::string& pilot);
void AcfaVoiceMute(const std::string& pilot, bool muted);
