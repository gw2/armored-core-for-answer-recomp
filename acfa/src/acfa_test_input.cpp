// Armored Core: For Answer - a test copy's own mouse and keyboard (testing only), as in Armored Core 4 (ac4_test_input).
//
// --acfa_test_input=<folder>: the copy no longer hears the real mouse and keyboard at all, the way --acfa_test_pad ties it to one
// pad. Its mouse and keys come from <folder>\input.cmd instead, which a test script writes (tools\nav.ps1, Nav-Input): the lines
// are turned into the same SDL events the real devices make and handed to the window's own event handlers on the UI thread, so
// every part of the game that takes the mouse or the keyboard (the mouse menus, the key screens, the keyboard emulation of the
// pad, mouse look, the host's own windows) gets them exactly as it would from a person. The real devices' events still come to
// the window, but a listener in front of all others takes them (marks them handled), so nothing behind it sees them. The places
// that read Shift, Ctrl and Alt straight from Windows (AcfaKeyHeld: a click with Ctrl or Alt, Shift on APPLY DECAL) read the
// test's keys instead. The real cursor is never moved and no real key is pressed, so a test runs while the person goes on using
// the PC, and two copies each have their own.
//
// input.cmd, one command a line (written whole, then renamed to input.cmd; the copy renames it to input.cmd.taken, runs its
// lines and then deletes input.cmd.taken; the script waits until neither is there):
//   move X Y          the pointer to (X, Y) in the window's client area, in pixels
//   rel DX DY         a relative movement (mouse look)
//   down B / up B     a button: left, right, middle, x1, x2
//   click B           down, 60 ms, up
//   wheel N           N notches (positive away from the user)
//   keydown K / keyup K / key K    a key by its SDL name (Return, Escape, Left, A, F1, Left Shift, ...), key = down, 60 ms, up
//   text T            typed text (the rest of the line)
//   wait MS           a pause between commands
//   focus             tells the copy it has the focus (the keyboard emulation and key screens only listen while focused)
// Unknown lines are logged and skipped.
#include "acfa_test_input.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/window_listener.h>
#include <rex/ui/window_sdl.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

REXCVAR_DEFINE_STRING(acfa_test_input, "", "ACFA",
                      "Testing: a folder whose input.cmd gives this copy its mouse and keyboard; with it the copy ignores the "
                      "real mouse and keyboard (tools\\nav.ps1, Nav-Input)");

namespace {
rex::ui::WindowSDL* g_window = nullptr;
std::function<void(std::function<void()>)> g_ui;
bool g_injecting = false;  // (UI thread only: set while the test's own event goes through the window)
float g_x = 0, g_y = 0;
SDL_MouseButtonFlags g_buttons = 0;
std::atomic<bool> g_shift{false}, g_ctrl{false}, g_alt{false};  // (the test's modifier keys, for AcfaKeyHeld)
std::mutex g_text_mutex;
std::deque<std::string> g_texts;  // (a text event points at its text: kept, the last 64)

// In front of every other listener: a real device's event is marked handled here, so no listener behind sees it.
class Blocker final : public rex::ui::WindowInputListener {
 public:
  void OnKeyDown(rex::ui::KeyEvent& e) override { Take(e); }
  void OnKeyUp(rex::ui::KeyEvent& e) override { Take(e); }
  void OnKeyChar(rex::ui::KeyEvent& e) override { Take(e); }
  void OnMouseDown(rex::ui::MouseEvent& e) override { Take(e); }
  void OnMouseMove(rex::ui::MouseEvent& e) override { Take(e); }
  void OnMouseUp(rex::ui::MouseEvent& e) override { Take(e); }
  void OnMouseWheel(rex::ui::MouseEvent& e) override { Take(e); }
  void OnTouchEvent(rex::ui::TouchEvent& e) override { Take(e); }

 private:
  template <typename E>
  static void Take(E& e) { if (!g_injecting) e.set_handled(true); }
};
Blocker g_blocker;

// Hands one event to the window on the UI thread, as the app context does with a real one, and waits until it is through.
void Send(SDL_Event e) {
  e.common.timestamp = SDL_GetTicksNS();
  std::atomic<bool> done{false};
  g_ui([e, &done]() mutable {
    if (g_window) {
      g_injecting = true;
      switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL:
          g_window->HandleMouseEvent(e); break;
        case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: g_window->HandleKeyEvent(e); break;
        case SDL_EVENT_TEXT_INPUT: g_window->HandleTextInputEvent(e); break;
        default: g_window->HandleWindowEvent(e); break;
      }
      g_injecting = false;
    }
    done = true;
  });
  for (int i = 0; i < 2000 && !done.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

Uint8 ButtonOf(const std::string& b) {
  if (b == "left") return SDL_BUTTON_LEFT;
  if (b == "right") return SDL_BUTTON_RIGHT;
  if (b == "middle") return SDL_BUTTON_MIDDLE;
  if (b == "x1") return SDL_BUTTON_X1;
  if (b == "x2") return SDL_BUTTON_X2;
  return 0;
}

void Move(float x, float y, float dx, float dy) {
  SDL_Event e{};
  e.type = SDL_EVENT_MOUSE_MOTION;
  e.motion.state = g_buttons;
  e.motion.x = x;
  e.motion.y = y;
  e.motion.xrel = dx;
  e.motion.yrel = dy;
  Send(e);
}

void Button(Uint8 b, bool down) {
  if (down) g_buttons |= SDL_BUTTON_MASK(b); else g_buttons &= ~SDL_BUTTON_MASK(b);
  SDL_Event e{};
  e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  e.button.button = b;
  e.button.down = down;
  e.button.clicks = 1;
  e.button.x = g_x;
  e.button.y = g_y;
  Send(e);
}

// Keys by SDL name (the scancode names: Return, Escape, Left, A, F1, Left Shift, ...). The table is SDL's own, compiled in here.
void Key(const std::string& name, bool down) {
  const SDL_Scancode sc = SDL_GetScancodeFromName(name.c_str());
  if (sc == SDL_SCANCODE_UNKNOWN) { REXLOG_WARN("[acfa] test input: no key named '{}'", name); return; }
  if (sc == SDL_SCANCODE_LSHIFT || sc == SDL_SCANCODE_RSHIFT) g_shift = down;
  if (sc == SDL_SCANCODE_LCTRL || sc == SDL_SCANCODE_RCTRL) g_ctrl = down;
  if (sc == SDL_SCANCODE_LALT || sc == SDL_SCANCODE_RALT) g_alt = down;
  SDL_Event e{};
  e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  e.key.scancode = sc;
  e.key.key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
  e.key.mod = SDL_Keymod((g_shift ? SDL_KMOD_LSHIFT : 0) | (g_ctrl ? SDL_KMOD_LCTRL : 0) | (g_alt ? SDL_KMOD_LALT : 0));
  e.key.down = down;
  Send(e);
}

void Run(const std::string& line) {
  std::istringstream in(line);
  std::string op;
  in >> op;
  auto pause = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
  if (op == "move") { float x = 0, y = 0; in >> x >> y; Move(x, y, x - g_x, y - g_y); g_x = x; g_y = y; }
  else if (op == "rel") { float dx = 0, dy = 0; in >> dx >> dy; Move(g_x, g_y, dx, dy); }
  else if (op == "down" || op == "up" || op == "click") {
    std::string b; in >> b;
    const Uint8 n = ButtonOf(b);
    if (!n) { REXLOG_WARN("[acfa] test input: no button '{}'", b); return; }
    if (op == "click") { Button(n, true); pause(60); Button(n, false); } else Button(n, op == "down");
  } else if (op == "wheel") {
    int n = 0; in >> n;
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.y = float(n);
    e.wheel.integer_y = n;
    e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    e.wheel.mouse_x = g_x;
    e.wheel.mouse_y = g_y;
    Send(e);
  } else if (op == "keydown" || op == "keyup" || op == "key") {
    std::string name; std::getline(in >> std::ws, name);
    if (op == "key") { Key(name, true); pause(60); Key(name, false); } else Key(name, op == "keydown");
  } else if (op == "text") {
    std::string t; std::getline(in >> std::ws, t);
    const char* p;
    {
      std::lock_guard<std::mutex> lock(g_text_mutex);
      g_texts.push_back(t);
      if (g_texts.size() > 64) g_texts.pop_front();
      p = g_texts.back().c_str();
    }
    SDL_Event e{};
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = p;
    Send(e);
  } else if (op == "wait") { int ms = 0; in >> ms; pause(ms); }
  else if (op == "focus") { SDL_Event e{}; e.type = SDL_EVENT_WINDOW_FOCUS_GAINED; Send(e); }
  else if (!op.empty()) { REXLOG_WARN("[acfa] test input: unknown command '{}'", line); return; }
  if (!op.empty()) REXLOG_INFO("[acfa] test input: {}", line);
}

void Loop(std::filesystem::path dir) {
  const auto cmd = dir / "input.cmd";
  // (taken: the file is renamed before its lines run, and only that name is deleted afterwards. Deleting input.cmd itself
  // once the lines were done could delete the script's NEXT file, written there meanwhile: its commands were then never
  // run; seen 2026-12-17 as clicks the game never got)
  const auto taken = dir / "input.cmd.taken";
  for (;;) {
    std::error_code ec;
    if (std::filesystem::exists(cmd, ec)) {
      std::filesystem::rename(cmd, taken, ec);
      if (ec) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
      // (the file can be held by another program for a moment, a virus scanner for one: read as empty it was deleted with its commands
      // never run; seen 2026-12-19 as one click of hundreds the game never got)
      std::ifstream f(taken);
      for (int i = 0; !f.is_open() && i < 400; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        f.clear();
        f.open(taken);
      }
      std::string line;
      std::deque<std::string> lines;
      while (std::getline(f, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); lines.push_back(line); }
      f.close();
      if (lines.empty()) REXLOG_WARN("[acfa] test input: LOST, the commands could not be read");  // (the menu suite fails the case)
      for (const auto& l : lines) Run(l);
      std::filesystem::remove(taken, ec);  // (done: the script waits for this)
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}
}  // namespace

bool AcfaTestInputOn() { return g_window != nullptr; }

bool AcfaKeyHeld(int vk) {
  if (AcfaTestInputOn()) {
#ifdef _WIN32
    if (vk == VK_SHIFT) return g_shift.load();
    if (vk == VK_CONTROL) return g_ctrl.load();
    if (vk == VK_MENU) return g_alt.load();
#endif
    return false;
  }
#ifdef _WIN32
  return (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
  return false;
#endif
}

void AcfaTestInputStart(rex::ui::Window* window, std::function<void(std::function<void()>)> run_in_ui_thread) {
  const std::string dir = REXCVAR_GET(acfa_test_input);
  if (dir.empty() || g_window || !window) return;
  g_window = dynamic_cast<rex::ui::WindowSDL*>(window);
  if (!g_window) { REXLOG_WARN("[acfa] test input: the window is not an SDL window; not on"); return; }
  g_ui = std::move(run_in_ui_thread);
  window->AddInputListener(&g_blocker, 1000000);  // (in front of every other listener)
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::filesystem::remove(std::filesystem::path(dir) / "input.cmd", ec);  // (an old one is not this copy's)
  std::filesystem::remove(std::filesystem::path(dir) / "input.cmd.taken", ec);
  std::thread(Loop, std::filesystem::path(dir)).detach();
  REXLOG_INFO("[acfa] test input: on, from {}; the real mouse and keyboard are ignored", dir);
}
