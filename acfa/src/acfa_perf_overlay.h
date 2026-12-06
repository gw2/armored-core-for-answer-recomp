// Armored Core For Answer - on-screen performance readout.
//
// A small ImGui panel in the top-left corner, chosen with PERFORMANCE
// OVERLAY in VIDEO OPTIONS (setting `acfa_perf_overlay`): 0 = off, 1 = frame
// rate only, 2 = detailed. It is separate from the SDK's F3 overlay.
#pragma once

#include <rex/ui/imgui_drawer.h>

// Creates the overlay; call once from OnCreateDialogs. The panel is drawn
// by the ImGui drawer every frame for as long as the game runs.
void AcfaCreatePerfOverlay(rex::ui::ImGuiDrawer* drawer);
