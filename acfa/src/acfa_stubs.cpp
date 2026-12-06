// Armored Core: For Answer - stand-ins for the parts of the port that are not
// carried over from Armored Core 4 yet. Each one goes away when its real
// source file is added to CMakeLists.txt.

#include <functional>
#include <utility>

#include <rex/cvar.h>

#include <rex/ui/window_listener.h>

#include <rex/ppc.h>

#include "acfa_control_menu.h"
#include "acfa_hooks.h"
#include "acfa_online.h"
#include "acfa_keyboard.h"
#include "acfa_keys_menu.h"
#include "acfa_menu_patch.h"
#include "acfa_mouse_menu.h"
#include "acfa_perf_overlay.h"
#include "acfa_video_menu.h"


#ifndef ACFA_HAVE_KEYS_MENU
REXCVAR_DEFINE_BOOL(acfa_mouse_look, false, "ACFA", "Mouse look: the mouse acts as the right stick");
void AcfaKeysApplyDefaultBindings() {}
void AcfaKeysMenuSetAvailable(bool) {}
void AcfaKeysMenuSetHost(AcfaKeysHost) {}
void AcfaKeysTitlePassed() {}
void AcfaKeysMenuTick(PPCContext&, uint8_t*) {}
bool AcfaKeysMenuOnCommand(PPCContext&, uint8_t*, uint32_t, uint32_t) { return false; }
#endif

#ifndef ACFA_HAVE_MOUSE_MENU
rex::ui::WindowInputListener* AcfaMouseMenuListener() {
  static rex::ui::WindowInputListener listener;
  return &listener;
}
void AcfaMouseMenuSetHost(AcfaMouseMenuHost) {}
void AcfaMouseMenuTick(PPCContext&, uint8_t*) {}
void AcfaMouseMenuFrameKeys(PPCContext&, uint8_t*, uint32_t) {}
#endif

#ifndef ACFA_HAVE_MENU_PATCH
bool AcfaInstallSystemMenuPatch(const std::filesystem::path&, const std::filesystem::path&) {
  return false;
}
void AcfaSetGameRoot(const std::filesystem::path&) {}
#endif

#ifndef ACFA_HAVE_KEYBOARD
void AcfaCreateKeyboardOverlay(rex::ui::ImGuiDrawer*, rex::ui::ImmediateDrawer*) {}
bool AcfaKeyboardActive() { return false; }
void AcfaKeyboardFilterPad(uint8_t*, uint32_t, uint32_t) {}
#endif


#ifndef ACFA_HAVE_VIDEO_MENU
void AcfaVideoMenuSetHost(AcfaVideoHost) {}
void AcfaVideoMenuSetAvailable(bool) {}
bool AcfaVideoMenuOnCommand(PPCContext&, uint8_t*, uint32_t, uint32_t) { return false; }
void AcfaVideoMenuLeaveConfirmed(PPCContext&, uint8_t*) {}
#endif

#ifndef ACFA_HAVE_CONTROL_MENU
void AcfaControlMenuOnDialogOpen(PPCContext&, uint8_t*, uint32_t) {}
void AcfaControlMenuReset() {}
bool AcfaControlMenuOnCommand(PPCContext&, uint8_t*, uint32_t, uint32_t) { return false; }
#endif

#ifndef ACFA_HAVE_PROFILES
void AcfaLogUser(const char*, uint32_t, uint64_t) {}
void AcfaSplitProgress(PPCContext&, uint8_t*) {}
#endif

#ifndef ACFA_HAVE_ONLINE
REXCVAR_DEFINE_BOOL(acfa_online, false, "ACFA", "ONLINE: play over the internet by address (not carried over yet)");
void AcfaOnlineTick(PPCContext&, uint8_t*) {}
#endif
