// Armored Core For Answer - mouse control of the menus. See acfa_mouse_menu.cpp.

#pragma once

#include <cstdint>
#include <functional>
#include <utility>

#include <rex/ppc.h>

namespace rex::ui {
class WindowInputListener;
}

struct AcfaMouseMenuHost {
  // The window's size in pixels (the menus are drawn 16:9 in the middle of it).
  std::function<std::pair<uint32_t, uint32_t>()> window_size;
  // Locks the pointer to the window and lets it move without end, or gives it back (APPLY DECAL, where the mouse turns the part).
  std::function<void(bool)> free_mouse;
};
void AcfaMouseMenuSetHost(AcfaMouseMenuHost host);

// The window listener that sees the mouse (register it with a high priority so it can keep the clicks from
// reaching the keyboard emulation while a menu is open).
rex::ui::WindowInputListener* AcfaMouseMenuListener();

// Called very often on a game thread (from the command router hook): hover focuses the control under the
// mouse, a left click presses it (or steps a selector), the wheel moves up and down, a right click goes back.
void AcfaMouseMenuTick(PPCContext& ctx, uint8_t* base);

// Called after the game has turned the frame's pad presses into messages: gives it the mouse's queued keys the same way.
void AcfaMouseMenuFrameKeys(PPCContext& ctx, uint8_t* base, uint32_t app);

// ASSEMBLE / SHOP: their script's question about what the pointer picked (kAcfaScriptAsm... in acfa_scripts.h).
bool AcfaMouseMenuScriptRequest(uint32_t request);

// DECAL's APPLY DECAL screen is up: there the mouse turns the part by itself, with every input device.
bool AcfaMouseMenuApplyDecal();
