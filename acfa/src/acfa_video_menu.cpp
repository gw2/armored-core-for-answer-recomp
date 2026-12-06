// Armored Core For Answer - the VIDEO OPTIONS screen.
//
// For Answer's menus are run by scripts (bind\scene.bnd), so the screen has
// three parts:
//   the layout   a "@VideoOptionDlg" dialog added to the System menu's layout
//                file (acfa_menu_patch.cpp): one row per setting, OK, DEFAULT
//   the script   added to the System menu's script (acfa_scripts.cpp): opens
//                the dialog from the VIDEO OPTIONS button, turns left / right,
//                OK, DEFAULT and back into requests, and shows the answers
//   this file    the settings themselves: what each row offers, reading and
//                changing the values, saving them. The script reaches it
//                through AcfaVideoMenuRequest (a request number in, a text
//                out), which arrives by way of the game's own "get a string"
//                script call (see acfa_scripts.cpp).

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
#include <rex/logging.h>
#include <rex/ui/window.h>

#include "acfa_hooks.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

REXCVAR_DEFINE_INT32(acfa_window_width, 0, "ACFA",
                     "Window width chosen in VIDEO OPTIONS (logical pixels); 0 = automatic");
REXCVAR_DEFINE_INT32(acfa_window_height, 0, "ACFA",
                     "Window height chosen in VIDEO OPTIONS (logical pixels); 0 = automatic");

namespace {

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

// (The description is shown on the game's one-line help bar: about 95 characters fit.)
constexpr char16_t kNeedsRestart[] = u" Takes effect after a restart.";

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
       u"BORDERLESS fills the display at the desktop resolution. FULLSCREEN can change the resolution.",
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
    s.help = u"Size of the window, and the resolution FULLSCREEN uses. BORDERLESS uses the desktop's.";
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
       u"Picture shape in missions. AUTO fills an ultrawide display. Menus and videos stay 16:9.",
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
    s.help = u"How much the camera sees in missions. Higher shows more, and makes things look smaller.";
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
       u"Keeps surfaces sharp when seen at a shallow angle, such as the ground ahead.",
       [] {
         const int value = GetInt("anisotropic_override");
         return value < 0 ? 0 : value <= 1 ? 1 : std::min(value, 5);
       },
       [](int v) { SetInt("anisotropic_override", v == 0 ? -1 : v == 1 ? 0 : v); },
       3});

  // VSYNC
  settings.push_back(
      {{u"ON", u"OFF"},
       u"Waits for the display before showing each frame, which prevents tearing.",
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
       u"Shows the frame rate in the top-left corner. DETAILED adds frame time. DEBUG shows the F3 panel.",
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
    u"OK keeps these settings. DEFAULT restores the standard ones. B leaves without keeping changes.";

// --- state ------------------------------------------------------------------

bool g_available = false;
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

// The scripts' strings are bytes; the screen's texts are plain ASCII, and a
// line break becomes a space (the help line is one line).
std::string Narrow(std::u16string_view text) {
  std::string out;
  for (char16_t c : text) {
    if (c == u'\n') {
      if (!out.empty() && out.back() != ' ') out.push_back(' ');
    } else {
      out.push_back(c >= 0x20 && c < 0x7F ? char(c) : '?');
    }
  }
  return out;
}

std::string ValueText(int row) {
  const Setting& s = Settings()[row];
  const int value = std::clamp(s.get(), 0, int(s.options.size()) - 1);
  return Narrow(value == s.automatic && s.automatic_text ? s.automatic_text() : s.options[value]);
}

}  // namespace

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
bool AcfaVideoMenuAvailable() { return g_available; }

void AcfaSaveSettings(std::vector<std::pair<std::string, std::string>> values) {
  if (g_host.save_settings) g_host.save_settings(std::move(values));
}

// The screen's script (acfa_scripts.cpp) asks for everything through one
// call, a request number -> a text. See the header for the numbers.
std::string AcfaVideoMenuRequest(uint32_t request) {
  const uint32_t op = request / 1000, arg = request % 1000;
  if (op == kAcfaVideoOpOpen) {
    g_settings = BuildSettings();
    g_at_open.clear();
    for (const Setting& s : Settings()) g_at_open.push_back(s.get());
    if (g_at_start.empty()) g_at_start = g_at_open;
    g_open = true;
    REXLOG_INFO("[acfa] video options: opened");
    return std::to_string(Settings().size());
  }
  const int rows = int(Settings().size());
  const int row = int(arg);
  switch (op) {
    case kAcfaVideoOpLabel:
      return row < kAcfaVideoRowCount ? Narrow(kAcfaVideoRowLabels[row]) : std::string();
    case kAcfaVideoOpValue:
      return row < rows ? ValueText(row) : std::string();
    case kAcfaVideoOpHelp:
      return Narrow(row < rows ? std::u16string_view(Settings()[row].help) : std::u16string_view(kButtonsHelp));
    case kAcfaVideoOpLeft:
    case kAcfaVideoOpRight: {
      if (row >= rows) return {};
      // A change can make the game stall for a moment (switching window mode
      // most of all). The menu system reads a stall as the direction being
      // held and repeats it, so one press would step the value several times.
      // Ignore further presses until things have settled: about a quarter of
      // a second normally, a full second after anything that rebuilds the
      // window.
      using clock = std::chrono::steady_clock;
      static clock::time_point ignore_until{};
      if (clock::now() >= ignore_until) {
        const bool rebuilds_window = row <= 1;  // DISPLAY MODE and RESOLUTION
        ignore_until = clock::now() + std::chrono::milliseconds(rebuilds_window ? 1000 : 250);
        const Setting& s = Settings()[row];
        const int count = int(s.options.size());
        s.set(((s.get() + (op == kAcfaVideoOpRight ? 1 : -1)) % count + count) % count);
      }
      return ValueText(row);
    }
    case kAcfaVideoOpAction:
      switch (arg) {
        case kAcfaVideoActionOk:
          if (g_host.save_settings) g_host.save_settings(SettingsFileValues());
          g_open = false;
          REXLOG_INFO("[acfa] video options: settings kept and saved");
          return RestartNeeded() ? "restart" : "";
        case kAcfaVideoActionDefault:
          for (const Setting& s : Settings()) {
            if (s.get() != s.fallback) s.set(s.fallback);
          }
          return {};
        case kAcfaVideoActionRevert:
          for (int i = 0; i < rows && i < int(g_at_open.size()); ++i) {
            if (Settings()[i].get() != g_at_open[i]) Settings()[i].set(g_at_open[i]);
          }
          g_open = false;
          REXLOG_INFO("[acfa] video options: left without keeping changes");
          return {};
        case kAcfaVideoActionChanged:
          for (int i = 0; i < rows && i < int(g_at_open.size()); ++i) {
            if (Settings()[i].get() != g_at_open[i]) return "1";
          }
          return "0";
        case kAcfaVideoActionRestart:
          REXLOG_INFO("[acfa] video options: restart confirmed");
          AcfaRestartNow();
          return {};
        default:
          return {};
      }
    default:
      return {};
  }
}
