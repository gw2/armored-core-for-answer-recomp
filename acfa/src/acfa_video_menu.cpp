// Armored Core For Answer - the VIDEO OPTIONS screen.
//
// A native menu screen built from the game's own parts. The layout patch
// (acfa_menu_patch.cpp) adds a "VideoOption" dialog to the System menu layout;
// this file creates a dialog object for it when the System screen starts,
// opens it from the VIDEO OPTIONS button, and gives its rows their behaviour.
//
// How the game's System screen (SystemSettingScene) does these things, which
// is what the code below copies:
//   create a dialog   operator new -> sub_824A6230(dialog, id) (base
//                     constructor) -> store the class's virtual table ->
//                     sub_82382A48(scene + 0x18, dialog, "Name", scene) binds
//                     it to the layout -> sub_823800D0(scene + 0x4CC, dialog)
//                     adds it to the screen's dialog list
//   open / close      sub_823800E0(scene + 0x4CC, dialog, help id, -1, 0) /
//                     sub_82380180(scene + 0x4CC, -1, 0)
//   focus a control   sub_824A6C08(dialog, control id)
//   set a text        sub_824A7458(dialog, L"object name", L"text") (printf
//                     style, so the text must not contain '%')
//   focused control   [dialog + 0x68], its id at +4
//   key presses       reach the dialog's handler (virtual slot 7) as a message
//                     {0x180, key code}; the base handler sub_824A43B0 moves
//                     the focus and turns A / B into button commands
//   button commands   arrive at sub_824DBE60 (see acfa_hooks.cpp) with the
//                     control id and code = 0x8036 << 16 | dialog id
//
// The dialog object uses the Regulations dialog's class (virtual table
// 0x82030B98), whose handler is sub_82349A58; that handler is hooked here and
// answers for our dialog.

#include "acfa_video_menu.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ui/window.h>
#include "acfa_keep_registers.h"

#include "acfa_hooks.h"
#include "acfa_keys_menu.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

REXCVAR_DEFINE_INT32(acfa_window_width, 0, "ACFA",
                     "Window width chosen in VIDEO OPTIONS (logical pixels); 0 = automatic");
REXCVAR_DEFINE_INT32(acfa_window_height, 0, "ACFA",
                     "Window height chosen in VIDEO OPTIONS (logical pixels); 0 = automatic");

REX_EXTERN(sub_821F6198);  // operator new(size, file, line)
REX_EXTERN(sub_824A6230);  // dialog base constructor(dialog, id)
REX_EXTERN(sub_82382A48);  // bind dialog to layout(resource, dialog, name, owner)
REX_EXTERN(sub_823800D0);  // dialog list: add(list, dialog)
REX_EXTERN(sub_823800E0);  // dialog list: open(list, dialog, help id, -1, 0)
REX_EXTERN(sub_82380180);  // dialog list: close(list, -1, 0)
REX_EXTERN(sub_824A6C08);  // dialog: focus control(dialog, id)
REX_EXTERN(sub_824A7458);  // dialog: set text(dialog, name, format, ...)
REX_EXTERN(sub_824A43B0);  // dialog base message handler(dialog, message)
REX_EXTERN(sub_822F6B50);  // dialog deleting destructor(dialog, 1)
REX_EXTERN(sub_82384198);  // play a menu sound(id)
REX_EXTERN(__imp__sub_82349DF0);
REX_EXTERN(__imp__sub_82349A58);
REX_EXTERN(__imp__sub_82348940);

namespace {

// --- guest memory helpers ---------------------------------------------------

uint32_t Load32(uint8_t* base, uint32_t addr) {
  const uint8_t* p = base + addr;
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
void Store32(uint8_t* base, uint32_t addr, uint32_t v) {
  uint8_t* p = base + addr;
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}
// Writes a NUL-terminated UTF-16BE string.
void StoreWide(uint8_t* base, uint32_t addr, std::u16string_view text) {
  uint8_t* p = base + addr;
  for (char16_t c : text) {
    *p++ = uint8_t(c >> 8);
    *p++ = uint8_t(c);
  }
  *p++ = 0;
  *p = 0;
}

// --- settings access ---------------------------------------------------------
//
// The settings live in different SDK modules (some in the graphics plugin), so
// they are read and written by name rather than through their variables.

bool GetBool(std::string_view name) {
  const std::string value = rex::cvar::GetFlagByName(name);
  return value == "true" || value == "1";
}
int GetInt(std::string_view name) {
  try {
    return std::stoi(rex::cvar::GetFlagByName(name));
  } catch (...) {
    return 0;
  }
}
void Set(std::string_view name, std::string_view value) {
  if (!rex::cvar::SetFlagByName(name, value)) {
    REXLOG_WARN("[acfa] video options: could not set {} = {}", name, value);
  }
}
void SetBool(std::string_view name, bool value) { Set(name, value ? "true" : "false"); }
void SetInt(std::string_view name, int value) { Set(name, std::to_string(value)); }

// --- the settings -----------------------------------------------------------

struct Setting {
  std::vector<std::u16string> options;
  std::u16string help;
  std::function<int()> get;
  std::function<void(int)> set;
  int fallback;  // what DEFAULT selects
  bool needs_restart = false;  // the game only reads it at start-up
  // For a choice that means "work it out for me": which option that is, and
  // what it currently works out to, shown in place of the option's own text.
  int automatic = -1;
  std::function<std::u16string()> automatic_text;
};

AcfaVideoHost g_host;
bool g_debug_overlay_on = false;

constexpr char16_t kNeedsRestart[] = u"\nTakes effect the next time the game is started.";

// Width that gives the guest picture the primary display's shape at the
// current guest height, e.g. 1720x720 on a 3440x1440 display.
int DisplayShapedWidth() {
  const int height = GetInt("video_mode_height");
#ifdef _WIN32
  const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
  if (sw > 0 && sh > 0) {
    return (height * sw / sh) & ~1;
  }
#endif
  return height * 16 / 9;
}

// The SDK keeps window sizes in logical (96 dpi) pixels; display modes are in
// physical pixels.
int DpiScale(int value, bool to_logical) {
#ifdef _WIN32
  const int dpi = int(GetDpiForSystem());
  if (dpi > 0) {
    return to_logical ? (value * 96 + dpi / 2) / dpi : (value * dpi + 48) / 96;
  }
#endif
  return value;
}

// Resolutions the primary display offers, smallest first, at least 1280x720.
std::vector<std::pair<int, int>> DisplayResolutions() {
  std::vector<std::pair<int, int>> modes;
#ifdef _WIN32
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i) {
    const std::pair<int, int> size(int(mode.dmPelsWidth), int(mode.dmPelsHeight));
    if (size.first >= 1280 && size.second >= 720 &&
        std::find(modes.begin(), modes.end(), size) == modes.end()) {
      modes.push_back(size);
    }
  }
  std::sort(modes.begin(), modes.end());
#endif
  return modes;
}

// The primary display's shape as people name it: "16:9", "21:9", ...
std::string DisplayRatioName() {
  double ratio = 16.0 / 9.0;
#ifdef _WIN32
  const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
  if (sw > 0 && sh > 0) ratio = double(sw) / sh;
#endif
  struct Named {
    double ratio;
    const char* name;
  };
  // "21:9" covers the usual ultrawide panels (2560x1080, 3440x1440, 3840x1600).
  for (const Named& n : {Named{4.0 / 3, "4:3"}, Named{5.0 / 4, "5:4"}, Named{16.0 / 10, "16:10"},
                         Named{16.0 / 9, "16:9"}, Named{2.37, "21:9"}, Named{32.0 / 9, "32:9"}}) {
    if (std::abs(ratio - n.ratio) < 0.06) return n.name;
  }
  char text[16];
  std::snprintf(text, sizeof(text), "%.2f:1", ratio);
  return text;
}

std::u16string Wide(const std::string& ascii) { return std::u16string(ascii.begin(), ascii.end()); }

// Built each time the screen opens, so the resolution list is current.
std::vector<Setting> BuildSettings() {
  std::vector<Setting> settings;

  // DISPLAY MODE
  settings.push_back(
      {{u"BORDERLESS", u"FULLSCREEN", u"WINDOWED"},
       u"BORDERLESS fills the display at the desktop resolution. FULLSCREEN\n"
       u"takes over the display and can change its resolution.",
       [] {
         return !GetBool("fullscreen") ? 2 : GetBool("fullscreen_exclusive") ? 1 : 0;
       },
       [](int v) {
         SetBool("fullscreen_exclusive", v == 1);
         SetBool("fullscreen", v != 2);
         if (g_host.set_fullscreen) g_host.set_fullscreen(v != 2, /*reapply=*/true);
       },
       0});

  // RESOLUTION
  {
    const auto modes = DisplayResolutions();
    Setting s;
    s.options.push_back(u"AUTO");
    s.automatic = 0;
    s.automatic_text = [] {
      // Fullscreen uses the desktop's resolution; a window uses the SDK's
      // default size.
      int w = 0, h = 0;
#ifdef _WIN32
      if (GetBool("fullscreen")) {
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
      }
#endif
      if (w == 0 || h == 0) {
        uint32_t lw = 0, lh = 0;
        rex::ui::Window::ResolveConfiguredLogicalSize(lw, lh);
        w = DpiScale(int(lw), false);
        h = DpiScale(int(lh), false);
      }
      return Wide("AUTO (" + std::to_string(w) + "X" + std::to_string(h) + ")");
    };
    for (const auto& [w, h] : modes) {
      s.options.push_back(Wide(std::to_string(w) + " X " + std::to_string(h)));
    }
    s.help = u"Size of the window, and the resolution FULLSCREEN switches the\n"
             u"display to. BORDERLESS always uses the desktop resolution.";
    s.get = [modes] {
      const int w = DpiScale(GetInt("acfa_window_width"), false), h = DpiScale(GetInt("acfa_window_height"), false);
      for (size_t i = 0; i < modes.size(); ++i) {
        // Allow a pixel of rounding from the dpi conversion.
        if (std::abs(modes[i].first - w) <= 1 && std::abs(modes[i].second - h) <= 1) return int(i) + 1;
      }
      return 0;
    };
    s.set = [modes](int v) {
      const int w = v > 0 ? DpiScale(modes[v - 1].first, true) : 0;
      const int h = v > 0 ? DpiScale(modes[v - 1].second, true) : 0;
      // Kept out of the SDK's window_width/height: while those are set the
      // SDK takes the game's picture shape from them, which would override
      // the 16:9 menus. They stay 0; the window is sized by the host call.
      SetInt("acfa_window_width", w);
      SetInt("acfa_window_height", h);
      SetInt("window_width", 0);
      SetInt("window_height", 0);
      if (g_host.set_window_size) g_host.set_window_size(w, h);
    };
    s.fallback = 0;
    settings.push_back(std::move(s));
  }

  // ASPECT RATIO
  {
    Setting s = Setting      {{u"16:9", u"AUTO"},
       u"Shape of the picture during missions. AUTO matches your display,\n"
       u"so it fills an ultrawide screen. Menus and videos are always 16:9.",
       [] { return AcfaGameplayWidth() * 9 <= GetInt("video_mode_height") * 16 ? 0 : 1; },
       [](int v) {
         const int height = GetInt("video_mode_height");
         AcfaSetGameplayWidth(v == 0 ? height * 16 / 9 : DisplayShapedWidth());
       },
       1};
    s.automatic = 1;
    s.automatic_text = [] { return Wide("AUTO (" + DisplayRatioName() + ")"); };
    settings.push_back(std::move(s));
  }

  // FIELD OF VIEW: a percentage of the game's own vertical field of view,
  // applied during missions only (see sub_82205200 in acfa_hooks.cpp).
  {
    static constexpr int kPercents[] = {100, 110, 120, 130, 140};
    Setting s;
    s.options = {u"GAME DEFAULT", u"110%", u"120%", u"130%", u"140%"};
    s.help = u"How much the camera sees during missions. Higher shows more\n"
             u"around your AC, at the cost of making things look smaller.";
    s.get = [] {
      const int value = GetInt("acfa_fov_percent");
      int best = 0;
      for (int i = 1; i < 5; ++i) {
        if (std::abs(kPercents[i] - value) < std::abs(kPercents[best] - value)) best = i;
      }
      return best;
    };
    s.set = [](int v) { SetInt("acfa_fov_percent", kPercents[std::clamp(v, 0, 4)]); };
    s.fallback = 0;
    settings.push_back(std::move(s));
  }

  // RENDER SCALE
  settings.push_back(
      {{u"1X (720P)", u"2X (1440P)", u"3X (2160P)", u"4X (2880P)"},
       std::u16string(u"Sharper picture, but needs a faster graphics card.") +
           kNeedsRestart,
       [] { return std::clamp(GetInt("resolution_scale"), 1, 4) - 1; },
       [](int v) { SetInt("resolution_scale", v + 1); },
       0});
  settings.back().needs_restart = true;

  // ANTI-ALIASING
  settings.push_back(
      {{u"OFF", u"FXAA", u"FXAA HIGH"},
       std::u16string(u"Smooths jagged edges in the finished picture.") + kNeedsRestart,
       [] {
         const std::string value = rex::cvar::GetFlagByName("swap_post_effect");
         return value == "fxaa" ? 1 : value == "fxaa_extreme" ? 2 : 0;
       },
       [](int v) { Set("swap_post_effect", v == 1 ? "fxaa" : v == 2 ? "fxaa_extreme" : "none"); },
       0});
  settings.back().needs_restart = true;

  // TEXTURE FILTERING: anisotropic_override is -1 (the game's own choice),
  // 0 (off), or 2..5 for 2x..16x.
  settings.push_back(
      {{u"GAME DEFAULT", u"OFF", u"2X", u"4X", u"8X", u"16X"},
       u"Anisotropic filtering: keeps surfaces sharp when seen at a shallow\n"
       u"angle, such as the ground ahead.",
       [] {
         const int value = GetInt("anisotropic_override");
         return value < 0 ? 0 : value <= 1 ? 1 : std::min(value, 5);
       },
       [](int v) { SetInt("anisotropic_override", v == 0 ? -1 : v == 1 ? 0 : v); },
       3});

  // VSYNC
  settings.push_back(
      {{u"ON", u"OFF"},
       u"Waits for the display before showing each frame, which prevents\n"
       u"tearing.",
       [] { return GetBool("vsync") ? 0 : 1; },
       [](int v) { SetBool("vsync", v == 0); },
       0});

  // FRAME RATE: how often the game believes the display refreshes. The game
  // keeps its speed at any rate (checked at 120), so higher is just smoother.
  // Offered up to the fastest rate the display supports.
  {
    int fastest = 60;
#ifdef _WIN32
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i) {
      fastest = std::max(fastest, int(mode.dmDisplayFrequency));
    }
#endif
    auto rates = std::make_shared<std::vector<int>>(std::vector<int>{60});
    for (int rate : {90, 100, 120, 144, 165, 180, 200, 240}) {
      if (rate <= fastest) rates->push_back(rate);
    }
    const int current = GetInt("video_mode_refresh_rate");
    if (std::find(rates->begin(), rates->end(), current) == rates->end() && current >= 24 && current <= 240) {
      rates->push_back(current);
      std::sort(rates->begin(), rates->end());
    }
    Setting s;
    for (int rate : *rates) {
      s.options.push_back(rate == 60 ? u"60 (ORIGINAL)" : Wide(std::to_string(rate)));
    }
    s.help = std::u16string(u"Frames per second in missions. Higher is smoother.") +
             kNeedsRestart;
    s.get = [rates] {
      const int value = GetInt("video_mode_refresh_rate");
      int best = 0;
      for (int i = 1; i < int(rates->size()); ++i) {
        if (std::abs((*rates)[i] - value) < std::abs((*rates)[best] - value)) best = i;
      }
      return best;
    };
    s.set = [rates](int v) { SetInt("video_mode_refresh_rate", (*rates)[std::clamp(v, 0, int(rates->size()) - 1)]); };
    s.fallback = 0;
    s.needs_restart = true;
    settings.push_back(std::move(s));
  }

  // VARIABLE REFRESH
  settings.push_back(
      {{u"ON", u"OFF"},
       u"Lets a G-SYNC or FreeSync display follow the game's frame rate.",
       [] { return GetBool("d3d12_allow_variable_refresh_rate_and_tearing") ? 0 : 1; },
       [](int v) { SetBool("d3d12_allow_variable_refresh_rate_and_tearing", v == 0); },
       0});

  // PERFORMANCE OVERLAY: our frame-rate panel, or the SDK's F3 debug panel
  // (DEBUG). Only one at a time, since both sit in the top-left corner. DEBUG
  // starts off each launch; the screen remembers whether it has shown it, so
  // pressing F3 yourself can put the two out of step.
  settings.push_back(
      {{u"OFF", u"FPS", u"DETAILED", u"DEBUG"},
       u"Shows the frame rate in the top-left corner. DETAILED adds the\n"
       u"display's frame rate and frame time. DEBUG shows the F3 panel.",
       [] { return g_debug_overlay_on ? 3 : std::clamp(GetInt("acfa_perf_overlay"), 0, 2); },
       [](int v) {
         SetInt("acfa_perf_overlay", v == 3 ? 0 : v);
         if ((v == 3) != g_debug_overlay_on) {
           g_debug_overlay_on = v == 3;
           if (g_host.toggle_debug_overlay) g_host.toggle_debug_overlay();
         }
       },
       0});

  return settings;
}

std::vector<Setting> g_settings;

const std::vector<Setting>& Settings() {
  if (g_settings.empty()) {
    g_settings = BuildSettings();
  }
  return g_settings;
}

// The settings this screen owns, as they should appear in the settings file.
std::vector<std::pair<std::string, std::string>> SettingsFileValues() {
  std::vector<std::pair<std::string, std::string>> values;
  for (const char* key : {"fullscreen", "fullscreen_exclusive", "acfa_window_width", "acfa_window_height",
                          "window_width", "window_height",
                          "resolution_scale", "anisotropic_override", "vsync", "video_mode_refresh_rate", "acfa_perf_overlay", "acfa_fov_percent",
                          "d3d12_allow_variable_refresh_rate_and_tearing"}) {
    values.emplace_back(key, rex::cvar::GetFlagByName(key));
  }
  // Not the live value: that is 16:9 while a menu is on screen.
  values.emplace_back("video_mode_width", std::to_string(AcfaGameplayWidth()));
  values.emplace_back("swap_post_effect", "\"" + rex::cvar::GetFlagByName("swap_post_effect") + "\"");
  return values;
}

constexpr char16_t kButtonsHelp[] =
    u"OK keeps these settings. DEFAULT restores the standard ones.\n"
    u"Press B to leave without keeping changes.";

// --- state ------------------------------------------------------------------

constexpr uint32_t kDialogClassVtable = 0x82030B98;  // the Regulations dialog's class
constexpr uint32_t kSceneSourceFile = 0x82030BF0;    // "...\\SystemSettingScene.cpp"
constexpr uint32_t kCommentName = 0x82030B6C;        // L"Comment", already in the game
constexpr uint32_t kOkButton = 0x232F, kDefaultButton = 0x2331;
constexpr uint32_t kSceneDialogList = 0x4CC, kSceneResource = 0x18;
// Which button hints the bar at the top shows; this is the one GAME OPTIONS
// uses (the Regulations dialog's, 0x4C9, adds "CHANGE STORAGE").
constexpr uint32_t kHelpBar = 0x4C6;

// Scratch memory in the guest: the dialog's name, the value texts' object
// names, and a buffer for the text being set.
constexpr uint32_t kScratchSize = 0x1000;
constexpr uint32_t kScratchDialogName = 0x000;  // "VideoOption"
constexpr uint32_t kScratchValueNames = 0x040;  // L"value0" ..., 0x20 apart
constexpr uint32_t kScratchText = 0x200;        // text being set

bool g_available = false;
uint32_t g_scratch = 0;
uint32_t g_scene = 0;
uint32_t g_dialog = 0;
bool g_open = false;
std::vector<int> g_at_open;
// The values the game started with, for the settings that only apply after a
// restart; filled the first time the screen opens.
std::vector<int> g_at_start;

// Has a setting that needs a restart been changed from what the game is running with?
bool RestartNeeded() {
  const auto& settings = Settings();
  for (size_t i = 0; i < settings.size() && i < g_at_start.size(); ++i) {
    if (settings[i].needs_restart && settings[i].get() != g_at_start[i]) return true;
  }
  return false;
}

// Calls a guest function with up to five arguments and returns r3.
template <typename Fn>
uint32_t Call(Fn fn, PPCContext& ctx, uint8_t* base, uint32_t a = 0, uint32_t b = 0,
              uint32_t c = 0, uint32_t d = 0, uint32_t e = 0) {
  ctx.r3.u64 = a;
  ctx.r4.u64 = b;
  ctx.r5.u64 = c;
  ctx.r6.u64 = d;
  ctx.r7.u64 = e;
  fn(ctx, base);
  return ctx.r3.u32;
}

void SetText(PPCContext& ctx, uint8_t* base, uint32_t object_name, std::u16string_view text) {
  StoreWide(base, g_scratch + kScratchText, text);
  Call(sub_824A7458, ctx, base, g_dialog, object_name, g_scratch + kScratchText);
}

int FocusedRow(uint8_t* base) {
  const uint32_t control = Load32(base, g_dialog + 0x68);
  if (!control) {
    return -1;
  }
  const uint32_t id = Load32(base, control + 4);
  return id >= kAcfaVideoRowButtonBase && id < kAcfaVideoRowButtonBase + kAcfaVideoRowCount
             ? int(id - kAcfaVideoRowButtonBase)
             : -1;
}

void ShowValues(PPCContext& ctx, uint8_t* base) {
  for (int row = 0; row < kAcfaVideoRowCount; ++row) {
    const Setting& s = Settings()[row];
    const int value = std::clamp(s.get(), 0, int(s.options.size()) - 1);
    const std::u16string text =
        value == s.automatic && s.automatic_text ? s.automatic_text() : s.options[value];
    SetText(ctx, base, g_scratch + kScratchValueNames + uint32_t(row) * 0x20, text);
  }
}

void ShowHelp(PPCContext& ctx, uint8_t* base) {
  const int row = FocusedRow(base);
  SetText(ctx, base, kCommentName, row >= 0 ? std::u16string_view(Settings()[row].help) : std::u16string_view(kButtonsHelp));
}

void CloseDialog(PPCContext& ctx, uint8_t* base) {
  Call(sub_82380180, ctx, base, g_scene + kSceneDialogList, 0xFFFFFFFFu, 0);
}

}  // namespace

void AcfaVideoMenuLeaveConfirmed(PPCContext& ctx, uint8_t* base) {
  if (!g_open) {
    return;
  }
  for (int row = 0; row < kAcfaVideoRowCount; ++row) {
    if (Settings()[row].get() != g_at_open[row]) Settings()[row].set(g_at_open[row]);
  }
  g_open = false;
  REXLOG_INFO("[acfa] video options: left without keeping changes");
  CloseDialog(ctx, base);
}

void AcfaVideoMenuSetHost(AcfaVideoHost host) {
  g_host = std::move(host);
  // Size the window as saved by VIDEO OPTIONS (the SDK's own window_width and
  // height are kept at 0, see the RESOLUTION setting).
  const int w = GetInt("acfa_window_width"), h = GetInt("acfa_window_height");
  if (w > 0 && h > 0 && g_host.set_window_size) {
    g_host.set_window_size(w, h);
  }
}
void AcfaVideoMenuSetAvailable(bool available) { g_available = available; }

void AcfaSaveSettings(std::vector<std::pair<std::string, std::string>> values) {
  if (g_host.save_settings) g_host.save_settings(std::move(values));
}

bool AcfaVideoMenuOnCommand(PPCContext& ctx, uint8_t* base, uint32_t control_id, uint32_t code) {
  constexpr uint32_t kButtonPressed = 0x8036;
  if (!g_dialog) {
    return false;
  }
  // B does not come from a button: the menu system sends the screen a
  // general "back" command (id 0x8084), and the System screen answers it by
  // closing whichever dialog is on top. If that is ours, put the settings
  // back first, then let the game close it.
  constexpr uint32_t kBackCommand = 0x8084;
  if (control_id == kBackCommand && g_open) {
    // Changes were made: ask before throwing them away. The back command is
    // answered here (the screen stays open); a yes comes back through
    // AcfaVideoMenuLeaveConfirmed.
    for (int row = 0; row < kAcfaVideoRowCount; ++row) {
      if (Settings()[row].get() != g_at_open[row]) {
        REXLOG_INFO("[acfa] video options: back pressed with changes; asking");
        AcfaAskAbandonChanges(ctx, base);
        return true;
      }
    }
    g_open = false;
    REXLOG_INFO("[acfa] video options: left with nothing changed");
    return false;
  }
  if ((code >> 16) != kButtonPressed) {
    return false;
  }
  const uint32_t from_dialog = code & 0xFFFF;

  // The VIDEO OPTIONS button on the System menu: open the screen.
  if (control_id == kAcfaVideoOptionsButtonId) {
    g_settings = BuildSettings();
    g_at_open.clear();
    for (const Setting& s : Settings()) {
      g_at_open.push_back(s.get());
    }
    if (g_at_start.empty()) g_at_start = g_at_open;
    Call(sub_824A6C08, ctx, base, g_dialog, kAcfaVideoRowButtonBase);
    ShowValues(ctx, base);
    ShowHelp(ctx, base);
    Call(sub_823800E0, ctx, base, g_scene + kSceneDialogList, g_dialog, kHelpBar, 0xFFFFFFFFu, 0);
    g_open = true;
    REXLOG_INFO("[acfa] video options: opened");
    return true;
  }
  if (from_dialog != kAcfaVideoDialogId) {
    return false;
  }
  switch (control_id) {
    case kOkButton:
      if (g_host.save_settings) g_host.save_settings(SettingsFileValues());
      g_open = false;
      REXLOG_INFO("[acfa] video options: settings kept and saved");
      CloseDialog(ctx, base);
      if (RestartNeeded()) {
        REXLOG_INFO("[acfa] video options: a setting needs a restart; asking");
        AcfaAskRestart(ctx, base);
      }
      break;
    case kDefaultButton:
      for (const Setting& s : Settings()) {
        if (s.get() != s.fallback) s.set(s.fallback);
      }
      ShowValues(ctx, base);
      break;
    default:
      break;  // A pressed on a row: nothing to do
  }
  return true;
}

// SystemSettingScene set-up: add our dialog to the freshly built screen.
REX_HOOK_RAW(sub_82349DF0) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82349DF0(ctx, base);
  const uint64_t result = ctx.r3.u64;
  if (g_available) {
    if (!g_scratch) {
      g_scratch = Call(sub_821F6198, ctx, base, kScratchSize, kSceneSourceFile, 1);
      if (g_scratch) {
        std::memset(base + g_scratch, 0, kScratchSize);
        std::memcpy(base + g_scratch + kScratchDialogName, kAcfaVideoDialogName,
                    sizeof(kAcfaVideoDialogName));
        for (int row = 0; row < kAcfaVideoRowCount; ++row) {
          std::u16string name = u"value";
          name.push_back(char16_t(u'0' + row));
          StoreWide(base, g_scratch + kScratchValueNames + uint32_t(row) * 0x20, name);
        }
      }
    }
    const uint32_t dialog = g_scratch ? Call(sub_821F6198, ctx, base, 0x140, kSceneSourceFile, 1) : 0;
    if (dialog) {
      Call(sub_824A6230, ctx, base, dialog, kAcfaVideoDialogId);
      Store32(base, dialog, kDialogClassVtable);
      Store32(base, dialog + 0x138, 0);
      Store32(base, dialog + 0x13C, 0);
      Call(sub_82382A48, ctx, base, scene + kSceneResource, dialog,
           g_scratch + kScratchDialogName, scene);
      Call(sub_823800D0, ctx, base, scene + kSceneDialogList, dialog);
      g_scene = scene;
      g_dialog = dialog;
      REXLOG_INFO("[acfa] video options: dialog {:08X} added to the System screen {:08X}", dialog,
                  scene);
    }
  }
  AcfaKeysMenuOnSceneSetup(ctx, base, scene);
  ctx.r3.u64 = result;
}

// SystemSettingScene tear-down: it deletes its own dialogs; delete ours too.
REX_HOOK_RAW(sub_82348940) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82348940(ctx, base);
  AcfaResetDialogTracking();
  {
    const uint64_t r3 = ctx.r3.u64;
    AcfaKeysMenuOnSceneTeardown(ctx, base, scene);
    ctx.r3.u64 = r3;
  }
  if (g_dialog && scene == g_scene) {
    const uint64_t result = ctx.r3.u64;
    Call(sub_822F6B50, ctx, base, g_dialog, 1);
    g_dialog = 0;
    g_scene = 0;
    g_open = false;
    ctx.r3.u64 = result;
  }
}

// The dialog class's message handler. For the Regulations dialog itself this
// is the game's code; for our dialog, left / right change the focused row's
// value and everything else goes to the base handler.
REX_HOOK_RAW(sub_82349A58) {
  {
    const PPCContext entry = ctx;
    if (AcfaKeysMenuHandleMessage(ctx, base)) {
      return;
    }
    ctx = entry;  // (not taken: the original must see its own arguments, acfa_keep_registers.h)
  }
  if (!g_dialog || ctx.r3.u32 != g_dialog) {
    __imp__sub_82349A58(ctx, base);
    return;
  }
  constexpr uint32_t kKeyMessage = 0x180;
  constexpr uint32_t kKeyA = 0x5801, kKeyLeft = 0x5812, kKeyRight = 0x5813, kStickRight = 0x5822,
                     kStickLeft = 0x5823;
  const uint32_t message = ctx.r4.u32;
  const uint32_t type = Load32(base, message), key = Load32(base, message + 4);
  const int row = FocusedRow(base);
  if (type == kKeyMessage && row >= 0) {
    const bool left = key == kKeyLeft || key == kStickLeft;
    const bool right = key == kKeyRight || key == kStickRight;
    // A change can make the game stall for a moment (switching window mode
    // most of all). The menu system reads a stall as the direction being held
    // and repeats it, so one press would step the value several times. Ignore
    // further presses until things have settled: about a quarter of a second
    // normally, a full second after anything that rebuilds the window.
    using clock = std::chrono::steady_clock;
    static clock::time_point ignore_until{};
    if ((left || right) && clock::now() >= ignore_until) {
      const bool rebuilds_window = row <= 1;  // DISPLAY MODE and RESOLUTION
      ignore_until = clock::now() + std::chrono::milliseconds(rebuilds_window ? 1000 : 250);
      const Setting& s = Settings()[row];
      const int count = int(s.options.size());
      s.set(((s.get() + (right ? 1 : -1)) % count + count) % count);
      Call(sub_82384198, ctx, base, 5);
      ShowValues(ctx, base);
    }
    if (key == kKeyA) {
      ctx.r3.u64 = 0;
      return;
    }
  }
  const uint32_t result = Call(sub_824A43B0, ctx, base, g_dialog, message);
  if (type == kKeyMessage) {
    ShowHelp(ctx, base);  // the focus may have moved
  }
  ctx.r3.u64 = result;
}
