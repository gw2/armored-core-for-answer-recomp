// Armored Core For Answer - mouse control of the menus.
//
// The menus are made of dialogs; each dialog keeps its controls (buttons and the selector and slider rows, which
// are buttons too) in an array, and each control has its rectangle, in the menu's own 1280 x 720 space, as four
// floats. The menus are drawn 16:9 in the middle of the window, so a mouse position converts to that space with
// one scale and an offset. Hovering sets the focus (the game's own call, as the pad's directions do), and clicks
// and the wheel call the game's functions or give it the key messages a pad button would produce, so every dialog
// (the game's own, and the ones added in this port) reacts as it does to a pad. No pad state is ever written.

#include "acfa_mouse_menu.h"
#include "acfa_online.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <format>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ppc/func.h>
#include <rex/ui/window_listener.h>
#include "acfa_keep_registers.h"

#include "acfa_control_menu.h"
#include "acfa_hooks.h"

REXCVAR_DEFINE_BOOL(acfa_mouse_menus, true, "ACFA",
                    "The mouse controls the menus: hover to select, left click to press (or step a selector), "
                    "wheel to move up and down, right click to go back");
REXCVAR_DEFINE_BOOL(acfa_skip_logos, true, "ACFA",
                    "A click during the logos before the intro movie skips them (settings file only, not in the game's menus)");
REXCVAR_DEFINE_BOOL(acfa_log_mouse_menu, false, "ACFA", "Log what the mouse does in the menus (testing)");
REXCVAR_DEFINE_BOOL(acfa_log_state, false, "ACFA", "Log the menu state (top dialog, garage page and focus) whenever it changes (menu test suite)");

REX_EXTERN(sub_824A6C08);  // dialog: focus control(dialog, id)
REX_EXTERN(sub_824A6C78);  // dialog: set focus to a control(dialog, control)
REX_EXTERN(sub_824A81C0);  // control: get its rectangle(out, control)
REX_EXTERN(__imp__sub_824A6C08);
REX_EXTERN(sub_823B0CA0);  // CONTROL OPTIONS: add to VIBRATION (dialog, delta); kept to 0..100 at dialog + 0x139, bar redrawn
// GAME OPTIONS: the same for BRIGHTNESS (0..100 at dialog + 0x138), MUSIC, SOUND EFFECTS and VOICE (0..80 at + 0x13A, B, C); each also
// applies its value (the screen's brightness, the volume).
REX_EXTERN(sub_823B1028);
REX_EXTERN(sub_823B10F8);
REX_EXTERN(sub_823B11B0);
REX_EXTERN(sub_823B1268);
REX_EXTERN(__imp__sub_823AFC68);  // slider: fill a bar to a fraction of its frame(dialog, bar, frame, f1)
REX_EXTERN(sub_821F6198);  // operator new(size, file, line)

bool AcfaSplitScreenActive(const uint8_t* base);  // acfa_profiles.cpp: the split-screen session is up
namespace {

constexpr float kMenuWidth = 1280.0f, kMenuHeight = 720.0f;
constexpr uint32_t kSourceFile = 0x82030BF0;  // a file name string in the game, for the allocation

// The game's key messages (type 0x180, then this code). Direct calls to a dialog's handler pass these as they are; for a queued
// key kKeyConfirm / kKeyBack mean the pad's A / B, whose codes are the other way round (see AcfaMouseMenuFrameKeys).
constexpr uint32_t kMessageKey = 0x180;
constexpr uint32_t kKeyConfirm = 0x5800, kKeyBack = 0x5801, kKeyUp = 0x5810, kKeyDown = 0x5811, kKeyLeft = 0x5812,
                   kKeyRight = 0x5813, kKeyY = 0x5803, kKeyX = 0x5802, kKeyStart = 0x5814, kKeyLB = 0x5805, kKeyRB = 0x5804;

std::function<std::pair<uint32_t, uint32_t>()> g_window_size;
std::atomic<int> g_x{-1}, g_y{-1};
std::atomic<bool> g_moved{false};
std::atomic<int> g_left_clicks{0}, g_right_clicks{0};
std::atomic<int> g_wheel{0};
std::atomic<int64_t> g_wheel_ms{0};  // when the wheel last turned (steady clock, ms)
std::atomic<bool> g_menu_open{false};
std::atomic<bool> g_skip_logos{false};  // a click during the logos: skip every logo that follows too (see sub_8234A4E0)
constexpr uint32_t kNoTitleYet = 0xFFFF;
std::atomic<uint32_t> g_title_state{kNoTitleYet};  // the title scene's state: 0 is PRESS START, 8 the menu (0xFFFF: no scene yet)
std::atomic<bool> g_press_start{false};  // a click on PRESS START, for the title scene to take (see sub_8235D650)
std::atomic<bool> g_left_down{false};
std::atomic<int> g_slider_updates{0};     // how many times the game has drawn a slider's fill
std::atomic<double> g_slider_value{-1};   // ... and the fraction it drew last
std::atomic<bool> g_fast_keys{false};  // dragging a slider: presses as fast as the game's frames can see them

// Clicks become the pad's own keystrokes (virtual keys 0x58xx), handed to the game the next time it asks for one,
// so the game builds its messages itself.
std::mutex g_queue_mutex;
std::deque<uint32_t> g_queue;
uint32_t g_up_pending = 0;

bool g_key_held = false;
size_t PendingKeys() {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  return g_queue.size();
}
void ClearPendingKeys() {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  g_queue.clear();
}
bool KeysBusy() {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  return g_key_held || !g_queue.empty();
}

void QueueKey(uint32_t key);

bool ImGuiWantsMouse() { return ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantCaptureMouse; }

class Listener final : public rex::ui::WindowInputListener {
 public:
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    g_x = e.x();
    g_y = e.y();
    g_moved = true;
    // (diagnostic: whether the window gets the pointer's moves at all; at most four lines a second)
    if (REXCVAR_GET(acfa_log_mouse_menu)) {
      static std::chrono::steady_clock::time_point said{};
      const auto now = std::chrono::steady_clock::now();
      if (now - said >= std::chrono::milliseconds(250)) {
        said = now;
        REXLOG_INFO("[acfa] mouse menu: window move {},{}", e.x(), e.y());
      }
    }
  }
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    // A click (any button) skips a full-screen movie or a logo, and presses START on the PRESS START screen. Until the title
    // scene has first been created only the logos (SEGA, ...) and the intro movie run, and START skips each of them.
    // (Not conditioned on g_menu_open: a leftover dialog from the boot can count as open during the logos, and then the click
    // went to the menu code, which has nothing to click there.)
    if (REXCVAR_GET(acfa_skip_logos) && !AcfaMovieActive() && g_title_state.load() == kNoTitleYet) {
      g_skip_logos = true;  // the logos: see sub_8234A4E0
      e.set_handled(true);
      return;
    }
    if (!AcfaMovieActive() && !g_menu_open && g_title_state.load() == 0) {
      g_press_start = true;
    } else if (AcfaMovieActive()) {
      QueueKey(kKeyStart);
      e.set_handled(true);
      return;
    }
    if (!g_menu_open) return;
    if (ImGuiWantsMouse()) return;  // the host's own windows (the keyboard input for AC NAME) take their clicks
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) {
      ++g_left_clicks;
      g_left_down = true;
    }
    else if (e.button() == rex::ui::MouseEvent::Button::kRight) ++g_right_clicks;
    else if (e.button() == rex::ui::MouseEvent::Button::kMiddle) {
      QueueKey(kKeyY);  // the Y button (GARAGE, FULL, ...)
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: middle button -> Y");
    } else if (e.button() == rex::ui::MouseEvent::Button::kX1) {
      QueueKey(kKeyX);  // X (SORT, ...)
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: side button 1 -> X");
    } else if (e.button() == rex::ui::MouseEvent::Button::kX2) {
      QueueKey(kKeyStart);  // START (KEY GUIDE)
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: side button 2 -> START");
    }
    else return;
    e.set_handled(true);  // not for the keyboard emulation's mouse-button keys
  }
  void OnMouseUp(rex::ui::MouseEvent& e) override {
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_left_down = false;
    if (!g_menu_open || ImGuiWantsMouse()) return;
    if (e.button() == rex::ui::MouseEvent::Button::kLeft || e.button() == rex::ui::MouseEvent::Button::kRight)
      e.set_handled(true);
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override {
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse wheel event {} (menu open {}, imgui wants {})", e.scroll_y(), bool(g_menu_open), ImGuiWantsMouse());
    if (!g_menu_open) return;
    if (ImGuiWantsMouse()) return;  // (the match list / leaderboard screen scrolls with it)
    g_wheel += e.scroll_y();
    g_wheel_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    e.set_handled(true);
  }
};
Listener g_listener;

// (A stale dialog's pointers may lead to memory the game has since released, when a scene changes, e.g. START in a lobby: reading
// it ended the game. The page's state is asked first, remembering the last committed region found.)
uintptr_t g_ok_lo = 0, g_ok_hi = 0;  // (reset at each tick: a region may be released between ticks)
bool Readable(const uint8_t* p, size_t n) {
  uintptr_t& lo = g_ok_lo;
  uintptr_t& hi = g_ok_hi;
  const uintptr_t a = reinterpret_cast<uintptr_t>(p);
  if (a >= lo && a + n <= hi) return true;
  MEMORY_BASIC_INFORMATION mbi;
  if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
  lo = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
  hi = lo + mbi.RegionSize;
  return a + n <= hi;
}
uint32_t Load32(const uint8_t* base, uint32_t addr) {
  if (!Readable(base + addr, 4)) return 0;
  return (uint32_t(base[addr]) << 24) | (uint32_t(base[addr + 1]) << 16) | (uint32_t(base[addr + 2]) << 8) | base[addr + 3];
}
void Store32(uint8_t* base, uint32_t addr, uint32_t v) {
  base[addr] = uint8_t(v >> 24);
  base[addr + 1] = uint8_t(v >> 16);
  base[addr + 2] = uint8_t(v >> 8);
  base[addr + 3] = uint8_t(v);
}
float LoadFloat(const uint8_t* base, uint32_t addr) {
  const uint32_t w = Load32(base, addr);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}

bool PlausibleGuestPointer(uint32_t p) { return p >= 0x82000000u && p < 0xA0000000u; }

struct Hit {
  uint32_t control = 0, id = 0;
  float left = 0, top = 0, right = 0, bottom = 0;
  bool list = false;  // a row of a scrolling list (the save slots)
  int row = 0;        // which of the visible rows
};

// The scrolling lists (the save slots, the schematics) are one control that keeps its own rows: +0x34 is the selected
// row, +0x40 the first visible row, +0x38 how many rows show, and the first row's cell is a rectangle at +0xE0 or
// +0xE8 (the rows follow, one cell height apart).
constexpr uint32_t kTabId = 0xFFFFFFF0u;  // what a hit on that selector reports
constexpr uint32_t kButtonVtable = 0x820438B8, kPlainVtable = 0x82041160;
struct ListGeometry {
  float left, top, right, pitch;
  uint32_t rows;
};
bool ListOf(const uint8_t* base, uint32_t c, ListGeometry& g) {
  const uint32_t vt = Load32(base, c);
  if (vt == kButtonVtable || vt == kPlainVtable) return false;
  const uint32_t rows = Load32(base, c + 0x38), selected = Load32(base, c + 0x34), first = Load32(base, c + 0x40);
  if (rows < 1 || rows > 12 || selected > 5000 || first > 5000) return false;
  // The SIMULATOR's lists (data packs, opponents, maps) are columns of cells that keep no rectangle the code above could read (a cell is 226,
  // 204 or 250 wide): their places are fixed by the screen's layout. Found by the menu test suite: hover and click did nothing there.
  if (vt == 0x820225F8) { g = {127.0f, 195.0f, 353.0f, 110.0f, rows}; return true; }  // DATA PACK
  if (vt == 0x82044670) { g = {118.0f, 230.0f, 322.0f, 105.0f, rows}; return true; }  // the opponents of a pack
  if (vt == 0x820446C0) { g = {116.0f, 195.0f, 366.0f, 105.0f, rows}; return true; }  // MAP LIST
  // (row 0 of the whole list sits a row higher for every row scrolled, so the top can be far above the screen)
  for (uint32_t off : {0xE0u, 0xE8u}) {
    const float l = LoadFloat(base, c + off), t = LoadFloat(base, c + off + 4), r = LoadFloat(base, c + off + 8),
                b = LoadFloat(base, c + off + 12);
    if (r - l > 500.0f && r - l <= kMenuWidth && b - t >= 20.0f && b - t <= 250.0f && t > -200000.0f && t < kMenuHeight) {
      g = {l, t, r, b - t, rows};
      return true;
    }
  }
  return false;
}

// The yes/no prompts keep their buttons' rectangles (at +0xC0) relative to the prompt box, which is
// centred in the menu: the buttons are centred horizontally too, so the shift follows from their own extent.
constexpr uint32_t kPromptVtable = 0x82047908;
bool HitTestPrompt(const uint8_t* base, uint32_t dialog, float x, float y, Hit& out) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!PlausibleGuestPointer(array) || count == 0 || count > 400) return false;
  float min_l = 1e9f, max_r = -1e9f;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!PlausibleGuestPointer(c)) continue;
    const uint32_t id = Load32(base, c + 4);
    if (Load32(base, c) != kButtonVtable || id == 0xFFFFFFFFu || !(base[c + 0x14] & 0x40)) continue;
    min_l = std::min(min_l, LoadFloat(base, c + 0xC0));
    max_r = std::max(max_r, LoadFloat(base, c + 0xC8));
  }
  if (!(max_r > min_l)) return false;
  const float shift = kMenuWidth * 0.5f - (min_l + max_r) * 0.5f;
  bool found = false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!PlausibleGuestPointer(c)) continue;
    const uint32_t id = Load32(base, c + 4);
    if (Load32(base, c) != kButtonVtable || id == 0xFFFFFFFFu || !(base[c + 0x14] & 0x40)) continue;
    const float l = LoadFloat(base, c + 0xC0) + shift, r = LoadFloat(base, c + 0xC8) + shift;
    if (x >= l && x <= r && y >= 250.0f && y <= 520.0f) {  // the buttons are one row somewhere in the middle
      out = {c, id, l, 0, r, 0};
      found = true;
    }
  }
  return found;
}

// The mission menu and the like are dialogs the menus never "open" through the list the others use; the game's
// focus call names the dialog, so the dialog it last named stands in for the top one when no list has one.
std::mutex g_focus_mutex;
uint32_t g_focus_dialogs[4] = {0, 0, 0, 0};  // the last few, newest first
void NoteFocusDialog(uint32_t d) {
  // A focus call means the dialog is in use: a new screen often gets the memory of one just closed (PAINT was left with no dialog at all).
  AcfaDialogInUse(d);
  std::lock_guard<std::mutex> lock(g_focus_mutex);
  if (g_focus_dialogs[0] != d) {
    int at = 3;
    for (int i = 0; i < 4; ++i)
      if (g_focus_dialogs[i] == d) at = i;
    for (int i = at; i > 0; --i) g_focus_dialogs[i] = g_focus_dialogs[i - 1];
    g_focus_dialogs[0] = d;
  }
}
// The game moves a dialog's focus with sub_824A6C78 (the pad's direction keys end in it, and it puts the focus back when a
// window closes), so that is noted as well: a closed window must not stay the newest.
// A dialog's per-frame update (sub_824A4968(dialog), the time step in f1): when each dialog last had one.
std::mutex g_update_mutex;
std::map<uint32_t, std::chrono::steady_clock::time_point> g_updated;
long long UpdateAgeMs(uint32_t d) {
  std::lock_guard<std::mutex> lock(g_update_mutex);
  auto it = g_updated.find(d);
  if (it == g_updated.end()) return -1;
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - it->second).count();
}
REX_EXTERN(__imp__sub_824A4968);
REX_HOOK_RAW(sub_824A4968) {
  {
    std::lock_guard<std::mutex> lock(g_update_mutex);
    g_updated[ctx.r3.u32] = std::chrono::steady_clock::now();
  }
  __imp__sub_824A4968(ctx, base);
}
REX_EXTERN(__imp__sub_824A6C78);
REX_HOOK_RAW(sub_824A6C78) {
  NoteFocusDialog(ctx.r3.u32);
  __imp__sub_824A6C78(ctx, base);
}
REX_HOOK_RAW(sub_824A6C08) {
  NoteFocusDialog(ctx.r3.u32);
  __imp__sub_824A6C08(ctx, base);
}

// The title scene (sub_8235C930(scene, state)): state 0 is the PRESS START screen, which has no dialog to find until the
// first press, so a click there has to be recognised from the scene's own state.
REX_EXTERN(__imp__sub_8235C930);
REX_HOOK_RAW(sub_8235C930) {
  g_title_state = ctx.r4.u32;
  __imp__sub_8235C930(ctx, base);
}

// PRESS START is not a key message: the title scene asks the pads who pressed START (sub_8235F648 / sub_8235F6E8), makes that
// pad the player's and goes on (sub_8235D3C8(scene)). For a click the same two steps
// are run from the scene's per-frame update, with the first pad unless the scene already knows whose it is (scene + 120).
REX_EXTERN(sub_8236F8E8);  // the application object
REX_EXTERN(sub_821FA358);  // the current user's number (out byte)
REX_EXTERN(sub_8235F6E8);  // give the user this pad and take it as the player's(application, user, pad)
REX_EXTERN(sub_82384198);  // menu sound(number)
REX_EXTERN(sub_8235D3C8);  // title scene: leave PRESS START(scene)
REX_EXTERN(__imp__sub_8235D650);
REX_HOOK_RAW(sub_8235D650) {
  const uint32_t scene = ctx.r3.u32;
  if (g_press_start.exchange(false) && PlausibleGuestPointer(scene)) {
    const uint32_t state = Load32(base, scene + 92);
    if (state == 0 || state == 10) {
      const AcfaKeepRegisters keep(ctx);
      const int32_t known = int32_t(Load32(base, scene + 120));
      sub_8236F8E8(ctx, base);
      const uint32_t app = ctx.r3.u32;
      ctx.r3.u64 = ctx.r1.u32 - 0x40;  // (a byte of scratch below the stack)
      const uint32_t out = ctx.r3.u32;
      sub_821FA358(ctx, base);
      const uint8_t user = base[out];
      ctx.r1.u64 = keep.saved.r1.u32 - 0x100;
      ctx.r3.u64 = app;
      ctx.r4.s64 = int8_t(user);
      ctx.r5.s64 = known >= 0 ? known : 0;
      sub_8235F6E8(ctx, base);
      ctx.r3.u64 = 1;
      sub_82384198(ctx, base);
      ctx.r3.u64 = scene;
      sub_8235D3C8(ctx, base);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: PRESS START taken (title state {})", state);
    }
  }
  __imp__sub_8235D650(ctx, base);
}

// The mission menu's scene keeps which pane has the input (the buttons on the right, or the mission list) in a mode word
// at +0x11C. sub_823A6240(scene, arg) is what the game runs for Left and Right, and sub_823A52F8(scene, mode) sets it.
REX_EXTERN(__imp__sub_823A6240);
REX_EXTERN(__imp__sub_82386000);  // menu root (vtable 82041E68): receive a command(root, id, code, a, b)
REX_EXTERN(__imp__sub_824A4D68);  // dialog: press the control with this id(dialog, id): what A does on a button
REX_EXTERN(__imp__sub_8238A280);
REX_EXTERN(__imp__sub_82386490);  // menu root: receive a message(root, msg, 0, 0x10, 0x20): what the pad's keys arrive as
REX_EXTERN(__imp__sub_82396A78);  // PAINT RGB panel: redraw its numbers and bars from its colour (panel)
REX_EXTERN(__imp__sub_82395E58);  // PAINT RGB panel: tell the edit dialog the colour changed (panel)
REX_EXTERN(__imp__sub_82396F08);  // colour from hue, saturation, value (out, f1, f2, f3)
REX_EXTERN(__imp__sub_823977E0);  // PAINT HSV panel: redraw (panel)
REX_EXTERN(__imp__sub_82395EF0);  // PAINT HSV panel: tell the edit dialog the colour changed (panel)
REX_EXTERN(__imp__sub_82398258);  // PAINT edit colour: set the level (dialog, 0 the mode tabs / 1 the rows or palette; dialog + 0x14C), which lights one and dims the other
REX_EXTERN(__imp__sub_823961C8);  // PAINT edit colour: set the mode (dialog, 0 RGB / 1 HSV / 2 PALLET), which switches the panel
REX_EXTERN(__imp__sub_824A7CC0);  // control: tell its owner a notification(control, code)
REX_EXTERN(__imp__sub_824A7D10);  // control: pass a message on to its owner's handler(control, message)  // list: set the selected index(list, index)
// The logos before the intro movie (FROM, SEGA, the publisher's and the rating's) are scenes whose message handler
// (sub_8234A558) takes START, A or B once the logo has faded in, and then ends the logo. Their per-frame method
// (sub_8234A4E0) is passed the scene, so a click during the logos delivers START to the scene right away, without
// waiting for the fade-in; one click skips this logo and every one after it, up to the intro movie.
REX_EXTERN(sub_8234A558);       // logo scene: message handler(scene, message)
REX_EXTERN(__imp__sub_8234A4E0);  // logo scene: per-frame update(scene)
REX_EXTERN(sub_821F6198);       // operator new(size, file, line)
uint32_t g_logo_message = 0;
// The scene switcher (this, next scene, fade-out seconds in f1, fade-in seconds in f2): while the logos are being
// skipped, switch with no fade at all, so a click really takes the logo away.
REX_EXTERN(__imp__sub_822F30C8);
REX_HOOK_RAW(sub_822F30C8) {
  if (g_skip_logos.load()) {
    if (AcfaMovieActive() || g_title_state.load() != kNoTitleYet) {
      g_skip_logos = false;
    } else {
      ctx.f1.f64 = 0.0;
      ctx.f2.f64 = 0.0;
    }
  }
  __imp__sub_822F30C8(ctx, base);
}
REX_HOOK_RAW(sub_8234A4E0) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_8234A4E0(ctx, base);
  static uint32_t last_scene = 0;
  static std::chrono::steady_clock::time_point last_skip{};
  if (AcfaMovieActive()) g_skip_logos = false;  // the intro movie is next: that one is skipped by its own click
  if (g_skip_logos.load() && PlausibleGuestPointer(scene) &&
      (scene != last_scene || std::chrono::steady_clock::now() - last_skip > std::chrono::milliseconds(1200))) {
    last_scene = scene;
    last_skip = std::chrono::steady_clock::now();
    const AcfaKeepRegisters keep(ctx);
    if (!g_logo_message) {
      ctx.r3.u64 = 0x40;
      ctx.r4.u64 = 0x82030BF0;
      ctx.r5.u64 = 1;
      sub_821F6198(ctx, base);
      g_logo_message = ctx.r3.u32;
    }
    if (g_logo_message) {
      std::memset(base + g_logo_message, 0, 0x40);
      Store32(base, g_logo_message, 0x180);       // a key message
      Store32(base, g_logo_message + 4, 0x5814);  // START
      ctx.r3.u64 = scene;
      ctx.r4.u64 = g_logo_message;
      sub_8234A558(ctx, base);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: click skipped the logo scene {:08X}", scene);
    }
  }
}

// A slider's fraction is what the game hands its fill function; the mouse reads it to steer the slider.
REX_HOOK_RAW(sub_823AFC68) {
  const double fraction = ctx.f1.f64;
  const uint32_t bar = ctx.r4.u32;
  __imp__sub_823AFC68(ctx, base);
  // Several bars are drawn on one screen (GAME OPTIONS has four), each with its own fraction: the value steered is that of the bar
  // whose fraction last changed (the one the steps move), not of whichever was drawn last.
  static std::map<uint32_t, double> seen;
  static std::mutex seen_mutex;
  std::lock_guard<std::mutex> lock(seen_mutex);
  auto it = seen.find(bar);
  const bool changed = it == seen.end() ? seen.size() > 0 && false : std::abs(it->second - fraction) > 1e-6;
  seen[bar] = fraction;
  if (changed || seen.size() == 1) {
    g_slider_value = fraction;
    ++g_slider_updates;
  }
}

// A control's rectangle: the screens' buttons keep it at +0x54, some (the mission menu's) at +0x64.
bool ControlRect(const uint8_t* base, uint32_t c, float& l, float& t, float& r, float& b) {
  for (uint32_t off : {0x54u, 0x64u, 0x6Cu}) {
    l = LoadFloat(base, c + off);
    t = LoadFloat(base, c + off + 4);
    r = LoadFloat(base, c + off + 8);
    b = LoadFloat(base, c + off + 12);
    if (r - l >= 1.0f && b - t >= 1.0f && l >= -50.0f && t >= -50.0f && r <= kMenuWidth + 50.0f && b <= kMenuHeight + 50.0f &&
        r - l <= kMenuWidth && b - t <= kMenuHeight)
      return true;
  }
  return false;
}

// The game keeps a scrolling list's selected row centred: sub_823891A8(list) answers which row should be first
// (selected - window / 2, clamped), and the per-frame update tweens the view towards it, so every press of Up or Down
// scrolls the list. Here the list only scrolls when the selection leaves the rows shown: the answer stays the row
// already first, unless the selection is above it (then it is the selected row) or below the last shown (then it is
// the row that puts the selection at the bottom). The pad, the wheel and the mouse all get this, and the mouse can
// set the selected row directly with nothing to scroll.
// The list object here is the control + 0x30: +4 selected row, +8 rows shown, +12 rows in all, +16 first row shown.
// The wheel scrolls a list's view and leaves the selected row alone: it sets the row that should be first, here, and the
// hook below answers with it for as long as the selection stays where it was. Any other selection change (the mouse,
// the pad) hands the view back to the selection.
std::atomic<uint32_t> g_scroll_list{0};      // the list object (control + 0x30) the wheel is scrolling
std::atomic<int32_t> g_scroll_first{-1};     // the row the wheel wants first
std::atomic<int32_t> g_scroll_selected{-1};  // the selected row when the wheel took over the view
std::atomic<uint32_t> g_scroll_epoch{0};     // counts the times the wheel took over a list's view
std::mutex g_bar_mutex;
std::map<uint32_t, uint32_t> g_bar_helpers;   // (rows in all << 16 | rows shown - 1) -> the scroll bar helper that last aimed with them
std::atomic<bool> g_bar_dirty{false};        // the view or the mouse's selection moved: the bar is to be aimed again
// A selection made by the mouse leaves the view (and the scroll bar, which the game puts by the selected row) where it is, as the
// wheel does: the view is held at the row now first, with the selection as it now is, until the pad moves the selection.
static void MouseSelected(uint32_t list_obj, int32_t selected, int32_t first) {
  if (g_scroll_list.load() != list_obj || g_scroll_first.load() < 0) {
    g_scroll_list = list_obj;
    g_scroll_first = first;
    ++g_scroll_epoch;
  }
  g_scroll_selected = selected;
  g_bar_dirty = true;
}
// The first visible scrolling list in a dialog (the control), or 0.
uint32_t VisibleListOf(const uint8_t* base, uint32_t dialog) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!PlausibleGuestPointer(array) || count == 0 || count > 400) return 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    ListGeometry lg;
    if (PlausibleGuestPointer(c) && (base[c + 0x14] & 0x40) && ListOf(base, c, lg)) return c;
  }
  return 0;
}

// The game puts a list's scroll thumb by the selected row: every frame its helper (sub_8239B1C0(helper, rows in all, rows shown - 1,
// position)) works out where the thumb should be from the selected row and eases the thumb there. While the mouse holds the
// view (the wheel or a hover), the position it is given is the view's first row instead, scaled the same way, so the game itself
// moves the thumb (no fighting it, no jitter); the pad's selection hands it back.
REX_EXTERN(__imp__sub_8239B1C0);
REX_HOOK_RAW(sub_8239B1C0) {
  {
    std::lock_guard<std::mutex> lock(g_bar_mutex);
    g_bar_helpers[(ctx.r4.u32 << 16) | (ctx.r5.u32 & 0xFFFF)] = ctx.r3.u32;
  }
  const uint32_t obj = g_scroll_list.load();
  const int32_t first = g_scroll_first.load();
  if (obj && first >= 0 && PlausibleGuestPointer(obj)) {
    const int32_t total = int32_t(Load32(base, obj + 0xC)), window = int32_t(Load32(base, obj + 8));
    if (int32_t(ctx.r4.u32) == total && int32_t(ctx.r5.u32) == window - 1 && int32_t(Load32(base, obj + 4)) == g_scroll_selected.load() &&
        total > window && window > 0) {
      const int32_t denom = total - (window - 1), range = total - window;
      ctx.r6.u64 = uint32_t(std::clamp((first * denom + range / 2) / range, 0, denom));
      __imp__sub_8239B1C0(ctx, base);
      return;
    }
  }
  // Following the selection (the pad): the game scales the position by rows - (shown - 1), so the thumb reaches the bottom when
  // the selection is still (shown - 1) rows from the last row, and sits there for the last few rows. Scaled by the whole span
  // instead, the thumb reaches the bottom on the last row and not before.
  {
    const int32_t total = int32_t(ctx.r4.u32), shown_m1 = int32_t(ctx.r5.u32), pos = int32_t(ctx.r6.u32);
    if (total > 1 && shown_m1 > 0 && shown_m1 < 64 && pos >= 0 && pos < total) {
      const int32_t denom = total - shown_m1;
      ctx.r6.u64 = uint32_t(std::clamp((pos * denom + (total - 1) / 2) / (total - 1), 0, denom));
    }
  }
  __imp__sub_8239B1C0(ctx, base);
}
REX_EXTERN(__imp__sub_823891A8);
REX_HOOK_RAW(sub_823891A8) {
  const uint32_t self = ctx.r3.u32;
  __imp__sub_823891A8(ctx, base);
  if (!PlausibleGuestPointer(self)) return;
  const int32_t selected = int32_t(Load32(base, self + 4)), window = int32_t(Load32(base, self + 8)),
                total = int32_t(Load32(base, self + 12)), first = int32_t(Load32(base, self + 16));
  if (window <= 0 || total <= 0 || window > 64 || total > 100000 || selected < 0 || selected >= total || first < 0) return;
  if (g_scroll_list.load() == self && g_scroll_first.load() >= 0) {
    if (selected == g_scroll_selected.load()) {
      ctx.r3.u64 = uint64_t(uint32_t(std::clamp(g_scroll_first.load(), 0, std::max(total - window, 0))));
      return;
    }
    g_scroll_first = -1;  // the selection moved by other means: the view follows it again
  }
  int32_t target = first;
  if (selected < first) target = selected;
  else if (selected > first + window - 1) target = selected - window + 1;
  const int32_t last_first = std::max(total - window, 0);
  ctx.r3.u64 = uint64_t(uint32_t(std::clamp(target, 0, last_first)));
}

// The garage (ACSIS) screen is one scene object (vtable 820234A0, id 0x416) that keeps its six pages in a table: the
// current page's number at +0xAA0 and then the page objects (+0xAA4, ...). Each page is a dialog of its own (vtable 82023220)
// with the page's buttons (the page object points to it at +4). Its command handler sub_822FBE28 runs all the time, so it tells where the scene is.
std::atomic<uint32_t> g_garage_scene{0};
REX_EXTERN(__imp__sub_822FBE28);
REX_HOOK_RAW(sub_822FBE28) {
  const uint32_t self = ctx.r3.u32;
  if (PlausibleGuestPointer(self) && Load32(base, self) == 0x820234A0) g_garage_scene = self;
  __imp__sub_822FBE28(ctx, base);
}

// The tuning panel (the four rows of a category, each a bar of 50 steps with arrows) is run by one persistent command object
// (vtable 820231B0) that holds the screen's tuning data (+0x18: +0 the selected row, +4 the category, +0xC one byte per
// category and row: the steps given). Its refresh sub_822FAA68 runs often, so that is where the object is seen. The game's
// own steps are sub_822FB7F0(cmd, row button id) to select a row and sub_822FB8D8(cmd, delta) to change the selected row by
// delta steps (limited by the points left), both ending in the refresh that redraws the numbers and the bar.
std::atomic<uint32_t> g_tune_cmd{0};
REX_EXTERN(__imp__sub_822FAA68);
REX_HOOK_RAW(sub_822FAA68) {
  const uint32_t self = ctx.r3.u32;
  if (PlausibleGuestPointer(self) && Load32(base, self) == 0x820231B0) g_tune_cmd = self;
  __imp__sub_822FAA68(ctx, base);
}
REX_EXTERN(sub_822FB7F0);
REX_EXTERN(sub_822FB8D8);

// From one of the mission menu's buttons (BC3 SCHEMATICS at the top, BC2 ACSIS, BC4 SYSTEM at the bottom) to the mission
// list: it sits above SCHEMATICS, so up as many times as it takes (with a pause for the focus animation between).
// Buttons whose rectangle has to be asked of the game (see AcfaMouseMenuTick): control, id, screen rectangle.
struct ExtraRect {
  uint32_t control, id;
  float l, t, r, b;
};
std::vector<ExtraRect> g_extra_rects;

// The control under (x, y) in menu space: the last one in the dialog's array wins, as the one drawn on top.
bool HitTest(const uint8_t* base, uint32_t dialog, float x, float y, Hit& out) {
  if (Load32(base, dialog) == kPromptVtable) return HitTestPrompt(base, dialog, x, y, out);
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!PlausibleGuestPointer(array) || count == 0 || count > 400) return false;
  bool found = false;
  // The title menu is a dialog of three buttons (ids 1F4 to 1F6) with a highlight frame, an id-less panel that moves to
  // the selected one; the frame is not something to press, so id-less controls are left out on that screen.
  bool title = false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x1F4) title = true;
  }
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!PlausibleGuestPointer(c)) continue;
    if (title && Load32(base, c + 4) == 0) continue;
    ListGeometry g;
    if ((base[c + 0x14] & 0x40) && ListOf(base, c, g)) {
      // The rows shown sit on a fixed grid once settled, whatever the scroll. The list's first-cell rectangle is only
      // that grid while the list is unscrolled (scrolled, it holds some other cell's position), so the grid top is
      // remembered from when the list is unscrolled (and defaults to the load screen's 147 if it was never seen so).
      static std::map<uint32_t, float> grid_top;
      if (Load32(base, c + 0x40) == 0) grid_top[c] = g.top;
      const auto known = grid_top.find(c);
      // (The SCHEMATICS list, vtable 82028EB0, keeps some other row's rectangle there: its rows start at 274, 62 apart.)
      const bool schematics_list = Load32(base, c) == 0x82028EB0;
      const float top = schematics_list ? 274.0f : known != grid_top.end() ? known->second : 147.0f;
      const int row = int(std::floor((y - top) / (schematics_list ? 62.0f : g.pitch)));
      if (x >= g.left && x <= g.right && row >= 0 && row < int(g.rows)) {
        const float pitch = schematics_list ? 62.0f : g.pitch;
        out = {c, Load32(base, c + 4), g.left, top + row * pitch, g.right, top + (row + 1) * pitch, true, row};
        return true;
      }
      continue;
    }
    const uint32_t id = Load32(base, c + 4);
    if (id == 0xFFFFFFFFu) {
      // Decoration, except the category selector ("< ALL >") of the schematics screen and the like: a frame about 420
      // wide and 37 tall near the top, which the shoulder buttons step. It has no control of its own to press.
      float tl, tt, tr, tb;
      if ((base[c + 0x14] & 0x40) && ControlRect(base, c, tl, tt, tr, tb) && tr - tl > 380.0f && tr - tl < 460.0f &&
          tb - tt > 30.0f && tb - tt < 45.0f && tt > 100.0f && tt < 175.0f && x >= tl && x <= tr && y >= tt && y <= tb) {
        out = {c, kTabId, tl, tt, tr, tb};
        found = true;
      }
      continue;
    }
    if (!(base[c + 0x14] & 0x40)) continue;  // hidden
    if (id == 0 && Load32(base, dialog) == 0x82023220 && Load32(base, c) != kButtonVtable) continue;  // a garage page's highlight frames
    if (id == 0 && Load32(base, c) == 0x820411A8) continue;  // the highlight frame that follows the focus: the row under it is the target
    float l, t, r, b;
    bool asked = false;
    for (const ExtraRect& e : g_extra_rects) {
      if (e.control == c) {
        l = e.l; t = e.t; r = e.r; b = e.b;
        asked = true;
      }
    }
    if (!asked && !ControlRect(base, c, l, t, r, b)) {
      // The title menu's three buttons (NEW GAME, LOAD GAME, MULTIPLAYER) keep no rectangle of their own; the
      // highlight frame around the selected one is x 547 to 737 and 50 tall, from y 460 + 50 * entry.
      if (id < 0x1F4 || id > 0x1F6) continue;
      l = 547.0f;
      r = 737.0f;
      t = 460.0f + 50.0f * float(id - 0x1F4);
      b = t + 50.0f;
    }
    // A popup that opens beside a button (the SPLIT-SCREEN MAP and TIME selectors: 18 controls, the SCHEMATICS player chooser: 13) keeps its rectangles relative to
    // its own origin, which the dialog holds at +0x70 / +0x74 (menu places).
    if (!asked && Load32(base, dialog) == 0x82044628 && (Load32(base, dialog + 0x1C) == 18 || Load32(base, dialog + 0x1C) == 13) && t < 120.0f) {
      const float ox = LoadFloat(base, dialog + 0x70), oy = LoadFloat(base, dialog + 0x74);
      if (ox > 0 && oy > 0 && ox < kMenuWidth && oy < kMenuHeight) {
        l += ox; r += ox; t += oy; b += oy;
      }
    }
    if (id == 0 && (r - l > 300.0f || b - t > 60.0f)) continue;  // panels and frames, not something to press
    if (x >= l && x <= r && y >= t && y <= b) {
      out = {c, id, l, t, r, b};
      found = true;
    }
  }
  return found;
}

void QueueKey(uint32_t key) {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  if (g_queue.size() < 16) g_queue.push_back(key);
}
void SendKey(PPCContext&, uint8_t*, uint32_t, uint32_t key);


}  // namespace

void AcfaMouseMenuSetHost(AcfaMouseMenuHost host) { g_window_size = std::move(host.window_size); }

rex::ui::WindowInputListener* AcfaMouseMenuListener() { return &g_listener; }


// The pad's A on a screen without buttons (a tile grid) reaches the menu root, the one object of class 82041E68, as a command
// whose id belongs to the screen (0x81B1 on the mission list, 0x834A on PAINT's colour sets); sub_82386000 receives it.
static uint32_t MenuRoot(uint8_t* base) {
  static uint32_t root = 0;
  if (root && Load32(base, root) != 0x82041E68) root = 0;
  for (uint32_t a2 = 0x83000000; !root && a2 < 0x88000000; a2 += 16)
    if (Load32(base, a2) == 0x82041E68 && PlausibleGuestPointer(Load32(base, a2 + 4))) root = a2;
  return root;
}
static void SendRootCommand(PPCContext& ctx, uint8_t* base, uint32_t id) {
  const uint32_t root = MenuRoot(base);
  if (!root) return;
  ctx.r3.u64 = root;
  ctx.r4.u64 = id;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = 0;
  ctx.r7.u64 = 0;
  __imp__sub_82386000(ctx, base);
}

// The pad's keys reach the game as the message {0x180, key} sent to the menu root through sub_82386490(root, msg, 0, 0x10, 0x20)
// (found by tracing the game's calls during a pad press). Sending that is what a press does, without any pad state.
static bool RootKey(PPCContext& ctx, uint8_t* base, uint32_t key) {
  const uint32_t root = MenuRoot(base);
  static uint32_t msg = 0;
  if (!root) return false;
  if (!msg) {
    ctx.r3.u64 = 0x40; ctx.r4.u64 = 0; ctx.r5.u64 = 0;
    sub_821F6198(ctx, base);
    msg = ctx.r3.u32;
  }
  if (!msg) return false;
  for (int i = 0; i < 12; ++i) Store32(base, msg + 4 * i, 0);
  Store32(base, msg, 0x180);
  Store32(base, msg + 4, key);
  ctx.r3.u64 = root; ctx.r4.u64 = msg; ctx.r5.u64 = 0; ctx.r6.u64 = 0x10; ctx.r7.u64 = 0x20; ctx.lr = 0;
  __imp__sub_82386490(ctx, base);
  return true;
}
// Left / Right / shoulder on a row or tab: the dialog's own message handler (virtual slot 7) is called with the same key message
// the pad's press makes ({0x180, key}), at once: no pad state, no hold time. (Rows keep their values in each dialog's own code, so
// there is no common "set the value" call to use instead.)
static uint32_t MenuRoot(uint8_t* base);
static bool CallKeyHandler(PPCContext& ctx, uint8_t* base, uint32_t dialog, uint32_t key, uint32_t slot_offset = 28) {
  static uint32_t msg = 0;
  if (!msg) {
    ctx.r3.u64 = 0x40;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0;
    sub_821F6198(ctx, base);
    msg = ctx.r3.u32;
  }
  if (!msg || !PlausibleGuestPointer(Load32(base, dialog))) return false;
  Store32(base, msg, 0x180);
  Store32(base, msg + 4, key);
  Store32(base, msg + 8, 0);
  Store32(base, msg + 12, 0);
  ctx.r3.u64 = dialog;
  ctx.r4.u64 = msg;
  ctx.lr = 0;
  (rex::runtime::ResolveIndirectFunction(Load32(base, Load32(base, dialog) + slot_offset)))(ctx, base);
  return ctx.r3.u32 != 0;
}
namespace {
// The key goes to the menu root's handler at once; where that does not take it (the STABILIZER page's rows and selector keep
// their focus where the root does not reach), it is queued for the game's once-a-frame key route (AcfaMouseMenuFrameKeys).
void KeyToDialog(PPCContext& ctx, uint8_t* base, uint32_t dialog, uint32_t key) {
  // (The root takes the key and reports it handled on the STABILIZER page and the COPY / SETTINGS dialog too, without anything
  // happening.)
  // Only dialogs watched to take it: GAME OPTIONS (82049030), PAINT's edit colour (82023FD0) and the garage pages (82023220).
  const uint32_t vt = Load32(base, dialog);
  // The COPY / SETTINGS dialog takes keys itself (its slot 7 hands them to the focused button, as the pad's do), without the root.
  // (The SCHEMATICS list takes the shoulder keys only by the once-a-frame route: its handler reports them taken and the category stays. The click on
  // the category selector's arrows did nothing. Found by the menu test suite.)
  if (vt == 0x82029058 && (key == kKeyLB || key == kKeyRB)) { QueueKey(key); return; }
  if ((vt == 0x82045718 || vt == 0x82029058) && CallKeyHandler(ctx, base, dialog, key)) return;
  if (!RootKey(ctx, base, key)) QueueKey(key);
}
void SendKey(PPCContext& ctx, uint8_t* base, uint32_t dialog, uint32_t key) {
  // The SCHEMATICS screen takes A and the rest in its own handler too (the root does not reach it).
  if (Load32(base, dialog) == 0x82029058 && CallKeyHandler(ctx, base, dialog, key)) return;
  if (key == kKeyBack && AcfaSplitScreenActive(base)) {  // (a screen player 2 owns does not hear the queued key)
    const bool ok = CallKeyHandler(ctx, base, dialog, key);
    if (ok) return;
  }
  // Left / Right / shoulder are for a row or a tab: those go straight to the dialog's handler; the rest (Up / Down for the wheel,
  // A and B for the few places with nothing to press) are queued.
  if (key == kKeyLeft || key == kKeyRight || key == kKeyLB || key == kKeyRB) KeyToDialog(ctx, base, dialog, key);
  else QueueKey(key);
}
}  // namespace

// The assembly screen's page strip: the game's own page switch sub_822FC338(scene, page) (what LB and RB end in) validates the page,
// focuses its dot (the button with id 0x424 + page), builds the page and keeps it at scene+5172. The scene is the object that keeps
// the screen's dialog at +0xA74.
REX_EXTERN(__imp__sub_822FC338);
static void TurnGaragePage(PPCContext& ctx, uint8_t* base, uint32_t gd, int step, int absolute = -1) {
  static uint32_t scene = 0, scene_for = 0;
  if (scene_for != gd || !scene || Load32(base, scene + 0xA74) != gd) {
    scene_for = gd;
    scene = 0;
    for (uint32_t a = 0x83000000 + 0xA74; a < 0x88000000 && !scene; a += 4)
      if (Load32(base, a) == gd && !(a >= gd && a < gd + 0x4000)) { const uint32_t o = a - 0xA74, vt = Load32(base, o); if (vt >= 0x82000000 && vt < 0x82800000) scene = o; }
  }
  if (!scene) {
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: page turn: no scene holds dialog {:08X}", gd);
    return;
  }
  const int cur = int(Load32(base, scene + 5172)), next = absolute >= 0 ? absolute : cur + step;
  // (diagnostic: page turns have been seen doing nothing)
  if (REXCVAR_GET(acfa_log_mouse_menu))
    REXLOG_INFO("[acfa] mouse menu: page turn {} -> {}: scene {:08X} (vtable {:08X}) dialog {:08X} garage scene {:08X}", cur, next, scene,
                Load32(base, scene), gd, g_garage_scene.load());
  if (cur < 0 || cur > 5 || next < 0 || next > 5) return;
  ctx.r3.u64 = scene;
  ctx.r4.u64 = uint32_t(next);
  __imp__sub_822FC338(ctx, base);
}

// A chapter page of the mission menu (the plate says "Chapter N") keeps its missions in a scrolling list: the list object (vtable
// 820474A8) sits inside the scene's page object (scene + 0x104, vtable 820475E0) at +0x170. Like every list here its scroll state is at
// list + 0x30: +4 selected, +8 rows shown, +0xC rows in all, +0x10 first row. Rows are 110 apart from y 204, 290 wide from x 703.
// (The scene's +0x12C is 1 on the MISSION LIST page, whose tile grid is at +0x108, and 0 on a chapter page.)
static uint32_t ChapterList(const uint8_t* base, uint32_t scene) {
  if (!scene) return 0;
  if (Load32(base, scene + 0x12C) != 0) return 0;  // 1 on the MISSION LIST page, 0 on a chapter page
  const uint32_t page = Load32(base, scene + 0x104);
  if (!PlausibleGuestPointer(page) || Load32(base, page) != 0x820475E0) return 0;
  const uint32_t list = page + 0x170;
  if (Load32(base, list) != 0x820474A8) return 0;
  const uint32_t shown = Load32(base, list + 0x38), total = Load32(base, list + 0x3C);
  if (shown == 0 || shown > 16 || total == 0 || total > 1000) return 0;
  return list;
}
// A key for the control that has the focus on a page: the button's own key handler (virtual slot 8), the one the pad's keys reach.
// False where the focus is not on a button.
static bool FocusedControlKey(PPCContext& ctx, uint8_t* base, uint32_t dialog, uint32_t key) {
  const uint32_t fc = Load32(base, dialog + 0x68);
  const bool r = PlausibleGuestPointer(fc) && Load32(base, fc) == kButtonVtable && CallKeyHandler(ctx, base, fc, key, 32);
  return r;
}
// The STABILIZER page's focus lives in a dialog of its own (vtable 82023508) next to the page dialog: the pad's Left / Right reach
// the group selector through it. Found by its vtable (and remembered while it still looks alive).
static uint32_t StabFocusDialog(const uint8_t* base) {
  // The dialog of that vtable that holds the group selector's control (id 0x442) and is in the game's list of open dialogs (one
  // is built per group, and the others stay in memory).
  uint32_t last = 0;
  for (const auto& [d, list] : AcfaAllDialogs()) {
    (void)list;
    if (Load32(base, d) != 0x82023508) continue;
    const uint32_t arr = Load32(base, d + 0x18), cnt = Load32(base, d + 0x1C);
    if (!PlausibleGuestPointer(arr) || cnt == 0 || cnt > 400) continue;
    for (uint32_t i = 0; i < cnt; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x442) last = d;
    }
  }
  return last;
}
static void StabSelectorKey(PPCContext& ctx, uint8_t* base, uint32_t page, uint32_t key) {
  const uint32_t sd = StabFocusDialog(base);
  if (sd) {
    uint32_t sel = 0;
    const uint32_t arr = Load32(base, sd + 0x18), cnt = Load32(base, sd + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 400; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x442) sel = c;
    }
    const bool okk = sel && CallKeyHandler(ctx, base, sel, key, 32);
    if (okk) return;
  }
  SendKey(ctx, base, page, key);
}
// PAINT's PALLET page turns (1 / 4) when the selection goes past its first or last row: the selection is put on that edge row and
// the step made (as for the colour sets), here through the edit dialog's own key handler.
static void PalettePage(PPCContext& ctx, uint8_t* base, uint32_t dialog, bool up) {
  const uint32_t pan = Load32(base, dialog + 0x140), list = pan + 0x150;
  if (!PlausibleGuestPointer(pan) || Load32(base, list + 0x30) != 36) return;
  const int col = int(Load32(base, list + 0x34)) % 12;
  ctx.r3.u64 = pan;
  ctx.r4.u64 = 0x1FEA;
  sub_824A6C08(ctx, base);
  ctx.r3.u64 = list;
  ctx.r4.u64 = uint32_t(up ? col : 24 + col);
  __imp__sub_8238A280(ctx, base);
  const bool ok = CallKeyHandler(ctx, base, pan, up ? kKeyUp : kKeyDown);
  (void)ok;
}
// PAINT's DECAL and EMBLEM image lists (IMAGES, with a scroll bar and arrows) are a list object (vtable 82028108, id 0x2B02) near the
// page dialog: +0x30 is the scroll state (+4 selected, +8 rows shown, +0xC rows in all, +0x10 first row), the tiles are 100 apart from
// y 238 and 81 wide from x 162 (menu space). Found by its vtable near the dialog, and remembered while it stays valid.
// The image screen's scene and list, as the game last made them (sub_8230F5B0 makes the list's dialog, kept at scene + 32, the list
// at that dialog + 0x138). The list can be anywhere in the heap, so a search near the page dialog does not always find it.
static std::atomic<uint32_t> g_image_scene{0}, g_image_list{0};
REX_EXTERN(__imp__sub_8230F5B0);
REX_HOOK_RAW(sub_8230F5B0) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_8230F5B0(ctx, base);
  const uint32_t holder = scene ? Load32(base, scene + 32) : 0;
  g_image_scene = scene;
  g_image_list = holder ? Load32(base, holder + 0x138) : 0;
}
static uint32_t ImageList(const uint8_t* base, uint32_t dialog) {
  const uint32_t made = g_image_list.load();
  // (the dialog can be the list's own, 82028158, where it took the address of the page that had the focus)
  if (made && dialog && (Load32(base, dialog) == 0x82044628 || Load32(base, dialog) == 0x82028158) && Load32(base, made) == 0x82028108 && Load32(base, made + 4) == 0x2B02 &&
      Load32(base, made + 0x38) > 0 && Load32(base, made + 0x38) < 32)
    return made;
  static uint32_t cached = 0, cached_for = 0;
  if (cached && Load32(base, cached) == 0x82028108 && Load32(base, cached + 4) == 0x2B02 && cached_for == dialog) return cached;
  cached = 0;
  cached_for = dialog;
  if (!dialog) return 0;
  const uint32_t lo = dialog > 0x40000 ? dialog - 0x40000 : dialog, hi = dialog + 0x40000;
  for (uint32_t a = lo & ~15u; a < hi && !cached; a += 16)
    if (Load32(base, a) == 0x82028108 && Load32(base, a + 4) == 0x2B02 && Load32(base, a + 0x38) > 0 && Load32(base, a + 0x38) < 32) cached = a;
  return cached;
}
// PAINT's COLOR SET list (16 tiles, 4 columns), or 0 where the dialog is not that page.
static uint32_t ColorSetList(const uint8_t* base, uint32_t dialog) {
  if (!dialog || Load32(base, dialog) != 0x82023F40) return 0;
  const uint32_t list = Load32(base, dialog + 0x138);
  if (!PlausibleGuestPointer(list) || Load32(base, list + 0x48) != 4 || Load32(base, list + 0x30) != 0x10) return 0;
  return list;
}
// The SELECT IMAGE popup (EMBLEM / EDIT IMAGE): a grid object (vtable 82028AA0) of 6 columns whose +0x34 is the selected tile, +0x38 /
// +0x3C its column / row and +0x6C the first visible row (6 rows show). Found near the dialog by its vtable.
static uint32_t ImageGrid(const uint8_t* base, uint32_t dialog) {
  static uint32_t cached = 0, cached_for = 0;
  if (cached_for == dialog && cached && Load32(base, cached) == 0x82028AA0) return cached;
  // (The grid can sit far from the dialog when the heap is busy, as in a long run of the menu suite: the search covers 4 MB each way, and a failed search
  // is repeated at most every 300 ms.)
  static std::chrono::steady_clock::time_point last_search{};
  if (cached_for == dialog && !cached && std::chrono::steady_clock::now() - last_search < std::chrono::milliseconds(500)) return 0;
  last_search = std::chrono::steady_clock::now();
  cached_for = dialog;
  cached = 0;
  if (!dialog || (Load32(base, dialog) != 0x82044628 && Load32(base, dialog) != 0x82028AF8)) return 0;
  for (uint32_t a = (dialog > 0x400000 ? dialog - 0x400000 : dialog) & ~15u; a < dialog + 0x400000 && !cached; a += 16)
    if (Load32(base, a) == 0x82028AA0 && Load32(base, a + 0x48) == 6) cached = a;
  // (one wider search per dialog, never repeated: the long scan starved the title screen when it ran every frame)
  static uint32_t wide_for = 0;
  if (!cached && wide_for != dialog) {
    wide_for = dialog;
    for (uint32_t a = (dialog > 0x2000000 ? dialog - 0x2000000 : dialog) & ~15u; a < dialog + 0x2000000 && !cached; a += 16)
      if (Load32(base, a) == 0x82028AA0 && Load32(base, a + 0x48) == 6) cached = a;
  }
  return cached;
}
// Is a pause menu of a mission, the craft test or a tutorial (buttons 0x2710 to 0x27FF: CONTINUE, RESTART, QUIT ...) open? Its
// questions ("Restart the test?") and its own buttons take the mouse's presses as a queued A, not as a direct call: the direct
// press crashed the game there now and then (a write to guest 0 to 4).
static bool MissionPauseMenuUp(const uint8_t* base) {
  for (auto [list, d] : AcfaAllDialogs()) {
    if (!PlausibleGuestPointer(d) || !PlausibleGuestPointer(list) || Load32(base, d) != 0x82044628) continue;
    const uint32_t n = Load32(base, list + 0x84);
    bool in_stack = false;
    for (uint32_t i = 0; i < n && i < 32 && !in_stack; ++i) in_stack = Load32(base, list + 4 + i * 4) == d;
    if (!in_stack) continue;
    const uint32_t arr = Load32(base, d + 0x18), cnt = Load32(base, d + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 60 && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (!PlausibleGuestPointer(c) || Load32(base, c) != 0x820438B8) continue;
      const uint32_t id = Load32(base, c + 4);
      if (id >= 0x2710 && id <= 0x27FF) return true;
    }
  }
  return false;
}
static uint32_t g_last_stab_page = 0;
static uint32_t g_popup_pending = 0, g_dismissed_popup = 0;

void AcfaMouseMenuTick(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(acfa_mouse_menus) || !g_window_size) return;
  static std::mutex mutex;
  std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
  if (!lock.owns_lock()) return;
  using clock = std::chrono::steady_clock;
  static clock::time_point last{};
  const auto now = clock::now();
  if (now - last < std::chrono::milliseconds(8)) return;
  last = now;
  g_ok_lo = g_ok_hi = 0;

  static uint32_t last_top = 1;
  if (REXCVAR_GET(acfa_log_mouse_menu) && AcfaTopDialog(base) != last_top) {
    last_top = AcfaTopDialog(base);
    REXLOG_INFO("[acfa] mouse menu: top dialog is now {:08X}", last_top);
    for (auto [list, d] : AcfaAllDialogs())
      REXLOG_INFO("[acfa]   dialog {:08X} in list {:08X}: vtable {:08X} flags {:08X} focus {:08X} controls {}", d, list,
                  Load32(base, d), Load32(base, d + 0x14), Load32(base, d + 0x68), Load32(base, d + 0x1C));
  }
  if (REXCVAR_GET(acfa_log_state)) {
    // For the menu test suite (tools\menu_suite.ps1): one line whenever the screen's state changes, so a test can read where the
    // game is (the top dialog, and on the garage screen the page and the page's focused button) instead of guessing from pixels.
    static uint32_t s_top = 1, s_page = 99, s_focus = 1;
    const uint32_t top = AcfaTopDialog(base);
    uint32_t page_no = 99, focus_id = 0;
    const uint32_t scene_obj = g_garage_scene.load();
    if (PlausibleGuestPointer(scene_obj) && Load32(base, scene_obj) == 0x820234A0) {
      page_no = Load32(base, scene_obj + 0xAA0);
      if (page_no < 6) {
        const uint32_t page = Load32(base, scene_obj + 0xAA4 + page_no * 4);
        const uint32_t pd = PlausibleGuestPointer(page) ? Load32(base, page + 4) : 0;
        const uint32_t fc = PlausibleGuestPointer(pd) ? Load32(base, pd + 0x68) : 0;
        if (PlausibleGuestPointer(fc) && Load32(base, fc) == 0x820438B8) focus_id = Load32(base, fc + 4);
      }
    }
    if (top != s_top || page_no != s_page || focus_id != s_focus) {
      s_top = top;
      s_page = page_no;
      s_focus = focus_id;
      REXLOG_INFO("[acfa] state: top={:08X} top_vtable={:08X} garage_page={} garage_focus={:X}", top, top ? Load32(base, top) : 0,
                  page_no == 99 ? -1 : int(page_no), focus_id);
    }
  }
  {
    // A popup answered by a click (AUTO / MANUAL on STABILIZER and TUNE) is remembered once the game has dropped it from the top,
    // so that its stale focus does not pass for the screen; when it opens again it counts again.
    const uint32_t top_now = AcfaTopDialog(base);
    if (g_popup_pending != 0 && top_now != g_popup_pending) {
      g_dismissed_popup = g_popup_pending;
      g_popup_pending = 0;
    }
    if (top_now == g_dismissed_popup) g_dismissed_popup = 0;
  }
  uint32_t dialog = AcfaTopDialog(base);
  // A dialog stays in the lists after the screen is left (and its memory is reused), so one only counts while it
  // still looks like a live dialog: a vtable with a message handler and a sane control array.
  auto live = [&](uint32_t d) {
    if (!PlausibleGuestPointer(d)) return false;
    const uint32_t vt = Load32(base, d), array = Load32(base, d + 0x18), count = Load32(base, d + 0x1C);
    return PlausibleGuestPointer(vt) && PlausibleGuestPointer(Load32(base, vt + 7 * 4)) && PlausibleGuestPointer(array) &&
           count > 0 && count <= 400;
  };
  if (!live(dialog)) dialog = 0;
  auto in_game_stack = [&](uint32_t d) {  // (entries from list + 4, their count at list + 0x84)
    for (auto [list, other] : AcfaAllDialogs()) {
      if (other != d || !PlausibleGuestPointer(list)) continue;
      const uint32_t n = Load32(base, list + 0x84);
      for (uint32_t i = 0; i < n && i < 32; ++i)
        if (Load32(base, list + 4 + i * 4) == d) return true;
    }
    return false;
  };
  // The tracker misses some dialogs closing (the tuning panel's): one only counts while it is still in the game's own stack
  // of open dialogs for its list (entries from list + 4, their count at list + 0x84).
  if (dialog) {
    // (every entry with this address counts: the game builds a new dialog where an old one was, and the old one's leftover entry
    // may sit in another list that no longer holds it)
    bool tracked = false;
    for (auto [list, d] : AcfaAllDialogs()) tracked = tracked || (d == dialog && PlausibleGuestPointer(list));
    if (tracked && !in_game_stack(dialog)) {
      if (REXCVAR_GET(acfa_log_mouse_menu)) {
        static uint32_t last_stale = 0;
        if (last_stale != dialog) {
          last_stale = dialog;
          REXLOG_INFO("[acfa] mouse menu: dialog {:08X} is no longer in the game's stack", dialog);
        }
      }
      dialog = 0;
    }
  }
  // A message or question (vtable 82047908) is always on top of whatever is under it, but the tracker above only sees a dialog when
  // it is pushed onto the list the menus last used: the error messages of the network screens ("No sessions found.") open on the
  // prompts' own list and the screen underneath stays the one found. The game's own stack of that list says which prompt is up.
  if (dialog == 0 || Load32(base, dialog) != kPromptVtable) {
    for (auto [list, d] : AcfaAllDialogs()) {
      if (!PlausibleGuestPointer(list) || !live(d) || Load32(base, d) != kPromptVtable) continue;
      const uint32_t n = Load32(base, list + 0x84);
      bool up = false;
      for (uint32_t i = 0; i < n && i < 32 && !up; ++i) up = Load32(base, list + 4 + i * 4) == d;
      if (up) {
        dialog = d;
        break;
      }
    }
  }
  if (!dialog) {
    // The dialogs the game last focused something in, newest first: the first that still holds the control it says
    // has the focus, visible.
    uint32_t recent[4];
    {
      std::lock_guard<std::mutex> lock(g_focus_mutex);
      std::memcpy(recent, g_focus_dialogs, sizeof(recent));
    }
    // Some dialogs are only a part of another one and are never opened or closed themselves, so they still look focused after the
    // screen is gone: EDIT COLOR's rows (82044FD0) belong to EDIT COLOR (82023FD0), the tutorial list (button 271B) to the pause menu
    // (button 2713). One only counts while its screen is in the game's stack.
    auto holds_button = [&](uint32_t d, uint32_t id) {
      const uint32_t array = Load32(base, d + 0x18), count = Load32(base, d + 0x1C);
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t c = Load32(base, array + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c) == kButtonVtable && Load32(base, c + 4) == id) return true;
      }
      return false;
    };
    auto screen_up = [&](auto&& is_screen) {
      for (auto [list, d] : AcfaAllDialogs())
        if (live(d) && is_screen(d) && in_game_stack(d)) return true;
      return false;
    };
    bool rows_left_over = false;
    for (uint32_t d : recent) {
      if (!live(d) || Load32(base, d) == kPromptVtable) continue;  // a prompt is always in the list while it is up
      // (the rows have a panel per mode: RGB 82044F88, HSV 82044FD0; their buttons are 1FE0 to 1FE5)
      if ((Load32(base, d) == 0x82044F88 || Load32(base, d) == 0x82044FD0 || holds_button(d, 0x1FE0) || holds_button(d, 0x1FE3)) &&
          Load32(base, d) != 0x82023FD0 && !screen_up([&](uint32_t s) { return Load32(base, s) == 0x82023FD0; })) {
        rows_left_over = true;
        continue;
      }
      if (holds_button(d, 0x271B) && !in_game_stack(d) && !screen_up([&](uint32_t s) { return holds_button(s, 0x2713); })) continue;
      // A popup that has been answered (AUTO / MANUAL) still looks focused. One the game still has in its stack of open dialogs is not
      // answered: after CANCEL on "Auto-equip stabilizers?" it is the screen again, and it was skipped (AUTO did nothing with the mouse).
      if (d == g_dismissed_popup && !in_game_stack(d)) continue;
      // A closed dialog still looks focused too: after YES on "Cancel editing?" the mouse stayed on the EDIT COLOR screen that had just closed.
      if (AcfaDialogClosed(d)) continue;
      // So does the tutorial's pause menu after CONTINUE, hidden but never closed: on show it gets its update every frame, so one that
      // has not had it for a second is not on the screen. Only asked of the pause menu (button 2713): other screens (the schematics FULL
      // view, the assembly part picker) rely on a dialog without updates to keep the mouse in the menus.
      if (holds_button(d, 0x2713) && Load32(base, Load32(base, d) + 6 * 4) == 0x824A4968) {
        const long long age = UpdateAgeMs(d);
        if (age < 0 || age > 1000) continue;
      }
      // The schematics row menu (82045718, five buttons) is a popup that the tracker sees when it opens; once it is closed it still looks
      // focused, and in the schematics FULL view (no tracked dialog) it was taken for the screen: the hover then focused its hidden
      // buttons and the next Y crashed the game. Found by the menu test suite.
      if (Load32(base, d) == 0x82045718 || Load32(base, d) == 0x82028F98) continue;  // (and the four-button popup of the same screen)
      const uint32_t array = Load32(base, d + 0x18), count = Load32(base, d + 0x1C), focus = Load32(base, d + 0x68);
      bool holds_focus = false;
      if (PlausibleGuestPointer(focus) && Readable(base + focus + 0x14, 1) && (base[focus + 0x14] & 0x40)) {
        for (uint32_t i = 0; i < count && !holds_focus; ++i) holds_focus = Load32(base, array + i * 4) == focus;
      }
      if (holds_focus) {
        dialog = d;
        break;
      }
    }
    // After EDIT COLOR is left, the list under it may no longer be in the focus history: it is the top of its own stack.
    if (!dialog && rows_left_over) {
      for (auto [list, d] : AcfaAllDialogs()) {
        if (!PlausibleGuestPointer(list) || !live(d) || Load32(base, d) != 0x82023E20) continue;
        const uint32_t n = Load32(base, list + 0x84);
        if (n > 0 && n <= 32 && Load32(base, list + 4 + (n - 1) * 4) == d) dialog = d;
      }
    }
  }
  // The STABILIZER page's part window is a dialog of its own (82044A98) whose buttons take the focus when an option is flipped:
  // the page itself (82044628, whose rows the mouse works on) is the one in the focus history that still holds its rows.
  // (Not for the part window of X on the other pages (its SELL button, id 0x44C): it is a dialog of the same kind, and it is the one the mouse
  // works on there; the redirect sent the mouse to an old menu dialog and the window's buttons did nothing. Found by the menu test suite.)
  bool sell_window = false;
  if (dialog != 0 && Load32(base, dialog) == 0x82044A98) {
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr) && !sell_window; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      sell_window = PlausibleGuestPointer(c) && Load32(base, c) == kButtonVtable && Load32(base, c + 4) == 0x44C && (base[c + 0x14] & 0x40) != 0;
    }
  }
  if (dialog != 0 && Load32(base, dialog) == 0x82044A98 && !sell_window) {
    uint32_t recent[4];
    {
      std::lock_guard<std::mutex> lock(g_focus_mutex);
      std::memcpy(recent, g_focus_dialogs, sizeof(recent));
    }
    uint32_t found = 0;
    for (uint32_t d : recent)
      if (!found && live(d) && Load32(base, d) == 0x82044628) found = d;
    for (auto [list, d] : AcfaAllDialogs())
      if (!found && live(d) && Load32(base, d) == 0x82044628) found = d;
    // (the focus history loses the page once a prompt has been answered, so the last one seen is kept)
    if (!found && live(g_last_stab_page) && Load32(base, g_last_stab_page) == 0x82044628) found = g_last_stab_page;
    if (found) dialog = found;
  }
  if (dialog != 0 && Load32(base, dialog) == 0x82044628) g_last_stab_page = dialog;
  if (REXCVAR_GET(acfa_log_mouse_menu)) {  // (diagnostic: which dialog the pointer is matched against)
    static uint32_t last_used = 1;
    if (last_used != dialog) {
      last_used = dialog;
      REXLOG_INFO("[acfa] mouse menu: working on {:08X} vtable {:08X}", dialog, dialog ? Load32(base, dialog) : 0);
    }
  }
  const bool open = dialog != 0 && PlausibleGuestPointer(Load32(base, dialog));
  if (open != g_menu_open.load()) {
    g_menu_open = open;
    // The keyboard emulation hides and locks the pointer while it looks around; in a menu it must be free.
    rex::input::mnk::SetMouseLookActive(!open);
    if (!open) {
      g_left_clicks = g_right_clicks = 0;
      g_wheel = 0;
    }
  }
  if (!open) return;

  // The registers belong to the caller (the router hook): keep them.
  const uint64_t r3 = ctx.r3.u64, r4 = ctx.r4.u64, r5 = ctx.r5.u64, lr = ctx.lr, r6 = ctx.r6.u64;
  struct Restore {
    PPCContext& ctx;
    uint64_t r3, r4, r5, r6, lr;
    ~Restore() {
      ctx.r3.u64 = r3;
      ctx.r4.u64 = r4;
      ctx.r5.u64 = r5;
      ctx.r6.u64 = r6;
      ctx.lr = lr;
    }
  } restore{ctx, r3, r4, r5, r6, lr};

  const auto [w, h] = g_window_size();
  if (w == 0 || h == 0) return;
  // The pointer's clicks and movement are taken once, before its position is read, and every check below works from that: one
  // that arrived part way through the checks was missed by the screen's own handlers and then swallowed as a click on nothing (or a
  // hover at the old place). What is not used by the time the function returns early is put back for the next pass.
  struct PointerInput {
    int clicks = g_left_clicks.exchange(0);
    bool moved = g_moved.exchange(false);
    ~PointerInput() {
      if (clicks) g_left_clicks += clicks;
      if (moved) g_moved = true;
    }
  } input;
  const float scale = std::min(float(w) / kMenuWidth, float(h) / kMenuHeight);
  const float ox = (float(w) - kMenuWidth * scale) * 0.5f, oy = (float(h) - kMenuHeight * scale) * 0.5f;
  const float mx = (float(g_x.load()) - ox) / scale, my = (float(g_y.load()) - oy) / scale;
  const bool inside = g_x.load() >= 0 && mx >= 0 && my >= 0 && mx <= kMenuWidth && my <= kMenuHeight;

  // The assembly screen's part picker has left and right arrows that are drawings, not controls. The screen is
  // recognised by its six page buttons (ids 424 to 429); the picker sits at the bottom middle.
  static int garage = 0;  // cached per dialog: 1 yes, -1 no
  static uint32_t garage_dialog = 0;
  if (garage_dialog != dialog) {
    garage_dialog = dialog;
    garage = -1;
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 400; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x424) garage = 1;
    }
  }
  // Once an empty slot is selected the game focuses a small dialog (the part picker) instead of the screen, so the screen's
  // own dialog is remembered; it counts while it still looks live and its page button (id 424) is still shown.
  static uint32_t garage_screen = 0;
  if (garage == 1) garage_screen = dialog;
  uint32_t gd = garage_screen;
  if (gd != 0) {
    bool shown = false;
    if (live(gd)) {
      const uint32_t arr = Load32(base, gd + 0x18), cnt = Load32(base, gd + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 400 && !shown; ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        shown = PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x424 && (base[c + 0x14] & 0x40);
      }
    }
    if (!shown) gd = garage_screen = 0;
  }
  // The dialog tracker keeps dialogs whose close it missed (a prompt closed by NO, say) above the screen, and the screen's own
  // dialog may then never be the top one; look for it among all the tracked dialogs: one that is alive and shows its page
  // button 424. (Found by the menu test suite: after a trip out of the assembly screen and back in, the part picker's arrows
  // and the picture did nothing.)
  if (gd == 0) {
    for (auto [list, d] : AcfaAllDialogs()) {
      if (!live(d)) continue;
      const uint32_t arr = Load32(base, d + 0x18), cnt = Load32(base, d + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 400; ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x424 && (base[c + 0x14] & 0x40)) {
          gd = garage_screen = d;
          break;
        }
      }
      if (gd != 0) break;
    }
  }
  // The slot rows of the BASE, BOOSTER and WEAPON pages are real buttons (ids 1000 and up, and the ">>NEXT PAGE" row 1050) in
  // a dialog of their own (vtable 82023220), one per page, which the game focuses with its own focus call. While the
  // garage screen is up and nothing like a prompt is on top, that dialog is the one the mouse works on: hover focuses the
  // row under the pointer at once and a click presses it, as everywhere else.
  constexpr uint32_t kPageDialogVtable = 0x82023220;
  // (Not while a window with buttons of its own is up, like the part's SELL / DISPLAY window on X: then the mouse is for that.)
  const bool nothing_open = AcfaTopDialog(base) == 0;
  bool window_with_buttons = false;
  const uint32_t wb_dialog = dialog;
  // (The dialog tracker may hand over the page's own dialog as the top one, after a trip out of the screen and back in: the rows
  // of the page are not a window of their own, so that one does not count.)
  uint32_t own_page_dialog = 0;
  {
    const uint32_t scene_obj = g_garage_scene.load();
    if (PlausibleGuestPointer(scene_obj) && Load32(base, scene_obj) == 0x820234A0 && Load32(base, scene_obj + 0xAA0) < 6) {
      const uint32_t page = Load32(base, scene_obj + 0xAA4 + Load32(base, scene_obj + 0xAA0) * 4);
      own_page_dialog = PlausibleGuestPointer(page) ? Load32(base, page + 4) : 0;
    }
  }
  if (!nothing_open && gd != 0 && dialog != 0 && dialog != gd && dialog != own_page_dialog) {
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 400 && !window_with_buttons && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      window_with_buttons = PlausibleGuestPointer(c) && Load32(base, c) == kButtonVtable && Load32(base, c + 4) != 0xFFFFFFFFu &&
                            (base[c + 0x14] & 0x40) != 0;
    }
  }
  // (When no dialog is open at all, a page-type dialog picked from the focus history may be a closed one, a popup that has just
  // gone, so the page's own dialog is taken then too.)
  if (gd != 0 && dialog != 0 && !window_with_buttons && Load32(base, dialog) != kPromptVtable &&
      (Load32(base, dialog) != kPageDialogVtable || nothing_open)) {
    const uint32_t scene_obj = g_garage_scene.load();
    if (PlausibleGuestPointer(scene_obj) && Load32(base, scene_obj) == 0x820234A0) {
      const uint32_t page_no = Load32(base, scene_obj + 0xAA0);
      if (page_no < 6) {
        const uint32_t page = Load32(base, scene_obj + 0xAA4 + page_no * 4);
        const uint32_t page_dialog = PlausibleGuestPointer(page) ? Load32(base, page + 4) : 0;  // the page object points to its dialog
        // (BASE, BOOSTER, WEAPON and FINISH are 82023220 dialogs, and TUNE one of 82023E20. STABILIZER's page dialog holds its
        // buttons in four columns, a strip scrolled by the group selector: its screen is another dialog, found as usual.)
        if (PlausibleGuestPointer(page_dialog) && live(page_dialog) &&
            (Load32(base, page_dialog) == kPageDialogVtable || (Load32(base, page_dialog) == 0x82023E20 && page_no == 4)))
          dialog = page_dialog;
      }
    }
  }
  // Buttons that keep no rectangle of their own (the STABILIZER and TUNE pages' rows, among others) answer the game's
  // rectangle request, the same call it makes to move its highlight to them: screen positions in menu space.
  g_extra_rects.clear();
  {
    static uint32_t rect_buf = 0;
    if (!rect_buf) {
      ctx.r3.u64 = 0x40;
      ctx.r4.u64 = 0;
      ctx.r5.u64 = 0;
      sub_821F6198(ctx, base);
      rect_buf = ctx.r3.u32;
    }
    std::string button_list;  // (for the menu test suite: every visible button of the dialog the mouse works on, with its rectangle)
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; rect_buf && i < cnt && i < 200 && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (!PlausibleGuestPointer(c) || Load32(base, c) != kButtonVtable || Load32(base, c + 4) == 0xFFFFFFFFu ||
          !(base[c + 0x14] & 0x40))
        continue;
      float l, t, r, b;
      const bool has_rect = ControlRect(base, c, l, t, r, b);
      // (A popup that opens beside a button, like the SPLIT-SCREEN MAP and TIME selectors, keeps rectangles relative to the
      // button; the game's own answer is in screen places, so it wins when the two differ by a lot.)
      const float own_l = l, own_t = t, own_r = r, own_b = b;
      ctx.r3.u64 = rect_buf;
      ctx.r4.u64 = c;
      sub_824A81C0(ctx, base);
      l = LoadFloat(base, rect_buf);
      t = LoadFloat(base, rect_buf + 4);
      r = LoadFloat(base, rect_buf + 8);
      b = LoadFloat(base, rect_buf + 12);
      const bool game_rect_ok = r - l > 20.0f && b - t > 10.0f && l >= 0 && t >= 0 && r <= kMenuWidth && b <= kMenuHeight;
      if (REXCVAR_GET(acfa_log_state) && (game_rect_ok || has_rect)) {
        const float bl = game_rect_ok ? l : own_l, bt = game_rect_ok ? t : own_t;
        button_list += fmt::format(" {:X}@{:.0f},{:.0f},{:.0f},{:.0f}", Load32(base, c + 4), bl, bt, game_rect_ok ? r : bl + (own_r - own_l), game_rect_ok ? b : bt + (own_b - own_t));
      }
      if (r - l > 20.0f && b - t > 10.0f && l >= 0 && t >= 0 && r <= kMenuWidth && b <= kMenuHeight &&
          (!has_rect || std::abs(l - own_l) > 30.0f || std::abs(t - own_t) > 30.0f))
        g_extra_rects.push_back({c, Load32(base, c + 4), l, t, r, b});
    }
    if (REXCVAR_GET(acfa_log_state)) {
      static std::string last_buttons;
      static uint32_t last_dialog_vt = 0;
      const uint32_t vt = Load32(base, dialog);
      if (button_list != last_buttons || vt != last_dialog_vt) {
        last_buttons = button_list;
        last_dialog_vt = vt;
        REXLOG_INFO("[acfa] buttons: dialog_vtable={:08X}{}", vt, button_list.empty() ? " (none)" : button_list);
        if (REXCVAR_GET(acfa_log_mouse_menu) && getenv("ACFA_DUMP_CONTROLS")) {  // (diagnostic: every control of the dialog, to find a list's fields)
          const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
          for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr); ++i) {
            const uint32_t cc = Load32(base, arr + i * 4);
            if (!PlausibleGuestPointer(cc)) continue;
            if ((Load32(base, cc + 4) >= 0x1770 && Load32(base, cc + 4) <= 0x1780) || (Load32(base, cc + 4) >= 0x2F00 && Load32(base, cc + 4) <= 0x2F10)) {
              std::string words;
              for (uint32_t w = 0x28; w < 0xC0; w += 4) words += fmt::format("{:X}:{:X} ", w, Load32(base, cc + w));
              REXLOG_INFO("[acfa] control words {:08X}: {}", cc, words);
            }
            REXLOG_INFO("[acfa] control #{} {:08X} vt {:08X} id {:X} flags {:02X} +34 {} +38 {} +40 {} r54 {:.0f},{:.0f},{:.0f},{:.0f} rE0 {:.0f},{:.0f},{:.0f},{:.0f} rE8 {:.0f},{:.0f},{:.0f},{:.0f}", i, cc,
                        Load32(base, cc), Load32(base, cc + 4), base[cc + 0x14], Load32(base, cc + 0x34), Load32(base, cc + 0x38), Load32(base, cc + 0x40),
                        LoadFloat(base, cc + 0x54), LoadFloat(base, cc + 0x58), LoadFloat(base, cc + 0x5C), LoadFloat(base, cc + 0x60),
                        LoadFloat(base, cc + 0xE0), LoadFloat(base, cc + 0xE4), LoadFloat(base, cc + 0xE8), LoadFloat(base, cc + 0xEC),
                        LoadFloat(base, cc + 0xE8), LoadFloat(base, cc + 0xEC), LoadFloat(base, cc + 0xF0), LoadFloat(base, cc + 0xF4));
          }
        }
      }
    }
  }
  // The part window on X has its own arrows (beside the part's picture) that flip to the category's previous / next part.
  // (Not the tuning panel, which is a window with buttons too: its second bar sits in that place.)
  // (Nor a prompt over the garage, like "Discard tuning adjustments?": its OK button sits in that zone.)
  if (window_with_buttons && Load32(base, dialog) != 0x82023270 && Load32(base, dialog) != kPromptVtable && inside && input.clicks > 0 && my >= 362.0f && my <= 412.0f) {
    const bool on_left = mx >= 226.0f && mx <= 266.0f, on_right = mx >= 510.0f && mx <= 550.0f;
    if (on_left || on_right) {
      input.clicks = 0;
      KeyToDialog(ctx, base, dialog, on_right ? kKeyRight : kKeyLeft);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: part window arrow {}", on_right ? "right" : "left");
    }
  }
  if (gd != 0 && !window_with_buttons && inside && my >= 505.0f && my <= 570.0f) {
    const bool on_left = mx >= 393.0f && mx <= 440.0f, on_right = mx >= 670.0f && mx <= 717.0f;
    if ((on_left || on_right) && input.clicks > 0) {
      input.clicks = 0;
      if (!RootKey(ctx, base, on_right ? kKeyRight : kKeyLeft)) QueueKey(on_right ? kKeyRight : kKeyLeft);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: part picker arrow {}", on_right ? "right" : "left");
    }
  }
  // A click on the part picker's picture equips the part shown (A on the pad), on the BASE, BOOSTER and WEAPON pages (the slot's row does the same).
  if (gd != 0 && !window_with_buttons && inside && input.clicks > 0 && mx >= 445.0f && mx <= 665.0f && my >= 412.0f && my <= 662.0f) {
    const uint32_t scene_obj = g_garage_scene.load();
    if (PlausibleGuestPointer(scene_obj) && Load32(base, scene_obj) == 0x820234A0 && Load32(base, scene_obj + 0xAA0) <= 2) {
      // What A does here: the page's focused slot button is pressed through its owner (the same call as a click on the row;
      // a {0x180, A} message sent to the root asks "Apply changes to schematic?" instead).
      const uint32_t page = Load32(base, scene_obj + 0xAA4 + Load32(base, scene_obj + 0xAA0) * 4);
      const uint32_t page_dialog = PlausibleGuestPointer(page) ? Load32(base, page + 4) : 0;
      const uint32_t fc = PlausibleGuestPointer(page_dialog) ? Load32(base, page_dialog + 0x68) : 0;
      if (PlausibleGuestPointer(fc) && Load32(base, fc) == kButtonVtable && PlausibleGuestPointer(Load32(base, fc + 0xC))) {
        input.clicks = 0;
        ctx.r3.u64 = Load32(base, fc + 0xC);
        ctx.r4.u64 = Load32(base, fc + 4);
        __imp__sub_824A4D68(ctx, base);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: part picker picture -> pressed slot button {:X}", Load32(base, fc + 4));
      }
    }
  }
  // The slot column (HEAD, CORE, ARMS, LEGS, FCS, GENERATOR, then BOOSTER) is drawn by the screen, not made of controls.
  // Two words in the dialog's memory hold the selected slot; hovering a row moves it with the pad's own up and down
  // presses and a click presses it, as with the lists.
  // The assembly screen has six pages (BASE, BOOSTER, WEAPON, STABILIZER, TUNE, FINISH; LB and RB turn them).
  if (gd != 0 && inside) {
    // The arrows beside the page's name turn the page, as LB and RB do.
    if (my >= 108.0f && my <= 148.0f && input.clicks > 0) {
      const bool left_arrow = mx >= 100.0f && mx <= 145.0f, right_arrow = mx >= 272.0f && mx <= 318.0f;
      if (left_arrow || right_arrow) {
        input.clicks = 0;
        TurnGaragePage(ctx, base, gd, right_arrow ? 1 : -1);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: page arrow {}", right_arrow ? "right" : "left");
      }
    }
    // The six dots after the name go to their page (the buttons 0x424 to 0x429 are drawn there, but the screen's dialog is not the
    // one the mouse works on, so the click is taken here).
    if (my >= 116.0f && my <= 142.0f && mx >= 356.0f && input.clicks > 0) {
      const int dot = int((mx - 356.0f) / 63.0f);
      if (dot >= 0 && dot <= 5 && std::abs(mx - (371.5f + 63.0f * dot)) <= 16.0f) {
        input.clicks = 0;
        TurnGaragePage(ctx, base, gd, 0, dot);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: page dot {}", dot);
      }
    }
  }
  // The PRESS START BUTTON screen is the title dialog with its three buttons hidden: a click presses START.
  {
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    bool has_title = false, title_visible = false;
    for (uint32_t i = 0; i < cnt && i < 400; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x1F4) {
        has_title = true;
        title_visible = (base[c + 0x14] & 0x40) != 0;
      }
    }
    if (has_title && !title_visible && input.clicks > 0) {
      input.clicks = 0;
      g_press_start = true;
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: click on the title screen -> START");
    }
  }
  // The mission menu (recognised by its buttons, ids BC2 to BC4) is run by a scene object that keeps which pane has the
  // input in a mode word (+0x11C: 1 the buttons on the right, 0 the mission list), and switches it with the game's own
  // sub_823A6240(scene, direction) (0 = Left, into the list; 1 = Right, back to the buttons). The scene is the object
  // whose +0x110 is the dialog. The mission list is not made of controls, so its row is a hotspot.
  uint32_t scene = 0;
  {
    static uint32_t cached_dialog = 0, cached_scene = 0;
    static bool mission_menu = false;
    if (cached_dialog != dialog) {
      cached_dialog = dialog;
      cached_scene = 0;
      mission_menu = false;
      const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 400; ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0xBC2) mission_menu = true;
      }
    }
    // A scene that no longer points at the dialog is stale (the menu was left and entered again): look for it again.
    if (cached_scene && Load32(base, cached_scene + 0x110) != dialog) cached_scene = 0;
    if (mission_menu && !cached_scene) {
      // The scene points at the dialog only once it has set itself up, so look again until it does.
      static auto last_scan = std::chrono::steady_clock::now() - std::chrono::seconds(1);
      if (std::chrono::steady_clock::now() - last_scan > std::chrono::milliseconds(150)) {
        last_scan = std::chrono::steady_clock::now();
        // Objects are 16-byte aligned; the scene can be anywhere in the heap (about 1.6 MB from the dialog on a fresh launch).
        for (uint32_t a = 0x83000000; a < 0x88000000 && !cached_scene; a += 16) {
          if (Load32(base, a + 0x110) == dialog && Load32(base, a + 0x11C) <= 1 &&
              PlausibleGuestPointer(Load32(base, a + 0x104)) && PlausibleGuestPointer(Load32(base, a + 0x108)))
            cached_scene = a;
        }
        if (cached_scene && REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: mission scene {:08X}", cached_scene);
      }
    }
    scene = mission_menu ? cached_scene : 0;
  }
  auto set_pane = [&](uint32_t direction) {  // 0: the list, 1: the buttons
    const uint32_t mode = Load32(base, scene + 0x11C);
    if (mode == (direction == 0 ? 0u : 1u)) return;
    ctx.r3.u64 = scene;
    ctx.r4.u64 = direction;
    __imp__sub_823A6240(ctx, base);
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: mission pane -> {}", direction == 0 ? "list" : "buttons");
  };
  // The title plate's arrows (MISSION LIST and the chapter pages) are what LB and RB do: the game's key map turns those into the
  // commands 0x81B3 (previous) and 0x81B4 (next) for the object at 87C93C10 (vtable 82036638), which they are sent to here.
  if (scene && inside && input.clicks > 0 && my >= 55.0f && my <= 95.0f) {
    const bool prev = mx >= 70.0f && mx <= 135.0f, next = (mx >= 495.0f && mx <= 560.0f) || (mx >= 600.0f && mx <= 675.0f);
    if ((prev || next) && Load32(base, 0x87C93C10) == 0x82036638) {
      input.clicks = 0;
      set_pane(0);
      ctx.r3.u64 = 0x87C93C10;
      ctx.r4.u64 = prev ? 0x81B3 : 0x81B4;
      ctx.r5.u64 = ctx.r6.u64 = ctx.r7.u64 = 0;
      ctx.lr = 0;
      (rex::runtime::ResolveIndirectFunction(Load32(base, Load32(base, 0x87C93C10) + 8)))(ctx, base);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: mission title arrow {}", prev ? "previous" : "next");
      if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] mission page: {} (scene +0x12C {}, selected {})", Load32(base, scene + 0x12C) ? "MISSION LIST" : "chapter", Load32(base, scene + 0x12C), Load32(base, scene + 0x188));
    }
  }
  // CONTROLLER CONFIGURATION (dialog 82049078) and KEYBOARD CONFIGURATION (82030B98): the category selector (MOVE, SIGHT, ...) between its two arrows is what LB and RB step.
  // Found by the menu test suite: a click on its arrows did nothing.
  bool group_selector_screen = dialog != 0 && Load32(base, dialog) == 0x82049078;
  if (!group_selector_screen && dialog != 0 && Load32(base, dialog) == 0x82030B98) {  // KEYBOARD CONFIGURATION: rows 0x2441 and up (the REGULATIONS screen has none)
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 400 && PlausibleGuestPointer(arr) && !group_selector_screen; ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      group_selector_screen = PlausibleGuestPointer(c) && Load32(base, c) == kButtonVtable && Load32(base, c + 4) == 0x2441;
    }
  }
  if (group_selector_screen && inside && input.clicks > 0 && mx >= 277.0f && mx <= 487.0f && my >= 161.0f && my <= 195.0f) {
    input.clicks = 0;
    const bool next = mx >= 382.0f;
    QueueKey(next ? kKeyRB : kKeyLB);
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: controller configuration category {}", next ? "next" : "previous");
  }
  static bool pending_hover = false;
  if (input.moved) pending_hover = true;
  if (const uint32_t cl = ChapterList(base, scene)) {
    const int32_t shown = int32_t(Load32(base, cl + 0x38)), total = int32_t(Load32(base, cl + 0x3C)), first = std::max(int32_t(Load32(base, cl + 0x40)), 0);
    const int row = int(std::floor((my - 189.0f) / 110.0f));
    if (inside && mx >= 703.0f && mx <= 993.0f && my >= 189.0f && row >= 0 && row < shown && first + row < total) {
      const int32_t index = first + row;
      const bool click = input.clicks > 0;
      if (click || pending_hover) {
        pending_hover = false;
        set_pane(0);
        if (int32_t(Load32(base, cl + 0x34)) != index) {
          // The page's own key handler steps the selection (and the mission shown beside the list) one row per Down / Up.
          const uint32_t page = Load32(base, scene + 0x104);
          for (int k = 0; k < 20 && int32_t(Load32(base, cl + 0x34)) != index; ++k)
            CallKeyHandler(ctx, base, page, int32_t(Load32(base, cl + 0x34)) < index ? kKeyDown : kKeyUp);
          MouseSelected(cl + 0x30, index, first);
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: chapter list row {} (first {}, of {}) selected", index, first, total);
        }
      }
      if (click) {
        input.clicks = 0;
        ClearPendingKeys();
        SendRootCommand(ctx, base, 0x81B1);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: chapter list row {} clicked", index);
      }
    }
  }
  // The MISSION LIST: a grid of picture tiles (three to a row, the first row holding one) that are no controls, so the pointer is
  // matched to them by place. The grid object (scene + 0x108 + 0x138) keeps the selected index at +0x34 (3 * row + column) and the
  // game's own sub_8238A280(grid, index) sets it; the wrapper's column / row / first row (+0x188, +0x18C, +0x1BC) follow.
  {
    const uint32_t lo = scene ? Load32(base, scene + 0x108) : 0;
    const bool grid = PlausibleGuestPointer(lo) && Load32(base, lo + 0x198) == 3 && Load32(base, lo + 0x19C) == 3 &&
                      Load32(base, lo + 0x1B4) == 4 && Load32(base, scene + 0x12C) == 1;
    if (grid) {
      const uint32_t top = Load32(base, lo + 0x1BC), inner = Load32(base, lo + 0x138);
      int col = -1, srow = -1;
      if (top <= 100 && PlausibleGuestPointer(inner) && inside && mx >= 114.0f && mx <= 964.0f && my >= 153.0f && my <= 524.0f) {
        col = int((mx - 114.0f) / 290.0f);
        srow = int((my - 153.0f) / 96.0f);
        if ((mx - 114.0f) - 290.0f * col > 270.0f || (my - 153.0f) - 96.0f * srow > 82.0f) col = srow = -1;
      }
      if (col >= 0 && srow >= 0) {
        const int row = int(top) + srow, idx = 3 * row + col, count = int(Load32(base, inner + 0x30));
        const bool valid = idx < count && (row > 0 || col == 0);
        static float last_mx = -1000, last_my = -1000;
        bool pointer_moved = std::abs(mx - last_mx) > 3.0f || std::abs(my - last_my) > 3.0f;
        // Once the wheel has stopped, the tile under the resting pointer is selected, as a movement of the pointer would.
        static int64_t handled_wheel = 0;
        const int64_t wheel_at = g_wheel_ms.load();
        const int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (wheel_at != handled_wheel && now_ms - wheel_at > 300) {
          handled_wheel = wheel_at;
          pointer_moved = true;
        }
        const bool clicking = input.clicks > 0;
        if (valid && (pointer_moved || clicking)) {
          last_mx = mx;
          last_my = my;
          set_pane(0);
          if (int(Load32(base, inner + 0x34)) != idx) {
            ctx.r3.u64 = inner;
            ctx.r4.u64 = uint32_t(idx);
            __imp__sub_8238A280(ctx, base);
            MouseSelected(inner + 0x5C, int32_t(Load32(base, inner + 0x5C + 4)), int32_t(Load32(base, inner + 0x5C + 0x10)));
          }
          if (clicking) {  // the press: the grid tells its owner it was chosen (what A on it does)
            SendRootCommand(ctx, base, 0x81B1);
          }
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: mission tile {} {}", idx, clicking ? "clicked" : "selected");
        }
        if (clicking) input.clicks = 0;
      }
    }
  }
  // PAINT's PALLET page: a grid of 36 colour tiles (12 across, 3 down; 1 / 4 pages) in the panel the edit-colour dialog keeps at +0x140.
  // The panel holds a list object at +0x150 like the colour sets' (+0x30 count, +0x34 selected = 12 * row + column); the game's
  // sub_8238A280(list, index) selects a tile. Tiles are 45 apart from (148, 549) (their centres) in menu space, about 28 square.
  if (Load32(base, dialog) == 0x82023FD0 && Load32(base, dialog + 0x148) == 2) {
    const uint32_t pan = Load32(base, dialog + 0x140), list = pan + 0x150;
    if (PlausibleGuestPointer(pan) && Load32(base, list + 0x30) == 36 && Load32(base, list + 0x48) == 12) {
      int col = -1, row_hit = -1;
      const float gx = 134.0f, gy = 535.0f;
      if (inside && mx >= gx && my >= gy) {
        const float fx = (mx - gx) / 45.0f, fy = (my - gy) / 35.0f;
        col = int(fx); row_hit = int(fy);
        if (col > 11 || row_hit > 2 || (fx - col) > 0.66f || (fy - row_hit) > 0.8f) col = row_hit = -1;
      }
      if (inside && input.clicks > 0 && mx >= 380.0f && mx <= 410.0f && ((my >= 514.0f && my <= 530.0f) || (my >= 641.0f && my <= 657.0f))) {
        input.clicks = 0;
        PalettePage(ctx, base, dialog, my < 580.0f);
      }
      if (col >= 0 && row_hit >= 0) {
        static float last_px = -1000, last_py = -1000;
        const bool clicking = input.clicks > 0;
        const bool pm = std::abs(mx - last_px) > 3.0f || std::abs(my - last_py) > 3.0f;
        const int idx = 12 * row_hit + col;
        if (pm || clicking) {
          last_px = mx; last_py = my;
          // The focus goes into the palette the way A on the mode row takes it there (that is a press of the PALLET tab's control).
          {
            const uint32_t df = Load32(base, dialog + 0x68);
            if (PlausibleGuestPointer(df) && Load32(base, df + 4) >= 0x1FD6 && Load32(base, df + 4) <= 0x1FD8) {
              SendRootCommand(ctx, base, 0x8354);  // what A on the mode row sends: the focus goes into the palette
            }
          }
          if (int(Load32(base, list + 0x34)) != idx) {
            ctx.r3.u64 = list;
            ctx.r4.u64 = uint32_t(idx);
            __imp__sub_8238A280(ctx, base);
          }
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: palette tile {} {}", idx, clicking ? "clicked" : "selected");
        }
        if (clicking) {
          input.clicks = 0;
          SendRootCommand(ctx, base, 0x8357);  // what A on a palette tile sends: the colour is taken

        }
      }
    }
  }
  // The image list's tiles: hover selects the tile under the pointer (the game's own set-selection call), a click presses it.
  if (const uint32_t il = ImageList(base, dialog)) {
    const int32_t shown = int32_t(Load32(base, il + 0x38)), total = int32_t(Load32(base, il + 0x3C)), first = std::max(int32_t(Load32(base, il + 0x40)), 0);
    // The arrows above and below the tiles (drawings): a click steps the selection one tile, as Up and Down do. Found by the menu test suite.
    if (inside && input.clicks > 0 && mx >= 176.0f && mx <= 226.0f && ((my >= 206.0f && my <= 234.0f) || (my >= 634.0f && my <= 662.0f))) {
      input.clicks = 0;
      const bool up = my < 400.0f;
      QueueKey(up ? kKeyUp : kKeyDown);
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: image list arrow {}", up ? "up" : "down");
    }
    const int row = int(std::floor((my - 238.0f) / 100.0f));
    if (inside && mx >= 162.0f && mx <= 243.0f && my >= 238.0f && row >= 0 && row < shown && (my - 238.0f) - 100.0f * row <= 82.0f && first + row < total) {
      const int32_t index = first + row;
      static float lx = -1000, ly = -1000;
      const bool pm = std::abs(mx - lx) > 3.0f || std::abs(my - ly) > 3.0f;
      const bool click = input.clicks > 0;
      if (pm || click) {
        lx = mx; ly = my;
        if (int32_t(Load32(base, il + 0x34)) != index) {
          Store32(base, il + 0x34, uint32_t(index));  // (as the other scroll lists' rows: the game's set call does not suit this list)
          MouseSelected(il + 0x30, index, first);
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: image tile {} selected", index);
        }
      }
      if (click) {
        input.clicks = 0;
        {
          uint32_t sc = g_image_scene.load();
          if (sc && Load32(base, sc) != 0x82028090u) sc = 0;
          for (uint32_t a2 = (il > 0x40000 ? il - 0x40000 : il) & ~15u; a2 < il + 0x40000 && !sc; a2 += 16) if (Load32(base, a2) == 0x82028090u) sc = a2;
          if (sc) Store32(base, sc + 0x30, 1);  // the scene's "open the tile menu" request, which its update takes (what A sets)
          else QueueKey(kKeyConfirm);
        }
      }
    }
  }
  // The SELECT IMAGE grid: tiles 80 apart, the first tile's top left at (194, 175) in menu space (its middle is (227, 208)), 66 square, 73 between rows.
  // (The tile areas began at the first tile's middle until the menu test suite hovered a tile's left half and got the tile before it.) Hover selects the tile (the game's own
  // set-selection call, which also scrolls to it), the wheel moves the selection a row, a click presses it.
  if (const uint32_t ig = ImageGrid(base, dialog)) {
    int col = -1, rw = -1;
    if (inside && mx >= 194.0f && my >= 175.0f) {
      const float fx = (mx - 194.0f) / 80.0f, fy = (my - 175.0f) / 73.0f;
      col = int(fx); rw = int(fy);
      if (col > 5 || rw > 5 || (fx - col) > 0.83f || (fy - rw) > 0.9f) col = rw = -1;
    }
    const int first = int(Load32(base, ig + 0x6C));
    static float gx = -1000, gy = -1000;
    // The arrows above and below the grid (drawings): a click moves the selection a row, as the wheel does. Found by the menu test suite.
    if (inside && input.clicks > 0 && mx >= 406.0f && mx <= 452.0f && ((my >= 138.0f && my <= 168.0f) || (my >= 614.0f && my <= 644.0f))) {
      input.clicks = 0;
      const bool up = my < 400.0f;
      const int cur = int(Load32(base, ig + 0x34)), cnt2 = int(Load32(base, ig + 0x30));
      const int tgt = std::clamp(cur + (up ? -6 : 6), 0, std::max(cnt2 - 1, 0));
      if (tgt != cur) { ctx.r3.u64 = ig; ctx.r4.u64 = uint32_t(tgt); __imp__sub_8238A280(ctx, base); }
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: image grid arrow {} (tile {} -> {})", up ? "up" : "down", cur, tgt);
    }
    if (col >= 0 && rw >= 0) {
      const bool click = input.clicks > 0;
      const bool pm = std::abs(mx - gx) > 3.0f || std::abs(my - gy) > 3.0f;
      const int idx = (first + rw) * 6 + col;
      if (pm || click) {
        gx = mx; gy = my;
        if (int(Load32(base, ig + 0x34)) != idx) {
          ctx.r3.u64 = ig;
          ctx.r4.u64 = uint32_t(idx);
          __imp__sub_8238A280(ctx, base);
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: image grid tile {} selected", idx);
        }
      }
      if (click) {
        input.clicks = 0;
        SendKey(ctx, base, Load32(base, ig + 0xC), kKeyConfirm);  // (A as a key to the grid's owner)
      }
    }
  }
  // The image editor's LAYERS list (dialog 82046140): a list object (vtable 82045E30, id 2EF4) that is no control of the dialog's array, found by its
  // vtable near the dialog; +0x34 is the selected layer, +0x38 the rows shown (4), +0x3C the layers, +0x40 the first shown. The rows are a number
  // and a tile, 82 tall every 100 from y 238, x 120 to 244. Hover selects the layer (the selection is stored, as the other lists do), a click presses it.
  if (dialog != 0 && Load32(base, dialog) == 0x82046140) {
    static uint32_t layers = 0, layers_for = 0;
    static std::chrono::steady_clock::time_point layers_search{};
    if (layers_for != dialog || (layers && Load32(base, layers) != 0x82045E30) || (!layers && std::chrono::steady_clock::now() - layers_search > std::chrono::milliseconds(300))) {
      layers_search = std::chrono::steady_clock::now();
      layers_for = dialog;
      layers = 0;
      for (uint32_t a = (dialog > 0x400000 ? dialog - 0x400000 : dialog) & ~15u; a < dialog + 0x400000 && !layers; a += 16)
        if (Load32(base, a) == 0x82045E30 && Load32(base, a + 4) == 0x2EF4 && Load32(base, a + 0x38) == 4) layers = a;
      // The list is allocated on its own and can be further from the dialog than that: then the whole heap, nearest first.
      const bool near_by = layers != 0;
      for (uint32_t a = 0x83000000, best = 0xFFFFFFFFu; !near_by && a < 0x88000000; a += 16) {
        if (Load32(base, a) != 0x82045E30 || Load32(base, a + 4) != 0x2EF4 || Load32(base, a + 0x38) != 4) continue;
        const uint32_t away = a > dialog ? a - dialog : dialog - a;
        if (away < best) { best = away; layers = a; }
      }
      // (So that a failure explains itself: also told when no list is found, once for each dialog.)
      static uint32_t told = 0, told_for = 0;
      if ((layers != told || dialog != told_for) && REXCVAR_GET(acfa_log_mouse_menu))
        REXLOG_INFO("[acfa] mouse menu: layer list {:08X} for dialog {:08X} ({}), shown {} layers {} first {}", layers, dialog, !layers ? "not found" : near_by ? "near it" : "far from it",
                    layers ? int(Load32(base, layers + 0x38)) : 0, layers ? int(Load32(base, layers + 0x3C)) : 0, layers ? int(Load32(base, layers + 0x40)) : 0);
      told = layers;
      told_for = dialog;
    }
    if (layers) {
      const int shown = int(Load32(base, layers + 0x38)), total = int(Load32(base, layers + 0x3C)), first = std::max(int(Load32(base, layers + 0x40)), 0);
      const int row = int(std::floor((my - 238.0f) / 100.0f));
      const bool on_row = inside && mx >= 120.0f && mx <= 244.0f && my >= 238.0f && row >= 0 && row < shown && (my - 238.0f) - 100.0f * row <= 82.0f;
      static int told_past = -1;  // (a row with no layer by the list's own count: told once, as a wrong list object would look like this)
      if (on_row && first + row >= total && told_past != first + row && REXCVAR_GET(acfa_log_mouse_menu)) {
        told_past = first + row;
        REXLOG_INFO("[acfa] mouse menu: layer row {} is past the {} layers of list {:08X}", row, total, layers);
      }
      if (on_row && first + row < total) {
        const int index = first + row;
        static float lyx = -1000, lyy = -1000;
        const bool pm = std::abs(mx - lyx) > 3.0f || std::abs(my - lyy) > 3.0f;
        const bool click = input.clicks > 0;
        if (pm || click) {
          lyx = mx; lyy = my;
          if (int(Load32(base, layers + 0x34)) != index) {
            Store32(base, layers + 0x34, uint32_t(index));
            MouseSelected(layers + 0x30, index, first);
            if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: list row {} (layer {}) selected", row, index);
          }
        }
        if (click) {
          input.clicks = 0;
          QueueKey(kKeyConfirm);
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: click on layer {}", index);
        }
      }
    }
  }
  // The SIMULATOR's ALL LINX DATA grid (dialog 820226C8, the Y view): its control (vtable 82022648, id 1773) is a grid of 4 columns whose
  // +0x30 is the tile count, +0x34 the selected tile, +0x48 the columns and +0x6C the first visible row (4 rows show); the tiles are 204 x 78
  // at (147, 183), 260 apart across and 85 down, in menu space. Hover selects the tile with the game's own set call, a click presses it.
  if (dialog != 0 && Load32(base, dialog) == 0x820226C8) {
    uint32_t grid = 0;
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c) == 0x82022648 && Load32(base, c + 0x48) == 4) grid = c;
    }
    int col = -1, rw = -1;
    if (grid && inside && mx >= 147.0f && my >= 183.0f) {
      const float fx = (mx - 147.0f) / 260.0f, fy = (my - 183.0f) / 85.0f;
      col = int(fx);
      rw = int(fy);
      if (col > 3 || rw > 3 || (fx - col) > 0.78f || (fy - rw) > 0.91f) col = rw = -1;
    }
    static float lgx = -1000, lgy = -1000;
    if (col >= 0 && rw >= 0) {
      const int idx = (int(Load32(base, grid + 0x6C)) + rw) * 4 + col;
      if (idx < int(Load32(base, grid + 0x30))) {
        const bool click = input.clicks > 0;
        const bool pm = std::abs(mx - lgx) > 3.0f || std::abs(my - lgy) > 3.0f;
        if (pm || click) {
          lgx = mx; lgy = my;
          if (int(Load32(base, grid + 0x34)) != idx) {
            ctx.r3.u64 = grid;
            ctx.r4.u64 = uint32_t(idx);
            __imp__sub_8238A280(ctx, base);
            if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: linx tile {} selected", idx);
          }
        }
        if (click) {
          input.clicks = 0;
          SendKey(ctx, base, dialog, kKeyConfirm);
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: click on linx tile {}", idx);
        }
      }
    }
  }
  // PAINT's SELECT COLOR SET page (dialog 82023F40): a grid of colour-set tiles (four to a row, four rows) that are no controls. The
  // dialog (0x2A8 bytes) keeps a pointer at +0x138 to a list object like the mission list's (count +0x30, selected index +0x34 = 4 * row + column,
  // column +0x38, row +0x3C, columns +0x48), and the game's sub_8238A280(list, index) sets it. The pointer is matched to a tile by
  // place; a click presses the page's A (see the press below).
  {
    const uint32_t set_list = ColorSetList(base, dialog);
    const bool grid = set_list != 0;
    if (grid) {
      int col = -1, row_hit = -1;
      if (inside && mx >= 126.0f && mx <= 664.0f && my >= 484.0f && my <= 634.0f) {
        col = int((mx - 126.0f) / 140.0f);
        row_hit = int((my - 484.0f) / 40.0f);
        if ((mx - 126.0f) - 140.0f * col > 118.0f || (my - 484.0f) - 40.0f * row_hit > 30.0f) col = row_hit = -1;
      }
      if (col >= 0 && row_hit >= 0) {
        static float last_mx = -1000, last_my = -1000;
        const bool pointer_moved = std::abs(mx - last_mx) > 3.0f || std::abs(my - last_my) > 3.0f;
        const bool clicking = input.clicks > 0;
        const int idx = 4 * row_hit + col;
        if (pointer_moved || clicking) {
          last_mx = mx;
          last_my = my;
          if (int(Load32(base, set_list + 0x34)) != idx) {
            ctx.r3.u64 = set_list;
            ctx.r4.u64 = uint32_t(idx);
            __imp__sub_8238A280(ctx, base);
          }
          if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: colour set tile {} {}", idx, clicking ? "clicked" : "selected");
        }
        if (clicking) {
          input.clicks = 0;
          SendRootCommand(ctx, base, 0x834A);
        }
      }
      // The two small arrows above and below the grid (they are drawings) turn the page, as the wheel does. Found by the menu test suite.
      if (inside && input.clicks > 0 && mx >= 372.0f && mx <= 420.0f && ((my >= 454.0f && my <= 482.0f) || (my >= 634.0f && my <= 662.0f))) {
        input.clicks = 0;
        const bool up = my < 560.0f;
        const int col = int(Load32(base, set_list + 0x38));
        ctx.r3.u64 = set_list;
        ctx.r4.u64 = uint32_t(up ? col : 12 + col);
        __imp__sub_8238A280(ctx, base);
        CallKeyHandler(ctx, base, dialog, up ? kKeyUp : kKeyDown);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: COLOR SET page arrow {}", up ? "up" : "down");
      }
    }
  }
  Hit hit;
  bool over = inside && HitTest(base, dialog, mx, my, hit);
  // The COPY dialog (82045718), once closed, can still look like the focused one, with the screen behind it not yet focused: when the
  // pointer hits nothing in it, the other dialogs the game knows of are tried, and the first with a control there is the one.
  // (The same for a SPLIT-SCREEN selector popup, 18 or 13 controls, that stays the top dialog after it has gone.)
  if (!over && inside && dialog != 0 && (Load32(base, dialog) == 0x82045718 ||
      (Load32(base, dialog) == 0x82044628 && (Load32(base, dialog + 0x1C) == 18 || Load32(base, dialog + 0x1C) == 13)))) {
    std::vector<uint32_t> others;
    {
      std::lock_guard<std::mutex> lock(g_focus_mutex);
      for (uint32_t d : g_focus_dialogs) others.push_back(d);
    }
    for (auto [list, d] : AcfaAllDialogs()) others.push_back(d);
    for (uint32_t d : others) {
      if (d == dialog || !live(d) || Load32(base, d) == kPromptVtable) continue;
      Hit h2;
      if (HitTest(base, d, mx, my, h2)) {
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: nothing under the pointer in {:08X}, using {:08X}", dialog, d);
        dialog = d;
        hit = h2;
        over = true;
        break;
      }
    }
  }
  const bool moved = std::exchange(input.moved, false);
  const uint32_t focused_control = Load32(base, dialog + 0x68);
  const uint32_t focused_id = PlausibleGuestPointer(focused_control) ? Load32(base, focused_control + 4) : 0xFFFFFFFFu;

  int left_clicks = std::exchange(input.clicks, 0);
  const int right_clicks = g_right_clicks.exchange(0);
  const int wheel = g_wheel.exchange(0);
  const bool log = REXCVAR_GET(acfa_log_mouse_menu);

  // Focuses a control: the game's own focus-by-id looks the id up and takes the first control that has it, but some windows
  // (the part's SELL / DISPLAY window on X) hold several controls with one id, the first not the visible one, so the control
  // the pointer found is handed over itself (the dialogs' set-focus function, the same one the pad's direction keys end in).
  auto focus = [&](uint32_t id, uint32_t control = 0) {
    ctx.r3.u64 = dialog;
    if (control != 0 && PlausibleGuestPointer(control)) {
      ctx.r4.u64 = control;
      sub_824A6C78(ctx, base);
    } else {
      ctx.r4.u64 = id;
      sub_824A6C08(ctx, base);
    }
  };

  // The tuning panel's bars (50 steps each, between a left and a right arrow): a click sets the bar to the step under the
  // pointer, holding the button and moving drags it, and a click on an arrow steps it by one. The game does the work
  // (see g_tune_cmd): it limits the change to the points left and redraws the numbers.
  {
    static int tune_bar = -1, tune_last = -1000;  // the bar a press started on while the button is held, and the step it was set to
    const uint32_t cmd = g_tune_cmd.load();
    const bool tune_panel = Load32(base, dialog) == 0x82023270 && PlausibleGuestPointer(cmd) && Load32(base, cmd) == 0x820231B0 &&
                            Load32(base, cmd + 0x10) == 3 && PlausibleGuestPointer(Load32(base, cmd + 0x18));
    if (!tune_panel || !g_left_down.load()) tune_bar = -1;
    if (tune_panel && inside) {
      struct Bar {
        float l, t, r, b;
      } bars[8];
      int n = 0;
      const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 200 && n < 8 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (!PlausibleGuestPointer(c) || Load32(base, c) != kPlainVtable || !(base[c + 0x14] & 0x40)) continue;
        const float l = LoadFloat(base, c + 0x54), t = LoadFloat(base, c + 0x58), r = LoadFloat(base, c + 0x5C), b = LoadFloat(base, c + 0x60);
        if (r - l > 450.0f && r - l < 560.0f && b - t > 6.0f && b - t < 24.0f && t > 0 && b < kMenuHeight) bars[n++] = {l, t, r, b};
      }
      std::sort(bars, bars + n, [](const Bar& a, const Bar& b) { return a.t < b.t; });
      auto step_of = [&](int k, float x) {
        return std::clamp(int(std::ceil((x - bars[k].l) / ((bars[k].r - bars[k].l) / 50.0f))), 0, 50);
      };
      // Selects the row (the game's own row step) and moves its bar: to a step, or (target < 0) by `relative` steps.
      auto set_bar = [&](int k, int target, int relative) {
        const uint32_t data = Load32(base, cmd + 0x18);
        if (Load32(base, data) != uint32_t(k)) {
          ctx.r3.u64 = cmd;
          ctx.r4.u64 = 0x43Bu + uint32_t(k);
          sub_822FB7F0(ctx, base);
        }
        const uint32_t category = Load32(base, data + 4);
        if (category > 7) return;
        const int current = base[data + 0xC + category * 4 + uint32_t(k)];
        const int delta = target >= 0 ? target - current : relative;
        if (delta == 0) return;
        ctx.r3.u64 = cmd;
        ctx.r4.u64 = uint64_t(uint32_t(int32_t(delta)));
        sub_822FB8D8(ctx, base);
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: tuning bar {} {} -> {} ({:+})", k, current, current + delta, delta);
      };
      if (left_clicks > 0) {
        for (int k = 0; k < n; ++k) {
          const Bar& bar = bars[k];
          if (my < bar.t - 12.0f || my > bar.b + 12.0f) continue;
          if (mx >= bar.l - 36.0f && mx < bar.l - 1.0f) {
            set_bar(k, -1, -1);
          } else if (mx > bar.r + 1.0f && mx <= bar.r + 36.0f) {
            set_bar(k, -1, +1);
          } else if (mx >= bar.l && mx <= bar.r) {
            tune_bar = k;
            tune_last = step_of(k, mx);
            set_bar(k, tune_last, 0);
          } else {
            continue;
          }
          left_clicks = 0;
          break;
        }
      } else if (tune_bar >= 0 && tune_bar < n && g_left_down.load()) {
        const int step = step_of(tune_bar, mx);
        if (step != tune_last) {
          tune_last = step;
          set_bar(tune_bar, step, 0);
        }
      }
    }
  }

  // A save slot list: hover and click move its selection with the pad's own up and down presses.
  static bool want_hover = false;
  // The pointer only selects when it moves, never because the list moved under it. Selecting a row at the edge of the window makes the game scroll to bring the next row in, which would slide
  // another row under the pointer, so the edge rows are selected by a click only.
  static float hover_x = -1000, hover_y = -1000;
  if (moved && (std::abs(mx - hover_x) > 3.0f || std::abs(my - hover_y) > 3.0f)) {
    want_hover = true;
    hover_x = mx;
    hover_y = my;
  }
  if (wheel != 0) {
    // The wheel moved the selection, not the pointer: the row under a resting pointer is not selected, but the very
    // next movement of the pointer selects the row it is on (so hovering works right after scrolling).
    want_hover = false;
    hover_x = hover_y = -1000;
  }
  // When the wheel has stopped (and its presses are done), look at where the pointer is once more: whatever it rests
  // on gets selected, as if the pointer had just moved there.
  static bool recheck = false;
  static auto wheel_stop = std::chrono::steady_clock::now();
  if (wheel != 0) {  // (lists included: once the wheel stops, the row under the resting pointer is selected, as the pointer's own movement would)
    recheck = true;
    wheel_stop = std::chrono::steady_clock::now();
  }
  bool recheck_now = false;
  if (recheck && std::chrono::steady_clock::now() - wheel_stop > std::chrono::milliseconds(300) && !KeysBusy()) {
    recheck = false;
    recheck_now = true;
    want_hover = true;
  }
  int list_move = 0;
  if (over && hit.list) {
    const int selected = int(Load32(base, hit.control + 0x34)), top = int(Load32(base, hit.control + 0x40));
    list_move = top + hit.row - selected;
    // The pointer sets the selected row (+0x34) directly. The list only scrolls when the selection leaves the rows
    // shown (see sub_823891A8 above), so selecting any shown row, edge rows included, moves nothing.
    if (want_hover && list_move != 0) {
      want_hover = false;
      Store32(base, hit.control + 0x34, uint32_t(top + hit.row));
      // (The mouse's own selection leaves the wheel's view alone: the scroll bar keeps showing the view; only a selection made by
      // the pad hands the view and the bar back to the selection.)
      MouseSelected(hit.control + 0x30, top + hit.row, int32_t(Load32(base, hit.control + 0x40)));
      if (log) REXLOG_INFO("[acfa] mouse menu: list row {} (selected {}, first {}) set directly", hit.row, selected, top);
    } else if (list_move == 0) {
      want_hover = false;
    }
    if (left_clicks) {
      ClearPendingKeys();
      if (list_move != 0) Store32(base, hit.control + 0x34, uint32_t(top + hit.row));
      MouseSelected(hit.control + 0x30, top + hit.row, int32_t(Load32(base, hit.control + 0x40)));
      if (log) REXLOG_INFO("[acfa] mouse menu: click on list row {}", hit.row);
      // The list screen's own key handler takes the A (a screen owned by player 2 reads player 2's pad, so a press of ours would not reach it).
      const bool handled = AcfaSplitScreenActive(base) && CallKeyHandler(ctx, base, dialog, kKeyConfirm);  // (only there: on LOAD GAME the handler's A drops back to the title)
      if (!handled) SendKey(ctx, base, dialog, kKeyConfirm);
    }
  }

  if (scene && over && hit.id >= 0xBC2 && hit.id <= 0xBC4 && (moved || left_clicks)) set_pane(1);  // the buttons take the input back
  // Hover and click both select the control under the pointer.
  if (over && !hit.list && hit.id != kTabId && (moved || left_clicks || recheck_now) && hit.id != focused_id) {
    if (log)
      REXLOG_INFO("[acfa] mouse menu: focus {:X} at ({:.0f},{:.0f}) rect ({:.0f},{:.0f},{:.0f},{:.0f}) in {:08X} (vtable {:08X}, control flags {:02X}, control {:08X} vt {:08X})",
                  hit.id, mx, my, hit.left, hit.top, hit.right, hit.bottom, dialog, Load32(base, dialog),
                  PlausibleGuestPointer(hit.control) ? base[hit.control + 0x14] : 0, hit.control, PlausibleGuestPointer(hit.control) ? Load32(base, hit.control) : 0);
    // The STABILIZER page's rows open the part window (the stabilizer's picture and numbers, with arrows to flip through the
    // options) from the game's own key handling, which a bare focus call skips: there the pointer moves the focus with the
    // Up and Down keys, one per row between (the selector is the row above the first).
    auto stab_order = [](uint32_t id) { return id == 0x413 ? 0 : (id >= 0x97 && id <= 0x9C) ? int(id - 0x97) + 1 : -1; };
    const int from = stab_order(focused_id), to = stab_order(hit.id);
    // The COPY dialog's rows (AC NAME 0x1398, CATEGORY, PROTECT, OK, CANCEL) are the same: a focus call leaves the game's keys
    // (Left / Right on PROTECT) with the row it had.
    // (rows: AC NAME, CATEGORY, then OK and CANCEL side by side, which Left / Right step between)
    bool protect_on = false;  // (SETTINGS' PROTECT takes the focus; COPY's does not)
    {
      const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 60 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x139A) protect_on = (base[c + 0x14] & 0x20) != 0;
      }
    }
    const int brow = protect_on ? 3 : 2;
    auto copy_order = [&](uint32_t id) {
      return id == 0x1398 ? 0 : id == 0x1399 ? 1 : (id == 0x139A && protect_on) ? 2 : (id == 0x139B || id == 0x139C) ? brow : -1;
    };
    const int cfrom = copy_order(focused_id), cto = copy_order(hit.id);
    const bool cancel_to = hit.id == 0x139C, cancel_from = focused_id == 0x139C;
    // (A row that cannot take the focus carries no 0x20 flag: COPY's PROTECT, SETTINGS' CATEGORY while PROTECT is on.)
    const bool protect_off = hit.id >= 0x1398 && hit.id <= 0x139C && PlausibleGuestPointer(hit.control) && !(base[hit.control + 0x14] & 0x20);
    if (protect_off) {
      // PROTECT cannot take the focus (the pad's Down steps over it), so the pointer leaves the focus where it is.
    } else if (cto >= 2 && cfrom < 0) {  // (cfrom is -1 when the focus is on none of the rows)
      // (A focus call does not take on OK or CANCEL: focus CATEGORY, which does, and step down from it.)
      uint32_t category = 0;
      const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 60 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x1399) category = c;
      }
      if (category && !KeysBusy()) {
        focus(0x1399, category);
        for (int k = 0; k < cto - 1; ++k) KeyToDialog(ctx, base, dialog, kKeyDown);
        if (cancel_to) KeyToDialog(ctx, base, dialog, kKeyRight);
      } else {
        focus(hit.id, hit.control);
      }
    } else if (cfrom >= 0 && cto >= 0) {
      if (!KeysBusy()) {
        for (int k = 0; k < std::abs(cto - cfrom); ++k) KeyToDialog(ctx, base, dialog, cto > cfrom ? kKeyDown : kKeyUp);
        if (cto == brow && cfrom < brow && cancel_to) KeyToDialog(ctx, base, dialog, kKeyRight);
        if (cto == brow && cfrom == brow && cancel_to != cancel_from) KeyToDialog(ctx, base, dialog, cancel_to ? kKeyRight : kKeyLeft);
      }
    } else if (Load32(base, dialog) == 0x82044628 && from >= 0 && to >= 0) {
      if (!KeysBusy()) {
        for (int k = 0; k < std::abs(to - from); ++k) {
          // A button's own key handler (its virtual slot 8: the one the pad's Down and Up reach) moves the focus to the next row, which
          // opens the part window as the pad does.
          const uint32_t fc = Load32(base, dialog + 0x68);
          if (!(PlausibleGuestPointer(fc) && Load32(base, fc) == kButtonVtable && CallKeyHandler(ctx, base, fc, to > from ? kKeyDown : kKeyUp, 32)))
            KeyToDialog(ctx, base, dialog, to > from ? kKeyDown : kKeyUp);
        }
      }
    } else {
      focus(hit.id, hit.control);
    }
  }

  // A message with no button of its own ("Cannot change settings on Company standard AC schematics.") closes with A: a click
  // anywhere does that, as a key press would.
  if (left_clicks && !over && Load32(base, dialog) == kPromptVtable) {
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    bool has_button = false;
    for (uint32_t i = 0; i < cnt && i < 400 && !has_button && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      has_button = PlausibleGuestPointer(c) && Load32(base, c) == kButtonVtable && Load32(base, c + 4) != 0xFFFFFFFFu &&
                   (base[c + 0x14] & 0x40) != 0;
    }
    if (!has_button) {
      if (!CallKeyHandler(ctx, base, dialog, kKeyConfirm)) QueueKey(kKeyConfirm);
      if (log) REXLOG_INFO("[acfa] mouse menu: click on a message with no button -> A");
    }
  }
  if (log && left_clicks && !over) {
    // A click that hit nothing: say what the dialog holds (for working out how a new screen is laid out).
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    REXLOG_INFO("[acfa] mouse menu: click at ({:.0f},{:.0f}) hit nothing; top dialog {:08X} vtable {:08X} ({} controls); garage screen {:08X} window_with_buttons {} nothing_open {} (dialog before the page switch {:08X} vtable {:08X})", mx, my,
                dialog, Load32(base, dialog), count, gd, window_with_buttons, nothing_open, wb_dialog, Load32(base, wb_dialog));
    for (uint32_t i = 0; i < count && i < 40; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      if (!PlausibleGuestPointer(c)) continue;
      float l = 0, t = 0, r = 0, b = 0;
      const bool ok = ControlRect(base, c, l, t, r, b);
      REXLOG_INFO("[acfa]   control {:08X} vt {:08X} id {:X} visible {} rect {} ({:.0f},{:.0f},{:.0f},{:.0f})", c, Load32(base, c),
                  Load32(base, c + 4), (base[c + 0x14] & 0x40) != 0, ok, l, t, r, b);
    }
  }
  // The STABILIZER group selector's left arrow keeps no rectangle (see below for the right one): the spot left of the name.
  if (left_clicks > 0 && !over && Load32(base, dialog) == 0x82044628 && mx >= 100.0f && mx <= 132.0f && my >= 164.0f && my <= 190.0f) {
    uint32_t selector = 0;
    const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < cnt && i < 60 && PlausibleGuestPointer(arr); ++i) {
      const uint32_t c = Load32(base, arr + i * 4);
      if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x413 && Load32(base, c) == kButtonVtable) selector = c;
    }
    if (selector) {
      focus(0x413, selector);
      if (log) REXLOG_INFO("[acfa] mouse menu: STABILIZER group selector left arrow -> key {:X}", kKeyLeft);
      if (focused_id >= 0x97 && focused_id <= 0x9C) {
        for (uint32_t k = focused_id - 0x97 + 1; k > 0; --k) QueueKey(kKeyUp);
        QueueKey(kKeyLeft);
      } else {
        StabSelectorKey(ctx, base, dialog, kKeyLeft);
      }
      --left_clicks;
    }
  }
  // The STABILIZER part window's arrows (flip through the options of the row in focus): left of and right of its picture.
  if (left_clicks > 0 && !over && Load32(base, dialog) == 0x82044628 && focused_id >= 0x97 && focused_id <= 0x9A && my >= 540.0f &&
      my <= 615.0f && ((mx >= 400.0f && mx <= 428.0f) || (mx >= 676.0f && mx <= 706.0f))) {
    if (log) REXLOG_INFO("[acfa] mouse menu: STABILIZER part window arrow {}", mx > 500.0f ? "right" : "left");
    if (!FocusedControlKey(ctx, base, dialog, mx > 500.0f ? kKeyRight : kKeyLeft)) SendKey(ctx, base, dialog, mx > 500.0f ? kKeyRight : kKeyLeft);
    --left_clicks;
  }
  // A click on the part window's picture picks the option shown (A on the pad).
  if (left_clicks > 0 && !over && Load32(base, dialog) == 0x82044628 && focused_id >= 0x97 && focused_id <= 0x9A && my >= 480.0f &&
      my <= 670.0f && mx >= 432.0f && mx <= 672.0f) {
    if (log) REXLOG_INFO("[acfa] mouse menu: STABILIZER part window picture -> A");
    if (!FocusedControlKey(ctx, base, dialog, kKeyConfirm)) SendKey(ctx, base, dialog, kKeyConfirm);
    --left_clicks;
  }
  // PAINT's EDIT COLOR sliders (RGB and HSV modes). The three rows are buttons (ids 0x1FE0 to 0x1FE2 for RGB, 0x1FE3 to 0x1FE5 for HSV) of
  // a panel dialog the edit-colour dialog keeps at +0x138 (RGB) and +0x13C (HSV). Left / Right on the focused row change its value by one;
  // the values are in the panel: RGB as bytes of the word at +0x138 (red first), HSV as three floats from +0x138. The row's bar is
  // 236 to 595 wide with an arrow at each end. The pointer takes the focus of the row it is over; a click or drag on the bar sets the
  // value to the pointer's place, a click on an arrow steps once.
  if (Load32(base, dialog) == 0x82023FD0 && Load32(base, dialog + 0x148) <= 1) {
    const uint32_t mode = Load32(base, dialog + 0x148);
    const uint32_t panel = Load32(base, dialog + (mode == 0 ? 0x138 : 0x13C));
    static bool dragging = false;
    static int drag_row = -1;
    if (!g_left_down.load()) dragging = false;
    int row = -1;
    uint32_t row_ctl = 0;
    if (PlausibleGuestPointer(panel) && inside) {
      const uint32_t arr = Load32(base, panel + 0x18), cnt = Load32(base, panel + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (!PlausibleGuestPointer(c) || Load32(base, c) != kButtonVtable) continue;
        const uint32_t id = Load32(base, c + 4), id0 = mode == 0 ? 0x1FE0u : 0x1FE3u;
        if (id < id0 || id > id0 + 2) continue;
        float l, t, r, b;
        if (ControlRect(base, c, l, t, r, b) && mx >= l && mx <= r && my >= t && my <= b) { row = int(id - id0); row_ctl = c; }
      }
      // A row's button sometimes has no rectangle (seen for HSV's first row): its place follows from another row's, 52 apart.
      if (row < 0) {
        uint32_t ctl[3] = {};
        int known = -1;
        float kl = 0, kt = 0, kr = 0, kb = 0;
        for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr); ++i) {
          const uint32_t c = Load32(base, arr + i * 4);
          if (!PlausibleGuestPointer(c) || Load32(base, c) != kButtonVtable) continue;
          const uint32_t id = Load32(base, c + 4), id0 = mode == 0 ? 0x1FE0u : 0x1FE3u;
          if (id < id0 || id > id0 + 2) continue;
          ctl[id - id0] = c;
          float l, t, r, b;
          if (known < 0 && ControlRect(base, c, l, t, r, b) && r > l + 100) { known = int(id - id0); kl = l; kt = t; kr = r; kb = b; }
        }
        for (int j = 0; known >= 0 && j < 3; ++j) {
          float l, t, r, b;
          const float off = 52.0f * float(j - known);
          if (ctl[j] && !(ControlRect(base, ctl[j], l, t, r, b) && r > l + 100) && mx >= kl && mx <= kr && my >= kt + off && my <= kb + off) {
            row = j;
            row_ctl = ctl[j];
          }
        }
      }
    }
    // (diagnostic: the pointer is where the rows are drawn, but no row's button was found under it)
    if (log && row < 0 && (moved || left_clicks > 0) && inside && mx >= 200.0f && mx <= 630.0f && my >= 503.0f && my <= 655.0f) {
      REXLOG_INFO("[acfa] mouse menu: PAINT no row at ({:.0f},{:.0f}): dialog {:08X} mode {} panel {:08X} controls {}", mx, my, dialog, mode, panel,
                  PlausibleGuestPointer(panel) ? Load32(base, panel + 0x1C) : 0);
      const uint32_t arr = PlausibleGuestPointer(panel) ? Load32(base, panel + 0x18) : 0, cnt = arr ? Load32(base, panel + 0x1C) : 0;
      for (uint32_t i = 0; i < cnt && i < 80 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (!PlausibleGuestPointer(c) || Load32(base, c) != kButtonVtable) continue;
        float l = 0, t = 0, r = 0, b = 0;
        const bool ok = ControlRect(base, c, l, t, r, b);
        REXLOG_INFO("[acfa]   row button {:08X} id {:X} rect {} ({:.0f},{:.0f},{:.0f},{:.0f})", c, Load32(base, c + 4), ok, l, t, r, b);
      }
    }
    auto value_of = [&](int rw) -> int {
      if (mode == 0) return int((Load32(base, panel + 0x138) >> (24 - 8 * rw)) & 0xFF);
      const uint32_t bits = Load32(base, panel + 0x138 + 4 * rw);
      float f;
      std::memcpy(&f, &bits, 4);
      return int(std::lround(f));
    };
    const int vmax[2][3] = {{255, 255, 255}, {360, 100, 100}};
    // The value is written as the panel's own Left / Right handler writes it (RGB: sub_82397670, HSV: sub_82397FF8), followed by the same redraw
    // and "changed" calls, so the bar is at the pointer at once. (Stepping there one key at a time took seconds, and in a burst crashed the game.)
    auto set_value = [&](int rw, int target) {
      if (value_of(rw) == target) return;
      if (mode == 0) {
        base[panel + 0x138 + rw] = uint8_t(target);
        ctx.r3.u64 = panel;
        __imp__sub_82396A78(ctx, base);
        ctx.r3.u64 = panel;
        __imp__sub_82395E58(ctx, base);
      } else {
        const float f = float(target);
        uint32_t bits;
        std::memcpy(&bits, &f, 4);
        Store32(base, panel + 0x138 + 4 * rw, bits);
        float v[3];
        for (int k = 0; k < 3; ++k) {
          const uint32_t b = Load32(base, panel + 0x138 + 4 * k);
          std::memcpy(&v[k], &b, 4);
        }
        ctx.r3.u64 = panel + 0x144;  // (the colour made from the three, kept beside them)
        ctx.f1.f64 = v[0];
        ctx.f2.f64 = v[1];
        ctx.f3.f64 = v[2];
        __imp__sub_82396F08(ctx, base);
        ctx.r3.u64 = panel;
        __imp__sub_823977E0(ctx, base);
        ctx.r3.u64 = panel;
        __imp__sub_82395EF0(ctx, base);
      }
    };
    // The pointer on a row goes into the rows, as A on the mode tab does with the pad: without it the rows stayed greyed out and unmarked while
    // the mouse changed their values.
    if (row >= 0 && (moved || left_clicks > 0) && Load32(base, dialog + 0x14C) == 0) {
      ctx.r3.u64 = dialog;
      ctx.r4.u64 = 1;
      __imp__sub_82398258(ctx, base);
      if (log) REXLOG_INFO("[acfa] mouse menu: PAINT colour rows entered");
    }
    if (row >= 0 && (moved || left_clicks > 0)) {
      ctx.r3.u64 = panel;
      ctx.r4.u64 = row_ctl;
      sub_824A6C78(ctx, base);
    }
    if (left_clicks > 0 && row >= 0) {
      left_clicks = 0;
      input.clicks = 0;
      if (mx >= 236.0f && mx <= 595.0f) {
        dragging = true;
        drag_row = row;
      } else if (mx < 236.0f && mx >= 200.0f) {
        CallKeyHandler(ctx, base, panel, kKeyLeft);
      } else if (mx > 595.0f && mx <= 630.0f) {
        CallKeyHandler(ctx, base, panel, kKeyRight);
      }
      if (log) REXLOG_INFO("[acfa] mouse menu: PAINT slider row {} clicked at {:.0f}", row, mx);
    }
    if (dragging && drag_row >= 0) {
      const float f = std::clamp((mx - 236.0f) / (595.0f - 236.0f), 0.0f, 1.0f);
      set_value(drag_row, int(std::lround(f * vmax[mode][drag_row])));
    }
  }
  // The pointer back on the mode tabs or their arrows lights them again (B's step with the pad).
  if (inside && dialog != 0 && Load32(base, dialog) == 0x82023FD0 && Load32(base, dialog + 0x14C) == 1 && (moved || left_clicks > 0) &&
      my >= 462.0f && my <= 491.0f && mx >= 218.0f && mx <= 574.0f) {
    ctx.r3.u64 = dialog;
    ctx.r4.u64 = 0;
    __imp__sub_82398258(ctx, base);
    if (log) REXLOG_INFO("[acfa] mouse menu: PAINT colour mode tabs entered");
  }
  // PAINT's EDIT COLOR mode arrows (beside RGB / HSV / PALLET): Left / Right on the mode row, which a press of the right
  // trigger takes the focus to when it is somewhere else.
  if (left_clicks > 0 && !over && Load32(base, dialog) == 0x82023FD0 && my >= 455.0f && my <= 500.0f &&
      ((mx >= 218.0f && mx <= 242.0f) || (mx >= 548.0f && mx <= 574.0f))) {
    if (log) REXLOG_INFO("[acfa] mouse menu: PAINT mode arrow {}", mx > 400.0f ? "right" : "left");
    ctx.r3.u64 = dialog;  // (the setter wraps the mode round: -1 is PALLET, 3 is RGB)
    ctx.r4.u64 = uint32_t(int(Load32(base, dialog + 0x148)) + (mx > 400.0f ? 1 : -1));
    __imp__sub_823961C8(ctx, base);
    --left_clicks;
  }
  // Sliders: pressing on the track steers the slider to the pointer, for as long as the button is down and until it
  // has got there. The game's own fill call says where it is, so each press is checked against the result.
  using sclock = std::chrono::steady_clock;
  static bool steering = false;
  static float steer_x = 0, track_l = 0, track_r = 1;
  static int steer_seen = 0, steer_wait = 0;
  static sclock::time_point steer_start{}, steer_sent{};
  static bool steer_probed = false;
  static bool steer_bright = false;  // BRIGHTNESS: its fill is not drawn by the slider call; its value is the byte at dialog + 0x138 (0 to 100)
  const bool down = g_left_down.load();
  static uint32_t set_bar = 0, set_dialog = 0;  // an options bar being set (the button id), and its dialog
  if (down && (steering || set_bar)) steer_x = mx;
  for (int i = 0; i < left_clicks && over && !hit.list; ++i) {
    if (hit.id >= 0x1398 && hit.id <= 0x139C && PlausibleGuestPointer(hit.control) && !(base[hit.control + 0x14] & 0x20)) continue;  // COPY's PROTECT: cannot be focused, so a key would go to the row above
    // A wide row is a selector or a slider: its right half steps up, its left half down. Anything else is pressed.
    // (The COPY dialog's CATEGORY and PROTECT rows are selectors too, though narrower: ids 0x1399 and 0x139A.)
    // (The SPLIT-SCREEN MAP and TIME selector is a 320 wide button with an arrow at each end: a click on an arrow steps it, a click
    // between them chooses the value shown, as A does.)
    const bool split_popup = Load32(base, dialog) == 0x82044628 && Load32(base, dialog + 0x1C) == 18 && hit.right - hit.left > 300.0f &&
                             hit.right - hit.left < 340.0f && (mx - hit.left < 45.0f || hit.right - mx < 45.0f);
    // (KEYBOARD CONFIGURATION's key rows, 0x2441 to 0x2446, are wide but press A to change the key, not Left / Right: found by the menu test suite.)
    const bool key_row = hit.id >= 0x2441 && hit.id <= 0x2446;
    const bool row = (hit.right - hit.left > 405.0f && !key_row) || hit.id == 0x1399 || hit.id == 0x139A || split_popup;
    const bool slider = hit.right - hit.left > 900.0f;
    track_l = hit.left + 333.0f;  // the bar between the arrows
    track_r = hit.right - 128.0f;
    // The bars of CONTROL OPTIONS (VIBRATION 0x2338, MOUSE SPEED 0x2431) and GAME OPTIONS (0x2332, 0x233D to 0x233F) go straight to the step nearest the pointer, and follow a drag.
    if (slider && mx >= track_l && mx <= track_r &&
        ((Load32(base, dialog) == 0x82048FE8 && (hit.id == 0x2338 || hit.id == 0x2431)) ||
         (Load32(base, dialog) == 0x82049030 && (hit.id == 0x2332 || (hit.id >= 0x233D && hit.id <= 0x233F))))) {
      focus(hit.id, hit.control);
      steering = false;
      set_bar = hit.id;
      set_dialog = dialog;
      steer_x = mx;
      continue;
    }
    if (slider && mx >= track_l && mx <= track_r) {
      steering = true;
      steer_x = mx;
      steer_seen = g_slider_updates.load();
      steer_wait = steer_seen;
      steer_probed = false;
      steer_bright = Load32(base, dialog) == 0x82049030 && hit.id == 0x2332;
      steer_start = sclock::now();
      steer_sent = steer_start;
      if (log) REXLOG_INFO("[acfa] mouse menu: steering slider {:X} to the pointer", hit.id);
      continue;
    }
    // The STABILIZER page's group selector (R FRONT, L FRONT, ...): its arrows are small controls with no id, and the selector
    // is the button with id 0x413 that Left and Right step once it is focused (not the shoulder buttons, which turn the page).
    if (hit.id == 0 && hit.right - hit.left < 40.0f && hit.top >= 150.0f && hit.bottom <= 200.0f && Load32(base, dialog) == 0x82044628) {
      uint32_t selector = 0;
      const uint32_t arr = Load32(base, dialog + 0x18), cnt = Load32(base, dialog + 0x1C);
      for (uint32_t i = 0; i < cnt && i < 60 && PlausibleGuestPointer(arr); ++i) {
        const uint32_t c = Load32(base, arr + i * 4);
        if (PlausibleGuestPointer(c) && Load32(base, c + 4) == 0x413 && Load32(base, c) == kButtonVtable) selector = c;
      }
      if (selector) {
        focus(0x413, selector);
        // From a row (its part window open) the pad goes Up to the selector first; the keys are queued in order.
        const uint32_t key = mx > 200.0f ? kKeyRight : kKeyLeft;
        if (log) REXLOG_INFO("[acfa] mouse menu: STABILIZER group selector arrow -> key {:X}", key);
        if (focused_id >= 0x97 && focused_id <= 0x9C) {
          // (From a row the Ups and the step are queued together: a direct step before the Ups have run was lost. Found by the menu test suite.)
          for (uint32_t k = focused_id - 0x97 + 1; k > 0; --k) QueueKey(kKeyUp);
          QueueKey(key);
        } else {
          StabSelectorKey(ctx, base, dialog, key);
        }
        continue;
      }
    }
    // PAINT's EDIT COLOR mode tabs (RGB / HSV / PALLET, ids 0x1FD6 to 0x1FD8): the mode (dialog + 0x148) is changed with Left / Right on
    // the row, so a click on a tab steps the mode to it.
    if (Load32(base, dialog) == 0x82023FD0 && hit.id >= 0x1FD6 && hit.id <= 0x1FD8) {
      const int want = int(hit.id - 0x1FD6);
      ctx.r3.u64 = dialog;
      ctx.r4.u64 = uint32_t(want);
      __imp__sub_823961C8(ctx, base);
      if (log) REXLOG_INFO("[acfa] mouse menu: PAINT mode tab {}", want);
      continue;
    }
    // A control with no id of its own (the keyboard screen's group selector) steps with the shoulder buttons.
    // (MATCH RESULTS draws its OK as a control with no id, bottom right: it was taken for such a selector and the click did nothing.)
    const bool result_ok = hit.id == 0 && std::abs(hit.left - 1037.0f) < 8.0f && std::abs(hit.top - 626.0f) < 8.0f && std::abs(hit.right - 1162.0f) < 8.0f;
    const bool tab = !result_ok && (hit.id == kTabId || (hit.id == 0 && hit.right - hit.left < 300.0f && hit.bottom - hit.top < 60.0f));
    // (A selector row of about 650 wide, the match RULES row, keeps its value between two arrows in the right quarter, not at its ends.)
    // (PAINT's PATTERN row, 564 wide, is the same: its left arrow is right of the middle. Found by the menu test suite: the left arrow stepped on.)
    const float split = (hit.right - hit.left > 540.0f && hit.right - hit.left < 700.0f) ? hit.left + 0.75f * (hit.right - hit.left) : (hit.left + hit.right) * 0.5f;
    const bool right_half = mx >= split;
    uint32_t key = tab ? (right_half ? kKeyRB : kKeyLB) : (result_ok || !row) ? kKeyConfirm : (right_half ? kKeyRight : kKeyLeft);
    // PAINT's PATTERN row (0x1FCD): only its two arrows step (at 417 and 658 in menu space); anywhere else on the row A confirms the
    // pattern, the key guide's "Confirm Pattern". (Before, the whole row was arrows and the mouse could not confirm.)
    const bool pattern_row = hit.id == 0x1FCD;
    if (pattern_row) key = std::abs(mx - 417.0f) <= 30.0f ? kKeyLeft : std::abs(mx - 658.0f) <= 30.0f ? kKeyRight : kKeyConfirm;
    if (log) REXLOG_INFO("[acfa] mouse menu: click on {:X} -> key {:X}", hit.id, key);
    if (Load32(base, dialog) == 0x82023220 && Load32(base, dialog + 0x1C) <= 14) g_popup_pending = dialog;  // the 12-control popup
    if (key == kKeyConfirm && hit.id >= 0x2B0C && hit.id <= 0x2B10 && PlausibleGuestPointer(hit.control) && Load32(base, hit.control) == kButtonVtable) {
      // DECAL's tile menu (SELECT / MOVE / LEVEL UP / LEVEL DOWN / REMOVE): its owner takes A as a key.
      SendKey(ctx, base, Load32(base, hit.control + 0xC), key);
      if (log) REXLOG_INFO("[acfa] mouse menu: DECAL menu {:X} via key to its owner", hit.id);
    } else if (key == kKeyConfirm && PlausibleGuestPointer(hit.control) && (pattern_row || (hit.id >= 0x2700 && hit.id <= 0x27FF) || hit.id == 0x2337 || hit.id == 0x2432 || ((hit.id == 0x9B || hit.id == 0x9C) && Load32(base, dialog) == 0x82044628) || ((hit.id == 0x232F || hit.id == 0x2331) && Load32(base, dialog) == 0x82048FE8) || (hit.id >= 0x2441 && hit.id <= 0x2446) || (Load32(base, dialog) == kPromptVtable && MissionPauseMenuUp(base)))) {
      // (CONTROLLER CONFIGURATION, 0x2337, and KEYBOARD CONFIGURATION, 0x2432, of CONTROL OPTIONS opened nothing with a direct press, and its OK,
      // 0x232F, crashed the game (a write to guest 0): found by the menu test suite; the pad's A does all three. DEFAULT, 0x2331, is the pad's
      // too, so CONTROL OPTIONS' DEFAULT acts the same with the mouse as with the pad.)
      // The pause menus of the missions, the craft test and the tutorials (CONTINUE, RESTART, QUIT, ...): their owner is not ready for a
      // press from outside the game's own input handling now and then (the direct press crashed the game with a write to guest 0x3
      // or 0x4 in the TEST's pause menu), so the control is focused and A is queued. Found by the menu test suite.
      focus(hit.id, hit.control);
      QueueKey(kKeyConfirm);  // (the game takes it in its own input handling)
      if (log) REXLOG_INFO("[acfa] mouse menu: pressed {:X} with A to the dialog", hit.id);
    } else if (key == kKeyConfirm && PlausibleGuestPointer(hit.control) && Load32(base, hit.control) == kButtonVtable &&
        PlausibleGuestPointer(Load32(base, hit.control + 0xC))) {
      // What A does on a button: its owner presses the control with its id (the same call, no pad involved).
      ctx.r3.u64 = Load32(base, hit.control + 0xC);
      ctx.r4.u64 = Load32(base, hit.control + 4);
      if (!AcfaOnlineButton(base, uint32_t(ctx.r3.u32), uint32_t(ctx.r4.u32))) __imp__sub_824A4D68(ctx, base);
      if (log) REXLOG_INFO("[acfa] mouse menu: pressed {:X} directly", hit.id);
    } else if (key == kKeyLeft || key == kKeyRight || key == kKeyLB || key == kKeyRB) {
      KeyToDialog(ctx, base, dialog, key);
      if (log) REXLOG_INFO("[acfa] mouse menu: key {:X} to the dialog's handler", key);
    } else {
      SendKey(ctx, base, dialog, key);
    }
  }
  if (set_bar) {
    if (set_dialog != dialog) {
      set_bar = 0;
    } else {
      const double t = std::clamp(double(steer_x - track_l) / double(track_r - track_l), 0.0, 1.0);
      struct Bar {
        uint32_t id, offset;
        int max;
        PPCFunc* add;
        const char* name;
      };
      static const Bar bars[] = {{0x2338, 0x139, 100, sub_823B0CA0, "VIBRATION"}, {0x2332, 0x138, 100, sub_823B1028, "BRIGHTNESS"},
                                 {0x233D, 0x13A, 80, sub_823B10F8, "MUSIC"},      {0x233E, 0x13B, 80, sub_823B11B0, "SOUND EFFECTS"},
                                 {0x233F, 0x13C, 80, sub_823B1268, "VOICE"}};
      if (set_bar == 0x2431) AcfaControlMenuSetSpeed(ctx, base, dialog, t);
      for (const Bar& bar : bars) {
        if (bar.id != set_bar) continue;
        const int want = int(std::lround(t * bar.max)), have = int(base[dialog + bar.offset]);
        if (want == have) continue;
        ctx.r3.u64 = dialog;
        ctx.r4.u64 = uint32_t(want - have);
        bar.add(ctx, base);
        if (log) REXLOG_INFO("[acfa] mouse menu: {} bar set to {}", bar.name, want);
      }
      if (!down) set_bar = 0;
    }
  }
  if (steering) {
    const auto now = sclock::now();
    const double target = std::clamp(double(steer_x - track_l) / double(track_r - track_l), 0.0, 1.0);
    // (BRIGHTNESS is not drawn through the slider call (its bar is set inline): its value is read from the dialog, and a changed value
    // counts as the answer to a step. Found by the menu test suite: a click on the bar did nothing.)
    const int updates = steer_bright ? 1000 + int(base[dialog + 0x138]) : g_slider_updates.load();
    const bool known = steer_bright ? true : updates > steer_seen;
    const double cur = steer_bright ? double(base[dialog + 0x138]) / 100.0 : g_slider_value.load();
    const double diff = target - cur;
    auto finish = [&](const char* why) {
      steering = false;
      if (log) REXLOG_INFO("[acfa] mouse menu: slider steering done ({}) at {:.3f}, target {:.3f}", why, cur, target);
    };
    if (now - steer_start > std::chrono::seconds(15)) {
      finish("timeout");
    } else if (!known) {
      // Nothing known of its value yet: one press to the side of the pointer's half makes the game draw it.
      if (!steer_probed && !KeysBusy()) {
        steer_probed = true;
        steer_sent = now;
        SendKey(ctx, base, dialog, target > 0.5 ? kKeyRight : kKeyLeft);
      } else if (steer_probed && now - steer_sent > std::chrono::milliseconds(600)) {
        finish("no value seen");
      }
    } else if (std::abs(diff) <= 0.008) {
      if (!KeysBusy() || down) {
        if (!down) finish("arrived");
      }
    } else if (std::abs(diff) > 0.06) {
      // far away: a step message every few milliseconds (what a held direction makes the game do), nothing held
      static auto last_far_step = sclock::time_point{};
      if (now - last_far_step > std::chrono::milliseconds(12)) {
        last_far_step = now;
        RootKey(ctx, base, diff > 0 ? kKeyRight : kKeyLeft);
      }
    } else {
      const bool answered = updates != steer_wait;
      if (!KeysBusy() && (answered || now - steer_sent > std::chrono::milliseconds(300))) {
        if (!answered && steer_wait != 0 && now - steer_sent > std::chrono::milliseconds(300) && steer_probed &&
            !down) {
          finish("stuck at an end");
        } else {
          steer_wait = updates;
          steer_sent = now;
          SendKey(ctx, base, dialog, diff > 0 ? kKeyRight : kKeyLeft);
        }
      }
    }
  }
  g_fast_keys = steering;
  for (int i = 0; i < right_clicks; ++i) {
    if (log) REXLOG_INFO("[acfa] mouse menu: right click -> back");
    SendKey(ctx, base, dialog, kKeyBack);
  }
  // The scrolling thing under the wheel: a list control's list object (control + 0x30), or the mission list grid's row axis
  // (the grid object + 0x5C: +4 selected row, +8 rows shown, +0xC rows in all, +0x10 first row; the game asks the same
  // sub_823891A8 for its first row). Both scroll the way the save list does.
  uint32_t scroll_obj = 0;
  if (const uint32_t list = VisibleListOf(base, dialog)) scroll_obj = list + 0x30;
  else if (const uint32_t cl = ChapterList(base, scene)) scroll_obj = cl + 0x30;
  else if (const uint32_t il2 = ImageList(base, dialog)) scroll_obj = il2 + 0x30;
  else if (scene && Load32(base, scene + 0x12C) == 1) {
    const uint32_t lo = Load32(base, scene + 0x108);
    if (PlausibleGuestPointer(lo) && Load32(base, lo + 0x198) == 3 && Load32(base, lo + 0x19C) == 3 && Load32(base, lo + 0x1B4) == 4) {
      const uint32_t inner = Load32(base, lo + 0x138);
      if (PlausibleGuestPointer(inner)) scroll_obj = inner + 0x5C;
    }
  }
  // The thumb is only re-aimed by the game when the selection changes, so when the mouse moves the view or selects, the game's own
  // aiming call is made once with the position the view stands for; the game eases the thumb there itself.
  if (g_bar_dirty.exchange(false) && scroll_obj && g_scroll_list.load() == scroll_obj && g_scroll_first.load() >= 0) {
    const int32_t total = int32_t(Load32(base, scroll_obj + 0xC)), window = int32_t(Load32(base, scroll_obj + 8));
    uint32_t helper = 0;
    {
      std::lock_guard<std::mutex> lock(g_bar_mutex);
      const auto it = g_bar_helpers.find((uint32_t(total) << 16) | (uint32_t(window - 1) & 0xFFFF));
      if (it != g_bar_helpers.end()) helper = it->second;
    }
    if (total > window && window > 0 && PlausibleGuestPointer(helper)) {
      const int32_t denom = total - (window - 1), range = total - window;
      ctx.r3.u64 = helper;
      ctx.r4.u64 = uint32_t(total);
      ctx.r5.u64 = uint32_t(window - 1);
      ctx.r6.u64 = uint32_t(std::clamp((g_scroll_first.load() * denom + range / 2) / range, 0, denom));
      __imp__sub_8239B1C0(ctx, base);
    }
  }
  // The wheel steps the selection one press per notch, but never builds up a backlog: presses still waiting are
  // dropped when the wheel turns the other way, at most two wait at a time, and they are quick, so the list stops
  // moving as soon as the wheel does.
  static auto wheel_last = std::chrono::steady_clock::time_point{};
  const int steps = std::min(std::abs(wheel) / 120, 4);
  if (steps > 0) {
    wheel_last = std::chrono::steady_clock::now();
    static int wheel_dir = 0;
    const int dir = wheel > 0 ? 1 : -1;
    if (dir != wheel_dir) {
      wheel_dir = dir;
      ClearPendingKeys();
    }
    if (scroll_obj) {
      // A list: the wheel only scrolls its view, one row per notch, and stops at the first and last rows. The selected
      // row stays where it is; only the mouse or the pad select (see g_scroll_list above).
      const int32_t window = int32_t(Load32(base, scroll_obj + 8)), total = int32_t(Load32(base, scroll_obj + 0xC)),
                    selected = int32_t(Load32(base, scroll_obj + 4));
      const bool was_active = g_scroll_list.load() == scroll_obj && g_scroll_first.load() >= 0 && g_scroll_selected.load() == selected;
      int32_t first = g_scroll_list.load() == scroll_obj && g_scroll_first.load() >= 0 ? g_scroll_first.load()
                                                                                       : int32_t(Load32(base, scroll_obj + 0x10));
      if (window > 0 && total > 0) {
        first = std::clamp(first + (wheel > 0 ? -1 : 1) * std::min(std::abs(wheel) / 120, 4), 0, std::max(total - window, 0));
        if (g_scroll_list.load() != scroll_obj || g_scroll_selected.load() != selected || !was_active) ++g_scroll_epoch;
        g_scroll_list = scroll_obj;
        g_scroll_selected = selected;
        g_scroll_first = first;
        g_bar_dirty = true;
        if (log) REXLOG_INFO("[acfa] mouse menu: wheel scrolls the view: first row {} of {} (selected {})", first, total, selected);
      }
    } else if (const uint32_t wg = ImageGrid(base, dialog)) {
      // The SELECT IMAGE grid: the wheel moves the selection one row (the game's own set call scrolls the view to it).
      static auto last_gw = std::chrono::steady_clock::time_point{};
      if (std::chrono::steady_clock::now() - last_gw > std::chrono::milliseconds(120)) {
        last_gw = std::chrono::steady_clock::now();
        const int cur = int(Load32(base, wg + 0x34)), cnt2 = int(Load32(base, wg + 0x30));
        const int tgt = std::clamp(cur + (wheel > 0 ? -6 : 6), 0, std::max(cnt2 - 1, 0));
        if (tgt != cur) { ctx.r3.u64 = wg; ctx.r4.u64 = uint32_t(tgt); __imp__sub_8238A280(ctx, base); }
      }
    } else if (dialog != 0 && Load32(base, dialog) == 0x82023FD0 && Load32(base, dialog + 0x148) == 2) {
      static auto last_pflip = std::chrono::steady_clock::time_point{};
      if (std::chrono::steady_clock::now() - last_pflip > std::chrono::milliseconds(250)) {
        last_pflip = std::chrono::steady_clock::now();
        PalettePage(ctx, base, dialog, wheel > 0);
      }
    } else if (const uint32_t set_list = ColorSetList(base, dialog)) {
      // PAINT's COLOR SET grid is paged (1 / 4): the wheel turns the page and leaves the pointer's choice alone. The game turns
      // the page when the selection goes past the last (or first) row, so the selection is put on that edge row (the game's
      // own set-selection call) and the step is made: the new page opens with its first (or last) row selected.
      static auto last_flip = std::chrono::steady_clock::time_point{};
      if (std::chrono::steady_clock::now() - last_flip > std::chrono::milliseconds(250)) {
        last_flip = std::chrono::steady_clock::now();
        const bool up = wheel > 0;
        const int col = int(Load32(base, set_list + 0x38));
        ctx.r3.u64 = set_list;
        ctx.r4.u64 = uint32_t(up ? col : 12 + col);
        __imp__sub_8238A280(ctx, base);
        CallKeyHandler(ctx, base, dialog, up ? kKeyUp : kKeyDown);
        if (log) REXLOG_INFO("[acfa] mouse menu: wheel turns the COLOR SET page {}", up ? "back" : "on");
      }
    } else {
      for (int i = 0; i < steps && PendingKeys() < 2; ++i) SendKey(ctx, base, dialog, wheel > 0 ? kKeyUp : kKeyDown);
    }
  }
  if (!steering) g_fast_keys = std::chrono::steady_clock::now() - wheel_last < std::chrono::milliseconds(400);
}

// The game turns pad presses into messages once a frame (sub_8235E078: {0x180, key} to the application object's virtual slot 4, which
// hands it to the menu root). The mouse's queued keys go in at that same point and by the same call, one at a time; no pad state is touched.
void AcfaMouseMenuFrameKeys(PPCContext& ctx, uint8_t* base, uint32_t app) {
  if (!g_menu_open.load() && !AcfaMovieActive() && g_title_state.load() != 0 && g_title_state.load() != kNoTitleYet) return;
  using clock = std::chrono::steady_clock;
  static clock::time_point next{};
  const auto now = clock::now();
  g_key_held = now < next;
  if (now < next || !PlausibleGuestPointer(Load32(base, app))) return;
  uint32_t key = 0;
  {
    std::lock_guard<std::mutex> lock(g_queue_mutex);
    if (g_queue.empty()) return;
    // A key waits two frames: the mouse code focuses a control and queues its key together, and the focus has to take first
    // (a pad's press, too, is only seen a frame or more after it is made).
    static int seen = 0;
    if (++seen < 3) { g_key_held = true; return; }
    seen = 0;
    key = g_queue.front();
    g_queue.pop_front();
  }
  // (the gap lets a screen the key opened or closed settle, as two presses of a button would)
  next = now + std::chrono::milliseconds(g_fast_keys.load() ? 85 : 200);
  g_key_held = true;
  const AcfaKeepRegisters keep(ctx);
  static uint32_t msg = 0;
  if (!msg) {
    ctx.r3.u64 = 0x40; ctx.r4.u64 = 0; ctx.r5.u64 = 0;
    sub_821F6198(ctx, base);
    msg = ctx.r3.u32;
    ctx = keep.saved;
  }
  if (!msg) return;
  for (int i = 0; i < 12; ++i) Store32(base, msg + 4 * i, 0);
  Store32(base, msg, 0x180);
  // The queue's confirm and back stand for the pad's A and B, and the game's own table makes A the message 0x5801 and B 0x5800 (watched
  // with a real press of each), the other way round from the two constants' values.
  if (key == kKeyConfirm) key = kKeyBack;
  else if (key == kKeyBack) key = kKeyConfirm;
  Store32(base, msg + 4, key);
  if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: key {:X} given to the game", key);
  ctx.r3.u64 = app; ctx.r4.u64 = msg; ctx.r5.u64 = 0; ctx.r6.u64 = 0x10; ctx.r7.u64 = 0x20; ctx.lr = 0;
  (rex::runtime::ResolveIndirectFunction(Load32(base, Load32(base, app) + 16)))(ctx, base);
}
