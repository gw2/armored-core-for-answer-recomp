// Armored Core For Answer - on-screen keyboard in the game's own style. See acfa_keyboard.h.
//
// XamShowKeyboardUI(user, flags, default text, title, description, buffer, buffer length, overlapped) is a thin guest function
// (sub_82735388). It is replaced here: the call opens this keyboard and returns "I/O pending" (997); when the player accepts
// or cancels, the text is written into the game's buffer and the overlapped record is completed, as the dashboard would.
// A call with no overlapped record waits for the answer.

#include "acfa_keyboard.h"
#include "acfa_voice.h"

#include "acfa_menu_patch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

REXCVAR_DEFINE_BOOL(acfa_game_keyboard, true, "ACFA",
                    "Use the game-style on-screen keyboard (controller, mouse, PC keyboard) for names; false: the SDK's small text box");
REXCVAR_DECLARE(bool, acfa_log_users);
REXCVAR_DECLARE(bool, acfa_log_state);  // (the menu test suite: the overlay's state, see LogOverlayState)
REXCVAR_DECLARE(bool, acfa_keyboard_only);  // INPUT DEVICE: KEYBOARD (pads ignored): no on-screen keys, the PC keyboard types

namespace {

constexpr uint32_t kErrorIoPending = 997, kErrorCancelled = 1223, kErrorEmpty = 4306;

// Pad buttons (XINPUT_GAMEPAD wButtons).
constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kStart = 0x0010, kBack = 0x0020, kA = 0x1000,
                   kB = 0x2000, kX = 0x4000, kY = 0x8000;

// The text is drawn with the game's own font (e1): its glyph atlas is read from the game folder and made a texture of its own (through
// the SDK's immediate drawer; ImGui's font texture is uploaded only once, so the atlas cannot be added to it), and each glyph is a textured
// quad. If the font cannot be loaded the overlay falls back to ImGui's font.
struct GameFont {
  static constexpr float kTracking = 1.5f;  // extra space between glyphs, in atlas pixels (the game spaces its text wider than the glyph table says)
  bool data_tried = false, data_ok = false;
  AcfaFontData data;
  rex::ui::ImmediateDrawer* drawer = nullptr;
  std::unique_ptr<rex::ui::ImmediateTexture> tex;
  std::unordered_map<uint32_t, int> index;

  bool Ready() {
    if (!data_tried) {
      data_tried = true;
      if (AcfaLoadGameFont("e1", data) && !data.glyphs.empty()) {
        data_ok = true;
        for (size_t i = 0; i < data.glyphs.size(); ++i) index[data.glyphs[i].cp] = int(i);
      }
      REXLOG_INFO("[acfa] game font: {}", data_ok ? "loaded" : "not loaded (the overlay uses ImGui's font)");
    }
    if (!data_ok || !drawer) return false;
    if (!tex) {  // (the texture needs the GPU device: tried again each frame until it is there)
      std::vector<uint8_t> rgba(size_t(data.w) * data.h * 4, 255);
      for (size_t i = 0; i < data.alpha.size(); ++i) rgba[i * 4 + 3] = data.alpha[i];
      tex = drawer->CreateTexture(uint32_t(data.w), uint32_t(data.h), rex::ui::ImmediateTextureFilter::kLinear, false, rgba.data());
      if (tex) REXLOG_INFO("[acfa] game font: texture {}x{} created", data.w, data.h);
    }
    return tex != nullptr;
  }
  const AcfaFontGlyph* Find(uint32_t cp) const {
    auto it = index.find(cp);
    if (it == index.end()) it = index.find('?');
    return it == index.end() ? nullptr : &data.glyphs[it->second];
  }
  static uint32_t Next(const char*& s) {  // the next code point of a UTF-8 string
    const uint8_t c = uint8_t(*s++);
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t cp = c & (0x3F >> n);
    while (n-- && (uint8_t(*s) & 0xC0) == 0x80) cp = (cp << 6) | (uint8_t(*s++) & 0x3F);
    return cp;
  }
  float Width(const char* text, float size) const {
    const float scale = size / float(data.cell);
    float x = 0;
    while (*text) {
      const AcfaFontGlyph* g = Find(Next(text));
      if (g) x += (g->advance + kTracking) * scale;
    }
    return x;
  }
  void Draw(ImDrawList* dl, float size, ImVec2 pos, ImU32 col, const char* text) {
    const float scale = size / float(data.cell);
    const ImTextureRef ref(reinterpret_cast<ImTextureID>(tex.get()));
    float x = pos.x;
    while (*text) {
      const AcfaFontGlyph* g = Find(Next(text));
      if (!g) continue;
      const float gw = (g->u1 - g->u0) * data.w, gh = (g->v1 - g->v0) * data.h;
      if (gw > 0 && gh > 0) {
        const ImVec2 a(x + g->bearing * scale, pos.y);
        dl->AddImage(ref, a, ImVec2(a.x + gw * scale, a.y + gh * scale), ImVec2(g->u0, g->v0), ImVec2(g->u1, g->v1), col);
      }
      x += (g->advance + kTracking) * scale;
    }
  }
};
GameFont g_game_font;

// What the drawing code calls: the game's font when it loaded, ImGui's otherwise.
struct Fnt {
  ImFont* im;
  ImVec2 CalcTextSizeA(float size, float max_width, float wrap_width, const char* text) const {
    if (g_game_font.Ready()) return ImVec2(g_game_font.Width(text, size), size);
    return im->CalcTextSizeA(size, max_width, wrap_width, text);
  }
  void Draw(ImDrawList* dl, float size, ImVec2 pos, ImU32 col, const char* text) const {
    if (g_game_font.Ready()) g_game_font.Draw(dl, size, pos, col, text);
    else dl->AddText(im, size, pos, col, text);
  }
};

enum Pad { kPadUp, kPadDown, kPadLeft, kPadRight, kPadA, kPadB, kPadX, kPadY, kPadStart };

struct Session {
  bool active = false;
  bool done = false;
  bool accepted = false;
  uint32_t user = 0, buffer = 0, buffer_len = 0, overlapped = 0;
  std::u16string text, title, description;
  std::function<void(bool, const std::u16string&)> callback;  // a request made by the port itself (no guest buffer)
  bool shift = false;
  bool numeric = false;  // the digits-only keypad for an IP address (dots are added by themselves)
  int selected = 0;
  // The connect form (ONLINE): rows MODE / ADDRESS / PORT and CONNECT / CANCEL; the keyboard is only a way to edit a row.
  bool is_connect = false;
  int keys_clear = 0;    // frames in a row without a key held since it opened (the key that opened it must not press anything in it)
  int view = 0;          // 0: the form, 1: editing a field with the keyboard
  int edit_field = 0;    // 1: address, 2: port
  bool port_edit = false;
  int row = 0, col = 0;  // the form's selection (row == rows: the CONNECT / CANCEL line)
  std::u16string form_title;
  AcfaConnectResult conn;
  bool conn_host = false;  // hosting: only the PORT row
  std::function<void(bool, const AcfaConnectResult&)> connect_cb;
  // The match list (CUSTOM MATCH with MATCHMAKING): a screen of its own.
  bool is_list = false;
  std::string note;       // the board's empty text (why there is nothing: no server, no answer)
  bool is_board = false;  // the list screen shows the leaderboard (no JOIN)
  std::vector<AcfaBoardRow> board;
  bool is_pilot = false;  // the list screen shows one pilot's page
  AcfaPilotStats pilot;
  bool is_trust = false;  // the list screen asks about a server's certificate
  std::string trust_server, trust_print;
  bool is_wait = false;   // the list screen is a message with CANCEL (note: its text)
  std::string wait_title;
  bool show_statistics = false;  // (the pilot's page: the second half of it)
  std::chrono::steady_clock::time_point wait_since{};
  size_t rows() const { return is_board ? board.size() : list.rows.size(); }
  AcfaListScreen list;
  int list_sel = 0, list_top = 0, list_button = -1;  // list_button: 0 JOIN, 1 REFRESH, 2 BACK when the pad / keys are on the buttons (-1: on the rows)
  int list_pick = -1;
  std::function<void(int)> list_cb;
};

std::mutex g_mutex;
std::condition_variable g_cv;
Session g_session;
std::string g_overlay_state;  // (the last "overlay:" line for the menu test suite: LogOverlayState)
std::deque<int> g_pad_events;       // from the game's pad read
std::atomic<bool> g_active{false};  // (readable without the lock)
std::atomic<bool> g_created{false};
std::atomic<bool> g_wait_release{false};  // after closing: the game sees no buttons until the pad is let go (the closing press is not the game's)
std::atomic<uint32_t> g_last_user{0};
uint8_t* g_base = nullptr;
rex::system::KernelState* g_kernel = nullptr;  // taken on the game thread (the UI thread has none of its own)
uint16_t g_held = 0;
std::chrono::steady_clock::time_point g_hold_start{}, g_hold_last{};

std::u16string ReadGuestString(const uint8_t* base, uint32_t addr) {
  std::u16string s;
  if (!addr) return s;
  for (uint32_t i = 0; i < 256; ++i) {
    const char16_t c = char16_t((uint16_t(base[addr + i * 2]) << 8) | base[addr + i * 2 + 1]);
    if (!c) break;
    s.push_back(c);
  }
  return s;
}

// Key layout, in menu space (1280 x 720).
struct Key {
  const char* label;
  enum Kind { kChar, kShift, kSpace, kDelete, kCancel, kOk, kMode } kind;
  char ch;
  float x, y, w, h;
  int row;
};
std::vector<Key> g_keys;

void BuildKeys() {
  if (!g_keys.empty()) return;
  const char* rows[4] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm,.'"};
  constexpr float kLeft0 = 244.0f, kTop0 = 292.0f, kW = 72.0f, kH = 50.0f, kGap = 8.0f;
  static char labels[40][2];
  int n = 0;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 10; ++c) {
      labels[n][0] = rows[r][c];
      labels[n][1] = 0;
      g_keys.push_back({labels[n], Key::kChar, rows[r][c], kLeft0 + c * (kW + kGap), kTop0 + r * (kH + kGap), kW, kH, r});
      ++n;
    }
  const float y = kTop0 + 4 * (kH + kGap) + 6.0f;
  float x = kLeft0;
  auto add = [&](const char* label, Key::Kind kind, float w) {
    g_keys.push_back({label, kind, 0, x, y, w, 46.0f, 4});
    x += w + kGap;
  };
  add("SHIFT", Key::kShift, 140.0f);
  add("SPACE", Key::kSpace, 260.0f);
  add("DELETE", Key::kDelete, 140.0f);
  add("CANCEL", Key::kCancel, 110.0f);
  add("OK", Key::kOk, 110.0f);
}

std::vector<Key> g_keys_num;
void BuildKeysNum() {
  if (!g_keys_num.empty()) return;
  static char labels[12][2];  // (11 keys: 1 to 9, the dot and 0)
  constexpr float kLeft0 = 450.0f, kTop0 = 292.0f, kW = 120.0f, kH = 50.0f, kGap = 10.0f;
  const char* grid[4] = {"123", "456", "789", ".0<"};  // (< is DELETE)
  int n = 0;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 3; ++c) {
      const float x = kLeft0 + c * (kW + kGap), y = kTop0 + r * (kH + 8.0f);
      if (grid[r][c] == '<') { g_keys_num.push_back({"DELETE", Key::kDelete, 0, x, y, kW, kH, r}); continue; }
      labels[n][0] = grid[r][c];
      labels[n][1] = 0;
      g_keys_num.push_back({labels[n], Key::kChar, grid[r][c], x, y, kW, kH, r});
      ++n;
    }
  const float y = kTop0 + 4 * (kH + 8.0f) + 6.0f;
  g_keys_num.push_back({"ABC", Key::kMode, 0, kLeft0, y, 120.0f, 46.0f, 4});
  g_keys_num.push_back({"CANCEL", Key::kCancel, 0, kLeft0 + 130.0f, y, 120.0f, 46.0f, 4});
  g_keys_num.push_back({"OK", Key::kOk, 0, kLeft0 + 260.0f, y, 120.0f, 46.0f, 4});
}

// The full keyboard of an address request: the same keys with a 123 key (back to the numpad) in place of part of SPACE. A server's address
// (the ONLINE forms' SERVER) can have a port behind it, so its keyboard has a ":" too, in place of more of SPACE; names and passwords have none.
std::vector<Key> g_keys_ip, g_keys_server;
void BuildKeysIp(std::vector<Key>& keys, bool colon) {
  if (!keys.empty()) return;
  BuildKeys();
  for (const Key& k : g_keys) if (k.row < 4) keys.push_back(k);
  const float y = 292.0f + 4 * 58.0f + 6.0f;
  float x = 244.0f;
  auto add = [&](const char* label, Key::Kind kind, float w, char ch = 0) {
    keys.push_back({label, kind, ch, x, y, w, 46.0f, 4});
    x += w + 8.0f;
  };
  add("SHIFT", Key::kShift, 140.0f);
  add("123", Key::kMode, 100.0f);
  if (colon) add(":", Key::kChar, 72.0f, ':');
  add("SPACE", Key::kSpace, colon ? 72.0f : 152.0f);
  add("DELETE", Key::kDelete, 140.0f);
  add("CANCEL", Key::kCancel, 110.0f);
  add("OK", Key::kOk, 110.0f);
}

// The keys on show: the name keyboard, or for an address request the numpad / the full keyboard with a switch key between them.
const std::vector<Key>& KeysOf(const Session& ses) {
  if (!ses.callback && !ses.is_connect) return g_keys;
  return ses.numeric ? g_keys_num : ses.is_connect ? g_keys_server : g_keys_ip;
}

// Typing an IPv4 address: the dots go in by themselves. An octet is closed (a dot follows) when it is three digits, a 0, or cannot
// take another digit (26 would become 260); a digit that would make the octet bigger than 255 starts the next octet. At most four.
void AddIpChar(std::u16string& t, char c) {
  int dots = 0;
  for (char16_t ch : t) if (ch == u'.') ++dots;
  const size_t last_dot = t.rfind(u'.');
  const std::u16string octet = last_dot == std::u16string::npos ? t : t.substr(last_dot + 1);
  if (c == '.') {
    if (!octet.empty() && dots < 3) t.push_back(u'.');
    return;
  }
  if (c < '0' || c > '9') return;
  int v = 0;
  for (char16_t ch : octet) v = v * 10 + (ch - u'0');
  if (!octet.empty() && (octet.size() >= 3 || octet == u"0" || v * 10 + (c - '0') > 255)) {  // does not fit in this octet
    if (dots >= 3) return;
    t.push_back(u'.');
    ++dots;
    v = 0;
    t.push_back(char16_t(c));
  } else {
    t.push_back(char16_t(c));
    v = v * 10 + (c - '0');
  }
  const size_t ld = t.rfind(u'.');
  const size_t len = ld == std::u16string::npos ? t.size() : t.size() - ld - 1;
  if ((len >= 3 || v == 0 || v * 10 > 255) && dots < 3) t.push_back(u'.');
}
std::u16string Widen(const std::string& t) {
  std::u16string r;
  for (char c : t) r.push_back(char16_t(uint8_t(c)));
  return r;
}
std::string Narrow8(const std::u16string& t) {
  std::string r;
  for (char16_t c : t) if (c >= 32 && c < 127) r.push_back(char(c));
  return r;
}
// What RANKED MATCH's form calls a match for this many.
const char* MatchName(int pilots) { return pilots == 8 ? "8 PILOTS" : pilots == 4 ? "4 PILOTS" : "1 VS 1"; }
// What a list shows, for the log: how many rows, and the one the highlight is on.
std::string OverlayRows(const Session& ses) {
  if (ses.is_trust) return "";
  if (ses.is_pilot) {
    std::string s = fmt::format(", '{}'", ses.pilot.total.name);
    if (!ses.show_statistics) {  // (every number the page draws, for the test that compares them with the server's)
      const AcfaBoardRow& t = ses.pilot.total;
      s += fmt::format(", rank {}, rating {}, battles {}, wins {}, losses {}, draws {}, kills {}, deaths {}, seconds {}, best AP {}, rating of 3 or more {}, matches", t.rank, t.rating,
                       t.battles, t.wins, t.losses, t.draws, t.kills, t.deaths, t.seconds, t.best_ap, ses.pilot.rating_multi);
      for (size_t i = 0; i < 4 && i < ses.pilot.recent.size(); ++i) {
        const AcfaPilotMatch& m = ses.pilot.recent[i];
        s += fmt::format(" [vs '{}' {} {} {} {} {}]", m.opponent, m.outcome, m.kills, m.deaths, m.seconds, m.ap);
      }
      return ses.note.empty() ? s : s + fmt::format(", note '{}'", ses.note);
    }
    s += fmt::format(", shots {}, average AP {}, parts", ses.pilot.shots, ses.pilot.average_ap);
    for (const AcfaUsed& u : ses.pilot.parts) s += fmt::format(" '{}' x{}", u.name, u.count);
    s += ", schematics";
    for (const AcfaUsed& u : ses.pilot.schematics) s += fmt::format(" '{}' x{}", u.name, u.count);
    return s;
  }
  std::string s = fmt::format(", of {}", ses.rows());
  if (ses.is_board || ses.list_sel >= int(ses.rows())) return s;
  const AcfaListRow& r = ses.list.rows[size_t(ses.list_sel)];
  return s + fmt::format(": '{}' '{}' '{}'", r.name, r.middle, r.right);
}
// What is wrong with the form (empty: nothing).
std::string ValidateConn(const AcfaConnectResult& c, bool host) {
  if (host && (c.port < 1 || c.port > 65000)) return "The port must be 1 to 65000";
  return c.server.empty() ? "Type the server's address (a name or an IP address)" : "";
}

void Finish(bool accepted) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_session.active) return;
  g_session.accepted = accepted;
  g_session.done = true;
}

// Writes the answer and completes the game's request. Runs on the UI thread, once the keyboard is closed.
void Complete(Session s) {
  if (s.accepted && g_base && s.buffer && s.buffer_len) {
    const uint32_t n = std::min<uint32_t>(uint32_t(s.text.size()), s.buffer_len - 1);
    for (uint32_t i = 0; i < n; ++i) {
      g_base[s.buffer + i * 2] = uint8_t(uint16_t(s.text[i]) >> 8);
      g_base[s.buffer + i * 2 + 1] = uint8_t(uint16_t(s.text[i]));
    }
    g_base[s.buffer + n * 2] = g_base[s.buffer + n * 2 + 1] = 0;
  }
  if (s.overlapped && g_kernel) g_kernel->CompleteOverlappedImmediate(s.overlapped, s.accepted ? 0 : kErrorCancelled);
  const auto callback = s.callback;
  const auto connect_cb = s.connect_cb;
  const auto list_cb = s.list_cb;
  g_wait_release = true;
  g_last_user = s.user;
  g_active = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_session = Session{};
  }
  g_cv.notify_all();
  if (callback) callback(s.accepted, s.text);
  if (connect_cb) connect_cb(s.accepted, s.conn);
  if (list_cb) list_cb(s.list_pick);
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] keyboard: closed ({}, {} chars)", s.accepted ? "accepted" : "cancelled", s.text.size());
  if (REXCVAR_GET(acfa_log_state)) { REXLOG_INFO("[acfa] overlay: closed ({})", s.accepted ? "accepted" : "cancelled"); g_overlay_state = "closed"; }
}

// For the menu test suite (acfa_log_state): the overlay's state, one line whenever it changes, so a test reads the forms, the on-screen keys
// and the lists from the log, never from the screen: "overlay: <what> ..." (the connect / host form: its view, the selected row and
// column, the field being edited and the values; the keys: the key selected and the text so far; a list: the row and button).
// Nothing is logged for players (the setting is off). The same lines as Armored Core 4's (ac4_keyboard.cpp).
void LogOverlayState(const Session& ses) {
  if (!REXCVAR_GET(acfa_log_state)) return;
  std::string st;
  const std::vector<Key>& keys = KeysOf(ses);
  const std::string key = ses.selected >= 0 && ses.selected < int(keys.size()) && keys[ses.selected].label ? keys[ses.selected].label : "-";
  if (!ses.active) st = "closed";
  else if (ses.is_connect && ses.view == 0)
    st = fmt::format("{} form, row {} col {}, server '{}', port {}, error '{}'{}", ses.conn.pilots ? "ranked" : ses.conn_host ? "host" : "connect", ses.row,
                     ses.col, ses.conn.server, ses.conn.port, ses.conn.error, ses.conn.pilots ? fmt::format(", match '{}'", MatchName(ses.conn.pilots)) : "");
  else if (ses.is_connect)
    st = fmt::format("{} form, editing {} on the {}, key {}, text '{}'", ses.conn.pilots ? "ranked" : ses.conn_host ? "host" : "connect", ses.edit_field == 2 ? "PORT" : "SERVER",
                     ses.numeric ? "numpad" : "keyboard", key, Narrow8(ses.text));
  else if (ses.is_wait)
    st = fmt::format("waiting, '{}'", ses.wait_title);
  else if (ses.is_list || ses.is_board || ses.is_pilot || ses.is_trust)
    st = fmt::format("{}, row {}, button {}{}",
                     ses.is_trust ? "trust question" : ses.is_pilot ? (ses.show_statistics ? "pilot statistics" : "pilot page") : ses.is_board ? "leaderboard" : ses.list.title,
                     ses.list_sel, ses.list_button, OverlayRows(ses)) +
         (ses.is_pilot && !ses.pilot.mute.empty() ? (AcfaVoiceMuted(ses.pilot.mute) ? ", muted" : ", not muted") : "");
  else
    st = fmt::format("keyboard, key {}, text '{}'", key, Narrow8(ses.text));
  if (st != g_overlay_state) REXLOG_INFO("[acfa] overlay: {}", st);
  g_overlay_state = st;
}

class KeyboardOverlay : public rex::ui::ImGuiDialog {
 public:
  explicit KeyboardOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    std::deque<int> pad;
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (!g_session.active) {
        last_mouse_ = io.MousePos;
        return;
      }
      if (g_session.done) return;  // (the game thread completes the request: see AcfaKeyboardFilterPad)
      pad.swap(g_pad_events);
    }
    BuildKeys();
    BuildKeysNum();
    BuildKeysIp(g_keys_ip, false);
    BuildKeysIp(g_keys_server, true);
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const float sc = std::min(W / 1280.0f, H / 720.0f);
    const float ox = (W - 1280.0f * sc) * 0.5f, oy = (H - 720.0f * sc) * 0.5f;
    auto P = [&](float x, float y) { return ImVec2(ox + x * sc, oy + y * sc); };

    // ---- input ----
    std::lock_guard<std::mutex> lock(g_mutex);
    Session& ses = g_session;
    LogOverlayState(ses);
    auto layout = [&]() -> const std::vector<Key>& { return KeysOf(ses); };
    const bool form = ses.is_connect && ses.view == 0;  // the connect form (not an edit with the keyboard)
    auto move = [&](int dx, int dy) {
      const std::vector<Key>& g_keys = layout();
      const Key& cur = g_keys[ses.selected];
      if (dx) {
        // the next key in the row (wrapping)
        std::vector<int> row;
        for (int i = 0; i < int(g_keys.size()); ++i) if (g_keys[i].row == cur.row) row.push_back(i);
        auto it = std::find(row.begin(), row.end(), ses.selected);
        const int idx = int(it - row.begin());
        ses.selected = row[(idx + dx + int(row.size())) % int(row.size())];
      } else {
        const int target = (cur.row + dy + 5) % 5;
        const float cx = cur.x + cur.w * 0.5f;
        int best = ses.selected;
        float bd = 1e9f;
        for (int i = 0; i < int(g_keys.size()); ++i)
          if (g_keys[i].row == target) {
            const float d = std::abs(g_keys[i].x + g_keys[i].w * 0.5f - cx);
            if (d < bd) { bd = d; best = i; }
          }
        ses.selected = best;
      }
    };
    const bool server_edit = ses.is_connect && ses.edit_field == 1;  // (an address can have a fingerprint behind it)
    const uint32_t maxlen = ses.port_edit ? 5 : server_edit ? 160 : ses.buffer_len ? ses.buffer_len - 1 : 31;
    // Leaves an edit of the form's address or port: the text goes back into the field when it was accepted.
    auto end_edit = [&](bool accepted) {
      if (accepted) {
        if (ses.edit_field == 1) ses.conn.server = Narrow8(ses.text);
        else if (ses.edit_field == 2) ses.conn.port = ses.text.empty() ? 0 : std::stoi(Narrow8(ses.text));
      }
      ses.view = 0;
      ses.edit_field = 0;
      ses.port_edit = false;
      ses.numeric = false;
      ses.text.clear();
      ses.title = ses.form_title;
      ses.conn.error.clear();
    };
    auto press = [&](const Key& k) {
      switch (k.kind) {
        case Key::kChar: {
          if (ses.port_edit) { if (k.ch >= '0' && k.ch <= '9' && ses.text.size() < maxlen) ses.text.push_back(char16_t(k.ch)); break; }
          if (ses.numeric) { AddIpChar(ses.text, k.ch); break; }
          if (ses.text.size() >= maxlen) break;
          char c = k.ch;
          if (ses.shift && c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
          ses.text.push_back(char16_t(c));
          if (ses.shift && k.ch >= 'a' && k.ch <= 'z') ses.shift = false;
          break;
        }
        case Key::kShift: ses.shift = !ses.shift; break;
        case Key::kSpace: if (ses.text.size() < maxlen) ses.text.push_back(u' '); break;
        case Key::kDelete: if (!ses.text.empty()) ses.text.pop_back(); break;
        case Key::kCancel: if (ses.is_connect) end_edit(false); else { ses.accepted = false; ses.done = true; } break;
        case Key::kOk: if (ses.is_connect) end_edit(true); else { ses.accepted = true; ses.done = true; } break;
        case Key::kMode: {
          if (ses.port_edit) break;
          ses.numeric = !ses.numeric;
          const std::vector<Key>& now = layout();
          for (int i = 0; i < int(now.size()); ++i) if (now[i].kind == Key::kMode) ses.selected = i;
          break;
        }
      }
    };
    auto find_kind = [&](Key::Kind kind) { for (const Key& k : layout()) if (k.kind == kind) return &k; return (const Key*)nullptr; };
    // INPUT DEVICE: KEYBOARD. The on-screen keys are for the pad (CONTROLLER, KEY + CON); with the keyboard alone an address request
    // is just the text field and the PC keyboard types into it (names go to the SDK's own text box, see the hook below).
    const bool compact = (ses.callback || (ses.is_connect && ses.view == 1)) && REXCVAR_GET(acfa_keyboard_only);
    if (compact) pad.clear();
    // The right button is B in everything shown here, as in the game's menus.
    if (ImGui::IsMouseClicked(1)) pad.push_back(kPadB);
    // The connect form's own rows. R is the number of field rows (MODE, ADDRESS, PORT; hosting: PORT only).
    // Fields: 1 SERVER (the matchmaking server: a name or an IP address), 2 PORT (hosting only: the port this copy listens on).
    // Every match goes through the server: a search shows SERVER; hosting SERVER and PORT, and the room is always listed.
    // RANKED MATCH's has 3 MATCH in place of the port: how many pilots.
    const int R = ses.conn_host || ses.conn.pilots ? 2 : 1;
    auto field_of_row = [&](int r) { return r == 0 ? 1 : ses.conn.pilots ? 3 : 2; };
    auto next_match = [&](int d) {
      int& p = ses.conn.pilots;
      p = d > 0 ? (p == 2 ? 4 : p == 4 ? 8 : 2) : (p == 2 ? 8 : p == 4 ? 2 : 4);
    };
    auto begin_edit = [&](int field) {
      ses.edit_field = field;
      ses.view = 1;
      ses.selected = 0;
      ses.shift = false;
      ses.port_edit = field == 2;
      ses.numeric = field == 2;
      ses.text = field == 1 ? Widen(ses.conn.server) : Widen(std::to_string(ses.conn.port));
      ses.title = field == 1 ? u"SERVER" : u"PORT";
      if (ses.callback == nullptr && ses.port_edit) {}
    };
    auto activate = [&](int row, int col) {
      if (row < R) {
        if (field_of_row(row) == 3) next_match(1); else begin_edit(field_of_row(row));
        return;
      }
      if (col == 1) { ses.accepted = false; ses.done = true; return; }
      if (col == 2) { ses.conn.list = ses.accepted = ses.done = true; return; }
      const std::string err = ValidateConn(ses.conn, ses.conn_host);
      if (!err.empty()) { ses.conn.error = err; return; }
      ses.accepted = true;
      ses.done = true;
    };
    auto form_move = [&](int dx, int dy) {
      if (dy) { ses.row = std::clamp(ses.row + dy, 0, R); }
      else if (ses.row == R) ses.col = std::clamp(ses.col + dx, 0, 2);
      else if (field_of_row(ses.row) == 3) next_match(dx);
      else if (field_of_row(ses.row) == 2) ses.conn.port = std::clamp(ses.conn.port + dx, 1, 65000);
    };
    if (form) {
      for (int e : pad) {
        switch (e) {
          case kPadUp: form_move(0, -1); break;
          case kPadDown: form_move(0, 1); break;
          case kPadLeft: form_move(-1, 0); break;
          case kPadRight: form_move(1, 0); break;
          case kPadA: activate(ses.row, ses.col); break;
          case kPadStart: activate(R, 0); break;
          case kPadB: ses.accepted = false; ses.done = true; break;
        }
      }
      pad.clear();
    }
    // The match list: up / down choose a row, A or START joins it, X refreshes, B goes back.
    auto list_pick = [&](int v) { ses.list_pick = v; ses.accepted = true; ses.done = true; };
    auto turn_page = [&] { ses.show_statistics = !ses.show_statistics; };  // (the pilot's page)
    auto mute = [&] { if (!ses.pilot.mute.empty()) AcfaVoiceMute(ses.pilot.mute, !AcfaVoiceMuted(ses.pilot.mute)); };
    const int pilot_buttons = ses.pilot.mute.empty() ? 2 : 3;  // BACK, STATISTICS and MUTE
    auto pilot_step = [&](int d) { ses.list_button = std::clamp(std::max(ses.list_button, 0) + d, 0, pilot_buttons - 1); };
    auto pilot_press = [&](int button) { if (button == 2) mute(); else if (button == 1) turn_page(); else list_pick(-1); };
    auto list_step = [&](int d) {
      const int n = int(ses.rows());
      ses.list_sel = std::clamp(ses.list_sel + d, 0, std::max(0, n - 1));
      constexpr int kVisible = 7;
      if (ses.list_sel < ses.list_top) ses.list_top = ses.list_sel;
      if (ses.list_sel >= ses.list_top + kVisible) ses.list_top = ses.list_sel - kVisible + 1;
    };
    if (ses.is_wait) {
      for (int e : pad) if (e == kPadA || e == kPadB) list_pick(-1);
      pad.clear();
    } else if (ses.is_trust) {
      for (int e : pad) {
        switch (e) {
          case kPadLeft: ses.list_button = 0; break;
          case kPadRight: ses.list_button = 1; break;
          case kPadA: list_pick(ses.list_button == 0 ? 0 : -1); break;
          case kPadB: list_pick(-1); break;
        }
      }
      pad.clear();
    } else if (ses.is_list && ses.is_pilot) {
      for (int e : pad) {
        switch (e) {
          case kPadLeft: pilot_step(-1); break;
          case kPadRight: pilot_step(1); break;
          case kPadA: pilot_press(ses.list_button); break;
          case kPadX: turn_page(); break;
          case kPadY: mute(); break;
          case kPadB: case kPadStart: list_pick(-1); break;
        }
      }
      pad.clear();
    } else if (ses.is_list) {
      for (int e : pad) {
        switch (e) {
          case kPadUp: list_step(-1); break;
          case kPadDown: list_step(1); break;
          case kPadA: case kPadStart: if (ses.rows()) list_pick(ses.list_sel); break;
          case kPadX: if (ses.is_board || ses.list.refresh) list_pick(-2); break;
          case kPadB: list_pick(-1); break;
        }
      }
      pad.clear();
    }
    for (int e : pad) {
      switch (e) {
        case kPadUp: move(0, -1); break;
        case kPadDown: move(0, 1); break;
        case kPadLeft: move(-1, 0); break;
        case kPadRight: move(1, 0); break;
        case kPadA: press(layout()[ses.selected]); break;
        case kPadX: press(*find_kind(Key::kDelete)); break;
        case kPadY: if (const Key* y = find_kind(ses.numeric ? Key::kMode : Key::kShift)) press(*y); break;
        case kPadStart: press(*find_kind(Key::kOk)); break;
        case kPadB: press(*find_kind(Key::kCancel)); break;
      }
    }
    // The PC keyboard.
    // (The drawer hands typed characters and clicks to the dialog only while an ImGui window wants them, so a full-screen window
    // with a one-pixel text input that always has the focus stands in for them; what is typed into it is taken at once.)
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::SetNextWindowBgAlpha(0.0f);
    constexpr ImGuiWindowFlags kCatch = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (ImGui::Begin("##acfa_kb_catch", nullptr, kCatch)) {
      static char buf[256];
      static size_t seen = 0;  // how much of buf has been taken (the input keeps its own copy, so it is not cleared each frame)
      ImGui::SetCursorPos(ImVec2(0, 0));
      ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
      ImGui::SetKeyboardFocusHere();
      ImGui::SetNextItemWidth(1.0f);
      ImGui::InputText("##acfa_kb_in", buf, sizeof buf);
      ImGui::PopStyleColor(2);
      const size_t n = strlen(buf);
      if (n < seen) seen = n;  // (BackSpace shortened it)
      for (size_t i = seen; i < n; ++i)
        if (form) {}
        else if (ses.port_edit) { if (buf[i] >= '0' && buf[i] <= '9' && ses.text.size() < maxlen) ses.text.push_back(char16_t(buf[i])); }
        else if (ses.numeric) AddIpChar(ses.text, buf[i]);
        else if (buf[i] >= 32 && buf[i] < 127 && ses.text.size() < maxlen) ses.text.push_back(char16_t(buf[i]));
      seen = n;
      if (n > 80) { buf[0] = 0; seen = 0; ImGui::ClearActiveID(); }
      ImGui::InvisibleButton("##acfa_kb_area", io.DisplaySize);  // (so the mouse is over an ImGui item)
    }
    ImGui::End();
    // (Where nothing is typed, W A S D move like the arrows, and Backspace and R go back like Esc, as these keys do in the game's menus.)
    const bool k_up = ImGui::IsKeyPressed(ImGuiKey_UpArrow, true) || ImGui::IsKeyPressed(ImGuiKey_W, true);
    const bool k_down = ImGui::IsKeyPressed(ImGuiKey_DownArrow, true) || ImGui::IsKeyPressed(ImGuiKey_S, true);
    const bool k_left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) || ImGui::IsKeyPressed(ImGuiKey_A, true);
    const bool k_right = ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) || ImGui::IsKeyPressed(ImGuiKey_D, true);
    const bool k_enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    const bool k_back = ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_R, false);
    // The key that opened this (Enter on the game's button) is often still down in the first frames and would press a second time, here:
    // CONNECT on the form, or OK on a name. Nothing is taken from the PC keyboard until two frames have had none of these keys down.
    if (ses.keys_clear < 2) {
      bool down = false;
      for (ImGuiKey k : {ImGuiKey_Enter, ImGuiKey_KeypadEnter, ImGuiKey_Escape, ImGuiKey_Backspace, ImGuiKey_R, ImGuiKey_UpArrow, ImGuiKey_DownArrow,
                         ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_W, ImGuiKey_A, ImGuiKey_S, ImGuiKey_D, ImGuiKey_F5})
        down = down || ImGui::IsKeyDown(k);
      ses.keys_clear = down ? 0 : ses.keys_clear + 1;
    } else if (ses.is_wait) {
      if (k_enter || k_back) list_pick(-1);
    } else if (ses.is_trust) {
      if (k_left) ses.list_button = 0;
      if (k_right) ses.list_button = 1;
      if (k_enter) list_pick(ses.list_button == 0 ? 0 : -1);
      if (k_back) list_pick(-1);
    } else if (ses.is_list) {
      if (k_up) list_step(-1);
      if (k_down) list_step(1);
      // (a pilot's page has nothing to choose: Enter closes it, as the pad's A does)
      if (k_left && ses.is_pilot) pilot_step(-1);
      if (k_right && ses.is_pilot) pilot_step(1);
      if (k_enter && ses.is_pilot) pilot_press(ses.list_button);
      else if (k_enter && ses.rows()) list_pick(ses.list_sel);
      if (ImGui::IsKeyPressed(ImGuiKey_F5, false) && !ses.is_pilot && (ses.is_board || ses.list.refresh)) list_pick(-2);
      if (k_back) list_pick(-1);
    } else if (form) {
      if (k_up) form_move(0, -1);
      if (k_down) form_move(0, 1);
      if (k_left) form_move(-1, 0);
      if (k_right) form_move(1, 0);
      if (k_enter) activate(ses.row, ses.col);
      if (k_back) { ses.accepted = false; ses.done = true; }
    } else {
      if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true) && !ses.text.empty()) ses.text.pop_back();
      if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
        if (ses.is_connect) end_edit(true); else { ses.accepted = true; ses.done = true; }
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (ses.is_connect) end_edit(false); else { ses.accepted = false; ses.done = true; }
      }
    }
    // The mouse: moving over a key selects it, a click presses it.
    const bool moved = io.MousePos.x != last_mouse_.x || io.MousePos.y != last_mouse_.y;
    last_mouse_ = io.MousePos;
    int over = -1;
    const std::vector<Key>& keys = layout();
    for (int i = 0; i < int(keys.size()) && !compact && !form && !ses.is_list; ++i) {
      const Key& k = keys[i];
      const ImVec2 a = P(k.x, k.y), b = P(k.x + k.w, k.y + k.h);
      if (io.MousePos.x >= a.x && io.MousePos.x <= b.x && io.MousePos.y >= a.y && io.MousePos.y <= b.y) over = i;
    }
    if (over >= 0 && moved) ses.selected = over;
    if (over >= 0 && ImGui::IsMouseClicked(0)) { ses.selected = over; press(keys[over]); }

    // ---- drawing, in the game's colours ----
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const Fnt font{ImGui::GetFont()};
    const ImU32 white = IM_COL32(235, 235, 235, 255), grey = IM_COL32(150, 150, 155, 255);
    if (ses.is_wait) {
      const ImVec2 b0 = P(540, 380), b1 = P(740, 430);
      if (io.MousePos.x >= b0.x && io.MousePos.x <= b1.x && io.MousePos.y >= b0.y && io.MousePos.y <= b1.y && ImGui::IsMouseClicked(0)) list_pick(-1);
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
      const ImVec2 fa = P(220, 200), fb = P(1060, 470);
      dl->AddRectFilledMultiColor(fa, fb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
      dl->AddRect(fa, fb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
      dl->AddRect(ImVec2(fa.x + 5 * sc, fa.y + 5 * sc), ImVec2(fb.x - 5 * sc, fb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
      font.Draw(dl, 34.0f * sc, P(246, 212), white, ses.wait_title.c_str());
      dl->AddLine(P(244, 256), P(1036, 256), grey, 1.0f);
      font.Draw(dl, 24.0f * sc, P(250, 282), white, ses.note.c_str());
      const int up = int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - ses.wait_since).count());
      char clock[32];
      std::snprintf(clock, sizeof clock, "%d:%02d", up / 60, up % 60);
      font.Draw(dl, 24.0f * sc, P(250, 322), grey, clock);
      dl->AddRectFilledMultiColor(b0, b1, IM_COL32(176, 112, 52, 255), IM_COL32(176, 112, 52, 255), IM_COL32(96, 52, 22, 255), IM_COL32(96, 52, 22, 255));
      dl->AddRect(b0, b1, IM_COL32(236, 160, 84, 255), 0.0f, 0, 1.5f);
      const float bs = 24.0f * sc;
      const ImVec2 ts = font.CalcTextSizeA(bs, 1e9f, 0.0f, "CANCEL");
      font.Draw(dl, bs, ImVec2((b0.x + b1.x - ts.x) * 0.5f, (b0.y + b1.y - bs) * 0.5f), white, "CANCEL");
      return;
    }
    if (ses.is_trust) {
      const float btn_y = 470.0f;
      auto btn_rect = [&](int c) { return std::pair<ImVec2, ImVec2>(P(244.0f + c * 220.0f, btn_y), P(444.0f + c * 220.0f, btn_y + 50)); };
      for (int c = 0; c < 2; ++c) {
        const auto r = btn_rect(c);
        if (io.MousePos.x < r.first.x || io.MousePos.x > r.second.x || io.MousePos.y < r.first.y || io.MousePos.y > r.second.y) continue;
        if (moved) ses.list_button = c;
        if (ImGui::IsMouseClicked(0)) list_pick(c == 0 ? 0 : -1);
      }
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
      const ImVec2 fa = P(220, 140), fb = P(1060, btn_y + 100);
      dl->AddRectFilledMultiColor(fa, fb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
      dl->AddRect(fa, fb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
      dl->AddRect(ImVec2(fa.x + 5 * sc, fa.y + 5 * sc), ImVec2(fb.x - 5 * sc, fb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
      font.Draw(dl, 34.0f * sc, P(246, 152), white, "NEW SERVER");
      dl->AddLine(P(244, 196), P(1036, 196), grey, 1.0f);
      const float fs = 22.0f * sc;
      font.Draw(dl, fs, P(250, 212), white, ses.trust_server.c_str());
      font.Draw(dl, fs, P(250, 248), grey, "This server made its own certificate, so nobody else can vouch for it.");
      font.Draw(dl, fs, P(250, 278), grey, "Its fingerprint should be the one its host gives you:");
      const size_t half = ses.trust_print.size() / 2;  // (in groups of four: the middle is a space)
      font.Draw(dl, 30.0f * sc, P(250, 322), white, ses.trust_print.substr(0, half).c_str());
      font.Draw(dl, 30.0f * sc, P(250, 362), white, ses.trust_print.substr(std::min(half + 1, ses.trust_print.size())).c_str());
      font.Draw(dl, fs, P(250, 416), grey, "TRUST remembers it. If it ever changes, the game will not connect.");
      for (int c = 0; c < 2; ++c) {
        const auto r = btn_rect(c);
        const bool sel = ses.list_button == c;
        const ImU32 top = sel ? IM_COL32(176, 112, 52, 255) : IM_COL32(58, 60, 66, 255), bottom = sel ? IM_COL32(96, 52, 22, 255) : IM_COL32(28, 29, 33, 255);
        dl->AddRectFilledMultiColor(r.first, r.second, top, top, bottom, bottom);
        dl->AddRect(r.first, r.second, sel ? IM_COL32(236, 160, 84, 255) : IM_COL32(130, 130, 135, 255), 0.0f, 0, 1.5f);
        const char* label = c == 0 ? "TRUST" : "CANCEL";
        const float bs = 24.0f * sc;
        const ImVec2 ts = font.CalcTextSizeA(bs, 1e9f, 0.0f, label);
        font.Draw(dl, bs, ImVec2((r.first.x + r.second.x - ts.x) * 0.5f, (r.first.y + r.second.y - bs) * 0.5f), white, label);
      }
      font.Draw(dl, 18.0f * sc, P(244, btn_y + 62), grey, "LEFT RIGHT  CHOOSE     A  SELECT     B  CANCEL");
      return;
    }
    if (ses.is_list && ses.is_pilot) {
      const AcfaPilotStats& ps = ses.pilot;
      const float btn_y = 214.0f + 7 * 48.0f + 18.0f;
      auto btn_rect = [&](int c) { return std::pair<ImVec2, ImVec2>(P(244.0f + c * 220.0f, btn_y), P(444.0f + c * 220.0f, btn_y + 50)); };
      for (int c = 0; c < pilot_buttons; ++c) {
        const auto r = btn_rect(c);
        if (io.MousePos.x < r.first.x || io.MousePos.x > r.second.x || io.MousePos.y < r.first.y || io.MousePos.y > r.second.y) continue;
        if (moved) ses.list_button = c;
        if (ImGui::IsMouseClicked(0)) pilot_press(c);
      }
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
      const ImVec2 fa = P(220, 140), fb = P(1060, btn_y + 50 + 50);
      dl->AddRectFilledMultiColor(fa, fb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
      dl->AddRect(fa, fb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
      dl->AddRect(ImVec2(fa.x + 5 * sc, fa.y + 5 * sc), ImVec2(fb.x - 5 * sc, fb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
      font.Draw(dl, 34.0f * sc, P(246, 152), white, ps.total.name.empty() ? "PILOT" : ps.total.name.c_str());
      const std::string rank = ps.total.rank > 0 ? "RANK " + std::to_string(ps.total.rank) : std::string();
      font.Draw(dl, 19.0f * sc, P(900, 164), grey, rank.c_str());
      dl->AddLine(P(244, 196), P(1036, 196), grey, 1.0f);
      if (!ses.note.empty()) {
        font.Draw(dl, 22.0f * sc, P(262, 232), grey, ses.note.c_str());
      } else if (ses.show_statistics) {
        const float lab = 17.0f * sc, val = 26.0f * sc, fs = 22.0f * sc;
        const AcfaBoardRow& t = ps.total;
        char ratio[32];
        std::snprintf(ratio, sizeof ratio, "%.2f", double(t.kills) / std::max(1, t.deaths));
        const std::pair<const char*, std::string> cells[] = {{"SHOTS FIRED", std::to_string(ps.shots)}, {"WINS / LOSSES", std::to_string(t.wins) + " / " + std::to_string(t.losses)},
                                                             {"KILLS / DEATHS", ratio}, {"AVERAGE AP LEFT ON A WIN", std::to_string(ps.average_ap)}};
        for (int i = 0; i < 4; ++i) {
          font.Draw(dl, lab, P(252.0f + i * 190.0f, 206), grey, cells[i].first);
          font.Draw(dl, val, P(252.0f + i * 190.0f, 226), white, cells[i].second.c_str());
        }
        dl->AddLine(P(244, 276), P(1036, 276), grey, 1.0f);
        auto most = [&](float x, const char* title, const std::vector<AcfaUsed>& used) {
          font.Draw(dl, lab, P(x, 284), grey, title);
          for (int i = 0; i < 5 && i < int(used.size()); ++i) {
            const std::string times = std::to_string(used[size_t(i)].count);
            font.Draw(dl, fs, P(x, 314.0f + i * 36.0f), white, used[size_t(i)].name.c_str());
            font.Draw(dl, fs, ImVec2(P(x + 360, 0).x - font.CalcTextSizeA(fs, 1e9f, 0.0f, times.c_str()).x, P(0, 314.0f + i * 36.0f).y), white, times.c_str());
          }
          if (used.empty()) font.Draw(dl, fs, P(x, 314), grey, "Nothing is recorded yet.");
        };
        most(252, "PARTS USED MOST (MATCHES)", ps.parts);
        most(660, "SCHEMATICS USED MOST (MATCHES)", ps.schematics);
      } else {
        auto mmss = [](int sec) { char t[32]; std::snprintf(t, sizeof t, "%d:%02d", sec / 60, sec % 60); return std::string(t); };
        const AcfaBoardRow& t = ps.total;
        const float lab = 17.0f * sc, val = 26.0f * sc;
        struct Cell { const char* name; std::string v; };
        const Cell cells[] = {{"ONLINE RATING", std::to_string(t.rating)}, {"BATTLES", std::to_string(t.battles)}, {"WINS", std::to_string(t.wins)},
                              {"LOSSES", std::to_string(t.losses)}, {"DRAWS", std::to_string(t.draws)}, {"KILLS", std::to_string(t.kills)},
                              {"DEATHS", std::to_string(t.deaths)}, {"TIME FOUGHT", mmss(t.seconds)}, {"BEST AP", std::to_string(t.best_ap)},
                              {"RATING, 3 OR MORE", std::to_string(ps.rating_multi)}};
        for (int i = 0; i < 10; ++i) {
          const float x = 252.0f + (i % 5) * 160.0f, y = 206.0f + (i / 5) * 64.0f;
          font.Draw(dl, lab, P(x, y), grey, cells[i].name);
          font.Draw(dl, val, P(x, y + 20), white, cells[i].v.c_str());
        }
        dl->AddLine(P(244, 340), P(1036, 340), grey, 1.0f);
        auto label = [&](float x, const char* s2) { font.Draw(dl, lab, P(x, 346), grey, s2); };
        label(252, "RECENT MATCHES"); label(520, "RESULT"); label(640, "KILLS"); label(730, "DEATHS"); label(840, "TIME"); label(930, "AP");
        const float fs = 22.0f * sc;
        for (int i = 0; i < 4 && i < int(ps.recent.size()); ++i) {
          const AcfaPilotMatch& m = ps.recent[i];
          const float y = 374.0f + i * 34.0f;
          const char* res = m.outcome == "win" ? "WON" : m.outcome == "loss" ? "LOST" : "DRAW";
          font.Draw(dl, fs, P(252, y), white, ("vs " + m.opponent).c_str());
          font.Draw(dl, fs, P(520, y), white, res);
          font.Draw(dl, fs, P(640, y), white, std::to_string(m.kills).c_str());
          font.Draw(dl, fs, P(730, y), white, std::to_string(m.deaths).c_str());
          font.Draw(dl, fs, P(840, y), white, mmss(m.seconds).c_str());
          font.Draw(dl, fs, P(930, y), white, std::to_string(m.ap).c_str());
        }
        if (ps.recent.empty()) font.Draw(dl, fs, P(252, 374), grey, "No matches are recorded for this pilot yet.");
      }
      const bool muted = AcfaVoiceMuted(ps.mute);
      for (int c = 0; c < pilot_buttons; ++c) {
        const auto r = btn_rect(c);
        const bool sel = c == std::max(ses.list_button, 0);
        const ImU32 top = sel ? IM_COL32(176, 112, 52, 255) : IM_COL32(58, 60, 66, 255), bottom = sel ? IM_COL32(96, 52, 22, 255) : IM_COL32(28, 29, 33, 255);
        dl->AddRectFilledMultiColor(r.first, r.second, top, top, bottom, bottom);
        dl->AddRect(r.first, r.second, sel ? IM_COL32(236, 160, 84, 255) : IM_COL32(130, 130, 135, 255), 0.0f, 0, 1.5f);
        const char* label = c == 0 ? "BACK" : c == 2 ? (muted ? "UNMUTE" : "MUTE") : ses.show_statistics ? "MATCHES" : "STATISTICS";
        const float bs = 24.0f * sc;
        const ImVec2 ts = font.CalcTextSizeA(bs, 1e9f, 0.0f, label);
        font.Draw(dl, bs, ImVec2((r.first.x + r.second.x - ts.x) * 0.5f, (r.first.y + r.second.y - bs) * 0.5f), white, label);
      }
      const std::string help = std::string("A  SELECT     X  ") + (ses.show_statistics ? "MATCHES" : "STATISTICS") +
                               (ps.mute.empty() ? "" : muted ? "     Y  UNMUTE" : "     Y  MUTE") + "     B  BACK";
      font.Draw(dl, 18.0f * sc, P(244, btn_y + 62), grey, help.c_str());
      return;
    }
    if (ses.is_list) {
      constexpr int kVisible = 7;
      const float row_y0 = ses.is_board ? 222.0f : 214.0f, row_h = 44.0f, row_step = 48.0f;
      const float btn_y = row_y0 + kVisible * row_step + 18.0f;
      auto row_rect = [&](int i) { return std::pair<ImVec2, ImVec2>(P(244, row_y0 + i * row_step), P(1036, row_y0 + i * row_step + row_h)); };
      auto btn_rect = [&](int c) { return std::pair<ImVec2, ImVec2>(P(244.0f + c * 220.0f, btn_y), P(244.0f + c * 220.0f + 200.0f, btn_y + 50)); };
      auto inside = [&](const std::pair<ImVec2, ImVec2>& r) { return io.MousePos.x >= r.first.x && io.MousePos.x <= r.second.x && io.MousePos.y >= r.first.y && io.MousePos.y <= r.second.y; };
      // the mouse: pointing at a row chooses it, a click joins it; the buttons under the rows
      for (int i = 0; i < kVisible; ++i) {
        const int m = ses.list_top + i;
        if (m >= int(ses.rows()) || !inside(row_rect(i))) continue;
        if (moved) { ses.list_sel = m; ses.list_button = -1; }
        if (ImGui::IsMouseClicked(0)) list_pick(m);
      }
      for (int c = 0; c < 3; ++c) {
        if ((c == 0 && ses.is_board) || (c == 1 && !ses.is_board && !ses.list.refresh) || !inside(btn_rect(c))) continue;
        if (moved) ses.list_button = c;
        if (ImGui::IsMouseClicked(0)) {
          if (c == 0 && ses.is_board) {}
          else if (c == 0 && ses.rows()) list_pick(ses.list_sel);
          else if (c == 1) list_pick(-2);
          else if (c == 2) list_pick(-1);
        }
      }
      if (moved && ses.list_button >= 0) { bool any = false; for (int c = 0; c < 3; ++c) any = any || inside(btn_rect(c)); if (!any) ses.list_button = -1; }
      if (ImGui::GetIO().MouseWheel != 0.0f) list_step(ImGui::GetIO().MouseWheel > 0 ? -1 : 1);
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
      const ImVec2 fa = P(220, 140), fb = P(1060, btn_y + 50 + 50);
      dl->AddRectFilledMultiColor(fa, fb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
      dl->AddRect(fa, fb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
      dl->AddRect(ImVec2(fa.x + 5 * sc, fa.y + 5 * sc), ImVec2(fb.x - 5 * sc, fb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
      font.Draw(dl, 34.0f * sc, P(246, 152), white, ses.is_board ? "LEADERBOARDS" : ses.list.title.c_str());
      const std::string count = ses.is_board ? std::to_string(ses.rows()) + (ses.rows() == 1 ? " pilot" : " pilots")
                                             : ses.list.about;
      font.Draw(dl, 19.0f * sc, P(ses.is_board ? 640 : 520, 164), grey, count.c_str());
      dl->AddLine(P(244, 196), P(1036, 196), grey, 1.0f);
      if (ses.is_board) {
        auto label = [&](float x, const char* t, bool r) { const float s2 = 17.0f * sc; const ImVec2 ws = font.CalcTextSizeA(s2, 1e9f, 0.0f, t); font.Draw(dl, s2, ImVec2(P(x, 0).x - (r ? ws.x : 0), P(0, 198).y), grey, t); };
        label(300, "RANK", true); label(326, "PILOT", false); label(700, "ONLINE RATING", true); label(810, "BATTLES", true); label(900, "WINS", true); label(1010, "KILLS", true);
      }
      auto paint = [&](const std::pair<ImVec2, ImVec2>& r, bool sel) {
        if (sel) dl->AddRectFilledMultiColor(r.first, r.second, IM_COL32(176, 112, 52, 255), IM_COL32(176, 112, 52, 255), IM_COL32(96, 52, 22, 255), IM_COL32(96, 52, 22, 255));
        else dl->AddRectFilledMultiColor(r.first, r.second, IM_COL32(58, 60, 66, 255), IM_COL32(58, 60, 66, 255), IM_COL32(28, 29, 33, 255), IM_COL32(28, 29, 33, 255));
        dl->AddRect(r.first, r.second, sel ? IM_COL32(236, 160, 84, 255) : IM_COL32(130, 130, 135, 255), 0.0f, 0, 1.5f);
      };
      const float fs = 24.0f * sc;
      for (int i = 0; i < kVisible; ++i) {
        const int m = ses.list_top + i;
        if (m >= int(ses.rows())) break;
        const auto rect = row_rect(i);
        paint(rect, m == ses.list_sel && ses.list_button < 0);
        const float ty = (rect.first.y + rect.second.y - fs) * 0.5f;
        if (ses.is_board) {
          const AcfaBoardRow& b = ses.board[m];
          auto right = [&](float x, const std::string& t) { const ImVec2 ws = font.CalcTextSizeA(fs, 1e9f, 0.0f, t.c_str()); font.Draw(dl, fs, ImVec2(P(x, 0).x - ws.x, ty), white, t.c_str()); };
          right(300, std::to_string(b.rank));
          font.Draw(dl, fs, ImVec2(P(326, 0).x, ty), white, b.name.c_str());
          right(700, std::to_string(b.rating));
          right(810, std::to_string(b.battles));
          right(900, std::to_string(b.wins));
          right(1010, std::to_string(b.kills));
          continue;
        }
        const AcfaListRow& e = ses.list.rows[size_t(m)];
        font.Draw(dl, fs, ImVec2(rect.first.x + 16 * sc, ty), white, e.name.c_str());
        font.Draw(dl, fs, ImVec2(P(610, 0).x, ty), white, e.middle.c_str());
        const ImVec2 ws = font.CalcTextSizeA(fs, 1e9f, 0.0f, e.right.c_str());
        font.Draw(dl, fs, ImVec2(rect.second.x - 20 * sc - ws.x, ty), white, e.right.c_str());
      }
      if (!ses.rows()) font.Draw(dl, 22.0f * sc, P(262, 232), grey, ses.is_board ? (ses.note.empty() ? "No results are on the server yet. REFRESH to look again." : ses.note.c_str()) : ses.list.nothing.c_str());
      if (ses.list_top > 0) font.Draw(dl, 18.0f * sc, P(1010, 200), grey, "^");
      if (ses.list_top + kVisible < int(ses.rows())) font.Draw(dl, 18.0f * sc, P(1010, btn_y - 22), grey, "v");
      for (int c = 0; c < 3; ++c) {
        if ((c == 0 && ses.is_board) || (c == 1 && !ses.is_board && !ses.list.refresh)) continue;
        const auto rect = btn_rect(c);
        paint(rect, ses.list_button == c);
        const char* label = c == 0 ? "SELECT" : c == 1 ? "REFRESH" : "BACK";
        const float bs = 24.0f * sc;
        const ImVec2 ts = font.CalcTextSizeA(bs, 1e9f, 0.0f, label);
        font.Draw(dl, bs, ImVec2((rect.first.x + rect.second.x - ts.x) * 0.5f, (rect.first.y + rect.second.y - bs) * 0.5f), white, label);
      }
      font.Draw(dl, 18.0f * sc, P(244, btn_y + 62), grey, ses.is_board ? "UP DOWN  CHOOSE     A  PILOT     X  REFRESH     B  BACK" 
                                                                  : ses.list.refresh ? "UP DOWN  CHOOSE     A  SELECT     X  REFRESH     B  BACK" : "UP DOWN  CHOOSE     A  SELECT     B  BACK");
      return;
    }
    if (form) {
      // Geometry (menu space): field rows 52 high from y 214, 64 apart; the CONNECT / CANCEL buttons below them.
      const float row_y0 = 214.0f, row_step = 64.0f;
      auto row_rect = [&](int r) { return std::pair<ImVec2, ImVec2>(P(244, row_y0 + r * row_step), P(1036, row_y0 + r * row_step + 52)); };
      const float btn_y = row_y0 + R * row_step + 30.0f;
      auto btn_rect = [&](int c) { return std::pair<ImVec2, ImVec2>(P(244.0f + c * 220.0f, btn_y), P(444.0f + c * 220.0f, btn_y + 50)); };
      const float panel_bottom = btn_y + 50 + 50;
      // the mouse: a row is selected by pointing at it, a click opens its keyboard
      const bool moved_f = moved;  // (computed above, before last_mouse_ was updated)
      auto inside = [&](const std::pair<ImVec2, ImVec2>& r) { return io.MousePos.x >= r.first.x && io.MousePos.x <= r.second.x && io.MousePos.y >= r.first.y && io.MousePos.y <= r.second.y; };
      for (int r = 0; r < R; ++r) {
        if (!inside(row_rect(r))) continue;
        if (moved_f) ses.row = r;
        if (ImGui::IsMouseClicked(0)) {
          ses.row = r;
          activate(r, 0);
        }
      }
      for (int c = 0; c < 3; ++c) {
        if (!inside(btn_rect(c))) continue;
        if (moved_f) { ses.row = R; ses.col = c; }
        if (ImGui::IsMouseClicked(0)) { ses.row = R; ses.col = c; activate(R, c); }
      }
      dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
      const ImVec2 fa = P(220, 140), fb = P(1060, panel_bottom);
      dl->AddRectFilledMultiColor(fa, fb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
      dl->AddRect(fa, fb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
      dl->AddRect(ImVec2(fa.x + 5 * sc, fa.y + 5 * sc), ImVec2(fb.x - 5 * sc, fb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
      std::string t8 = Narrow8(ses.form_title.empty() ? std::u16string(u"ONLINE") : ses.form_title);
      font.Draw(dl, 34.0f * sc, P(246, 152), white, t8.c_str());
      if (!ses.conn.error.empty())
        font.Draw(dl, 19.0f * sc, ImVec2(P(246, 0).x + font.CalcTextSizeA(34.0f * sc, 1e9f, 0.0f, t8.c_str()).x + 24.0f * sc, P(0, 164).y),
                    IM_COL32(236, 120, 90, 255), ses.conn.error.c_str());
      dl->AddLine(P(244, 196), P(1036, 196), grey, 1.0f);
      auto paint = [&](const std::pair<ImVec2, ImVec2>& r, bool sel) {
        if (sel) dl->AddRectFilledMultiColor(r.first, r.second, IM_COL32(176, 112, 52, 255), IM_COL32(176, 112, 52, 255), IM_COL32(96, 52, 22, 255), IM_COL32(96, 52, 22, 255));
        else dl->AddRectFilledMultiColor(r.first, r.second, IM_COL32(58, 60, 66, 255), IM_COL32(58, 60, 66, 255), IM_COL32(28, 29, 33, 255), IM_COL32(28, 29, 33, 255));
        dl->AddRect(r.first, r.second, sel ? IM_COL32(236, 160, 84, 255) : IM_COL32(130, 130, 135, 255), 0.0f, 0, 1.5f);
      };
      for (int r = 0; r < R; ++r) {
        const auto rect = row_rect(r);
        const bool sel = ses.row == r;
        paint(rect, sel);
        const int f = field_of_row(r);
        const char* label = f == 1 ? "SERVER" : f == 3 ? "MATCH" : "PORT";
        std::string value;
        if (f == 1) {
          value = ses.conn.server.empty() ? "-" : ses.conn.server;
          if (value.find('#') != std::string::npos) value = value.substr(0, value.find('#')) + "  + FINGERPRINT";
        } else {
          value = f == 3 ? MatchName(ses.conn.pilots) : std::to_string(ses.conn.port);
        }
        const float fs = 26.0f * sc;
        font.Draw(dl, fs, ImVec2(rect.first.x + 16 * sc, (rect.first.y + rect.second.y - fs) * 0.5f), white, label);
        const ImVec2 vs = font.CalcTextSizeA(fs, 1e9f, 0.0f, value.c_str());
        font.Draw(dl, fs, ImVec2(rect.second.x - 24 * sc - vs.x, (rect.first.y + rect.second.y - fs) * 0.5f), white, value.c_str());
      }
      if (!ses.conn_host)
        font.Draw(dl, 17.0f * sc, P(250, row_y0 + R * row_step - 4), grey,
                  ses.conn.pilots ? "The server finds opponents of about your rating. The result counts for the leaderboards."
                                  : "MATCHMAKING: the search goes to every room on the server's list");
      for (int c = 0; c < 3; ++c) {
        const auto rect = btn_rect(c);
        paint(rect, ses.row == R && ses.col == c);
        const char* label = c == 0 ? (ses.conn.pilots ? "SEARCH" : ses.conn_host ? "HOST" : "CONNECT") : c == 1 ? "CANCEL" : "SERVER LIST";
        const float fs = 24.0f * sc;
        const ImVec2 ts = font.CalcTextSizeA(fs, 1e9f, 0.0f, label);
        font.Draw(dl, fs, ImVec2((rect.first.x + rect.second.x - ts.x) * 0.5f, (rect.first.y + rect.second.y - fs) * 0.5f), white, label);
      }
      font.Draw(dl, 18.0f * sc, P(244, panel_bottom - 34), grey, "A  SELECT     LEFT RIGHT  CHANGE     START  CONNECT     B  CANCEL");
      return;
    }
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(W, H), IM_COL32(0, 0, 0, 170));
    const ImVec2 pa = P(220, 140), pb = P(1060, compact ? 330 : 640);
    dl->AddRectFilledMultiColor(pa, pb, IM_COL32(44, 46, 52, 245), IM_COL32(44, 46, 52, 245), IM_COL32(18, 19, 22, 245), IM_COL32(18, 19, 22, 245));
    dl->AddRect(pa, pb, IM_COL32(170, 170, 175, 255), 0.0f, 0, 2.0f * sc);
    dl->AddRect(ImVec2(pa.x + 5 * sc, pa.y + 5 * sc), ImVec2(pb.x - 5 * sc, pb.y - 5 * sc), IM_COL32(90, 90, 95, 255), 0.0f, 0, 1.0f);
    const std::u16string& title16 = ses.title.empty() ? std::u16string(u"ENTER NAME") : ses.title;
    std::string title;
    for (char16_t c : title16) title.push_back(c < 128 ? char(c) : '?');
    font.Draw(dl, 34.0f * sc, P(246, 152), white, title.c_str());
    if (ses.callback && !ses.description.empty()) {  // (the port's own requests carry a note: what to type)
      std::string note;
      for (char16_t c : ses.description) note.push_back(c < 128 ? char(c) : '?');
      const float tw = font.CalcTextSizeA(34.0f * sc, 1e9f, 0.0f, title.c_str()).x;
      font.Draw(dl, 19.0f * sc, ImVec2(P(246, 0).x + tw + 24.0f * sc, P(0, 164).y), grey, note.c_str());
    }
    dl->AddLine(P(244, 196), P(1036, 196), grey, 1.0f);
    // the text field
    dl->AddRectFilled(P(244, 212), P(1036, 268), IM_COL32(10, 10, 12, 255));
    dl->AddRect(P(244, 212), P(1036, 268), IM_COL32(120, 120, 125, 255), 0.0f, 0, 1.0f);
    std::string text;
    for (char16_t c : ses.text) text.push_back(c < 128 ? char(c) : '?');
    const bool blink = (int(ImGui::GetTime() * 2.0) & 1) == 0;
    if (text.size() > 44) text = "..." + text.substr(text.size() - 41);  // (the end of it: that is where typing goes on)
    const std::string shown = text + (blink ? "_" : "");
    font.Draw(dl, 32.0f * sc, P(258, 222), white, shown.c_str());
    char count[32];
    snprintf(count, sizeof count, "%d / %u", int(ses.text.size()), maxlen);
    const ImVec2 cs = font.CalcTextSizeA(20.0f * sc, 1e9f, 0.0f, count);
    font.Draw(dl, 20.0f * sc, ImVec2(P(1024, 0).x - cs.x, P(0, 230).y), grey, count);
    // the keys
    const std::vector<Key>& shown_keys = layout();
    for (int i = 0; i < int(shown_keys.size()) && !compact; ++i) {
      const Key& k = shown_keys[i];
      const bool sel = i == ses.selected;
      const bool lit = k.kind == Key::kShift && ses.shift;
      const ImVec2 a = P(k.x, k.y), b = P(k.x + k.w, k.y + k.h);
      if (sel)
        dl->AddRectFilledMultiColor(a, b, IM_COL32(176, 112, 52, 255), IM_COL32(176, 112, 52, 255), IM_COL32(96, 52, 22, 255), IM_COL32(96, 52, 22, 255));
      else
        dl->AddRectFilledMultiColor(a, b, IM_COL32(58, 60, 66, 255), IM_COL32(58, 60, 66, 255), IM_COL32(28, 29, 33, 255), IM_COL32(28, 29, 33, 255));
      dl->AddRect(a, b, sel ? IM_COL32(236, 160, 84, 255) : (lit ? IM_COL32(236, 160, 84, 255) : IM_COL32(130, 130, 135, 255)), 0.0f, 0, 1.5f);
      std::string label = k.label;
      if (k.kind == Key::kChar && ses.shift && k.ch >= 'a' && k.ch <= 'z') label[0] = char(k.ch - 'a' + 'A');
      const float fs = (k.kind == Key::kChar ? 28.0f : 22.0f) * sc;
      const ImVec2 ts = font.CalcTextSizeA(fs, 1e9f, 0.0f, label.c_str());
      font.Draw(dl, fs, ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), lit && !sel ? IM_COL32(236, 160, 84, 255) : white, label.c_str());
    }
    // the hints
    const char* hints[5] = {"A  TYPE", "X  DELETE", ses.numeric ? "Y  ABC" : "Y  SHIFT", "START  OK", "B  CANCEL"};
    if (compact) {
      font.Draw(dl, 20.0f * sc, P(244, 290), grey, "ENTER  OK");
      font.Draw(dl, 20.0f * sc, P(420, 290), grey, "ESC  CANCEL");
    } else {
      for (int i = 0; i < 5; ++i) font.Draw(dl, 20.0f * sc, P(244.0f + i * 160.0f, 604), grey, hints[i]);
    }
  }

 private:
  ImVec2 last_mouse_{0, 0};
};

}  // namespace

void AcfaCreateKeyboardOverlay(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer) {
  g_game_font.drawer = immediate_drawer;
  new KeyboardOverlay(drawer);
  g_created = true;
}

bool AcfaKeyboardOpen() { return g_active.load(); }

bool AcfaKeyboardActive() { return g_active.load() || g_wait_release.load(); }

void AcfaKeyboardFilterPad(uint8_t* base, uint32_t user, uint32_t state) {
  if (!g_active.load()) {
    if (g_wait_release.load() && state && user == g_last_user.load()) {
      uint32_t any = 0;
      for (uint32_t o = 4; o < 8; ++o) any |= base[state + o];  // (buttons and triggers; a stick may drift)
      // One read without a button is not yet "let go": the overlay can hear a key of the PC keyboard a read or two before the keyboard
      // emulation does (seen on a busy PC, 2026-12-21: Enter closed the keyboard, the next read had no button, the one after it had A,
      // and the keyboard opened again). So it takes a few clean reads in a row, over a moment.
      static std::atomic<int> clean_reads{0};
      static std::atomic<int64_t> clean_since{0};
      const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
      if (any) {
        clean_reads = 0;
        for (uint32_t o = 4; o < 16; ++o) base[state + o] = 0;
      } else {
        if (clean_reads.fetch_add(1) == 0) clean_since = ms;
        if (clean_reads.load() >= 4 && ms - clean_since.load() >= 60) { clean_reads = 0; g_wait_release = false; }
      }
    }
    return;
  }
  {
    // The answer is handed to the game from here, on a game thread (the kernel's completion needs one).
    Session done;
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (g_session.active && g_session.done) done = g_session;
    }
    if (done.done) {
      Complete(done);
      if (state) for (uint32_t o = 4; o < 16; ++o) base[state + o] = 0;  // (this read still carries the closing press)
      return;
    }
  }
  if (!state) return;
  uint32_t session_user;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    session_user = g_session.user;
  }
  if (user != session_user) return;
  uint16_t b = uint16_t((uint16_t(base[state + 4]) << 8) | base[state + 5]);
  const int16_t lx = int16_t((uint16_t(base[state + 8]) << 8) | base[state + 9]);
  const int16_t ly = int16_t((uint16_t(base[state + 10]) << 8) | base[state + 11]);
  if (ly > 16000) b |= kUp;
  if (ly < -16000) b |= kDown;
  if (lx < -16000) b |= kLeft;
  if (lx > 16000) b |= kRight;
  const auto now = std::chrono::steady_clock::now();
  const uint16_t pressed = uint16_t(b & ~g_held);
  auto push = [&](uint16_t mask, int ev) {
    if (pressed & mask) { std::lock_guard<std::mutex> lock(g_mutex); g_pad_events.push_back(ev); }
  };
  push(kUp, kPadUp); push(kDown, kPadDown); push(kLeft, kPadLeft); push(kRight, kPadRight);
  push(kA, kPadA); push(kB, kPadB); push(kX, kPadX); push(kY, kPadY); push(kStart, kPadStart);
  const uint16_t dirs = kUp | kDown | kLeft | kRight;
  if (pressed & dirs) { g_hold_start = now; g_hold_last = now; }
  // a held direction repeats after a short wait
  if ((b & dirs) && !(pressed & dirs) && now - g_hold_start > std::chrono::milliseconds(380) && now - g_hold_last > std::chrono::milliseconds(85)) {
    g_hold_last = now;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (b & kUp) g_pad_events.push_back(kPadUp);
    else if (b & kDown) g_pad_events.push_back(kPadDown);
    else if (b & kLeft) g_pad_events.push_back(kPadLeft);
    else if (b & kRight) g_pad_events.push_back(kPadRight);
  }
  g_held = b;
  // the game sees nothing meanwhile
  for (uint32_t o = 4; o < 16; ++o) base[state + o] = 0;
}

bool AcfaKeyboardRequest(const std::u16string& title, const std::u16string& description, const std::u16string& initial,
                        uint32_t max_chars, std::function<void(bool, const std::u16string&)> done, bool numeric) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = max_chars;
  g_session.text = initial;
  if (max_chars && g_session.text.size() >= max_chars) g_session.text.resize(max_chars - 1);
  g_session.title = title;
  g_session.description = description;
  g_session.callback = std::move(done);
  g_session.numeric = numeric && !REXCVAR_GET(acfa_keyboard_only);  // (typing on the PC keyboard: the dots are the player's own)
  g_pad_events.clear();
  g_held = 0xFFFF;  // the press that opened it is not a press in it
  g_active = true;
  return true;
}

bool AcfaPilotRequest(AcfaPilotStats stats, const std::string& note, std::function<void(int)> done) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_list = true;
  g_session.is_pilot = true;
  g_session.pilot = std::move(stats);
  g_session.note = note;
  g_session.list_cb = std::move(done);
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

bool AcfaBoardRequest(std::vector<AcfaBoardRow> rows, const std::string& note, std::function<void(int)> done, int select) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_list = true;
  g_session.is_board = true;
  g_session.board = std::move(rows);
  g_session.list_sel = std::clamp(select, 0, std::max(0, int(g_session.board.size()) - 1));
  g_session.list_top = std::max(0, g_session.list_sel - 6);
  g_session.note = note;
  g_session.list_cb = std::move(done);
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

bool AcfaTrustRequest(const std::string& server, const std::string& fingerprint, std::function<void(int)> done) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_list = true;
  g_session.is_trust = true;
  g_session.trust_server = server;
  g_session.trust_print = fingerprint;
  g_session.list_button = 1;  // (CANCEL: the button that opened the last screen, pressed again, must not trust anybody)
  g_session.list_cb = std::move(done);
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

bool AcfaWaitRequest(const std::string& title, const std::string& text, std::function<void(int)> done) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_list = true;
  g_session.is_wait = true;
  g_session.wait_title = title;
  g_session.note = text;
  g_session.wait_since = std::chrono::steady_clock::now();
  g_session.list_cb = std::move(done);
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

void AcfaWaitDone() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_session.active || !g_session.is_wait || g_session.done) return;
  g_session.list_pick = 0;
  g_session.accepted = g_session.done = true;
}

bool AcfaListRequest(AcfaListScreen screen, std::function<void(int)> done) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_list = true;
  g_session.list = std::move(screen);
  g_session.list_cb = std::move(done);
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

bool AcfaConnectRequest(bool host, const AcfaConnectResult& initial, const std::string& error, std::function<void(bool, const AcfaConnectResult&)> done) {
  if (!g_created.load()) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_session.active) return false;
  g_session = Session{};
  g_session.active = true;
  g_session.user = 0;
  g_session.buffer_len = 64;
  g_session.is_connect = true;
  g_session.conn_host = host;
  g_session.conn = initial;
  g_session.conn.error = error;
  g_session.form_title = initial.pilots ? u"RANKED MATCH" : host ? u"HOST A MATCH" : u"ONLINE";
  g_session.title = g_session.form_title;
  g_session.connect_cb = std::move(done);
  g_session.row = host ? 2 : 1;  // (searching: the address, the thing most often changed; hosting: the HOST button)
  g_pad_events.clear();
  g_held = 0xFFFF;
  g_active = true;
  return true;
}

REX_EXTERN(__imp__sub_82735388);

// XamShowKeyboardUI(user, flags, default text, title, description, buffer, buffer length, overlapped)
REX_HOOK_RAW(sub_82735388) {
  if (!REXCVAR_GET(acfa_game_keyboard) || !g_created.load() || REXCVAR_GET(acfa_keyboard_only)) {
    __imp__sub_82735388(ctx, base);
    return;
  }
  const uint32_t user = ctx.r3.u32, deflt = ctx.r5.u32, title = ctx.r6.u32, desc = ctx.r7.u32, buffer = ctx.r8.u32, len = ctx.r9.u32,
                 overlapped = ctx.r10.u32;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_session.active) {  // one at a time
      ctx.r3.u64 = kErrorCancelled;
      return;
    }
    g_base = base;
    g_kernel = REX_KERNEL_STATE();
    g_session = Session{};
    g_session.active = true;
    g_session.user = user;
    g_session.buffer = buffer;
    g_session.buffer_len = len;
    g_session.overlapped = overlapped;
    g_session.text = ReadGuestString(base, deflt);
    g_session.title = ReadGuestString(base, title);
    g_session.description = ReadGuestString(base, desc);
    if (len && g_session.text.size() >= len) g_session.text.resize(len - 1);
    g_pad_events.clear();
    g_held = 0xFFFF;  // the press that opened it is not a press in it
    g_active = true;
  }
  if (REXCVAR_GET(acfa_log_users))
    REXLOG_INFO("[acfa] keyboard: opened (user {}, buffer {} chars, overlapped {:X})", user, len, overlapped);
  if (overlapped) {
    // The request is pending until the answer comes: the game polls the record's result word (997 = pending; anything else = done).
    base[overlapped] = 0; base[overlapped + 1] = 0; base[overlapped + 2] = uint8_t(kErrorIoPending >> 8); base[overlapped + 3] = uint8_t(kErrorIoPending);
    ctx.r3.u64 = kErrorIoPending;
    return;
  }
  // no overlapped record: wait for the answer
  std::unique_lock<std::mutex> lock(g_mutex);
  g_cv.wait(lock, [] { return !g_session.active; });
  ctx.r3.u64 = 0;
}


