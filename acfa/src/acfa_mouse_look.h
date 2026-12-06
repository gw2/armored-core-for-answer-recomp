// Armored Core For Answer - mouse look. See acfa_mouse_look.cpp.

#pragma once

namespace rex::input {
class InputSystem;
}
namespace rex::ui {
class Window;
}

// Adds our own mouse device to the input system: the right stick comes from the mouse movement, worked out
// here (separate horizontal and vertical speed, the stick vector kept at its true angle when it reaches full,
// the game's dead zone added back so small movements count) instead of by the SDK's one-line formula. The
// SDK's keyboard emulation keeps the keys, the mouse capture and the cursor; its own mouse stick is switched
// off (mnk_sensitivity = 0). Call once at start-up, after the window exists.
void AcfaInstallMouseLook(rex::input::InputSystem* input, rex::ui::Window* window);
