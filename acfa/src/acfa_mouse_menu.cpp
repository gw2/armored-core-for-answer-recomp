// Armored Core For Answer - mouse control of the menus.
//
// The menus are made of dialogs. A dialog keeps its controls in an array (the
// address at +0x18, the count at +0x1C) and the one with the highlight at
// +0x68; a control has its id at +4, "shown" in bit 0x40 of the byte at +0x14,
// and a shape (at +0x10) that knows its rectangle in the menu's own 1280 x 720
// space. The same layout as Armored Core 4's, found again in For Answer.
//
// The menus are drawn 16:9 in the middle of the window, so a mouse position
// converts to that space with one scale and an offset. What the mouse does is
// done with the game's own calls, never by pretending a pad was pressed:
//   pointing     sub_826454C0(dialog, control): put the highlight on a control
//                (what the pad's directions end in)
//   left click   sub_82643278(dialog, id): press the control with this id (what
//                A does on a button), and where that is not taken, as on
//                PAINT's screens, the button's own "pressed" to its dialog's
//                script (sub_82646AE8(control, 258)): the two things, in that
//                order, that a button's key handler (sub_82429118) does for A
//   right click, wheel, the other buttons
//                the key message a pad button makes ({0x180, key}), given to
//                the game at the point where it turns the frame's pad presses
//                into such messages (sub_823F5620, see acfa_hooks.cpp)
//
//   a row of a scrolling list (the save slots)
//                the list's selected row is set (control + 0x34); a click is
//                then the A key message, which the screen's own code takes
//   a cell of ASSEMBLE's or SHOP's grids (slots, parts)
//                the pick is left for the screen's script, which steps its
//                own selection (kAssembleScript in acfa_scripts.cpp)
//   PRESS START  the title scene's own "a pad pressed START" word
//   a panel inside a dialog (PAINT's colour editor: RGB, HSV, PALETTE)
//                is a control that is a dialog of its own; the pointer goes
//                into it, and the highlight is put on the panel in the outer
//                dialog and on the control in the panel
//   a slider (the colour editor's bars)
//                the slider's own "set the value" (sub_8242AC28(slider,
//                value), which tells the screen's script as a pad step does):
//                a click or a drag on the bar sets the value under the
//                pointer, a click on an arrow steps it. (GAME SETTINGS keeps
//                its sliders beside its rows, and its script reads them when a
//                pad steps the row: see g_row_slider.)
//   a list's scroll bar and its arrows
//                a press or a drag on the bar selects the row at that place of
//                the whole list, a click on an arrow the row before or after
//                (FindScroller, ScrollBarAt, ScrollArrowAt: any list or grid)
//   APPLY DECAL  no dialog: the movement goes to the view's own update
//                (sub_82463CA8) as the sticks and triggers would say it
//   in a mission or AC TEST, with no menu up
//                the forward side button is START: the pause menu
//
// Which dialog is on top comes from acfa_hooks.cpp (AcfaTopDialog); the title
// menu, which is not on the game's lists, from the title scene.

#include "acfa_mouse_menu.h"
#include "acfa_test_input.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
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

#include "acfa_hooks.h"
#include "acfa_intro.h"
#include "acfa_keep_registers.h"
#include "acfa_scripts.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(acfa_mouse_menus, true, "ACFA",
                    "The mouse controls the menus: point to select, left click to press, wheel to move up and down, "
                    "right click to go back");
REXCVAR_DEFINE_BOOL(acfa_log_mouse_menu, false, "ACFA", "Log what the mouse does in the menus (testing)");
REXCVAR_DECLARE(int32_t, video_mode_width);
REXCVAR_DECLARE(int32_t, video_mode_height);
REXCVAR_DECLARE(bool, acfa_log_state);

REX_EXTERN(sub_826454C0);  // dialog: put the highlight on a control(dialog, control)
REX_EXTERN(sub_82643278);  // dialog: press the control with this id(dialog, id)
REX_EXTERN(sub_823BC6B8);  // the ranking scene: the input goes from the list to the buttons, or back (scene)
REX_EXTERN(sub_823D5C30);  // MATCH RESULTS: the input went from the list of pilots to OK, or back (scene)
REX_EXTERN(sub_8242A0B0);  // a list: select a row(list, row), telling its dialog
REX_EXTERN(sub_82448970);  // COOPERATION's lobby: the members' list's selection moved (list dialog)
REX_EXTERN(sub_82361E98);  // COOPERATION's lobby: back from the members' list to its menu (scene)
REX_EXTERN(sub_82448908);  // a match's lobby: the members' list's selection moved (list dialog)
REX_EXTERN(sub_8239EC20);  // a match's lobby: back from the members' list to its menu (pages)
REX_EXTERN(sub_82646FE0);  // control: get its rectangle(out, control)
REX_EXTERN(sub_821D0790);  // operator new(size, file, line)
REX_EXTERN(sub_8242B488);  // grid: move the selection(out, grid, position {x, y}, by {dx, dy})
REX_EXTERN(sub_82646B30);  // control: tell its owner(control, what): 5 = the selection moved
REX_EXTERN(sub_8242AC28);  // slider: set its value(slider, value), telling its dialog's script (message 259)
REX_EXTERN(sub_82646AE8);  // control: send a message to its dialog's script(control, message): 258 = pressed
REX_EXTERN(sub_82389818);  // DESIGN's scene: the folder before this one(scene) (its handler for Left)
REX_EXTERN(sub_823CEC30);  // TRADE's scene: the folder before this one(scene)
REX_EXTERN(sub_823CECB0);  // TRADE's scene: the folder after this one(scene)
REX_EXTERN(sub_823F5CC8);  // the pad's state(player; -1: the menus' player)
REX_EXTERN(sub_82389870);  // DESIGN's scene: the folder after this one(scene) (its handler for Right)

namespace {

constexpr float kMenuWidth = 1280.0f, kMenuHeight = 720.0f;
constexpr uint32_t kSourceFile = 0x82059020;  // a file name string in the game, for the allocation

// The game's key messages (type 0x180, then one of these): what a pad button arrives as.
constexpr uint32_t kMessageKey = 0x180;
constexpr uint32_t kKeyB = 0x5800, kKeyA = 0x5801, kKeyX = 0x5802, kKeyY = 0x5803, kKeyRB = 0x5804, kKeyLB = 0x5805,
                   kKeyLT = 0x5806, kKeyRT = 0x5807, kKeyUp = 0x5810, kKeyDown = 0x5811, kKeyLeft = 0x5812, kKeyRight = 0x5813, kKeyStart = 0x5814;

std::function<std::pair<uint32_t, uint32_t>()> g_window_size;
std::function<void(bool)> g_free_mouse;
std::atomic<int> g_x{-1}, g_y{-1};
std::atomic<bool> g_moved{false};
std::atomic<int> g_left_clicks{0}, g_right_clicks{0}, g_wheel{0};
std::atomic<bool> g_menu_open{false};
// DECAL's APPLY DECAL screen (sub_82384370): on while it is up, when its update last ran, its view, and what the mouse has
// done that the view has not been given yet (movement in 1/16 pixels, the wheel in its own units, a turn in degrees).
std::atomic<bool> g_apply_decal{false};
std::atomic<int64_t> g_apply_decal_ms{0};
std::atomic<uint32_t> g_decal_view{0};
std::atomic<int> g_decal_dx{0}, g_decal_dy{0}, g_decal_wheel{0}, g_decal_roll{0};
std::atomic<int> g_middle_clicks{0}, g_side_clicks{0};  // counted for the piece editor, where they flip the piece
std::atomic<bool> g_left_down{false};   // the left button is held (a drag on a slider)
std::atomic<bool> g_col_skip{false};    // COLORING: the part group's name was clicked (the script's "skip category")
// EDIT COLOR: which of the six colours of the set being edited the pointer is on (-1: none), whether it was clicked,
// and how many "one more" answers the script is still owed for the colour it was told (see kEditColorScript).
std::atomic<int> g_ec_place{-1}, g_ec_count{0};
std::atomic<bool> g_ec_press{false};
std::atomic<int64_t> g_ec_ms{0};
std::atomic<int64_t> g_title_seen_ms{0};  // when the title scene last ran (steady clock, ms)
std::atomic<uint32_t> g_title_scene{0};   // the title scene and its state, as last seen by its update
std::atomic<uint32_t> g_title_state{0};
std::atomic<bool> g_press_start{false};  // a click with no menu up, for the title scene to take (see sub_823E0880)

// What the pointer picked on ASSEMBLE / SHOP, for their script to take (see
// the grids below): steps to the slot and the part (+ next, - previous), a
// press of the selected part, and when it was picked (a pick nobody takes,
// on a screen whose script does not ask, is dropped).
std::atomic<int> g_asm_place{0}, g_asm_part{0};
std::atomic<bool> g_asm_press{false};
std::atomic<int> g_tune_to{-1};  // TUNE: where the pointer put the bar of the thing being tuned (-1: nowhere)
std::atomic<int64_t> g_asm_ms{0};
int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
bool AsmWaiting() { return g_asm_place.load() != 0 || g_asm_part.load() != 0 || g_asm_press.load() || g_col_skip.load() || g_tune_to.load() >= 0; }

// Keys waiting for the game's once-a-frame key route.
std::mutex g_queue_mutex;
std::deque<uint32_t> g_queue;
void QueueKey(uint32_t key) {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  if (g_queue.size() < 8) g_queue.push_back(key);
}

bool ImGuiWantsMouse() { return ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().WantCaptureMouse; }

class Listener final : public rex::ui::WindowInputListener {
 public:
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    g_x = e.x();
    g_y = e.y();
    g_moved = true;
    if (g_apply_decal.load()) {
      g_decal_dx += int(e.dx() * 16.0f);
      g_decal_dy += int(e.dy() * 16.0f);
    }
  }
  void OnMouseDown(rex::ui::MouseEvent& e) override {
    if (!REXCVAR_GET(acfa_mouse_menus) || ImGuiWantsMouse()) return;
    if (AcfaSkipLogos()) {
      e.set_handled(true);
      return;
    }
    // A click skips a full-screen movie (START does, or A for a part of a briefing). (Not with a dialog up:
    // the briefing's movie is still counted as playing behind "Accept this
    // mission?", where a click is for OK or CANCEL.)
    if (AcfaMovieActive() && !g_menu_open) {
      QueueKey(AcfaMovieIsBriefing() ? kKeyA : kKeyStart);
      e.set_handled(true);
      return;
    }
    // APPLY DECAL: there is no pointer there (moving the mouse turns the
    // part, as it looks around in a mission). The left button applies (A),
    // the right one goes back (B), the middle and side buttons are Y and X.
    if (g_apply_decal.load() && !g_menu_open) {
      using Button = rex::ui::MouseEvent::Button;
      if (e.button() == Button::kLeft) QueueKey(kKeyA);
      else if (e.button() == Button::kRight) QueueKey(kKeyB);
      else if (e.button() == Button::kMiddle) QueueKey(kKeyY);
      else if (e.button() == Button::kX1) QueueKey(kKeyX);
      else return;
      e.set_handled(true);
      return;
    }
    // With no menu up and no mission running the game is on a logo or on
    // PRESS START BUTTON: a click is START there.
    if (!g_menu_open && !AcfaInGameplay()) {
      // (On the title screen only the scene's own step is used: a START key
      // message as well would arrive once the title menu is up and press
      // whatever the pointer is on.)
      const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                              std::chrono::steady_clock::now().time_since_epoch()).count();
      if (now - g_title_seen_ms.load() < 500) g_press_start = true;
      else QueueKey(kKeyStart);
      e.set_handled(true);
      return;
    }
    using Button = rex::ui::MouseEvent::Button;
    if (!g_menu_open) {
      // In a mission or AC TEST the buttons are the pilot's (KEY CONFIGURATION), but for the forward side button: START, which
      // opens the pause menu.
      if (e.button() != Button::kX2) return;
      if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: the forward side button (START) in a mission");
      QueueKey(kKeyStart);
      e.set_handled(true);
      return;
    }
    if (e.button() == Button::kLeft) {
      ++g_left_clicks;
      g_left_down = true;
    }
    else if (e.button() == Button::kRight) ++g_right_clicks;
    else if (e.button() == Button::kMiddle) {
      QueueKey(kKeyY);
      ++g_middle_clicks;
    } else if (e.button() == Button::kX1) {
      QueueKey(kKeyX);
      ++g_side_clicks;
    }
    else if (e.button() == Button::kX2) QueueKey(kKeyStart);
    else return;
    e.set_handled(true);  // not for the keyboard emulation's mouse-button keys
  }
  void OnMouseUp(rex::ui::MouseEvent& e) override {
    if (e.button() == rex::ui::MouseEvent::Button::kLeft) g_left_down = false;
    if (!g_menu_open || ImGuiWantsMouse()) return;
    using Button = rex::ui::MouseEvent::Button;
    if (e.button() == Button::kLeft || e.button() == Button::kRight) e.set_handled(true);
  }
  void OnMouseWheel(rex::ui::MouseEvent& e) override {
    if ((!g_menu_open && !g_apply_decal.load()) || ImGuiWantsMouse()) return;
    if (g_apply_decal.load()) g_decal_wheel += e.scroll_y();
    else g_wheel += e.scroll_y();
    e.set_handled(true);
  }
};
Listener g_listener;

// --- guest memory, read with care: a dialog's pointers may lead to memory the game has released ---

uintptr_t g_ok_lo = 0, g_ok_hi = 0;  // (reset at each tick: a region may be released between ticks)
bool Readable(const uint8_t* p, size_t n) {
#ifdef _WIN32
  const uintptr_t a = reinterpret_cast<uintptr_t>(p);
  if (a >= g_ok_lo && a + n <= g_ok_hi) return true;
  MEMORY_BASIC_INFORMATION mbi;
  if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
  g_ok_lo = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
  g_ok_hi = g_ok_lo + mbi.RegionSize;
  return a + n <= g_ok_hi;
#else
  (void)p; (void)n;
  return true;
#endif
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
// Heap objects and the game's own data.
bool Pointer(uint32_t p) { return p >= 0x40000000u && p < 0xC0000000u && (p & 3) == 0; }
bool CodePointer(uint32_t p) { return p >= 0x82000000u && p < 0x83000000u; }

// A dialog still counts while it looks like one: a class with code behind it and a sane control array.
bool Live(const uint8_t* base, uint32_t d) {
  if (!Pointer(d)) return false;
  const uint32_t vt = Load32(base, d), array = Load32(base, d + 0x18), count = Load32(base, d + 0x1C);
  return CodePointer(vt) && CodePointer(Load32(base, vt + 7 * 4)) && Pointer(array) && count > 0 && count <= 400;
}

// GAME SETTINGS (BRIGHTNESS, MUSIC, SOUND, VOICE, VIBRATION): its sliders lie beside its rows and take no highlight. The value is the
// slider's; the script reads it when a pad's Left or Right steps the row, adds or takes off 1, and puts what comes out into use. So a
// place on the bar is taken in the same way: the slider is set to one beside the value wanted, and the row is stepped onto it.
struct RowSlider {
  uint32_t dialog = 0, slider = 0;
  int to = 0;
  bool dragging = false;
  int tries = 0, tried = -1;  // (a row that does not answer is let go)
} g_row_slider;
// A scroll bar being dragged: the list or grid it belongs to and where the bar is.
struct ScrollDrag {
  uint32_t dialog = 0, control = 0;
  float top = 0, bottom = 0;
} g_scroll_drag;
bool KeysWaiting() {
  std::lock_guard<std::mutex> lock(g_queue_mutex);
  return !g_queue.empty();
}

uint32_t g_scratch = 0;  // 0x40 bytes of guest memory: a rectangle, a key message

struct Rect {
  float l = 0, t = 0, r = 0, b = 0;
  bool Holds(float x, float y) const { return x >= l && x <= r && y >= t && y <= b; }
};

// Asks the game for a control's rectangle: four floats (left, top, right,
// bottom) in menu space.
bool ControlRect(PPCContext& ctx, uint8_t* base, uint32_t control, Rect& out, float ox = 0.0f, float oy = 0.0f) {
  if (!g_scratch || !Pointer(Load32(base, control + 0x10))) return false;
  for (int i = 0; i < 4; ++i) Store32(base, g_scratch + 4 * i, 0);
  ctx.r3.u64 = g_scratch;
  ctx.r4.u64 = control;
  sub_82646FE0(ctx, base);
  out = {LoadFloat(base, g_scratch), LoadFloat(base, g_scratch + 4), LoadFloat(base, g_scratch + 8),
         LoadFloat(base, g_scratch + 12)};
  // (ox, oy: where the dialog's own corner is, when its rectangles are relative to it)
  return out.r - out.l >= 1.0f && out.b - out.t >= 1.0f && out.l + ox >= -50.0f && out.t + oy >= -50.0f &&
         out.r + ox <= kMenuWidth + 50.0f && out.b + oy <= kMenuHeight + 50.0f;
}

struct Hit {
  uint32_t control = 0, id = 0;
  Rect rect;
  bool list = false;  // a row of a scrolling list (the save slots): rect is the row's
  int row = 0;        // which row of the whole list
  bool edge = false;  // a row of a list that would scroll if it were selected
  bool selector = false;  // a value between two arrows (class 0x82068F30): rect takes the arrows in
  bool grid = false;  // a cell of a grid (the parts and their categories): rect is the cell's
  int dx = 0, dy = 0; // how far the cell is from the selected one
  bool scrolls = false;  // the grid has more than it shows, so it moves under the pointer when the selection does
  bool across = false;   // the grid is a row (the slots), not a column (the parts)
  int tab = -1;          // DESIGN's row of tabs: which one (the row only shows the folder, it does not choose it)
  uint32_t dialog = 0;     // the dialog the control is in: the top one, or a panel in it
  uint32_t container = 0;  // the top dialog's control that the panel is (0: the control is in the top dialog itself)
  // The panels the control is in, outermost first: each a dialog and its control that is the next panel.
  std::vector<std::pair<uint32_t, uint32_t>> path;
  float ox = 0, oy = 0;    // where that dialog's rectangles start in menu space
  bool slider = false;     // a slider in a panel: rect is its row (bar and arrows), bar the bar
  int arrow = 0;           // an arrow at the end of a row that has more than it shows: -1 the left one, 1 the right one
  Rect bar;
};

// The grids of ASSEMBLE and the like (class 0x82068938: the parts down the
// left, their categories along the top) keep two of the list objects above,
// one for each direction: control + 0x40 across and + 0x64 down, each with
// + 4 the selected one, + 8 how many show, + 0xC how many there are, + 0x10
// the first shown. The cells share the control's rectangle evenly, and a
// list longer than it shows goes round (the cell after the last is the first).
// + 0x1C and + 0x20 say which cells show for a selection (see FirstFor).
constexpr uint32_t kGridClass = 0x82068938;
// (PAINT's EMBLEM and EDIT IMAGE list their images in a grid of a class of its own, made from that one.)
constexpr uint32_t kImageGridClass = 0x8204DB88;
// (and the image editor's grid of pieces)
constexpr uint32_t kPieceGridClass = 0x8206BB78;
// (and DESIGN's: the schematics, one column of them, and the row of tabs over it)
constexpr uint32_t kSchematicsClass = 0x8206AA58, kSchematicTabsClass = 0x8206AAB0;
constexpr uint32_t kTradeSceneClass = 0x8205AAE8;
constexpr uint32_t kDesignSceneClass = 0x8204E210;
// (the dialog the list is on, and the one that shows a schematic's sheet)
constexpr uint32_t kSchematicsDialogClass = 0x8206ABF0, kSchematicSheetClass = 0x82047820;
bool IsGridClass(uint32_t cls) {
  return cls == kGridClass || cls == kImageGridClass || cls == kPieceGridClass || cls == kSchematicsClass || cls == kSchematicTabsClass;
}
constexpr uint32_t kSelectorClass = 0x82068F30;
constexpr uint32_t kButtonClass = 0x82068E30;
struct Axis {
  int selected = 0, shown = 1, total = 1, first = 0, place = 0, mode = 0;
  bool Load(const uint8_t* base, uint32_t a) {
    selected = int(Load32(base, a + 4));
    shown = int(Load32(base, a + 8));
    total = int(Load32(base, a + 0xC));
    first = int(Load32(base, a + 0x10));
    place = int(Load32(base, a + 0x1C));
    mode = int(Load32(base, a + 0x20));
    if (first == -1 && total <= shown) first = 0;  // (TUNE's grids, which never scroll, keep -1 there)
    return shown >= 1 && shown <= 32 && total >= 1 && total <= 4000 && selected >= 0 && selected < total && first >= 0 && first < total;
  }
  // How far the cell at `at` (of those shown) is from the selected one, or false when the cell is empty.
  bool Delta(int at, int& d) const {
    if (total <= shown) {
      if (first + at >= total) return false;
      d = first + at - selected;
      return true;
    }
    // (The cells shown are the ones from the first on, going round.)
    const int from_first = ((selected - first) % total + total) % total;
    d = at - from_first;
    return true;
  }
  // The first cell shown when `at` is the selected one, as the game works it out (sub_82429688): a list keeps its selection at the top
  // (place 0), in the middle (1) or at the bottom (2) of what shows, as far as its ends let it; or it goes round (mode 1) or by whole
  // pages (mode 2). MISSION SELECT's is of the middle kind: six show, and the fifth selected is the list a row further.
  int FirstFor(int at) const {
    if (mode == 2) return at / shown * shown;
    if (place < 0 || place > 2) return 0;
    const int first_cell = at - (place == 0 ? 0 : place == 1 ? std::min(shown / 2, total / 2) : std::min(shown - 1, total - 1));
    return mode == 1 ? first_cell : std::clamp(first_cell, 0, std::max(total - shown, 0));
  }
  // Whether selecting the cell `by` from the selected one moves the list under the pointer.
  bool Scrolls(int by) const { return total > shown && FirstFor(((selected + by) % total + total) % total) != FirstFor(selected); }
};

// A scrolling list (the save slots) is one control that keeps its own rows, as
// in Armored Core 4: control + 0x34 is the selected row, + 0x38 how many rows
// show, + 0x3C how many there are, + 0x40 the first row shown. The rows share
// the control's rectangle evenly.
// (PAINT's lists of layers, DECAL's and EDIT IMAGE's, are lists of this kind in classes of their own, 180 wide.)
constexpr uint32_t kDecalLayersClass = 0x8204CDA0, kImageLayersClass = 0x8206B7E8;
// EDIT IMAGE's piece editor: its dialog and scene, where the picture is on the screen, the row of colours under it.
constexpr uint32_t kPieceEditorClass = 0x8206B210, kPieceEditorSceneClass = 0x8204F290;
constexpr float kPictureLeft = 312.0f, kPictureTop = 115.0f, kPictureSize = 510.0f, kPieceUnitsPerPixel = 0.5f;
constexpr float kSwatchLeft = 871.0f, kSwatchPitch = 42.9f, kSwatchTop = 552.0f;
bool ListRows(const uint8_t* base, uint32_t control, const Rect& r, int& selected, int& shown, int& total, int& first) {
  const uint32_t cls = Load32(base, control);
  const bool layers = cls == kDecalLayersClass || cls == kImageLayersClass;
  if (r.b - r.t < 200.0f || (r.r - r.l < 200.0f && !layers)) return false;
  selected = int(Load32(base, control + 0x34));
  shown = int(Load32(base, control + 0x38));
  total = int(Load32(base, control + 0x3C));
  first = int(Load32(base, control + 0x40));
  return shown >= 2 && shown <= 16 && total >= 1 && total <= 2000 && selected >= 0 && selected < total && first >= 0 && first < total;
}

// A message or question (class 0x8206D238) keeps its controls' rectangles
// relative to its own box, which is drawn in the middle of the menu: the first
// control is the box, from (0, 0) to its size. Returns how far the dialog's
// rectangles are from menu space.
constexpr uint32_t kPromptClass = 0x8206D238;
void DialogOrigin(PPCContext& ctx, uint8_t* base, uint32_t dialog, float& dx, float& dy) {
  dx = dy = 0;
  if (Load32(base, dialog) != kPromptClass) {
    // A small dialog opened beside a button (the lobby's MEMBERS) keeps its
    // controls relative to its own corner, which is at +0x70 / +0x74 (a
    // dialog over the whole screen has 0, 0 there, then 1280, 720).
    const float ox = LoadFloat(base, dialog + 0x70), oy = LoadFloat(base, dialog + 0x74);
    if (ox >= 0.0f && ox < kMenuWidth && oy >= 0.0f && oy < kMenuHeight) {
      dx = ox;
      dy = oy;
    }
    return;
  }
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    Rect r;
    if (!Pointer(c) || !ControlRect(ctx, base, c, r)) continue;
    if (r.l == 0.0f && r.t == 0.0f) {
      dx = (kMenuWidth - r.r) * 0.5f;
      dy = (kMenuHeight - r.b) * 0.5f;
      return;
    }
  }
}

// Whether the dialog is a message that shows no button: its three buttons
// are always there, and the ones a message does not use have the id 0.
// So is a page that ends with "PRESS A BUTTON": the Mission Report (scene MissionDebriefingScene).
constexpr uint32_t kMissionReportSceneClass = 0x82053EE8;
constexpr uint32_t kPartnerReportSceneClass = 0x820453D0;  // the same after a mission with a partner
bool PromptWithoutButtons(const uint8_t* base, uint32_t dialog) {
  const uint32_t owner = Load32(base, dialog + 8);
  const uint32_t scene = Pointer(owner) ? Load32(base, owner) : 0;
  const bool report = scene == kMissionReportSceneClass || scene == kPartnerReportSceneClass;
  if (Load32(base, dialog) != kPromptClass && !report) return false;
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count == 0 || count > 400) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (Pointer(c) && Load32(base, c) == kButtonClass && Load32(base, c + 4) != 0) return false;
  }
  return true;
}

// The control under (x, y) in menu space: something shown, with an id, that is
// not the dialog's whole background. The last match wins (drawn on top).
constexpr uint32_t kChildDialogClass = 0x82068E88;  // a control that holds a dialog of its own (see ChildDialog)
constexpr uint32_t kSaveListClass = 0x820663E8;  // a save list (SAVE / LOAD / DELETE GAME): +0x34 the row selected
constexpr uint32_t kSliderClass = 0x82068EE0;       // +0x34 least, +0x38 most, +0x3C value, +0x40 step, +0x44 the bar (four floats)
// A panel's own dialog, as the game itself gets it (sub_82646C10, sub_82423A00): the panel (0x38 bytes long) has a view (+0x10), and the
// view has the dialog (+0xC). The three are made one after the other, so the dialog mostly lies right after the panel in memory, but not
// when a gap of just the panel's size was free: then something else follows the panel, and the place after it says nothing.
constexpr uint32_t kDialogViewClass = 0x82067108;
uint32_t ChildDialog(const uint8_t* base, uint32_t panel) {
  const uint32_t view = Load32(base, panel + 0x10);
  if (!Pointer(view) || !Readable(base + view, 0x10) || Load32(base, view) != kDialogViewClass) return 0;
  const uint32_t dialog = Load32(base, view + 0xC);
  return Pointer(dialog) && Readable(base + dialog, 0x70) ? dialog : 0;
}
// (x, y: in the dialog's own space; dx, dy: where that space starts in the menu's.)
bool HitTestAt(PPCContext& ctx, uint8_t* base, uint32_t dialog, float x, float y, float dx, float dy, int depth, Hit& out) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count == 0 || count > 400) return false;
  bool found = false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    // (+0x14: 0x40 shown, 0x20 can be chosen; PARTNERSHIP greyed out is shown without the second.)
    if (!Pointer(c) || !Readable(base + c + 0x14, 1) || (base[c + 0x14] & 0x60) != 0x60) continue;
    const uint32_t id = Load32(base, c + 4);
    Rect r;
    // A panel (the colour editor's RGB, HSV and PALETTE): what is under the
    // pointer inside it. With nothing there the panel itself is the hit, as
    // any control with an id is.
    if (const uint32_t child = Load32(base, c) == kChildDialogClass ? ChildDialog(base, c) : 0; child && depth < 2 && ControlRect(ctx, base, c, r, dx, dy) && r.Holds(x, y)) {
      Hit h;
      if (HitTestAt(ctx, base, child, x - r.l, y - r.t, dx + r.l, dy + r.t, depth + 1, h)) {
        h.container = c;
        h.path.insert(h.path.begin(), {dialog, c});
        out = h;
        found = true;
        continue;
      }
    }
    // A slider in a panel: its own rectangle is the filled part of the bar,
    // so the bar itself is used, with the arrow at each end of it.
    if (Load32(base, c) == kSliderClass && depth > 0 && id != 0 && id != 0xFFFFFFFFu) {
      const Rect bar = {LoadFloat(base, c + 0x44), LoadFloat(base, c + 0x48), LoadFloat(base, c + 0x4C), LoadFloat(base, c + 0x50)};
      // (the row: its name before the bar, its number after it)
      const Rect row = {bar.l - 105.0f, bar.t - 8.0f, bar.r + 85.0f, bar.b + 8.0f};
      if (bar.r - bar.l >= 20.0f && bar.b - bar.t >= 4.0f && row.Holds(x, y)) {
        Hit h = {c, id, row};
        h.slider = true;
        h.bar = bar;
        h.dialog = dialog;
        h.ox = dx;
        h.oy = dy;
        out = h;
        found = true;
      }
      continue;
    }
    if (Load32(base, c) == kSchematicTabsClass) {
      // DESIGN's tabs show which folder the list is of; the folder itself is the screen's (Left / Right on a pad).
      const int tabs = int(Load32(base, c + 0x48));
      if (tabs < 1 || tabs > 32 || !ControlRect(ctx, base, c, r, dx, dy) || !r.Holds(x, y)) continue;
      const float cw = (r.r - r.l) / float(tabs);
      Hit h;
      h.control = c;
      h.id = id;
      h.tab = std::min(int((x - r.l) / cw), tabs - 1);
      h.rect = {r.l + h.tab * cw, r.t, r.l + (h.tab + 1) * cw, r.b};
      h.dialog = dialog;
      h.ox = dx;
      h.oy = dy;
      out = h;
      found = true;
      continue;
    }
    if (IsGridClass(Load32(base, c))) {
      Axis ax, ay;
      // A row with an id of its own that has more than it shows (the colour
      // editor's PALETTE, 12 of 72) has an arrow just outside each end.
      if (id != 0 && id != 0xFFFFFFFFu && ControlRect(ctx, base, c, r, dx, dy) && y >= r.t && y <= r.b &&
          ((x >= r.l - 20.0f && x < r.l) || (x > r.r && x <= r.r + 20.0f)) && ax.Load(base, c + 0x40) &&
          ay.Load(base, c + 0x64) && ay.shown == 1 && ax.total > ax.shown) {
        Hit h;
        h.control = c;
        h.id = id;
        h.grid = true;
        h.across = true;
        h.arrow = x < r.l ? -1 : 1;
        // (one past the end of what shows: the row scrolls by one)
        int at_first = 0, at_last = 0;
        ax.Delta(0, at_first);
        ax.Delta(ax.shown - 1, at_last);
        h.dx = h.arrow < 0 ? at_first - 1 : at_last + 1;
        h.rect = {x < r.l ? r.l - 20.0f : r.r, r.t, x < r.l ? r.l : r.r + 20.0f, r.b};
        h.dialog = dialog;
        h.ox = dx;
        h.oy = dy;
        out = h;
        found = true;
        continue;
      }
      if (!ControlRect(ctx, base, c, r, dx, dy) || !r.Holds(x, y) || !ax.Load(base, c + 0x40) || !ay.Load(base, c + 0x64)) continue;
      const float cw = (r.r - r.l) / float(ax.shown), ch = (r.b - r.t) / float(ay.shown);
      const int cx = std::min(int((x - r.l) / cw), ax.shown - 1), cy = std::min(int((y - r.t) / ch), ay.shown - 1);
      Hit h;
      if (!ax.Delta(cx, h.dx) || !ay.Delta(cy, h.dy)) continue;
      h.control = c;
      h.id = id;
      h.grid = true;
      h.across = ax.shown > 1;
      // (A row always goes round under the pointer, by the grid's own scrolling or, in TUNE, because the script
      // puts the chosen group first: it never follows the pointer, only a click.)
      h.scrolls = h.across || ax.total > ax.shown || ay.total > ay.shown;
      h.rect = {r.l + cx * cw, r.t + cy * ch, r.l + (cx + 1) * cw, r.t + (cy + 1) * ch};
      // (a cell whose selection moves the column: with every move of the pointer it would run on)
      h.edge = ay.Scrolls(h.dy);
      h.dialog = dialog;
      h.ox = dx;
      h.oy = dy;
      out = h;
      found = true;
      continue;
    }
    if (id == 0 || id == 0xFFFFFFFFu) continue;
    // (Plain pictures and texts can carry an id too: the sort list's frame has its list's.)
    const uint32_t cls = Load32(base, c);
    if (cls == 0x82065308u || cls == 0x82065358u || cls == 0x820652B8u) continue;
    if (!ControlRect(ctx, base, c, r, dx, dy)) continue;
    // A selector (OPTION's REGULATIONS, COCKPIT's two) is the value's own
    // rectangle; its arrows are pictures just outside it, left and right.
    const bool selector = Load32(base, c) == kSelectorClass;
    if (selector) {
      r.l -= 14.0f;
      r.r += 14.0f;
    }
    if (r.r - r.l > 1200.0f && r.b - r.t > 600.0f) continue;
    // COLORING's PATTERN button has its caption over it as a control of its
    // own (id 0x3F0), which the highlight cannot leave: the button under it
    // is the one to point at.
    if (id == 0x03F0 && found && out.id == 0x1FB9) continue;
    if (r.Holds(x, y)) {
      Hit h = {c, id, r};
      h.dialog = dialog;
      h.ox = dx;
      h.oy = dy;
      h.selector = selector;
      int selected, shown, total, first;
      if (ListRows(base, c, r, selected, shown, total, first)) {
        const float pitch = (r.b - r.t) / float(shown);
        const int at = std::min(int((y - r.t) / pitch), shown - 1);
        if (first + at >= total) continue;
        h.list = true;
        h.row = first + at;
        // (The list scrolls on when its last row shown is selected and there are more below, and the same at
        // the top: pointing there would run through the whole list a row at a time.)
        h.edge = (at == shown - 1 && first + shown < total) || (at == 0 && first > 0);
        // (A list of layers keeps the selected layer in one place and moves the others past it: pointing there
        // would run through the whole list, so only a click selects.)
        if (cls == kDecalLayersClass || cls == kImageLayersClass) h.edge = true;
        h.rect = {r.l, r.t + at * pitch, r.r, r.t + (at + 1) * pitch};
      }
      out = h;
      found = true;
    }
  }
  return found;
}
// For the tests (acfa_log_mouse_menu): what the grids and sliders of the
// dialog on top, and of its panels, are set to, logged when it changes.
// "state: grid <id> selected <across>,<down>", "state: slider <id> value <n>" and, for a panel, which of its
// controls has its highlight: "state: panel <id> focus <id>".
// The id a selector is logged under: its own, or, for one inside a panel that has no id of its own (OPTION's COCKPIT and
// CONTROL OPTIONS rows, GAME SETTINGS' VIBRATION), the id of that panel: the row the highlight is on.
std::unordered_map<uint32_t, uint32_t> g_owner_id;
void LogValues(const uint8_t* base, uint32_t dialog, int depth, std::vector<std::pair<uint32_t, uint64_t>>& seen, uint32_t owner = 0) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (depth > 2 || !Pointer(array) || count == 0 || count > 400) return;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c)) continue;
    const uint32_t cls = Load32(base, c);
    if (cls == kChildDialogClass) {
      // (a panel: which of its controls has its highlight)
      const uint32_t child = ChildDialog(base, c), at = child ? Load32(base, child + 0x68) : 0;
      seen.push_back({c, Pointer(at) ? Load32(base, at + 4) : 0});
      if (child) LogValues(base, child, depth + 1, seen, Load32(base, c + 4));
    } else if (cls == kDecalLayersClass || cls == kImageLayersClass) {
      // (a list of layers: which layer is selected)
      seen.push_back({c, Load32(base, c + 0x34)});
    } else if (IsGridClass(cls)) {
      seen.push_back({c, (uint64_t(Load32(base, c + 0x44)) << 32) | Load32(base, c + 0x68)});
    } else if (cls == kSaveListClass) {
      // (the save lists of SAVE GAME, LOAD GAME and DELETE GAME: the row selected, which the pad's up / down move)
      seen.push_back({c, Load32(base, c + 0x34)});
    } else if (cls == kSliderClass) {
      seen.push_back({c, Load32(base, c + 0x3C)});
    } else if (cls == kSelectorClass) {
      // (a selector: the value it is set to; FILE SETTINGS' CATEGORY: which folder, 0 for USER 01. Every selector is
      // logged, so the pad tests can see a value row change)
      seen.push_back({c, Load32(base, c + 0x34)});
      if (owner) g_owner_id[c] = owner;
    }
  }
}
// The settings rows that show their value as a label beside them, not in a selector of their own (CONTROL OPTIONS: KEY TYPE,
// AUTO SIGHTING, AUTO BOOST, AUTO PURGE): when a label's text changes while the highlight stays on the same row, that row's
// value has changed (left / right on it). For the menu test suite: "[acfa] state: value <row> <text>". A label that changes as the
// highlight comes to a row is that row's help line: "[acfa] state: help <row> <text>" (its first 40 letters).
// Two classes of text control: most labels, and the help line under the System menu. Both hold what they draw at +0x10; when that is a
// text, its +0x28 points to the text itself, UTF-16, ending with 0, kept right behind it at +0x30 (a picture has other values there).
constexpr uint32_t kLabelClass = 0x82065308, kHelpLabelClass = 0x820652B8;
std::string LabelText(const uint8_t* base, uint32_t c) {
  const uint32_t drawn = Load32(base, c + 0x10);
  if (!Pointer(drawn)) return {};
  const uint32_t text = Load32(base, drawn + 0x28);
  if (text != drawn + 0x30) return {};
  std::string t;
  for (uint32_t k = 0; k < 40; ++k) {
    const uint16_t ch = uint16_t(base[text + 2 * k] << 8 | base[text + 2 * k + 1]);
    if (ch == 0) break;
    if ((ch >= 0xA0 && ch <= 0xFF) || ch == 0x2019) {  // (French and Spanish: an accent, for the log)
      t += '?';
      continue;
    }
    if (ch < 0x20 || ch > 0x7E) return {};  // (not a value's text: the labels drawn letter by letter as a screen opens, and others)
    t += char(ch);
  }
  return t;
}
void LogLabelValues(const uint8_t* base, uint32_t dialog) {
  static uint32_t s_dialog = 0, s_row = 0;
  static std::unordered_map<uint32_t, std::string> s_text;
  const uint32_t focused = Load32(base, dialog + 0x68);
  const uint32_t row = Pointer(focused) ? Load32(base, focused + 4) : 0;
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count == 0 || count > 400) return;
  const bool same = dialog == s_dialog && row == s_row;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c)) continue;
    const bool help = Load32(base, c) == kHelpLabelClass;   // (always a help line, also when its text comes a moment after the highlight)
    if (!help && Load32(base, c) != kLabelClass) continue;
    std::string t = LabelText(base, c);
    auto it = s_text.find(c);
    if (same && !help && row != 0 && it != s_text.end() && !t.empty() && !it->second.empty() && t != it->second)   // (row 0: no row highlighted, a loading screen's dots)
      REXLOG_INFO("[acfa] state: value {:04X} {}", row, t);
    else if (dialog == s_dialog && (help || row != s_row) && row != 0 && it != s_text.end() && !t.empty() && !it->second.empty() && t != it->second)
      REXLOG_INFO("[acfa] state: help {:04X} {}", row, t);
    s_text[c] = std::move(t);
  }
  if (!same) {
    if (dialog != s_dialog) s_text.clear();
    s_dialog = dialog;
    s_row = row;
  }
}

void LogValueChanges(const uint8_t* base, uint32_t dialog) {
  static std::vector<std::pair<uint32_t, uint64_t>> last;
  std::vector<std::pair<uint32_t, uint64_t>> now;
  LogValues(base, dialog, 0, now);
  for (const auto& [c, v] : now) {
    bool same = false;
    for (const auto& [lc, lv] : last) same = same || (lc == c && lv == v);
    if (same) continue;
    if (IsGridClass(Load32(base, c))) {
      REXLOG_INFO("[acfa] state: grid {:04X} selected {},{}", Load32(base, c + 4), uint32_t(v >> 32), uint32_t(v));
    } else if (Load32(base, c) == kChildDialogClass) {
      REXLOG_INFO("[acfa] state: panel {:04X} focus {:04X}", Load32(base, c + 4), uint32_t(v));
    } else if (Load32(base, c) == kDecalLayersClass || Load32(base, c) == kImageLayersClass) {
      REXLOG_INFO("[acfa] state: layers {:04X} row {}", Load32(base, c + 4), uint32_t(v));
    } else if (Load32(base, c) == kSaveListClass) {
      REXLOG_INFO("[acfa] state: list {:04X} row {}", Load32(base, c + 4), uint32_t(v));
    } else if (Load32(base, c) == kSelectorClass) {
      uint32_t id = Load32(base, c + 4);
      if (id == 0) {
        const auto it = g_owner_id.find(c);
        if (it != g_owner_id.end()) id = it->second;
      }
      if (id == 0) {
        // (a selector beside its row, not in it: the row the highlight is on, which the D-pad's left / right just changed)
        const uint32_t focused = Load32(base, dialog + 0x68);
        if (Pointer(focused)) id = Load32(base, focused + 4);
      }
      REXLOG_INFO("[acfa] state: selector {:04X} value {}", id, uint32_t(v));
    } else {
      REXLOG_INFO("[acfa] state: slider {:04X} value {}", Load32(base, c + 4), uint32_t(v));
    }
  }
  last = std::move(now);
  LogLabelValues(base, dialog);
}

bool HitTest(PPCContext& ctx, uint8_t* base, uint32_t dialog, float x, float y, Hit& out) {
  float dx = 0, dy = 0;
  DialogOrigin(ctx, base, dialog, dx, dy);
  return HitTestAt(ctx, base, dialog, x - dx, y - dy, dx, dy, 0, out);
}

constexpr uint32_t kPictureClass = 0x82065308;
// Every control of a dialog that is a plain picture and shown, with its rectangle in the dialog's own space: fn(rect) until it says true.
template <typename Fn>
bool AnyPicture(PPCContext& ctx, uint8_t* base, uint32_t dialog, Fn&& fn) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count > 400) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c) || Load32(base, c) != kPictureClass || !(base[c + 0x14] & 0x40)) continue;
    Rect r;
    if (ControlRect(ctx, base, c, r) && fn(r)) return true;
  }
  return false;
}

// A list or grid with more than it shows: what its scroll bar and its arrows are for. (The layouts give no tie between them, so the
// bar and the arrows are found by where they are: beside the list and as high as it, above and below its middle.)
struct Scroller {
  uint32_t control = 0, id = 0;
  bool grid = false, across = false;
  Rect rect;
  int selected = 0, total = 0;
};
template <typename Fn>
bool FindScroller(PPCContext& ctx, uint8_t* base, uint32_t dialog, Scroller& out, Fn&& fits) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count > 400) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c) || !(base[c + 0x14] & 0x40)) continue;
    const uint32_t cls = Load32(base, c);
    if (cls == kPictureClass || cls == kButtonClass || cls == kChildDialogClass || cls == kSchematicTabsClass) continue;
    Scroller s;
    s.control = c;
    s.id = Load32(base, c + 4);
    if (s.id == 0xFFFFFFFFu) s.id = 0;
    if (!ControlRect(ctx, base, c, s.rect)) continue;
    if (IsGridClass(cls)) {
      Axis ax, ay;
      if (!ax.Load(base, c + 0x40) || !ay.Load(base, c + 0x64)) continue;
      s.grid = true;
      s.across = ay.shown == 1 && ax.shown > 1;
      const Axis& a = s.across ? ax : ay;
      if (a.total <= (s.across && s.id == 0 ? 1 : a.shown)) continue;  // (the row of slots goes round though it shows them all)
      s.selected = a.selected;
      s.total = a.total;
    } else {
      int shown = 0, first = 0;
      if (s.id == 0 || !ListRows(base, c, s.rect, s.selected, shown, s.total, first) || s.total <= shown) continue;
    }
    if (fits(s)) {
      out = s;
      return true;
    }
  }
  return false;
}

// The scroll bar under (x, y), in the dialog's own space.
bool ScrollBarAt(PPCContext& ctx, uint8_t* base, uint32_t dialog, float x, float y, Scroller& out, Rect& bar) {
  return AnyPicture(ctx, base, dialog, [&](const Rect& r) {
    const float width = r.r - r.l, height = r.b - r.t;
    if (width < 8.0f || width > 14.0f || height < 150.0f || !Rect{r.l - 5.0f, r.t, r.r + 5.0f, r.b}.Holds(x, y)) return false;
    bar = r;
    return FindScroller(ctx, base, dialog, out, [&](const Scroller& s) {
      if (s.across || s.id == 0 || std::abs(s.rect.t - r.t) > 30.0f || std::abs(s.rect.b - r.b) > 30.0f) return false;
      const bool before = r.r <= s.rect.l + 12.0f && r.r >= s.rect.l - 40.0f, after = r.l >= s.rect.r - 12.0f && r.l <= s.rect.r + 40.0f;
      // (some bars lie on the list's own edge: there only the bar itself is the bar)
      return (before && x <= std::max(r.r, s.rect.l)) || (after && x >= std::min(r.l, s.rect.r));
    });
  });
}

// The arrow under (x, y) just outside a list's or grid's ends: -1 back, 1 on, 0 none.
int ScrollArrowAt(PPCContext& ctx, uint8_t* base, uint32_t dialog, float x, float y, Scroller& out) {
  int way = 0;
  AnyPicture(ctx, base, dialog, [&](const Rect& r) {
    const float width = r.r - r.l, height = r.b - r.t;
    const bool lying = width >= 14.0f && width <= 32.0f && height >= 8.0f && height <= 18.0f;     // (up, down)
    const bool standing = height >= 14.0f && height <= 32.0f && width >= 8.0f && width <= 18.0f;  // (left, right)
    if ((!lying && !standing) || !Rect{r.l - 6.0f, r.t - 4.0f, r.r + 6.0f, r.b + 4.0f}.Holds(x, y)) return false;
    return FindScroller(ctx, base, dialog, out, [&](const Scroller& s) {
      const float cx = (r.l + r.r) * 0.5f, cy = (r.t + r.b) * 0.5f;
      if (!s.across && lying && cx > s.rect.l && cx < s.rect.r) {
        if (cy < s.rect.t && cy > s.rect.t - 30.0f) way = -1;
        else if (cy > s.rect.b - 5.0f && cy < s.rect.b + 30.0f) way = 1;
      } else if (s.across && standing && cy > s.rect.t && cy < s.rect.b) {
        if (cx < s.rect.l && cx > s.rect.l - 30.0f) way = -1;
        else if (cx > s.rect.r && cx < s.rect.r + 30.0f) way = 1;
      }
      return way != 0;
    });
  });
  return way;
}

// Selects a row of a list or grid as pointing at it does.
void ScrollTo(PPCContext& ctx, uint8_t* base, const Scroller& s, int to) {
  to = std::clamp(to, 0, s.total - 1);
  if (to == s.selected) return;
  if (!s.grid) {
    Store32(base, s.control + 0x34, uint32_t(to));
    return;
  }
  if (s.id == 0) {  // (ASSEMBLE's and the like: their script steps its own selection)
    g_asm_place = s.across ? to - s.selected : 0;
    g_asm_part = s.across ? 0 : to - s.selected;
    g_asm_press = false;
    g_asm_ms = NowMs();
    return;
  }
  Store32(base, g_scratch + 0x10, Load32(base, s.control + 0x44));
  Store32(base, g_scratch + 0x14, Load32(base, s.control + 0x68));
  Store32(base, g_scratch + 0x18, uint32_t(s.across ? to - s.selected : 0));
  Store32(base, g_scratch + 0x1C, uint32_t(s.across ? 0 : to - s.selected));
  ctx.r3.u64 = g_scratch + 0x20;
  ctx.r4.u64 = s.control;
  ctx.r5.u64 = g_scratch + 0x10;
  ctx.r6.u64 = g_scratch + 0x18;
  sub_8242B488(ctx, base);
  ctx.r3.u64 = s.control;
  ctx.r4.u64 = 5;
  sub_82646B30(ctx, base);
}

// The mouse on a dialog's scroll bars and arrows; true when it was for one of them.
bool ScrollParts(PPCContext& ctx, uint8_t* base, uint32_t dialog, float mx, float my, bool click, bool held, bool log) {
  float dx = 0, dy = 0;
  DialogOrigin(ctx, base, dialog, dx, dy);
  const float x = mx - dx, y = my - dy;
  Scroller s;
  if (click) {
    Rect bar;
    if (ScrollBarAt(ctx, base, dialog, x, y, s, bar)) {
      g_scroll_drag = {dialog, s.control, bar.t, bar.b};
    } else if (const int way = ScrollArrowAt(ctx, base, dialog, x, y, s)) {
      if (AsmWaiting() && s.id == 0) return true;
      if (log) REXLOG_INFO("[acfa] mouse menu: the {} arrow of list {:04X}", way < 0 ? "first" : "last", s.id);
      if (s.id == 0) {  // (their script goes round by itself, so the step is given to it as it is)
        g_asm_place = s.across ? way : 0;
        g_asm_part = s.across ? 0 : way;
        g_asm_press = false;
        g_asm_ms = NowMs();
      } else {
        ScrollTo(ctx, base, s, s.selected + way);
      }
      return true;
    }
  }
  if ((!held && !click) || g_scroll_drag.dialog != dialog) return false;
  // (held: the list follows until the button is let go, wherever the pointer goes)
  if (!FindScroller(ctx, base, dialog, s, [&](const Scroller& f) { return f.control == g_scroll_drag.control; })) {
    g_scroll_drag = {};
    return false;
  }
  const float t = std::clamp((y - g_scroll_drag.top) / std::max(g_scroll_drag.bottom - g_scroll_drag.top, 1.0f), 0.0f, 1.0f);
  const int to = int(std::lround(t * float(s.total - 1)));
  if (to != s.selected) {
    if (log) REXLOG_INFO("[acfa] mouse menu: the scroll bar of list {:04X} to row {} of {}", s.id, to + 1, s.total);
    ScrollTo(ctx, base, s, to);
  }
  return true;
}

// The slider beside a row (GAME SETTINGS) whose bar is under (x, y), in the dialog's own space: the slider, or 0.
uint32_t RowSliderAt(const uint8_t* base, uint32_t dialog, float x, float y) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (!Pointer(array) || count > 400) return 0;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c) || Load32(base, c) != kSliderClass || !(base[c + 0x14] & 0x40)) continue;
    const Rect bar = {LoadFloat(base, c + 0x44), LoadFloat(base, c + 0x48), LoadFloat(base, c + 0x4C), LoadFloat(base, c + 0x50)};
    if (bar.r - bar.l >= 20.0f && Rect{bar.l - 4.0f, bar.t - 10.0f, bar.r + 4.0f, bar.b + 10.0f}.Holds(x, y)) return c;
  }
  return 0;
}
// Gives the row its next step towards where the pointer put the slider, once the game has taken the last one.
void StepRowSlider(PPCContext& ctx, uint8_t* base, uint32_t dialog, bool log) {
  RowSlider& s = g_row_slider;
  if (!s.slider) return;
  if (dialog != s.dialog || Load32(base, s.slider) != kSliderClass) {
    s = {};
    return;
  }
  if (KeysWaiting()) return;
  const int at = int(Load32(base, s.slider + 0x3C)), least = int(Load32(base, s.slider + 0x34));
  if (at == s.to) {
    if (!s.dragging) s = {};
    return;
  }
  static int64_t last = 0;
  if (NowMs() - last < 40) return;  // (the key just taken is a frame or two from being answered)
  last = NowMs();
  if (s.to != s.tried) s.tries = 0;
  s.tried = s.to;
  if (++s.tries > 5) {
    s = {};
    return;
  }
  const bool up = s.to > least;
  if (log) REXLOG_INFO("[acfa] mouse menu: the row's slider to {}", s.to);
  ctx.r3.u64 = s.slider;
  ctx.r4.u64 = uint32_t(up ? s.to - 1 : s.to + 1);
  sub_8242AC28(ctx, base);
  QueueKey(up ? kKeyRight : kKeyLeft);
}

// The pair of small arrows a row draws round its value (the match forms, OPTION's pages), when (x, y) is on one: -1 left, 1 right.
int RowArrowAt(PPCContext& ctx, uint8_t* base, uint32_t dialog, const Rect& row, float x, float y) {
  Rect found[2];
  int n = 0;
  AnyPicture(ctx, base, dialog, [&](const Rect& r) {
    const float width = r.r - r.l, height = r.b - r.t;
    if (width < 9.0f || width > 13.0f || height < 17.0f || height > 21.0f || r.l < row.l || r.r > row.r) return false;
    const float cy = (r.t + r.b) * 0.5f;
    if (cy < row.t || cy > row.b) return false;
    if (n < 2) found[n] = r;
    ++n;
    return false;
  });
  if (n != 2) return 0;
  if (found[0].l > found[1].l) std::swap(found[0], found[1]);
  for (int i = 0; i < 2; ++i) {
    if (x >= found[i].l - 12.0f && x <= found[i].r + 12.0f) return i == 0 ? -1 : 1;
  }
  return 0;
}

void DumpDialog(PPCContext& ctx, uint8_t* base, uint32_t dialog, int depth = 0) {
  const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
  if (depth > 3 || !Pointer(array) || count > 400) return;
  REXLOG_INFO("[acfa] mouse menu: dialog {:08X} class {:08X}, {} controls, highlight {:08X}", dialog, Load32(base, dialog), count,
              Load32(base, dialog + 0x68));
  {
    std::string words;
    for (uint32_t o = 0x20; o < 0x120; o += 4) words += fmt::format(" {:X}", Load32(base, dialog + o));
    REXLOG_INFO("[acfa]   dialog +20:{}", words);
  }
  for (uint32_t i = 0; i < count && i < 120; ++i) {
    const uint32_t c = Load32(base, array + i * 4);
    if (!Pointer(c)) continue;
    Rect r;
    const bool ok = ControlRect(ctx, base, c, r);
    REXLOG_INFO("[acfa]   {:3} {:08X} class {:08X} id {:04X} flags {:02X} rect {} ({:.0f},{:.0f})-({:.0f},{:.0f})", i, c,
                Load32(base, c), Load32(base, c + 4), Readable(base + c + 0x14, 1) ? base[c + 0x14] : 0, ok ? "ok" : "--", r.l, r.t,
                r.r, r.b);
    const uint32_t cls = Load32(base, c);
    if (cls != 0x82065308 && cls != 0x82065358 && cls != 0x820652B8 && cls != 0x82068E30) {
      std::string words;
      for (uint32_t o = 0x18; o < 0x118; o += 4) words += fmt::format(" {:X}", Load32(base, c + o));
      REXLOG_INFO("[acfa]       +18:{}", words);
    }
    int selected, shown, total, first;
    if (ok && Load32(base, c + 4) != 0 && ListRows(base, c, r, selected, shown, total, first))
      REXLOG_INFO("[acfa]       a list: row {} selected, {} shown of {}, first {}", selected, shown, total, first);
    if (const uint32_t child = cls == kChildDialogClass ? ChildDialog(base, c) : 0) DumpDialog(ctx, base, child, depth + 1);
  }
}

}  // namespace

// The title menu's dialog (NEW GAME 1F4, LOAD GAME 1F5, MULTIPLAYER 1F6): the title scene's own, at scene + 0x40, while the scene is in
// state 8; 0 when it is not up. It is in no list of dialogs, so the state line for the test tools asks here (acfa_hooks.cpp).
uint32_t AcfaLiveHighlight(const uint8_t* base, uint32_t dialog) {
  if (!Live(base, dialog)) return 0;
  const uint32_t control = Load32(base, dialog + 0x68);
  return Pointer(control) ? control : 0;
}

bool AcfaDialogLive(const uint8_t* base, uint32_t dialog) { return Live(base, dialog); }

uint32_t AcfaTitleDialog(const uint8_t* base) {
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  const uint32_t scene = g_title_scene.load();
  if (ms - g_title_seen_ms.load() >= 500 || g_title_state.load() != 8 || !Pointer(scene)) return 0;
  const uint32_t dialog = Load32(base, scene + 0x40);
  return Live(base, dialog) ? dialog : 0;
}

// PRESS START BUTTON is not a key message: the title scene's per-frame update
// (sub_823E0880) looks at which pad pressed START, kept at scene + 0xCC (-1
// while none has), and when one has, makes it the player's and goes on
// (sub_823DE9B8, then sub_823E06E0). Its state is at scene + 0xA4: 0 and 10
// are the PRESS START screen. A click there names the first pad, and the
// scene's own code does the rest.
//
// The pad's own START leaves scene + 0xCC at -1; left set, the scene takes the
// start for one made from an invitation and goes to MULTI (state 12). So it is
// put back as soon as sub_823DE9B8 has made that pad the player's: the second
// time at the title (after QUIT TO TITLE) the scene goes all the way to its
// menu within the same frame.
bool g_press_pad_set = false;  // (the game's thread only)

REX_EXTERN(__imp__sub_823DE9B8);
REX_HOOK_RAW(sub_823DE9B8) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_823DE9B8(ctx, base);
  if (g_press_pad_set && Pointer(scene)) {
    Store32(base, scene + 0xCC, 0xFFFFFFFF);
    g_press_pad_set = false;
  }
}

REX_EXTERN(__imp__sub_823E0880);
REX_HOOK_RAW(sub_823E0880) {
  const uint32_t scene = ctx.r3.u32;
  g_title_seen_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
  if (Pointer(scene)) {
    g_ok_lo = g_ok_hi = 0;
    g_title_scene = scene;
    g_title_state = Load32(base, scene + 0xA4);
  }
  if (REXCVAR_GET(acfa_log_mouse_menu) && Pointer(scene)) {
    static uint32_t last_state = ~0u, last_pad = ~1u;
    const uint32_t s = Load32(base, scene + 0xA4), p = Load32(base, scene + 0xCC);
    if (s != last_state || p != last_pad) {
      REXLOG_INFO("[acfa] mouse menu: title state {} pad {:08X}", s, p);
      last_state = s;
      last_pad = p;
    }
  }
  if (g_press_start.load() && Pointer(scene)) {
    g_ok_lo = g_ok_hi = 0;
    const uint32_t state = Load32(base, scene + 0xA4);
    if (state == 0 || state == 10) {
      g_press_start = false;
      if (int32_t(Load32(base, scene + 0xCC)) < 0) {
        Store32(base, scene + 0xCC, 0);
        g_press_pad_set = true;
        if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: PRESS START taken (title state {})", state);
      }
    }
  }
  __imp__sub_823E0880(ctx, base);
}

// EDIT COLOR's script asks: is a colour of the set picked (then, as many
// times as the colour's number, "one more?"), and was it clicked.
bool EditColorRequest(uint32_t request) {
  switch (request) {
    case kAcfaScriptEcAny: {
      const int place = g_ec_place.exchange(-1);
      if (place < 0 || NowMs() - g_ec_ms.load() > 1000) {
        g_ec_press = false;
        return false;
      }
      g_ec_count = place;
      return true;
    }
    case kAcfaScriptEcPlace: {
      const int n = g_ec_count.load();
      if (n <= 0) return false;
      g_ec_count = n - 1;
      return true;
    }
    case kAcfaScriptEcPress: return g_ec_press.exchange(false);
  }
  return false;
}

bool AcfaMouseMenuScriptRequest(uint32_t request) {
  if (request >= kAcfaScriptEcAny && request <= kAcfaScriptEcPress) return EditColorRequest(request);
  if (request >= kAcfaScriptEcAt && request < kAcfaScriptEcAt + 8) {
    // (for the tests: which colour of the set the script has selected after a pick)
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] state: colour set place {}", request - kAcfaScriptEcAt);
    return false;
  }
  // (for the tests: ASSEMBLE's and SHOP's view after Y, and the selected part's place in the list before and after a sort)
  if (request >= kAcfaScriptAsmView && request < kAcfaScriptAsmSortTo + 400) {
    if (REXCVAR_GET(acfa_log_mouse_menu)) {
      if (request < kAcfaScriptAsmSortFrom) REXLOG_INFO("[acfa] state: parts view {}", request - kAcfaScriptAsmView);
      else if (request < kAcfaScriptAsmSortTo) REXLOG_INFO("[acfa] state: sorting, the part is at {}", request - kAcfaScriptAsmSortFrom);
      else REXLOG_INFO("[acfa] state: sorted, the part is at {}", request - kAcfaScriptAsmSortTo);
    }
    return false;
  }
  if (NowMs() - g_asm_ms.load() > 1000) {
    g_asm_place = 0;
    g_asm_part = 0;
    g_asm_press = false;
    g_col_skip = false;
    g_tune_to = -1;
    return false;
  }
  // (for the tests: where TUNE's bar is when a click on it is taken: the setting the script asks about first)
  static std::atomic<int> tune_from{-1};
  if (request >= kAcfaScriptTuneUp && request <= kAcfaScriptTuneDown + kAcfaTuneMost && g_tune_to.load() >= 0) {
    int none = -1;
    tune_from.compare_exchange_strong(none, int(request - (request >= kAcfaScriptTuneDown ? kAcfaScriptTuneDown : kAcfaScriptTuneUp)));
  }
  if (request >= kAcfaScriptTuneDown) return g_tune_to.load() >= 0 && g_tune_to.load() < int(request - kAcfaScriptTuneDown);
  if (request >= kAcfaScriptTuneUp) return g_tune_to.load() > int(request - kAcfaScriptTuneUp);
  auto step = [](std::atomic<int>& n, int way) {
    const int v = n.load();
    if (v * way <= 0) return false;
    n = v - way;
    return true;
  };
  switch (request) {
    case kAcfaScriptAsmAny: return AsmWaiting();
    case kAcfaScriptAsmNextPart: return step(g_asm_part, 1);
    case kAcfaScriptAsmPrevPart: return step(g_asm_part, -1);
    case kAcfaScriptAsmNextPlace: return step(g_asm_place, 1);
    case kAcfaScriptAsmPrevPlace: return step(g_asm_place, -1);
    case kAcfaScriptAsmPress: return g_asm_press.exchange(false);
    case kAcfaScriptColSkip: return g_col_skip.exchange(false);
    case kAcfaScriptTuneTaken: {
      const int from = tune_from.exchange(-1), to = g_tune_to.exchange(-1);
      if (from >= 0 && to >= 0 && REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] state: TUNE's bar was at {}, asked to {}", from, to);
      return false;
    }
  }
  return false;
}

// Dialogs the game does not open with the call the port watches (PAINT's
// EMBLEM, DECAL and EDIT IMAGE are of this kind): a dialog that is given its
// highlight tells the port where its list is (AcfaNoteDialog).
REX_EXTERN(__imp__sub_826454C0);
REX_HOOK_RAW(sub_826454C0) {
  AcfaNoteDialog(base, ctx.r3.u32);
  __imp__sub_826454C0(ctx, base);
}

// DESIGN's folder, by any input: the scene's own handlers for Left and Right step it (a pad's Left / Right, and the clicks on a tab
// above). For the test tools (acfa_log_state) each step is logged as "state: design folder tab <n>" (1 ALL to 9 ENEMY, as the tabs
// are counted); nothing else is changed.
namespace {
void LogDesignFolder(const uint8_t* base, uint32_t scene) {
  if (!REXCVAR_GET(acfa_log_state) || !Pointer(scene) || Load32(base, scene) != kDesignSceneClass) return;
  const uint32_t keeper = Load32(base, scene + 0x2BC), data = Pointer(keeper) ? Load32(base, keeper + 4) : 0;
  if (Pointer(data)) REXLOG_INFO("[acfa] state: design folder tab {}", int(Load32(base, data + 0x8380)) + 1);
}
}  // namespace
REX_EXTERN(__imp__sub_82389818);
REX_HOOK_RAW(sub_82389818) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82389818(ctx, base);
  LogDesignFolder(base, scene);
}
REX_EXTERN(__imp__sub_82389870);
REX_HOOK_RAW(sub_82389870) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82389870(ctx, base);
  LogDesignFolder(base, scene);
}
bool AcfaMouseMenuApplyDecal() { return g_apply_decal.load(); }

// PAINT, DECAL: the APPLY DECAL screen's update, once a frame (screen, seconds). + 0x240 / + 0x244: the decal's width and height, which
// the d-pad changes by 4 from 4 to 256; + 0x248: 1 once the decal is on the AC to be looked at. (Armored Core 4's is sub_8230FE78.)
//   moving the mouse    turns the part, as the right stick does; with Shift moves it, as the left stick does
//   wheel               sizes the decal; with Ctrl its width, with Alt its height; with Shift rolls the part, as LT and RT do
//   left / right button apply / back; middle and side buttons Y and X
REX_EXTERN(__imp__sub_82384370);
REX_HOOK_RAW(sub_82384370) {
  constexpr uint32_t kWidth = 0x240, kHeight = 0x244, kPlaced = 0x248;
  constexpr int kStep = 4, kLeast = 4, kMost = 256, kDegreesPerNotch = 5;
  const uint32_t screen = ctx.r3.u32;
  g_apply_decal_ms = NowMs();
  const uint32_t view = Load32(base, screen + 0x18) + 0x160;
  g_decal_view = view;
  const int notches = g_decal_wheel.load() / 120;  // (a notch is 120)
  g_decal_wheel -= notches * 120;
#ifdef _WIN32
  const bool shift = AcfaKeyHeld(VK_SHIFT), ctrl = AcfaKeyHeld(VK_CONTROL), alt = AcfaKeyHeld(VK_MENU);  // (the test's keys with acfa_test_input)
#else
  const bool shift = false, ctrl = false, alt = false;
#endif
  if (notches && shift) {
    g_decal_roll += notches * kDegreesPerNotch;
  } else if (notches && Load32(base, screen + kPlaced) == 0) {
    auto grow = [&](uint32_t at) { Store32(base, screen + at, uint32_t(std::clamp(int(Load32(base, screen + at)) + notches * kStep, kLeast, kMost))); };
    if (!alt) grow(kWidth);
    if (!ctrl) grow(kHeight);
  }
  __imp__sub_82384370(ctx, base);
  if (REXCVAR_GET(acfa_log_mouse_menu)) {
    static uint32_t last_screen = 0, last_w = 0, last_h = 0, last_placed = 0;
    static int64_t last_ms = 0;
    const uint32_t w = Load32(base, screen + kWidth), h = Load32(base, screen + kHeight), placed = Load32(base, screen + kPlaced);
    const bool fresh = screen != last_screen || NowMs() - last_ms > 500;
    if (fresh || w != last_w || h != last_h) REXLOG_INFO("[acfa] state: decal size {},{}", w, h);
    if (placed != last_placed) REXLOG_INFO("[acfa] state: decal {}", placed ? "placed" : "being placed");
    // The view of the part (sub_82463CA8): the right stick turns it and the triggers roll it (its matrix at + 0x100), the left stick
    // moves it (+ 0x140, + 0x144).
    static float last_m[6] = {}, last_x = 0, last_y = 0;
    const float m[6] = {LoadFloat(base, view + 0x100), LoadFloat(base, view + 0x104), LoadFloat(base, view + 0x108),
                        LoadFloat(base, view + 0x120), LoadFloat(base, view + 0x124), LoadFloat(base, view + 0x128)};  // (its x and z)
    const float x = LoadFloat(base, view + 0x140), y = LoadFloat(base, view + 0x144);
    float moved = 0;
    for (int i = 0; i < 6; ++i) moved += std::abs(m[i] - last_m[i]);
    if (moved > 0.01f) {
      REXLOG_INFO("[acfa] state: decal view turned to {:.3f},{:.3f},{:.3f} {:.3f},{:.3f},{:.3f}", m[0], m[1], m[2], m[3], m[4], m[5]);
      std::copy(m, m + 6, last_m);
    }
    if (std::abs(x - last_x) + std::abs(y - last_y) > 0.02f) {
      REXLOG_INFO("[acfa] state: decal view moved to {:.2f},{:.2f}", x, y);
      last_x = x;
      last_y = y;
    }
    last_screen = screen;
    last_w = w;
    last_h = h;
    last_placed = placed;
    last_ms = NowMs();
  }
}

// The view of an AC follows the pad (view, seconds; the pad's state: held + 4, pressed + 0xC, left stick + 0x10, right stick + 0x18, the
// two triggers + 0x20). On APPLY DECAL it gets the mouse's movement in the same way: the pad's state says it while the view reads it, and is
// put back. The game turns by whole degrees: by a stick held for a third of a second and pushed past 0.6 (a trigger past 0.8), or by
// one degree for each press.
REX_EXTERN(__imp__sub_82463CA8);
REX_HOOK_RAW(sub_82463CA8) {
  constexpr uint32_t kHeld = 4, kPressed = 0xC, kLeftX = 0x10, kLeftY = 0x14, kRightX = 0x18, kRightY = 0x1C, kTriggerA = 0x20, kTriggerB = 0x24;
  constexpr uint32_t kTurnTime = 0xF0, kRollTime = 0xF4;
  constexpr uint32_t kRightUp = 0x400000, kRightDown = 0x800000, kRightLeft = 0x1000000, kRightRight = 0x2000000, kRollOn = 0x100, kRollBack = 0x200;
  constexpr float kDegreesPerPixel = 0.25f, kFull = 180.0f, kStickNeeded = 0.6f, kTriggerNeeded = 0.8f;  // (a full stick turns 180 degrees a second)
  const uint32_t view = ctx.r3.u32;
  const float seconds = float(ctx.f1.f64);
  if (view != g_decal_view.load() || !g_apply_decal.load() || seconds <= 0.0f || (!g_decal_dx.load() && !g_decal_dy.load() && !g_decal_roll.load())) {
    __imp__sub_82463CA8(ctx, base);
    return;
  }
  uint32_t pad = 0;
  {
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.s64 = -1;
    sub_823F5CC8(ctx, base);
    pad = ctx.r3.u32;
  }
  if (!Pointer(pad) && !CodePointer(pad)) {
    __imp__sub_82463CA8(ctx, base);
    return;
  }
  uint8_t kept[0x28];
  std::memcpy(kept, base + pad, sizeof(kept));
  auto store = [&](uint32_t at, float value) { Store32(base, at, std::bit_cast<uint32_t>(value)); };
  auto press = [&](uint32_t bits) {
    Store32(base, pad + kHeld, Load32(base, pad + kHeld) | bits);
    Store32(base, pad + kPressed, Load32(base, pad + kPressed) | bits);
  };
#ifdef _WIN32
  const bool shift = AcfaKeyHeld(VK_SHIFT);
#else
  const bool shift = false;
#endif
  bool turned = false, rolled = false;
  if (shift && (g_decal_dx.load() || g_decal_dy.load())) {
    constexpr float kPixelsPerSecond = 720.0f;  // (a full left stick)
    store(pad + kLeftX, float(g_decal_dx.exchange(0)) / 16.0f / (kPixelsPerSecond * seconds));
    store(pad + kLeftY, -float(g_decal_dy.exchange(0)) / 16.0f / (kPixelsPerSecond * seconds));
  } else if (!shift) {
    auto whole = [&](std::atomic<int>& moved) {  // the whole degrees moved so far; the rest waits for the next frame
      const int degrees = int(float(moved.load()) / 16.0f * kDegreesPerPixel);
      moved -= int(float(degrees) * 16.0f / kDegreesPerPixel);
      return degrees;
    };
    const int right = whole(g_decal_dx), down = whole(g_decal_dy);
    if (right || down) {
      const float x = float(right) / (kFull * seconds), y = -float(down) / (kFull * seconds);
      press((right > 0 ? kRightRight : right < 0 ? kRightLeft : 0) | (down > 0 ? kRightDown : down < 0 ? kRightUp : 0));
      store(pad + kRightX, x);
      store(pad + kRightY, y);
      store(view + kTurnTime, std::max(std::abs(x), std::abs(y)) >= kStickNeeded ? 1.0f : 0.0f);
      turned = true;
    }
  }
  if (const int roll = g_decal_roll.load()) {
    // (all of it in one frame, or a degree a frame when that is too little for the trigger's own way)
    const float much = float(std::abs(roll)) / (kFull * seconds);
    const bool all = much >= kTriggerNeeded;
    press(roll > 0 ? kRollOn : kRollBack);
    store(pad + kTriggerA, all && roll > 0 ? much : 0.0f);
    store(pad + kTriggerB, all && roll < 0 ? much : 0.0f);
    store(view + kRollTime, all ? 1.0f : 0.0f);
    g_decal_roll -= all ? roll : (roll > 0 ? 1 : -1);
    if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: the part rolled by {}", all ? roll : (roll > 0 ? 1 : -1));
    rolled = true;
  }
  __imp__sub_82463CA8(ctx, base);
  std::memcpy(base + pad, kept, sizeof(kept));
  if (turned) store(view + kTurnTime, 0.0f);
  if (rolled) store(view + kRollTime, 0.0f);
}

void AcfaMouseMenuSetHost(AcfaMouseMenuHost host) {
  g_window_size = std::move(host.window_size);
  g_free_mouse = std::move(host.free_mouse);
}
rex::ui::WindowInputListener* AcfaMouseMenuListener() { return &g_listener; }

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
  const bool log = REXCVAR_GET(acfa_log_mouse_menu);

  if (!g_scratch) {
    ctx.r3.u64 = 0x40;
    ctx.r4.u64 = kSourceFile;
    ctx.r5.u64 = 1;
    sub_821D0790(ctx, base);
    g_scratch = ctx.r3.u32;
    if (!g_scratch) return;
  }

  uint32_t dialog = AcfaTopDialog(base);
  if (!Live(base, dialog)) dialog = 0;
  if (!dialog) {
    // The title menu (NEW GAME / LOAD GAME / MULTIPLAYER) is the title
    // scene's own dialog, at scene + 0x40, while the scene is in state 8.
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    const uint32_t scene = g_title_scene.load();
    if (ms - g_title_seen_ms.load() < 500 && g_title_state.load() == 8 && Pointer(scene)) {
      dialog = Load32(base, scene + 0x40);
      if (!Live(base, dialog)) dialog = 0;
    }
  }
  if ((dialog != 0) != g_menu_open.load()) {
    g_menu_open = dialog != 0;
    // The keyboard emulation hides and locks the pointer while it looks
    // around (mouse look in a mission); with a menu or a question up (the
    // pause question, say) the pointer must be free.
    rex::input::mnk::SetMouseLookActive(dialog == 0);
  }
  static uint32_t dumped = 0;
  if (log && dialog != dumped) {
    dumped = dialog;
    if (dialog) DumpDialog(ctx, base, dialog);
    else REXLOG_INFO("[acfa] mouse menu: no dialog");
  }
  const int left = g_left_clicks.exchange(0), right = g_right_clicks.exchange(0), wheel = g_wheel.exchange(0);
  if (!dialog || Load32(base, dialog) != kPieceEditorClass) {
    g_middle_clicks = 0;
    g_side_clicks = 0;
  }
  // DECAL's APPLY DECAL screen (after an image is picked for a layer, or MOVE): it has no dialog, the pad works on the part and the
  // decal themselves. It is up while its update runs with no dialog over it (sub_82384370, where the mouse's part is described). A
  // question over it, "Apply decal to the selected location?", does not end it: the screen is back when the question goes.
  {
    static bool up = false, freed = false;
    const int64_t since = NowMs() - g_apply_decal_ms.load();
    const bool question = dialog != 0 && Load32(base, dialog) == kPromptClass;
    if (!up && dialog == 0 && since < 250) {
      up = true;
      g_decal_dx = g_decal_dy = g_decal_wheel = g_decal_roll = 0;
      if (log) REXLOG_INFO("[acfa] state: APPLY DECAL is up");
    } else if (up && ((dialog != 0 && !question) || (dialog == 0 && since > 600))) {
      up = false;
      if (log) REXLOG_INFO("[acfa] state: APPLY DECAL is over");
    }
    const bool on = up && dialog == 0;
    g_apply_decal = on;
    // (The pointer is locked to the window there, with every input device, so that the turning does not end at the screen's edge.)
    if (on != freed && g_free_mouse && !AcfaTestInputOn()) g_free_mouse(freed = on);
  }
  if (!dialog) return;
  if (log) LogValueChanges(base, dialog);

  // The picture is 1280 x 720 shown at the shape the game is set to (16:9 in
  // the menus, the display's during a mission), in the middle of the window.
  const auto [w, h] = g_window_size();
  if (w == 0 || h == 0) return;
  const float shape = float(std::max(REXCVAR_GET(video_mode_width), 1)) / float(std::max(REXCVAR_GET(video_mode_height), 1));
  const float picture_h = std::min(float(h), float(w) / shape), picture_w = picture_h * shape;
  const float ox = (float(w) - picture_w) * 0.5f, oy = (float(h) - picture_h) * 0.5f;
  // Whether the pointer moved is taken before where it is: a move that arrived between the two was marked as seen with the place before
  // it, and the end of a drag was lost (the piece editor, 2026-12-23). Not used by the time this returns, it is put back for the next pass.
  struct PointerMoved {
    bool now = g_moved.exchange(false);
    ~PointerMoved() {
      if (now) g_moved = true;
    }
    bool Take() { return std::exchange(now, false); }
  } pointer_moved;
  const float mx = (float(g_x.load()) - ox) * kMenuWidth / picture_w, my = (float(g_y.load()) - oy) * kMenuHeight / picture_h;
  if (log) {  // (for the tests: a case that says pointing changes nothing must show that the pointer was there)
    static int at_x = -1, at_y = -1;
    const int now_x = int(std::lround(mx)), now_y = int(std::lround(my));
    if (now_x != at_x || now_y != at_y) REXLOG_INFO("[acfa] mouse menu: pointer at {},{}", at_x = now_x, at_y = now_y);
  }

  // EDIT IMAGE's piece editor (a piece of a layer being placed): there is no
  // highlight there, the pad's sticks, d-pad and triggers work on the piece
  // itself. The piece is the scene's (the dialog's owner): + 0x36C / + 0x370
  // where it is, + 0x374 / + 0x378 how wide and high (negative: flipped),
  // + 0x37C how far it is turned; its colour is the dialog's + 0x138.
  //   drag on the picture      moves the piece
  //   wheel                    sizes it (both ways at once); with Ctrl its width, with Alt its height
  //   Shift + wheel            turns it
  //   click on a colour        takes that colour
  //   click on OK / Back in the list of keys, or right click for Back
  if (Load32(base, dialog) == kPieceEditorClass) {
    const uint32_t scene = Load32(base, dialog + 8);
    if (!Pointer(scene) || Load32(base, scene) != kPieceEditorSceneClass) return;
    static bool dragging = false;
    static float last_x = 0, last_y = 0, rest_x = 0, rest_y = 0;
    static int wheel_left = 0;
    const bool moved_now = pointer_moved.Take();
    const bool down = g_left_down.load();
    const bool on_picture = mx >= kPictureLeft && mx <= kPictureLeft + kPictureSize && my >= kPictureTop && my <= kPictureTop + kPictureSize;
    auto get = [&](uint32_t o) { return int32_t(Load32(base, scene + o)); };
    auto put = [&](uint32_t o, int v) { Store32(base, scene + o, uint32_t(v)); };
    bool changed = false;
    if (right > 0) QueueKey(kKeyB);
    // Flip (X and Y on a pad, which this screen reads from the pad itself and
    // not as key messages): the side button and the middle button turn over
    // the piece's two "flipped" bits (+ 0x388: 1 left to right, 2 top to bottom).
    {
      const int middle = g_middle_clicks.exchange(0), side = g_side_clicks.exchange(0);
      int flips = get(0x388);
      if (side & 1) flips ^= 1;
      if (middle & 1) flips ^= 2;
      if (flips != get(0x388)) {
        put(0x388, flips);
        changed = true;
      }
    }
    if (left > 0 && on_picture) {
      dragging = true;
      last_x = mx;
      last_y = my;
      rest_x = rest_y = 0;
    }
    if (!down) dragging = false;
    if (dragging && moved_now) {
      rest_x += (mx - last_x) * kPieceUnitsPerPixel;
      rest_y += (my - last_y) * kPieceUnitsPerPixel;
      last_x = mx;
      last_y = my;
      const int sx = int(rest_x), sy = int(rest_y);
      if (sx != 0 || sy != 0) {
        rest_x -= float(sx);
        rest_y -= float(sy);
        // (the pad's own limits)
        put(0x36C, std::clamp(get(0x36C) + sx, -255, 255));
        put(0x370, std::clamp(get(0x370) + sy, -255, 255));
        changed = true;
      }
    }
    wheel_left += wheel;
    const int notches = wheel_left / 120;
    wheel_left -= notches * 120;
    if (notches != 0) {
#ifdef _WIN32
      const bool shift = AcfaKeyHeld(VK_SHIFT), ctrl = AcfaKeyHeld(VK_CONTROL),
                 alt = AcfaKeyHeld(VK_MENU);   // (the test's keys with acfa_test_input)
#else
      const bool shift = false, ctrl = false, alt = false;
#endif
      auto grow = [&](uint32_t o) {
        const int v = get(o), size = std::abs(v) + notches;
        put(o, (v < 0 ? -1 : 1) * std::clamp(size, 1, 127));
      };
      if (shift) {
        // (4096 to the full turn, kept from -2048 to 2047 as the game keeps it)
        put(0x37C, ((get(0x37C) + notches * 64 + 2048) % 4096 + 4096) % 4096 - 2048);
      } else {
        if (!alt) grow(0x374);
        if (!ctrl) grow(0x378);
      }
      changed = true;
    }
    if (left > 0 && !on_picture) {
      if (my >= kSwatchTop && my <= kSwatchTop + 36.0f && mx >= kSwatchLeft - 20.0f && mx <= kSwatchLeft + 7.5f * kSwatchPitch) {
        // The colour is stepped as the triggers step it (their key messages:
        // the screen's own handler moves its mark along the row too).
        const int colour = std::clamp(int(std::lround((mx - kSwatchLeft) / kSwatchPitch)), 0, 7);
        const int steps = colour - int(Load32(base, dialog + 0x138));
        if (log) REXLOG_INFO("[acfa] mouse menu: piece editor, colour {} ({} steps)", colour, steps);
        for (int i = 0; i < std::abs(steps); ++i) QueueKey(steps > 0 ? kKeyRT : kKeyLT);
      } else if (mx >= 838.0f && mx <= 1172.0f && my >= 420.0f && my <= 446.0f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: piece editor, OK");
        QueueKey(kKeyA);
      } else if (mx >= 838.0f && mx <= 1172.0f && my >= 468.0f && my <= 494.0f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: piece editor, Back");
        QueueKey(kKeyB);
      }
    }
    if (log) {
      // (+ 0x388: 1 flipped left to right, 2 top to bottom. Logged on every change, and once on coming in.)
      static int last[7] = {0x7FFFFFFF};
      static int64_t last_ms = 0;
      const int now[7] = {get(0x36C), get(0x370), get(0x374), get(0x378), get(0x37C), int(Load32(base, dialog + 0x138)), get(0x388) & 3};
      const int64_t ms = NowMs();
      if (std::memcmp(last, now, sizeof now) != 0 || ms - last_ms > 500) {
        std::memcpy(last, now, sizeof now);
        REXLOG_INFO("[acfa] state: piece at {},{} size {},{} turned {} colour {} flip {}{}", now[0], now[1], now[2], now[3], now[4],
                    now[5], now[6], changed ? " (mouse)" : "");
      }
      last_ms = ms;
    }
    return;
  }
  if (right > 0) QueueKey(kKeyB);
  // (The wheel reports 120 a notch; a finer wheel adds up to notches here. One row a notch, three at most in a tick.)
  static int wheel_rest = 0;
  wheel_rest += wheel;
  const int notches = wheel_rest / 120;
  wheel_rest -= notches * 120;
  if (notches != 0 && Load32(base, dialog) == kSchematicsDialogClass) {
    // DESIGN: Up and Down go from the list's ends to the row of tabs and
    // back, so there the wheel moves the list's selection itself (as pointing
    // at a row does), and stops at the list's ends.
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; Pointer(array) && i < count && i < 400; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      Axis ay;
      if (!Pointer(c) || Load32(base, c) != kSchematicsClass || !ay.Load(base, c + 0x64)) continue;
      const int to = std::clamp(ay.selected - std::clamp(notches, -3, 3), 0, ay.total - 1);
      if (to == ay.selected) break;
      if (log) REXLOG_INFO("[acfa] mouse menu: wheel, list grid {:04X} by 0,{}", Load32(base, c + 4), to - ay.selected);
      Store32(base, g_scratch + 0x10, Load32(base, c + 0x44));
      Store32(base, g_scratch + 0x14, Load32(base, c + 0x68));
      Store32(base, g_scratch + 0x18, 0);
      Store32(base, g_scratch + 0x1C, uint32_t(to - ay.selected));
      ctx.r3.u64 = g_scratch + 0x20;
      ctx.r4.u64 = c;
      ctx.r5.u64 = g_scratch + 0x10;
      ctx.r6.u64 = g_scratch + 0x18;
      sub_8242B488(ctx, base);
      ctx.r3.u64 = c;
      ctx.r4.u64 = 5;
      sub_82646B30(ctx, base);
      break;
    }
  } else {
    for (int i = 0; i < std::min(std::abs(notches), 3); ++i) QueueKey(notches > 0 ? kKeyUp : kKeyDown);
  }

  const bool held = g_left_down.load();
  if (!held) {
    g_scroll_drag = {};
    g_row_slider.dragging = false;
  }
  StepRowSlider(ctx, base, dialog, log);
  const bool moved = pointer_moved.Take();
  if (!moved && left == 0) return;
  // (For the test tools: the pointer put in the picture's top left corner logs the controls again.)
  if (log && moved && mx >= 0.0f && mx < 6.0f && my >= 0.0f && my < 6.0f) DumpDialog(ctx, base, dialog);
  // (and at the top right corner, the dialog's and its owner's own memory, for comparing before and after)
  if (log && moved && mx > 1274.0f && mx <= 1280.0f && my >= 0.0f && my < 6.0f) {
    for (int which = 0; which < 2; ++which) {
      const uint32_t at = which == 0 ? dialog : Load32(base, dialog + 8);
      if (!Pointer(at)) continue;
      for (uint32_t o = 0; o < 0x500; o += 0x20) {
        std::string words;
        for (uint32_t k = 0; k < 0x20; k += 4) words += fmt::format(" {:08X}", Load32(base, at + o + k));
        REXLOG_INFO("[acfa] raw: {} {:08X} +{:03X}:{}", which == 0 ? "dialog" : "owner", at, o, words);
      }
    }
  }
  // (and at the bottom left corner, the dialogs under it on its list)
  if (log && moved && mx >= 0.0f && mx < 6.0f && my > 714.0f && my <= 720.0f) {
    for (uint32_t d : AcfaTopDialogs(base)) {
      if (d != dialog && Live(base, d)) DumpDialog(ctx, base, d);
    }
  }
  if (g_row_slider.dragging) {
    const uint32_t c = g_row_slider.slider;
    float ox2 = 0, oy2 = 0;
    DialogOrigin(ctx, base, dialog, ox2, oy2);
    const float l = LoadFloat(base, c + 0x44), r = LoadFloat(base, c + 0x4C);
    const int least = int(Load32(base, c + 0x34)), most = int(Load32(base, c + 0x38));
    g_row_slider.to = least + int(std::lround(std::clamp((mx - ox2 - l) / std::max(r - l, 1.0f), 0.0f, 1.0f) * float(most - least)));
    return;
  }
  if (ScrollParts(ctx, base, dialog, mx, my, left > 0, held, log)) return;
  // TUNE: the bar of the thing being tuned runs from 216 to 668, 276 down (50
  // steps), with an arrow at each end. A click on an arrow is Left or Right,
  // which the screen's script takes as one step down or up. A click on the bar
  // sets it to the step under the pointer, and moving with the button held
  // drags it: where to is left for the script (kAssembleScript), which moves
  // it with the pad's own step. TUNE is told by its column of four (the only
  // grid from 192 to 412 down the left).
  {
    static bool dragging = false;
    if (!held) dragging = false;
    const bool on_row = my >= 264.0f && my <= 288.0f && mx >= 194.0f && mx <= 690.0f;
    bool tune = false;
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; (dragging || (left > 0 && on_row)) && !tune && i < count; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      Rect r;
      tune = Pointer(c) && IsGridClass(Load32(base, c)) && ControlRect(ctx, base, c, r) && std::abs(r.t - 192.0f) < 3.0f &&
             std::abs(r.b - 412.0f) < 3.0f && r.r < 200.0f;
    }
    if (tune) {
      constexpr float kBarLeft = 216.0f, kBarRight = 668.0f;
      if (!dragging && (mx < kBarLeft || mx > kBarRight)) {
        if (log) REXLOG_INFO("[acfa] mouse menu: TUNE's {} arrow", mx < 400.0f ? "left" : "right");
        QueueKey(mx < 400.0f ? kKeyLeft : kKeyRight);
        return;
      }
      static int last_to = -1;
      const float at = std::clamp((mx - kBarLeft) / (kBarRight - kBarLeft), 0.0f, 1.0f);
      const int to = int(std::lround(at * float(kAcfaTuneMost)));
      if (!dragging || to != last_to) {
        if (log) REXLOG_INFO("[acfa] mouse menu: TUNE's bar to {}", to);
        last_to = to;
        g_tune_to = to;
        g_asm_ms = NowMs();
      }
      dragging = true;
      return;
    }
    dragging = false;
  }
  // COLORING: the strip of the AC's parts along the top (a grid from 98 to
  // 679, the only one there) has an arrow at each end; a click on one is one
  // part back or on, taken by the screen's script as a pick in the strip is.
  if (left > 0 && my >= 150.0f && my <= 180.0f && ((mx >= 78.0f && mx < 98.0f) || (mx > 679.0f && mx <= 696.0f))) {
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      Rect r;
      if (!Pointer(c) || !IsGridClass(Load32(base, c)) || Load32(base, c + 4) != 0 || !ControlRect(ctx, base, c, r)) continue;
      if (std::abs(r.l - 98.0f) < 3.0f && std::abs(r.r - 679.0f) < 3.0f && std::abs(r.t - 117.0f) < 3.0f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: the part strip's {} arrow", mx < 400.0f ? "left" : "right");
        g_asm_place = mx < 400.0f ? -1 : 1;
        g_asm_part = 0;
        g_asm_press = false;
        g_asm_ms = NowMs();
        return;
      }
    }
  }
  // EDIT IMAGE's pieces (a grid from 848 to 1168 across, 193 down): the
  // "<<" and ">>" beside the page's name over it turn the page (LB / RB).
  if (left > 0 && my >= 136.0f && my <= 166.0f && ((mx >= 880.0f && mx <= 925.0f) || (mx >= 1125.0f && mx <= 1170.0f))) {
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      if (!Pointer(c) || Load32(base, c) != kPieceGridClass) continue;
      if (log) REXLOG_INFO("[acfa] mouse menu: the pieces' {} page", mx < 1000.0f ? "previous" : "next");
      QueueKey(mx < 1000.0f ? kKeyLB : kKeyRB);
      return;
    }
  }
  // COLORING: the name over the strip (ALL, ALL FRAME, HEAD, ...) is the
  // group of parts the strip is in; a click on it goes to the next group
  // (the screen's "skip category", RB on a pad).
  if (left > 0 && my >= 112.0f && my <= 135.0f && mx >= 98.0f && mx <= 400.0f) {
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      Rect r;
      if (!Pointer(c) || !IsGridClass(Load32(base, c)) || Load32(base, c + 4) != 0 || !ControlRect(ctx, base, c, r)) continue;
      if (std::abs(r.l - 98.0f) < 3.0f && std::abs(r.r - 679.0f) < 3.0f && std::abs(r.t - 117.0f) < 3.0f && my < r.t + 18.0f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: the part strip's group name (the next group)");
        g_col_skip = true;
        g_asm_ms = NowMs();
        return;
      }
    }
  }
  // EDIT COLOR, with a colour set chosen (A on it) and before one of its six
  // colours is: the set's button no longer takes the highlight, and the
  // screen's script keeps which colour is selected (left / right on a pad, A
  // to edit it). Pointing at a colour of that set selects it and a click
  // edits it, through the script (kEditColorScript). The set is the panel
  // 0x200A's highlighted button, the colours share its width unevenly (the
  // first is the widest), and the editor's panel (0x1FD8) does not take the
  // highlight yet.
  {
    const uint32_t array = Load32(base, dialog + 0x18), count = Load32(base, dialog + 0x1C);
    uint32_t sets = 0, tool = 0;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t c = Load32(base, array + i * 4);
      if (!Pointer(c) || Load32(base, c) != kChildDialogClass) continue;
      if (Load32(base, c + 4) == 0x200A) sets = c;
      if (Load32(base, c + 4) == 0x1FD8) tool = c;
    }
    Rect panel, button;
    if (sets && tool && (base[tool + 0x14] & 0x60) == 0x40 && (base[sets + 0x14] & 0x40) && ControlRect(ctx, base, sets, panel)) {
      const uint32_t own = ChildDialog(base, sets), chosen = own ? Load32(base, own + 0x68) : 0;
      const uint32_t id = Pointer(chosen) ? Load32(base, chosen + 4) : 0;
      if (id >= 0x2134 && id <= 0x2143 && (base[chosen + 0x14] & 0x60) == 0x40 &&
          ControlRect(ctx, base, chosen, button, panel.l, panel.t)) {
        const float bx = mx - panel.l, by = my - panel.t;
        if (button.Holds(bx, by)) {
          static constexpr float kEnds[6] = {0.22f, 0.42f, 0.60f, 0.74f, 0.87f, 1.01f};
          const float t = (bx - button.l) / std::max(button.r - button.l, 1.0f);
          int place = 0;
          while (place < 5 && t > kEnds[place]) ++place;
          static int last_place = -1;
          if (left > 0 || place != last_place) {
            if (log) REXLOG_INFO("[acfa] mouse menu: colour {} of set {:04X}{}", place, id, left > 0 ? " (click)" : "");
            g_ec_place = place;
            g_ec_press = left > 0;
            g_ec_ms = NowMs();
            last_place = place;
          }
          return;
        }
      }
    }
  }
  // DESIGN: Y shows the selected schematic's sheet, and Y again the list
  // (the hint in the top right corner: "SWITCH", then "LIST"). A click on the
  // hint is that Y, and so is a click anywhere on the sheet, which has
  // nothing else to click.
  if (left > 0 && (Load32(base, dialog) == kSchematicSheetClass ||
                   (Load32(base, dialog) == kSchematicsDialogClass && mx >= 940.0f && mx <= 1056.0f && my >= 44.0f && my <= 72.0f))) {
    if (log) REXLOG_INFO("[acfa] mouse menu: click on {} (Y)", Load32(base, dialog) == kSchematicSheetClass ? "the schematic's sheet" : "SWITCH");
    QueueKey(kKeyY);
    return;
  }
  // LEADERBOARD: the list is a dialog of its own under the one with SEARCH and EXIT, and the scene keeps which of the two has the
  // input (+ 0x219C: 1 the list, 6 the buttons). Pointing at the buttons, and a click on a row, hand it over with the scene's own
  // step for that (the pad's left and right).
  {
    constexpr uint32_t kRankingSceneClass = 0x82056840, kMode = 0x219C, kListDialog = 0x228, kListControl = 0x138, kList = 1, kButtons = 6;
    const uint32_t scene = Load32(base, dialog + 8);
    if (Pointer(scene) && Load32(base, scene) == kRankingSceneClass && Pointer(Load32(base, scene + kListDialog))) {
      const uint32_t list = Load32(base, scene + kListDialog) + kListControl, mode = Load32(base, scene + kMode);
      if (mode == kList || (mode == kButtons && left > 0)) {
        // (the list's own bar and arrows)
        if (ScrollParts(ctx, base, Load32(base, scene + kListDialog), mx, my, left > 0, held, log)) {
          if (mode == kButtons) {
            ctx.r3.u64 = scene;
            sub_823BC6B8(ctx, base);
          }
          return;
        }
      }
      int selected = 0, shown = 0, total = 0, first = 0;
      Rect r;
      if (ControlRect(ctx, base, list, r) && r.Holds(mx, my) && ListRows(base, list, r, selected, shown, total, first)) {
        const int row = first + std::min(int((my - r.t) * float(shown) / (r.b - r.t)), shown - 1);
        if (row >= total || (mode != kList && (mode != kButtons || left == 0))) return;
        if (mode == kButtons) {
          ctx.r3.u64 = scene;
          sub_823BC6B8(ctx, base);
        }
        const bool edge = (row == first && first > 0) || (row == first + shown - 1 && first + shown < total);
        if (row != selected && (left > 0 || !edge)) {
          if (log) REXLOG_INFO("[acfa] mouse menu: ranking row {}", row);
          Store32(base, list + 0x34, uint32_t(row));
        }
        if (left > 0) {
          if (log) REXLOG_INFO("[acfa] mouse menu: click on ranking row {}", row);
          QueueKey(kKeyA);
        }
        return;
      }
      Hit button;
      if (mode == kList && HitTest(ctx, base, dialog, mx, my, button)) {
        ctx.r3.u64 = scene;
        sub_823BC6B8(ctx, base);
      }
    }
  }
  // MATCH RESULTS after a match of three or more: the pilots are a list of their own beside the page with OK, and the scene keeps
  // which of the two has the input (+ 0x1648: 1 the list, 2 OK). Pointing at a pilot selects it, which shows its numbers on the
  // left, and a click shows its card (X, as the hint says).
  {
    constexpr uint32_t kResultsSceneClass = 0x8205C000, kMode = 0x1648, kPilot = 0x164C, kPilots = 0x720, kListDialog = 0x508;
    constexpr uint32_t kListControl = 0x138, kList = 1, kOk = 2;
    const uint32_t scene = Load32(base, dialog + 8);
    if (Pointer(scene) && Load32(base, scene) == kResultsSceneClass && Load32(base, scene + kPilots) > 2 &&
        Pointer(Load32(base, scene + kListDialog))) {
      const uint32_t pilots = Load32(base, scene + kListDialog), list = pilots + kListControl, mode = Load32(base, scene + kMode);
      const int shown = int(Load32(base, list + 0x38)), total = int(Load32(base, list + 0x3C)), first = std::max(int(Load32(base, list + 0x40)), 0);
      Rect r;
      float px = 0, py = 0;  // (the list's page has a corner of its own)
      DialogOrigin(ctx, base, pilots, px, py);
      const bool have = ControlRect(ctx, base, list, r, px, py);
      if (have && r.Holds(mx - px, my - py) && shown >= 1 && shown <= 16) {
        const int row = first + std::min(int((my - py - r.t) * float(shown) / (r.b - r.t)), shown - 1);
        if (row >= total) return;
        if (mode != kList) {
          Store32(base, scene + kMode, kList);
          ctx.r3.u64 = scene;
          sub_823D5C30(ctx, base);
        }
        if (mode != kList || row != int(Load32(base, list + 0x34))) {
          if (log) REXLOG_INFO("[acfa] mouse menu: pilot {} of {}", row + 1, total);
          ctx.r3.u64 = list;
          ctx.r4.u64 = uint32_t(row);
          sub_8242A0B0(ctx, base);
          Store32(base, scene + kPilot, uint32_t(row));
        }
        if (left > 0) {
          if (log) REXLOG_INFO("[acfa] mouse menu: click on pilot {} (X)", row + 1);
          QueueKey(kKeyX);
        }
        return;
      }
      Hit button;
      if (mode == kList && HitTest(ctx, base, dialog, mx, my, button)) {
        Store32(base, scene + kMode, kOk);
        ctx.r3.u64 = scene;
        sub_823D5C30(ctx, base);
      }
    }
  }
  // The lobby's MEMBERS: MEMBER STATS and KICK OUT hand the input to the list of members, which is a dialog of its own beside the
  // menu and says so itself (+ 0x2E0). Pointing at a member selects it and a click picks it; a click on the menu takes the input
  // back first, as B does.
  {
    constexpr uint32_t kPartnerLobbyClass = 0x820452F8, kPartnerList = 0x2AC, kPartnerMenu = 0x2BC;
    constexpr uint32_t kMatchMenuClass = 0x82052890, kMatchPages = 0x5C, kMatchList = 0x44C, kMatchMenu = 0x460;  // (the latter two in its pages)
    constexpr uint32_t kMembers = 0x138, kPicking = 0x2E0;
    uint32_t lobby = Load32(base, dialog + 8);
    const uint32_t cls = Pointer(lobby) ? Load32(base, lobby) : 0;
    const bool partner = cls == kPartnerLobbyClass;
    if (cls == kMatchMenuClass) lobby = Load32(base, lobby + kMatchPages);
    if (partner || (cls == kMatchMenuClass && Pointer(lobby))) {
      const uint32_t list = Load32(base, lobby + (partner ? kPartnerList : kMatchList));
      if (Load32(base, lobby + (partner ? kPartnerMenu : kMatchMenu)) == dialog && Pointer(list) && Load32(base, list + kPicking) != 0) {
        const uint32_t members = list + kMembers;
        const int shown = int(Load32(base, members + 0x38)), total = int(Load32(base, members + 0x3C));
        const int first = std::max(int(Load32(base, members + 0x40)), 0);  // (-1 while all of them fit)
        Rect r;
        if (ControlRect(ctx, base, members, r) && r.Holds(mx, my) && shown >= 1 && shown <= 16) {
          const int row = first + std::min(int((my - r.t) * float(shown) / (r.b - r.t)), shown - 1);
          if (row < 0 || row >= total) return;
          if (row != int(Load32(base, members + 0x34))) {
            if (log) REXLOG_INFO("[acfa] mouse menu: member {} of {}", row + 1, total);
            Store32(base, members + 0x34, uint32_t(row));
            ctx.r3.u64 = list;
            if (partner) sub_82448970(ctx, base);
            else sub_82448908(ctx, base);
          }
          if (left > 0) {
            // (MEMBER STATS does what it is for with X, "SHOW GAMER CARD", and nothing with A)
            const uint32_t chosen = Load32(base, dialog + 0x68);
            const bool stats = Pointer(chosen) && Load32(base, chosen + 4) == 0x1B8E;
            if (log) REXLOG_INFO("[acfa] mouse menu: click on member {} ({})", row + 1, stats ? "X" : "A");
            QueueKey(stats ? kKeyX : kKeyA);
          }
          return;
        }
        Hit button;
        if (left == 0 || !HitTest(ctx, base, dialog, mx, my, button)) return;
        if (log) REXLOG_INFO("[acfa] mouse menu: back from the members' list to the menu");
        ctx.r3.u64 = lobby;
        if (partner) sub_82361E98(ctx, base);
        else sub_8239EC20(ctx, base);
      }
    }
  }
  Hit hit;
  if (!HitTest(ctx, base, dialog, mx, my, hit)) {
    // A message without buttons ("Import complete.") waits for a key: a
    // click anywhere is A. (One that shows work going on does nothing with
    // it, as on a pad.)
    if (left > 0 && PromptWithoutButtons(base, dialog)) {
      if (log) REXLOG_INFO("[acfa] mouse menu: click on a message without buttons (A)");
      QueueKey(kKeyA);
    }
    return;
  }
  const float dx = hit.ox, dy = hit.oy;
  // Something in a panel: the outer dialog's highlight goes to the panel
  // (which the screen's script is told of, as when the pad moves it there).
  for (const auto& [panel_dialog, panel] : hit.path) {
    if (Load32(base, panel_dialog + 0x68) == panel) continue;
    if (log) REXLOG_INFO("[acfa] mouse menu: highlight to panel {:04X}", Load32(base, panel + 4));
    ctx.r3.u64 = panel_dialog;
    ctx.r4.u64 = panel;
    sub_826454C0(ctx, base);
  }
  // A panel with nothing of its own under the pointer: its title (RGB or
  // HSV, at its left end) is where the two kinds of bars are switched (Y).
  if (left > 0 && Load32(base, hit.control) == kChildDialogClass && (hit.id == 0x1FD6 || hit.id == 0x1FD7) &&
      mx - dx - hit.rect.l < 115.0f && hit.rect.r - hit.rect.l < 700.0f) {
    const uint32_t owner = hit.dialog ? hit.dialog : dialog;
    if (Load32(base, owner + 0x68) != hit.control) {
      ctx.r3.u64 = owner;
      ctx.r4.u64 = hit.control;
      sub_826454C0(ctx, base);
    }
    if (log) REXLOG_INFO("[acfa] mouse menu: click on the bars' title (Y: the other kind of bars)");
    QueueKey(kKeyY);
    return;
  }
  dialog = hit.dialog ? hit.dialog : dialog;
  if (hit.slider) {
    if (Load32(base, dialog + 0x68) != hit.control) {
      if (log) REXLOG_INFO("[acfa] mouse menu: highlight to slider {:04X} at {:.0f},{:.0f}", hit.id, mx, my);
      ctx.r3.u64 = dialog;
      ctx.r4.u64 = hit.control;
      sub_826454C0(ctx, base);
    }
    if (left == 0 && !(held && moved)) return;
    const int least = int(Load32(base, hit.control + 0x34)), most = int(Load32(base, hit.control + 0x38)),
              now_at = int(Load32(base, hit.control + 0x3C)), step = std::max(int(Load32(base, hit.control + 0x40)), 1);
    if (most <= least || most - least > 100000) return;
    const float lx = mx - dx;
    int value = now_at;
    if (lx < hit.bar.l - 24.0f || lx > hit.bar.r + 24.0f) {
      // The row's name or its number: a click there is A on the row, which
      // on these bars takes the colour (the pad's "Color Settings").
      if (left > 0) {
        if (log) REXLOG_INFO("[acfa] mouse menu: click on slider {:04X}'s row (A)", hit.id);
        QueueKey(kKeyA);
      }
      return;
    }
    if (lx < hit.bar.l - 3.0f || lx > hit.bar.r + 3.0f) {
      if (left == 0) return;  // (an arrow: one step a click, nothing while dragging past the end)
      value = now_at + (lx < hit.bar.l ? -step : step);
    } else {
      const float t = std::clamp((lx - hit.bar.l) / (hit.bar.r - hit.bar.l), 0.0f, 1.0f);
      value = least + int(std::lround(t * float(most - least)));
    }
    value = std::clamp(value, least, most);
    if (value != now_at) {
      if (log) REXLOG_INFO("[acfa] mouse menu: slider {:04X} to {}", hit.id, value);
      ctx.r3.u64 = hit.control;
      ctx.r4.u64 = uint32_t(value);
      sub_8242AC28(ctx, base);
    }
    return;
  }
  if (hit.tab >= 0) {
    // DESIGN's tabs show the folder the list is of. The folder is the
    // scene's (class 0x8204E210, the dialog's owner): its keeper is at scene +
    // 0x2BC, the keeper's data at + 4 and the folder's number in that at +
    // 0x8380, -1 for ALL to 7 for ENEMY (one less than its tab). A click on a tab
    // steps the folder to it with the scene's own handlers for Left and
    // Right, which also fill the list again.
    const uint32_t scene = Load32(base, dialog + 8);
    if (left == 0 || !Pointer(scene)) return;
    if (Load32(base, scene) == kTradeSceneClass) {
      // TRADE's list of schematics looks the same, but has the player's own folders only (USER 01 to 05, 0 to 4, going round).
      const uint32_t data = Load32(base, scene + 0x258);
      if (!Pointer(data) || hit.tab < 1 || hit.tab > 5) return;
      for (int n = 0; n < 5; ++n) {
        const int at = int(Load32(base, data + 0x8380)) + 1;
        if (at == hit.tab || at < 1 || at > 5) break;
        ctx.r3.u64 = scene;
        if (at < hit.tab) sub_823CECB0(ctx, base);
        else sub_823CEC30(ctx, base);
      }
      if (log) REXLOG_INFO("[acfa] mouse menu: click on tab {}; state: trade folder tab {}", hit.tab, int(Load32(base, data + 0x8380)) + 1);
      return;
    }
    if (Load32(base, scene) != kDesignSceneClass) return;
    const uint32_t keeper = Load32(base, scene + 0x2BC), data = Pointer(keeper) ? Load32(base, keeper + 4) : 0;
    if (!Pointer(data)) return;
    for (int n = 0; n < 9; ++n) {
      const int at = int(Load32(base, data + 0x8380)) + 1;
      if (at == hit.tab || at < 0 || at > 8) break;
      ctx.r3.u64 = scene;
      if (at < hit.tab) sub_82389870(ctx, base);
      else sub_82389818(ctx, base);
    }
    if (log) REXLOG_INFO("[acfa] mouse menu: click on tab {}; state: design folder tab {}", hit.tab, int(Load32(base, data + 0x8380)) + 1);
    return;
  }
  if (hit.grid && hit.id != 0) {
    // A grid with an id of its own is a list the screen reads: KEY ASSIGN's
    // (0x238C), whose script is told by the grid when its selection moves
    // (message 0x104, "OnList_SelChanged"). There the grid itself is moved,
    // with its own function (what its key handler calls with one step) and
    // the notice to its owner. Pointing selects, except on a row that would
    // move the list when it is selected (it would run on); a click selects
    // any row, and on the row's arrows (at about 0.70 and 0.955 of its width)
    // it is Left or Right, which the screen takes as the previous or next
    // button for that action.
    const bool here = hit.dx == 0 && hit.dy == 0;
    if (hit.arrow != 0 && left == 0) return;  // (an arrow does nothing until it is clicked)
    if (!here && (left > 0 || !hit.edge)) {
      if (log) REXLOG_INFO("[acfa] mouse menu: list grid {:04X} by {},{}", hit.id, hit.dx, hit.dy);
      Store32(base, g_scratch + 0x10, Load32(base, hit.control + 0x44));
      Store32(base, g_scratch + 0x14, Load32(base, hit.control + 0x68));
      Store32(base, g_scratch + 0x18, uint32_t(hit.dx));
      Store32(base, g_scratch + 0x1C, uint32_t(hit.dy));
      ctx.r3.u64 = g_scratch + 0x20;
      ctx.r4.u64 = hit.control;
      ctx.r5.u64 = g_scratch + 0x10;
      ctx.r6.u64 = g_scratch + 0x18;
      sub_8242B488(ctx, base);
      if (Load32(base, g_scratch + 0x20) != Load32(base, g_scratch + 0x10) ||
          Load32(base, g_scratch + 0x24) != Load32(base, g_scratch + 0x14)) {
        ctx.r3.u64 = hit.control;
        ctx.r4.u64 = 5;
        sub_82646B30(ctx, base);
      }
    }
    constexpr uint32_t kKeyAssignList = 0x238C;
    if (hit.arrow != 0) return;
    if (left > 0 && hit.id != kKeyAssignList) {
      // (Any other list of this kind, the sort list of ASSEMBLE and SHOP for one: a click on a row is A on it.)
      if (log) REXLOG_INFO("[acfa] mouse menu: click on list grid {:04X}", hit.id);
      QueueKey(kKeyA);
    } else if (left > 0) {
      const float at = (mx - dx - hit.rect.l) / std::max(hit.rect.r - hit.rect.l, 1.0f);
      if (at >= 0.66f && at <= 0.74f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: left arrow of list grid {:04X}", hit.id);
        QueueKey(kKeyLeft);
      } else if (at >= 0.92f) {
        if (log) REXLOG_INFO("[acfa] mouse menu: right arrow of list grid {:04X}", hit.id);
        QueueKey(kKeyRight);
      }
    }
    return;
  }
  if (hit.grid) {
    // The grids of ASSEMBLE and SHOP show a selection their script keeps
    // (moving the grid itself changes the picture and nothing else), so the
    // pick is left for the script, which steps its selection with the
    // functions its pad handlers use (see kAssembleScript in
    // acfa_scripts.cpp). The row of slots along the top steps the slot, the
    // column of parts the part.
    // A grid that shows all it has follows the pointer as the lists do. One
    // that scrolls keeps its selection in one place and moves its cells, so
    // there only a click selects (following the pointer would never settle).
    // A click on the selected part is the screen's A.
    if (AsmWaiting() && NowMs() - g_asm_ms.load() < 1000) return;  // (the last pick is not taken yet)
    const bool here = hit.dx == 0 && hit.dy == 0;
    if (!here && (left > 0 || !hit.scrolls)) {
      if (log) REXLOG_INFO("[acfa] mouse menu: grid {:08X} by {},{}", hit.control, hit.dx, hit.dy);
      g_asm_place = hit.dx;
      g_asm_part = hit.dy;
      g_asm_press = false;
      g_asm_ms = NowMs();
    } else if (here && left > 0 && !hit.across) {
      if (log) REXLOG_INFO("[acfa] mouse menu: click on the selected part");
      g_asm_place = 0;
      g_asm_part = 0;
      g_asm_press = true;
      g_asm_ms = NowMs();
    }
    return;
  }
  if (hit.list) {
    // The pointer sets the selected row itself; a click is then A, which the
    // screen's own code takes as on the pad.
    // A row at the edge of the view, with more beyond it, is left to a click
    // (and the wheel scrolls).
    if (int(Load32(base, hit.control + 0x34)) != hit.row && (left > 0 || !hit.edge)) {
      if (log) REXLOG_INFO("[acfa] mouse menu: list {:04X} row {}", hit.id, hit.row);
      Store32(base, hit.control + 0x34, uint32_t(hit.row));
    }
    if (left > 0) {
      if (log) REXLOG_INFO("[acfa] mouse menu: click on list {:04X} row {}", hit.id, hit.row);
      QueueKey(kKeyA);
    }
    return;
  }
  if (Load32(base, dialog + 0x68) != hit.control) {
    if (log) REXLOG_INFO("[acfa] mouse menu: highlight to {:04X} at {:.0f},{:.0f}", hit.id, mx, my);
    ctx.r3.u64 = dialog;
    ctx.r4.u64 = hit.control;
    sub_826454C0(ctx, base);
  }
  // (A panel is not pressed: what is in it is.)
  if (left > 0 && Load32(base, hit.control) != kChildDialogClass) {
    // A setting's row (the game's GAME SETTINGS rows and this port's pages
    // share one frame, 1130 wide) draws an arrow at about a third of its
    // width and another near its right end: a click on one steps the value
    // that way, with the key message Left or Right makes. Anywhere else on
    // the row, and on every other control, a click is a press.
    // Two other kinds of row have arrows, elsewhere along them: CONTROL
    // OPTIONS' four selectors (ids 0x2333 to 0x2336, 500 wide: arrows at
    // about 0.60 and 0.95) and the rows of the match forms (CREATE MATCH and
    // the RULES pages, 742 wide: at about 0.54 and 0.96).
    const float width = hit.rect.r - hit.rect.l, at = (mx - dx - hit.rect.l) / std::max(width, 1.0f);
    float left_from = 2.0f, left_to = 2.0f, right_from = 2.0f, right_to = 2.0f;  // (2: nowhere)
    if (width > 900.0f) {
      left_from = 0.31f, left_to = 0.40f, right_from = 0.83f, right_to = 0.91f;
    } else if (width > 720.0f && width < 760.0f) {
      // (The left arrow is at 0.54 on CREATE MATCH and at 0.735 on OPTION's
      // COCKPIT and REGULATIONS, with the value between it and the right
      // arrow: the stretch from the first to past the second steps down.)
      left_from = 0.51f, left_to = 0.76f, right_from = 0.92f, right_to = 0.99f;
    } else if (hit.id >= 0x2333 && hit.id <= 0x2336 && width > 450.0f && width < 550.0f) {
      left_from = 0.57f, left_to = 0.64f, right_from = 0.91f, right_to = 0.98f;
    }
    const int row_arrow = hit.selector ? 0 : RowArrowAt(ctx, base, dialog, hit.rect, mx - dx, my - dy);
    const uint32_t row_slider = hit.path.empty() ? RowSliderAt(base, dialog, mx - dx, my - dy) : 0;
    if (row_slider) {
      const float l = LoadFloat(base, row_slider + 0x44), r = LoadFloat(base, row_slider + 0x4C);
      const int least = int(Load32(base, row_slider + 0x34)), most = int(Load32(base, row_slider + 0x38));
      if (most <= least || most - least > 100000) return;
      const int to = least + int(std::lround(std::clamp((mx - dx - l) / std::max(r - l, 1.0f), 0.0f, 1.0f) * float(most - least)));
      if (log) REXLOG_INFO("[acfa] mouse menu: the slider of row {:04X} taken at {}", hit.id, to);
      g_row_slider = {dialog, row_slider, to, held};
    } else if (row_arrow != 0) {
      if (log) REXLOG_INFO("[acfa] mouse menu: {} arrow of {:04X}", row_arrow < 0 ? "left" : "right", hit.id);
      QueueKey(row_arrow < 0 ? kKeyLeft : kKeyRight);
    } else if (hit.selector) {
      // (its left half steps down, its right half up)
      if (log) REXLOG_INFO("[acfa] mouse menu: {} arrow of {:04X}", at < 0.5f ? "left" : "right", hit.id);
      QueueKey(at < 0.5f ? kKeyLeft : kKeyRight);
    } else if (at >= left_from && at <= left_to) {
      if (log) REXLOG_INFO("[acfa] mouse menu: left arrow of {:04X}", hit.id);
      QueueKey(kKeyLeft);
    } else if (at >= right_from && at <= right_to) {
      if (log) REXLOG_INFO("[acfa] mouse menu: right arrow of {:04X}", hit.id);
      QueueKey(kKeyRight);
    } else if (hit.id == 0x1FD8 && Load32(base, hit.control) == kButtonClass) {
      // EDIT COLOR's PALETTE button (under the bars of a single colour): A
      // on it is a command of the screen's key table, which the highlight
      // arriving there switches to, not a press of the button.
      if (log) REXLOG_INFO("[acfa] mouse menu: click on PALETTE (A)");
      QueueKey(kKeyA);
    } else {
      if (log) REXLOG_INFO("[acfa] mouse menu: press {:04X}", hit.id);
      ctx.r3.u64 = dialog;
      ctx.r4.u64 = hit.id;
      sub_82643278(ctx, base);
      // A button nobody took the press of tells its dialog's script "pressed"
      // (258), and makes its sound if that was taken: the rest of what its
      // key handler does for A. COLORING's buttons are of this kind.
      if (ctx.r3.u32 == 0 && Load32(base, hit.control) == kButtonClass) {
        ctx.r3.u64 = hit.control;
        ctx.r4.u64 = 258;
        sub_82646AE8(ctx, base);
        const uint32_t sound = Load32(base, hit.control + 0x34);
        if (ctx.r3.u32 != 0) {
          if (log) REXLOG_INFO("[acfa] mouse menu: {:04X} told its dialog it was pressed", hit.id);
          if (sound != 0) {
            ctx.r3.u64 = hit.control;
            ctx.r4.u64 = sound;
            sub_82646B30(ctx, base);
          }
        }
      }
    }
  }
}

// The game turns pad presses into messages once a frame (sub_823F5620: {0x180,
// key} to the application object's virtual function at +0x14, which hands it
// to the menu root; its table of buttons and keys is at 0x82060128: A 0x5801,
// B 0x5800, X 0x5802, Y 0x5803, ...). (Armored Core 4 uses the function at
// +0x10.) The mouse's queued keys go in at that same point and by the same
// call, one at a time; no pad state is touched.
void AcfaMouseMenuFrameKeys(PPCContext& ctx, uint8_t* base, uint32_t app) {
  using clock = std::chrono::steady_clock;
  static clock::time_point next{};
  const auto now = clock::now();
  if (now < next || !g_scratch || !CodePointer(Load32(base, app))) return;
  uint32_t key = 0;
  {
    std::lock_guard<std::mutex> lock(g_queue_mutex);
    if (g_queue.empty()) return;
    key = g_queue.front();
    g_queue.pop_front();
  }
  next = now + std::chrono::milliseconds(150);  // (lets a screen the key opened or closed settle)
  const AcfaKeepRegisters keep(ctx);
  const uint32_t msg = g_scratch + 0x10;
  for (int i = 0; i < 12; ++i) Store32(base, msg + 4 * i, 0);
  Store32(base, msg, kMessageKey);
  Store32(base, msg + 4, key);
  if (REXCVAR_GET(acfa_log_mouse_menu)) REXLOG_INFO("[acfa] mouse menu: key {:X} given to the game", key);
  ctx.r3.u64 = app;
  ctx.r4.u64 = msg;
  ctx.r5.u64 = 0;
  ctx.r6.u64 = 0x10;
  ctx.r7.u64 = 0x20;
  ctx.lr = 0;
  (rex::runtime::ResolveIndirectFunction(Load32(base, Load32(base, app) + 0x14)))(ctx, base);
}

