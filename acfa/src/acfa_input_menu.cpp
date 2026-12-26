// Armored Core For Answer - keyboard and mouse: the KEYBOARD / MOUSE and KEY
// CONFIGURATION pages of the port's settings screen (acfa_port_menu.h), and
// the standard keys.
//
// The SDK can read the keyboard (and mouse) as a controller: `mnk_mode` turns
// that on, the `keybind_*` settings say which keys press which pad input
// (`keybind_a = "RMB,Return"`), and `mnk_mouse` with `acfa_mouse_look` lets
// the mouse act as the right stick (acfa_mouse_look.cpp). The game itself only
// ever sees a pad: what each pad input does in the game is chosen on the
// game's own CONTROL OPTIONS and KEY ASSIGN screens, so the rows here are
// named after the pad's inputs.
//
// KEYBOARD / MOUSE: INPUT DEVICE (CONTROLLER / KEYBOARD / KEY + CON), MOUSE
// LOOK, MOUSE SPEED, VERTICAL SPEED, DEAD ZONE FIX, and a row that opens KEY
// CONFIGURATION. Changes are held until OK, which applies them and writes them
// to acfa.toml; back drops them. (Applying them as they are stepped would let
// a keyboard-only player switch the keyboard off and be left with nothing to
// press.)
//
// KEY CONFIGURATION: a group selector (MOVE, CAMERA, BUTTONS, TRIGGERS, D-PAD,
// START) and a row for each pad input of the group with its keys. A on a row
// asks for a key; the next key pressed (Esc cancels) becomes the row's key. OK
// applies and saves the keys and returns to KEYBOARD / MOUSE.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "acfa_controllers.h"
#include "acfa_input_menu.h"
#include "acfa_port_menu.h"
#include "acfa_video_menu.h"
#include "acfa_voice.h"

REXCVAR_DEFINE_BOOL(acfa_mouse_look, false, "ACFA",
                    "Mouse look: with the keyboard on, the mouse acts as the right stick");

namespace {

// --- what can be bound ----------------------------------------------------------------

struct KeyInput {
  const char* label;
  const char* cvar;
  const char* standard;               // this port's standard key(s)
  bool locked_by_mouse_look = false;  // a right stick direction: unused while the mouse aims
};

struct Group {
  const char* name;
  std::vector<KeyInput> inputs;
};

const std::vector<Group>& Groups() {
  static const std::vector<Group> groups = {
      {"MOVE",
       {{"LEFT STICK UP", "keybind_lstick_up", "W"},
        {"LEFT STICK DOWN", "keybind_lstick_down", "S"},
        {"LEFT STICK LEFT", "keybind_lstick_left", "A"},
        {"LEFT STICK RIGHT", "keybind_lstick_right", "D"},
        {"LEFT STICK PRESS", "keybind_lstick_press", "F"}}},
      {"CAMERA",
       {{"RIGHT STICK UP", "keybind_rstick_up", "Up", true},
        {"RIGHT STICK DOWN", "keybind_rstick_down", "Down", true},
        {"RIGHT STICK LEFT", "keybind_rstick_left", "Left", true},
        {"RIGHT STICK RIGHT", "keybind_rstick_right", "Right", true},
        {"RIGHT STICK PRESS", "keybind_rstick_press", "V,MMB"}}},
      {"BUTTONS",
       {{"A BUTTON", "keybind_a", "RMB,Return"},
        {"B BUTTON", "keybind_b", "R,Backspace"},
        {"X BUTTON", "keybind_x", "LMB"},
        {"Y BUTTON", "keybind_y", "X"}}},
      {"TRIGGERS",
       {{"LEFT TRIGGER", "keybind_left_trigger", "Space"},
        {"RIGHT TRIGGER", "keybind_right_trigger", "C"},
        {"LEFT BUMPER", "keybind_left_shoulder", "Q"},
        {"RIGHT BUMPER", "keybind_right_shoulder", "E"}}},
      {"D-PAD",
       {{"D-PAD UP", "keybind_dpad_up", "Up"},
        {"D-PAD DOWN", "keybind_dpad_down", "Down"},
        {"D-PAD LEFT", "keybind_dpad_left", "Left"},
        {"D-PAD RIGHT", "keybind_dpad_right", "Right"}}},
      {"START",
       {{"START", "keybind_start", "Escape,P"}, {"BACK", "keybind_back", "Tab"}}},
  };
  return groups;
}

// The SDK's own defaults for the keys we set standards for.
const char* SdkDefault(const std::string& cvar) {
  static const std::vector<std::pair<const char*, const char*>> table = {
      {"keybind_a", "Semicolon,Space"}, {"keybind_b", "Quote,Backspace"}, {"keybind_x", "L"}, {"keybind_y", "P"},
      {"keybind_left_trigger", "Q,I"}, {"keybind_right_trigger", "E,O"}, {"keybind_left_shoulder", "1"},
      {"keybind_right_shoulder", "3"}, {"keybind_lstick_up", "W"}, {"keybind_lstick_down", "S"},
      {"keybind_lstick_left", "A"}, {"keybind_lstick_right", "D"}, {"keybind_lstick_press", "F"},
      {"keybind_rstick_up", "Up"}, {"keybind_rstick_down", "Down"}, {"keybind_rstick_left", "Left"},
      {"keybind_rstick_right", "Right"}, {"keybind_rstick_press", "K"}, {"keybind_dpad_up", "Shift+Up"},
      {"keybind_dpad_down", "Shift+Down"}, {"keybind_dpad_left", "Shift+Left"}, {"keybind_dpad_right", "Shift+Right"},
      {"keybind_back", "Z,Tab"}, {"keybind_start", "X,Return"}};
  for (const auto& [name, value] : table)
    if (cvar == name) return value;
  return nullptr;
}

// All inputs in one list (the order of the pending keys).
std::vector<const KeyInput*> AllInputs() {
  std::vector<const KeyInput*> all;
  for (const Group& g : Groups())
    for (const KeyInput& k : g.inputs) all.push_back(&k);
  return all;
}
int FlatIndex(int group, int i) {
  int index = 0;
  for (int g = 0; g < group; ++g) index += int(Groups()[g].inputs.size());
  return index + i;
}

// The text shown for a key list ("RMB,Return" -> "RMB / ENTER").
std::string Display(const std::string& keys) {
  std::string out;
  size_t at = 0;
  while (at <= keys.size()) {
    const size_t comma = keys.find(',', at);
    std::string key = keys.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
    while (!key.empty() && key.front() == ' ') key.erase(key.begin());
    for (char& c : key) c = char(std::toupper(static_cast<unsigned char>(c)));
    if (key == "RETURN") key = "ENTER";
    else if (key == "ESCAPE") key = "ESC";
    else if (key == "BACKSPACE") key = "BKSP";
    else if (key == "SEMICOLON") key = ";";
    else if (key == "QUOTE") key = "'";
    if (!key.empty()) out += (out.empty() ? "" : " / ") + key;
    if (comma == std::string::npos) break;
    at = comma + 1;
  }
  return out.empty() ? "NONE" : out;
}

// --- settings access ---------------------------------------------------------------------

bool GetBool(const char* name) { return rex::cvar::GetFlagByName(name) == "true"; }
void SetBool(const char* name, bool v) { rex::cvar::SetFlagByName(name, v ? "true" : "false"); }
double GetNumber(const char* name, double fallback) {
  try {
    return std::stod(rex::cvar::GetFlagByName(name));
  } catch (...) {
    return fallback;
  }
}
std::string Number(double v) {
  char text[32];
  std::snprintf(text, sizeof(text), "%g", v);
  return text;
}

// A choice among numbers kept in a setting.
struct Choice {
  const char* cvar;
  std::vector<const char*> names;
  std::vector<double> values;
  int standard;
  int Nearest() const {
    const double value = GetNumber(cvar, values[standard]);
    int best = 0;
    for (size_t i = 1; i < values.size(); ++i)
      if (std::abs(values[i] - value) < std::abs(values[best] - value)) best = int(i);
    return best;
  }
};
// The speed of our own mouse look (acfa_mouse_look.cpp): the movement of each frame x this x 200 (of 32767).
// The last step is MAX: any movement turns at full speed, at the angle the mouse moved.
const Choice kSpeed = {"acfa_mouse_speed",
                       {"1X", "2X", "4X", "6X", "8X", "12X", "16X", "24X", "32X", "45X", "60X", "MAX"},
                       {1, 2, 4, 6, 8, 12, 16, 24, 32, 45, 60, 1000}, 5};
const Choice kVertical = {"acfa_mouse_vertical",
                          {"0.5X", "0.75X", "1X", "1.25X", "1.5X", "2X", "3X"},
                          {0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0}, 2};
const Choice kDeadZone = {"acfa_mouse_deadzone", {"OFF", "LOW", "MEDIUM", "HIGH"}, {0.0, 0.15, 0.27, 0.4}, 2};

// --- state -------------------------------------------------------------------------------

AcfaKeysHost g_host;

// What the KEYBOARD / MOUSE page shows, not applied until OK.
struct InputSettings {
  int device = 0;  // 0 CONTROLLER, 1 KEYBOARD, 2 KEY + CON
  bool mouse_look = false;
  int speed = 5, vertical = 2, dead_zone = 2;
  bool operator==(const InputSettings&) const = default;
};
InputSettings g_input, g_input_at_open;

InputSettings CurrentInput() {
  InputSettings s;
  s.device = !GetBool("mnk_mode") ? 0 : GetBool("acfa_keyboard_only") ? 1 : 2;
  s.mouse_look = GetBool("acfa_mouse_look");
  s.speed = kSpeed.Nearest();
  s.vertical = kVertical.Nearest();
  s.dead_zone = kDeadZone.Nearest();
  return s;
}

void ApplyInput(const InputSettings& s) {
  SetBool("mnk_mode", s.device != 0);
  SetBool("acfa_keyboard_only", s.device == 1);
  SetBool("acfa_mouse_look", s.mouse_look);
  SetBool("mnk_mouse", s.device != 0 && s.mouse_look);
  rex::cvar::SetFlagByName(kSpeed.cvar, Number(kSpeed.values[s.speed]));
  rex::cvar::SetFlagByName(kVertical.cvar, Number(kVertical.values[s.vertical]));
  rex::cvar::SetFlagByName(kDeadZone.cvar, Number(kDeadZone.values[s.dead_zone]));
  AcfaSetKeyboardOnly(s.device == 1);
  AcfaSaveSettings({{"mnk_mode", s.device != 0 ? "true" : "false"},
                    {"acfa_keyboard_only", s.device == 1 ? "true" : "false"},
                    {"acfa_mouse_look", s.mouse_look ? "true" : "false"},
                    {"mnk_mouse", s.device != 0 && s.mouse_look ? "true" : "false"},
                    {kSpeed.cvar, Number(kSpeed.values[s.speed])},
                    {kVertical.cvar, Number(kVertical.values[s.vertical])},
                    {kDeadZone.cvar, Number(kDeadZone.values[s.dead_zone])}});
}

// KEY CONFIGURATION.
int g_group = 0;
std::vector<std::string> g_keys, g_keys_at_open;  // the key list of each input, not applied until OK
int g_capturing = -1;                             // the input (flat index) being rebound, or -1
std::mutex g_captured_mutex;
std::optional<std::string> g_captured;            // from the UI thread: the key, "" if cancelled

std::string g_configured_start;  // the Start key as configured (before the title screen's extra Enter)
bool g_start_has_extra_enter = false;

void LoadKeys() {
  g_keys.clear();
  for (const KeyInput* k : AllInputs()) {
    std::string value = rex::cvar::GetFlagByName(k->cvar);
    if (g_start_has_extra_enter && std::strcmp(k->cvar, "keybind_start") == 0) value = g_configured_start;
    g_keys.push_back(std::move(value));
  }
}

void StopCapture() {
  if (g_capturing < 0) return;
  g_capturing = -1;
  if (g_host.cancel_capture) g_host.cancel_capture();
  std::lock_guard<std::mutex> lock(g_captured_mutex);
  g_captured.reset();
}

// The right stick's directions are not used while the mouse aims.
bool Locked(const KeyInput& k) { return g_input.mouse_look && g_input.device != 0 && k.locked_by_mouse_look; }

}  // namespace

void AcfaKeysSetHost(AcfaKeysHost host) { g_host = std::move(host); }

void AcfaKeysApplyDefaultBindings() {
  // A key still set to the SDK's own default gets this port's standard. One
  // that has been changed, or saved with other keys, is left alone.
  for (const KeyInput* k : AllInputs()) {
    const char* sdk = SdkDefault(k->cvar);
    if (sdk && rex::cvar::GetFlagByName(k->cvar) == sdk) rex::cvar::SetFlagByName(k->cvar, k->standard);
  }
  // The title screen wants Start and A does nothing there, so Enter counts as
  // Start until the title screen has been passed; after that Enter is Confirm
  // (A) like in any menu.
  g_configured_start = rex::cvar::GetFlagByName("keybind_start");
  if (g_configured_start.find("Return") == std::string::npos) {
    rex::cvar::SetFlagByName("keybind_start", g_configured_start + ",Return");
    g_start_has_extra_enter = true;
  }
}

void AcfaKeysTitlePassed() {
  if (!g_start_has_extra_enter) return;
  rex::cvar::SetFlagByName("keybind_start", g_configured_start);
  g_start_has_extra_enter = false;
}

AcfaMenuPage AcfaInputPage() {
  AcfaMenuPage page;
  page.title = "KEYBOARD / MOUSE";
  page.buttons_help = "OK keeps these settings. DEFAULT restores the standard ones. B leaves without keeping changes.";
  page.open = [] {
    g_input = g_input_at_open = CurrentInput();
    LoadKeys();
    g_keys_at_open = g_keys;
  };
  page.rows = [] {
    std::vector<AcfaMenuRow> rows(6);
    rows[0].label = "INPUT DEVICE";
    rows[0].value = [] { return std::string(g_input.device == 0 ? "CONTROLLER" : g_input.device == 1 ? "KEYBOARD" : "KEY + CON"); };
    rows[0].help = "CONTROLLER: the pad only. KEYBOARD: keyboard and mouse only. KEY + CON: all of them.";
    rows[0].step = [](int d) { g_input.device = ((g_input.device + d) % 3 + 3) % 3; };
    rows[1].label = "MOUSE LOOK";
    rows[1].value = [] { return std::string(g_input.mouse_look ? "ON" : "OFF"); };
    rows[1].help = "With the keyboard on, the mouse aims: it acts as a very precise right stick.";
    rows[1].step = [](int) { g_input.mouse_look = !g_input.mouse_look; };
    auto choice_row = [](AcfaMenuRow& row, const char* label, const char* help, const Choice& c, int InputSettings::*field) {
      row.label = label;
      row.help = help;
      row.value = [&c, field] { return std::string(c.names[g_input.*field]); };
      row.step = [&c, field](int d) {
        const int n = int(c.values.size());
        g_input.*field = ((g_input.*field + d) % n + n) % n;
      };
    };
    choice_row(rows[2], "MOUSE SPEED", "How far the stick moves for a mouse movement. MAX: any movement turns at full speed.",
               kSpeed, &InputSettings::speed);
    choice_row(rows[3], "VERTICAL SPEED", "The mouse's up and down speed compared with left and right.", kVertical,
               &InputSettings::vertical);
    choice_row(rows[4], "DEAD ZONE FIX", "Makes up for the stick dead zone, so that small mouse movements still turn the AC.",
               kDeadZone, &InputSettings::dead_zone);
    rows[5].label = "KEY CONFIGURATION";
    rows[5].value = [] { return std::string("PRESS A"); };
    rows[5].help = "Choose which keys press which controller input.";
    rows[5].press = [] { return kAcfaPageKeys; };
    return rows;
  };
  page.ok = [] {
    ApplyInput(g_input);
    return false;
  };
  page.defaults = [] { g_input = InputSettings{}; };
  page.revert = [] {};
  page.changed = [] { return !(g_input == g_input_at_open); };
  return page;
}

AcfaMenuPage AcfaKeysPage() {
  AcfaMenuPage page;
  page.title = "KEY CONFIGURATION";
  page.parent = kAcfaPageInput;
  page.buttons_help = "OK keeps these keys. DEFAULT restores the standard ones. B leaves without keeping changes.";
  page.open = [] {
    g_group = 0;
    g_keys_at_open = g_keys;
    g_capturing = -1;
  };
  page.rows = [] {
    const Group& group = Groups()[g_group];
    std::vector<AcfaMenuRow> rows(1 + group.inputs.size());
    rows[0].label = "KEY GROUP";
    rows[0].value = [] { return std::string(Groups()[g_group].name); };
    rows[0].help = "Left and right choose the group of controller inputs shown below.";
    rows[0].step = [](int d) {
      StopCapture();
      const int n = int(Groups().size());
      g_group = ((g_group + d) % n + n) % n;
    };
    for (size_t i = 0; i < group.inputs.size(); ++i) {
      const KeyInput& input = group.inputs[i];
      const int flat = FlatIndex(g_group, int(i));
      AcfaMenuRow& row = rows[1 + i];
      row.label = input.label;
      if (Locked(input)) {
        row.value = [] { return std::string("MOUSE"); };
        row.help = "The mouse aims while MOUSE LOOK is on, so this direction has no key.";
        continue;
      }
      row.value = [flat] { return g_capturing == flat ? std::string("PRESS A KEY") : Display(g_keys[flat]); };
      row.help = "Press A, then the key to use for this input.";
      row.press = [flat] {
        StopCapture();
        if (g_host.capture_key) {
          g_capturing = flat;
          g_host.capture_key([](std::string key) {
            std::lock_guard<std::mutex> lock(g_captured_mutex);
            g_captured = std::move(key);
          });
        }
        return -1;
      };
    }
    return rows;
  };
  page.poll = [] {
    std::optional<std::string> key;
    {
      std::lock_guard<std::mutex> lock(g_captured_mutex);
      key.swap(g_captured);
    }
    if (!key || g_capturing < 0) return false;
    if (!key->empty()) {
      REXLOG_INFO("[acfa] keys: {} = {}", AllInputs()[g_capturing]->cvar, *key);
      g_keys[g_capturing] = *key;
    }
    g_capturing = -1;
    return true;
  };
  page.help_override = [] { return std::string(g_capturing >= 0 ? "Press the key to use. Esc cancels." : ""); };
  page.ok = [] {
    StopCapture();
    const auto all = AllInputs();
    std::vector<std::pair<std::string, std::string>> file;
    for (size_t i = 0; i < all.size(); ++i) {
      rex::cvar::SetFlagByName(all[i]->cvar, g_keys[i]);
      file.emplace_back(all[i]->cvar, "\"" + g_keys[i] + "\"");
    }
    // (the title screen's extra Enter, if it is still on, stays on top of the new Start key)
    if (g_start_has_extra_enter) {
      g_configured_start = rex::cvar::GetFlagByName("keybind_start");
      if (g_configured_start.find("Return") == std::string::npos) {
        rex::cvar::SetFlagByName("keybind_start", g_configured_start + ",Return");
      }
    }
    AcfaSaveSettings(std::move(file));
    g_keys_at_open = g_keys;
    return false;
  };
  page.defaults = [] {
    StopCapture();
    const auto all = AllInputs();
    for (size_t i = 0; i < all.size(); ++i) g_keys[i] = all[i]->standard;
  };
  page.revert = [] {
    StopCapture();
    g_keys = g_keys_at_open;
  };
  page.changed = [] { return g_keys != g_keys_at_open; };
  return page;
}

// --- NETWORK -----------------------------------------------------------------------------
//
// SYSTEM LINK looks for matches on the local network. A host elsewhere is
// found by sending the search to its address instead (acfa_net_peers, see
// acfa_netlog.cpp); this page sets that, so the settings file is not needed.
// The address is typed on the PC's keyboard, a key at a time through the same
// "next key" request KEY CONFIGURATION uses.

REXCVAR_DEFINE_STRING(acfa_net_host, "", "ACFA",
                      "NETWORK page: the host address last typed (kept while FIND MATCHES is LOCAL NETWORK)");
std::string AcfaNetLocalAddressText();  // acfa_netlog.cpp

namespace {

// Voice chat over ONLINE (acfa_voice.cpp): the microphone, and what is held to talk.
const std::vector<std::pair<const char*, const char*>> kMicrophone = {{"off", "OFF"}, {"open", "OPEN MIC"}, {"push", "PUSH TO TALK"}};
const std::vector<std::pair<const char*, const char*>> kTalkButtons = {
    {"back", "BACK"},        {"up", "D-PAD UP"},           {"down", "D-PAD DOWN"},          {"left", "D-PAD LEFT"}, {"right", "D-PAD RIGHT"},
    {"lb", "LEFT BUMPER"},   {"rb", "RIGHT BUMPER"},       {"lstick", "LEFT STICK PRESS"},  {"rstick", "RIGHT STICK PRESS"}};
int IndexOf(const std::vector<std::pair<const char*, const char*>>& all, const std::string& value) {
  for (size_t i = 0; i < all.size(); ++i)
    if (value == all[i].first) return int(i);
  return 0;
}

struct NetSettings {
  bool by_address = false;
  std::string host;
  int microphone = 0, talk = 0;
  bool operator==(const NetSettings&) const = default;
};
NetSettings g_net, g_net_at_open;
bool g_typing = false;
std::string g_typed;  // the address while it is being typed

void AskNextCharacter() {
  if (!g_host.capture_key) return;
  g_host.capture_key([](std::string key) {
    std::lock_guard<std::mutex> lock(g_captured_mutex);
    g_captured = key.empty() ? std::string("Escape") : std::move(key);
  });
}

void StopTyping(bool keep) {
  if (!g_typing) return;
  g_typing = false;
  if (keep) g_net.host = g_typed;
  if (g_host.cancel_capture) g_host.cancel_capture();
  std::lock_guard<std::mutex> lock(g_captured_mutex);
  g_captured.reset();
}

// What a key adds to an address: a digit, a letter, a dot, a hyphen or a colon ("" for any other key).
std::string AddressCharacter(std::string key) {
  const bool shift = key.rfind("Shift+", 0) == 0;
  if (shift) key = key.substr(6);
  std::string lower;
  for (char c : key) lower += char(std::tolower(static_cast<unsigned char>(c)));
  if (lower.size() == 1 && std::isalnum(static_cast<unsigned char>(lower[0]))) return lower;
  // (the number pad's keys end in their digit: "Numpad7")
  if (lower.rfind("num", 0) == 0 && lower.size() > 3 && std::isdigit(static_cast<unsigned char>(lower.back()))) {
    return std::string(1, lower.back());
  }
  if (lower.find("period") != std::string::npos || lower.find("decimal") != std::string::npos || lower == ".") return ".";
  if (lower.find("minus") != std::string::npos || lower.find("subtract") != std::string::npos || lower == "-") return "-";
  if (lower.find("semicolon") != std::string::npos || lower.find("colon") != std::string::npos) return shift ? ":" : "";
  return "";
}

}  // namespace

AcfaMenuPage AcfaNetworkPage() {
  AcfaMenuPage page;
  page.title = "NETWORK";
  page.buttons_help = "OK keeps these settings. DEFAULT: the local network, no voice chat. B leaves without keeping changes.";
  page.open = [] {
    const std::string peers = rex::cvar::GetFlagByName("acfa_net_peers");
    g_net.by_address = !peers.empty();
    g_net.host = !peers.empty() ? peers : rex::cvar::GetFlagByName("acfa_net_host");
    g_net.microphone = IndexOf(kMicrophone, rex::cvar::GetFlagByName("acfa_voice_mic"));
    g_net.talk = IndexOf(kTalkButtons, rex::cvar::GetFlagByName("acfa_voice_button"));
    g_net_at_open = g_net;
    g_typing = false;
  };
  page.rows = [] {
    std::vector<AcfaMenuRow> rows(5);
    rows[0].label = "FIND MATCHES";
    rows[0].value = [] { return std::string(g_net.by_address ? "BY ADDRESS" : "LOCAL NETWORK"); };
    rows[0].help = "Where SYSTEM LINK's ENTER MATCH looks: on your own network, or at the host's address below.";
    rows[0].step = [](int) {
      StopTyping(true);
      g_net.by_address = !g_net.by_address;
    };
    rows[1].label = "HOST ADDRESS";
    rows[1].value = [] {
      if (g_typing) return g_typed + "_";
      return g_net.host.empty() ? std::string("NONE") : g_net.host;
    };
    rows[1].help = "The host's address for BY ADDRESS. Press A, type it on the keyboard, then Enter.";
    rows[1].press = [] {
      if (g_typing) {
        StopTyping(true);
      } else if (g_host.capture_key) {
        g_typing = true;
        g_typed = g_net.host;
        AskNextCharacter();
      }
      return -1;
    };
    rows[2].label = "THIS PC";
    rows[2].value = [] { return AcfaNetLocalAddressText(); };
    rows[2].help = "This PC's address on your network: what a player there types to find a match you create.";
    rows[3].label = "VOICE CHAT";
    rows[3].value = [] { return std::string(kMicrophone[size_t(g_net.microphone)].second); };
    rows[3].help = "ONLINE: your microphone. Off, on in every room, or on while the button below is held.";
    rows[3].step = [](int d) {
      StopTyping(true);
      const int n = int(kMicrophone.size());
      g_net.microphone = ((g_net.microphone + d) % n + n) % n;
    };
    rows[4].label = "TALK BUTTON";
    rows[4].value = [] { return std::string(kTalkButtons[size_t(g_net.talk)].second); };
    rows[4].help = "PUSH TO TALK: hold this to speak. On the keyboard it is the key KEY CONFIGURATION gives it.";
    rows[4].step = [](int d) {
      StopTyping(true);
      const int n = int(kTalkButtons.size());
      g_net.talk = ((g_net.talk + d) % n + n) % n;
    };
    return rows;
  };
  page.poll = [] {
    std::optional<std::string> key;
    {
      std::lock_guard<std::mutex> lock(g_captured_mutex);
      key.swap(g_captured);
    }
    if (!key || !g_typing) return false;
    std::string lower;
    for (char c : *key) lower += char(std::tolower(static_cast<unsigned char>(c)));
    if (lower == "escape") {
      StopTyping(false);
    } else if (lower == "return" || lower == "enter") {
      StopTyping(true);
    } else {
      if (lower == "backspace" || lower == "back") {
        if (!g_typed.empty()) g_typed.pop_back();
      } else if (g_typed.size() < 40) {
        g_typed += AddressCharacter(*key);
      }
      AskNextCharacter();
    }
    return true;
  };
  page.help_override = [] { return std::string(g_typing ? "Type the address. Enter keeps it, Esc cancels, Backspace deletes." : ""); };
  page.ok = [] {
    StopTyping(true);
    if (g_net.host.empty()) g_net.by_address = false;  // nowhere to look
    rex::cvar::SetFlagByName("acfa_net_peers", g_net.by_address ? g_net.host : std::string());
    rex::cvar::SetFlagByName("acfa_net_host", g_net.host);
    AcfaSaveSettings({{"acfa_net_peers", "\"" + (g_net.by_address ? g_net.host : std::string()) + "\""},
                      {"acfa_net_host", "\"" + g_net.host + "\""},
                      {"acfa_voice_mic", "\"" + std::string(kMicrophone[size_t(g_net.microphone)].first) + "\""},
                      {"acfa_voice_button", "\"" + std::string(kTalkButtons[size_t(g_net.talk)].first) + "\""}});
    rex::cvar::SetFlagByName("acfa_voice_mic", kMicrophone[size_t(g_net.microphone)].first);
    rex::cvar::SetFlagByName("acfa_voice_button", kTalkButtons[size_t(g_net.talk)].first);
    AcfaVoiceApplySettings();
    REXLOG_INFO("[acfa] voice: set to {}, talk with {}", kMicrophone[size_t(g_net.microphone)].second, kTalkButtons[size_t(g_net.talk)].second);
    REXLOG_INFO("[acfa] network: matches are looked for {}", g_net.by_address ? "at " + g_net.host : std::string("on the local network"));
    g_net_at_open = g_net;
    return false;
  };
  page.defaults = [] {
    StopTyping(false);
    g_net.by_address = false;
    g_net.microphone = g_net.talk = 0;
  };
  page.revert = [] {
    StopTyping(false);
    g_net = g_net_at_open;
  };
  page.changed = [] { return !(g_net == g_net_at_open); };
  return page;
}
