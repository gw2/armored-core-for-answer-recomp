// Armored Core For Answer - ONLINE: the game's Xbox Live menus over the internet, without Xbox Live.
//
// The game's menus keep "Xbox Live or SYSTEM LINK" in two places. The match menu's own copy (its session object, +0x320) says which
// pages, buttons and texts are shown. The network manager's copy (+0x58, set by the one function that starts the network,
// sub_8266B4C0) says which half of the matching library does the work. ONLINE is the first one on Xbox Live and the second one on
// SYSTEM LINK: the player gets the game's own online pages (QUICK MATCH, CUSTOM MATCH with its conditions and its list of rooms,
// CREATE MATCH), and what they start is SYSTEM LINK's search and sessions, carried over the internet by tunnel.cpp.
//
//   - The Xbox Live button is lit, and lets the player through, when the signed-in state reads 2 (signed in to Live). It is made 2
//     for the readers that decide just that (kLiveStateReaders), and nowhere else.
//   - Where a search goes and which port a host listens on is asked with the connect form (acfa_keyboard.cpp) before the game's own
//     page: at QUICK MATCH, CUSTOM MATCH and CREATE MATCH, and at the two buttons of COOPERATION's online menu. By address or name the
//     search goes to that host; by server it goes to every room listed there, and the rooms that meet the conditions answer
//     themselves, so the game's list shows what it would show on the console.
//   - A host with LIST ON SERVER is listed for as long as the game's host service (which answers searches) is there.
//   - After a match the result is sent to the server. It is read where the game hands the match's results to its MATCH RESULTS screen.
//   - LEADERBOARDS shows the server's ranking. RANKED MATCH and TRADE need Xbox Live and say so.
//
// The hooks are on the functions the buttons' commands run (the menu's message table, 0x82BA5D58), so the pad, the keyboard and the
// mouse all come through them.

#include "acfa_online.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#include "acfa_keep_registers.h"
#include "acfa_keyboard.h"
#include "acfa_match_server.h"
#include "acfa_ranking.h"
#include "tunnel.h"
#include "acfa_userdata.h"

REXCVAR_DEFINE_BOOL(acfa_online_direct, true, "ACFA",
                    "Testing: false sends everything of a match through the matchmaking server, as between routers that let nothing through directly");
REXCVAR_DEFINE_STRING(acfa_online_bind, "", "ACFA",
                      "Testing: ONLINE listens on this address only (two copies on one PC use 127.0.0.1, which Windows Firewall does not ask about)");
REXCVAR_DEFINE_BOOL(acfa_online, true, "ACFA", "MULTIPLAYER: ONLINE plays over the internet, by address or through a matchmaking server (false: it stays dark, as without Xbox Live)");
REXCVAR_DEFINE_BOOL(acfa_online_ask, true, "ACFA", "ONLINE: ask for the address or server with the connect form (false: use the settings below and online.txt at once, for tests)");
REXCVAR_DEFINE_STRING(acfa_online_host, "", "ACFA", "ONLINE: the host address the form starts with (empty: the last one used)");
REXCVAR_DEFINE_INT32(acfa_online_port, 0, "ACFA", "ONLINE: the port the form starts with (0: the last one used, 5003 at first)");
REXCVAR_DEFINE_STRING(acfa_online_server, "", "ACFA", "ONLINE: the matchmaking server the form starts with, a name or an IP address, asked over HTTPS; :port if it is not 443; #fingerprint for a server with a certificate of its own (empty: the last one used)");
REXCVAR_DEFINE_BOOL(acfa_online_game_board, true, "ACFA", "LEADERBOARDS shows the game's own ranking screen (false: the port's list, with a page for each pilot)");

REX_EXTERN(__imp__sub_823F6408);  // the signed-in state of the game's user (out, users)
REX_EXTERN(__imp__sub_823F5878);  // whether a user may play online (users, user)
REX_EXTERN(__imp__sub_8266B4C0);  // the network manager: start (manager, on Xbox Live)
REX_EXTERN(__imp__sub_8266AD38);  // the network manager: stop (manager)
REX_EXTERN(sub_8266AD38);
REX_EXTERN(__imp__sub_823A6628);  // RANKED MATCH (scene)
REX_EXTERN(__imp__sub_823A8740);  // TRADE (scene)
REX_EXTERN(__imp__sub_823A8748);  // LEADERBOARDS (scene)
REX_EXTERN(__imp__sub_823A3CB0);  // QUICK MATCH (scene)
REX_EXTERN(__imp__sub_823A7708);  // CUSTOM MATCH (scene)
REX_EXTERN(__imp__sub_823A7748);  // CREATE MATCH (scene)
REX_EXTERN(__imp__sub_8236B300);  // COOPERATION, online: look for a partner (scene)
REX_EXTERN(__imp__sub_8236B260);  // COOPERATION, online: create (scene)
REX_EXTERN(sub_823A48C0);         // the match menu: show a message (pages, text id, UTF-16 text for its %s)
REX_EXTERN(__imp__sub_82693FC0);  // CREATE MATCH's OK: make the room (session object)
REX_EXTERN(__imp__sub_82690110);  // COOPERATION: the same (session, conditions, on Xbox Live)
REX_EXTERN(__imp__sub_82369618);  // COOPERATION: the page's OK was pressed: make the room (scene)
REX_EXTERN(__imp__sub_82A002A0);  // the host service: start answering searches (service)
REX_EXTERN(__imp__sub_829FF500);  // the host service: stop (service)
REX_EXTERN(__imp__sub_8269DE50);  // the rooms a search found, for the list (search, out)
REX_EXTERN(__imp__sub_823A7268);  // the match is over: fill the MATCH RESULTS screen (scene, results, match)
REX_EXTERN(__imp__sub_82698050);  // the match menu's session object: go online or to SYSTEM LINK (session, online)
REX_EXTERN(__imp__sub_829B9DD0);  // the matching library: a player's gamertag (out: a std::wstring, player)
REX_EXTERN(__imp__sub_8239F150);  // a match's lobby: INVITE (pages)
REX_EXTERN(__imp__sub_82361E08);  // COOPERATION's lobby: INVITE (scene)
REX_EXTERN(__imp__sub_829BB9E8);  // a player's gamer card (player)
REX_EXTERN(sub_821B3310);         // std::wstring: made of these letters (string, letters)
REX_EXTERN(__imp__sub_826917B8);  // COOPERATION: a room a search found, made ready for the list (out, result)
REX_EXTERN(sub_826A10A8);         // a room's member by number (out: 0x38 bytes, members, number)

namespace {

constexpr uint32_t kEmptyText = 0x82093068;         // L""
constexpr uint32_t kNeedsXboxLiveText = 50089;      // (reworded in acfa_texts.cpp)

// The network manager.
constexpr uint32_t kManagerStarted = 0x61;
// The match menu's inner scene.
constexpr uint32_t kScenePages = 0x5C;
// The host service.
constexpr uint32_t kServiceMost = 0x54, kServiceCount = 0x58, kServiceOpen = 0x5C;

// Return addresses in the functions that ask whether the player is signed in to Xbox Live only to light the button and let them in.
constexpr uint32_t kLiveStateReaders[] = {
    0x823A0584,  // the MULTI page opens: which button has the highlight first
    0x823A466C,  // every frame of it: is ONLINE lit?
    0x82698090,  // ONLINE pressed
    0x82369BE8,  // COOPERATION's online menu opens
    0x823AF4F4,  // the mission list of the story, every frame: is its PARTNERSHIP lit?
};
constexpr uint32_t kPrivilegeReaders[] = {
    0x826981C4,  // ONLINE pressed: may this player play online?
    0x823E1404,  // the story's PARTNERSHIP pressed: the same
};

uint32_t Load32(const uint8_t* base, uint32_t a) {
  return (uint32_t(base[a]) << 24) | (uint32_t(base[a + 1]) << 16) | (uint32_t(base[a + 2]) << 8) | base[a + 3];
}
uint32_t Load16(const uint8_t* base, uint32_t a) { return (uint32_t(base[a]) << 8) | base[a + 1]; }
void Store32(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24);
  base[a + 1] = uint8_t(v >> 16);
  base[a + 2] = uint8_t(v >> 8);
  base[a + 3] = uint8_t(v);
}

// A pilot's name as the game's screens have room for it.
constexpr uint32_t kMostNameLetters = 23;
void StoreName(uint8_t* base, uint32_t at, const std::u16string& name) {
  const uint32_t letters = std::min<uint32_t>(uint32_t(name.size()), kMostNameLetters);
  for (uint32_t i = 0; i <= letters; ++i) {
    const char16_t c = i < letters ? name[i] : u'\0';
    base[at + i * 2] = uint8_t(c >> 8);
    base[at + i * 2 + 1] = uint8_t(c);
  }
}
void StorePlainName(uint8_t* base, uint32_t at, const std::u16string& name) {
  const uint32_t letters = std::min<uint32_t>(uint32_t(name.size()), kMostNameLetters);
  for (uint32_t i = 0; i < letters; ++i) base[at + i] = name[i] < 128 ? uint8_t(name[i]) : uint8_t('?');
  base[at + letters] = 0;
}

std::atomic<bool> g_online{false};  // the network runs for ONLINE

// --- the connect form's settings --------------------------------------------------------------------------------------

std::mutex g_settings_mutex;
AcfaConnectResult g_settings;
bool g_settings_loaded = false;

std::filesystem::path SettingsFile() {
  const std::filesystem::path root = AcfaPlayerFolder();
  return root.empty() ? root : root / "online.txt";
}

// What the form starts with: the last connection, unless the settings say something.
AcfaConnectResult LoadSettings() {
  std::lock_guard<std::mutex> lock(g_settings_mutex);
  if (!g_settings_loaded) {
    g_settings_loaded = true;
    std::ifstream in(SettingsFile());
    std::string line;
    while (std::getline(in, line)) {
      const size_t eq = line.find('=');
      if (eq == std::string::npos) continue;
      const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
      const int number = std::atoi(value.c_str());
      if (key == "mode") g_settings.mode = number >= 0 && number <= 2 ? number : 0;
      else if (key == "address") g_settings.address = value;
      else if (key == "port" && number >= 1 && number <= 65000) g_settings.port = number;
      else if (key == "server") g_settings.server = value;
      else if (key == "list") g_settings.list = number != 0;
    }
    if (!REXCVAR_GET(acfa_online_host).empty()) g_settings.address = REXCVAR_GET(acfa_online_host);
    if (!REXCVAR_GET(acfa_online_server).empty()) g_settings.server = REXCVAR_GET(acfa_online_server);
    if (REXCVAR_GET(acfa_online_port) > 0) g_settings.port = REXCVAR_GET(acfa_online_port);
  }
  return g_settings;
}

void SaveSettings(const AcfaConnectResult& s) {
  std::lock_guard<std::mutex> lock(g_settings_mutex);
  g_settings = s;
  g_settings.error.clear();
  const auto file = SettingsFile();
  if (file.empty()) return;
  std::ofstream out(file, std::ios::trunc);
  out << "mode=" << s.mode << "\naddress=" << s.address << "\nport=" << s.port << "\nserver=" << s.server << "\nlist=" << (s.list ? 1 : 0)
      << "\n";
}

// --- from a button to the game's own page ----------------------------------------------------------------------------

using GameFunction = void (*)(PPCContext&, uint8_t*);

// What a button was about to do. It is done on the game's main thread once the form is answered.
struct Step {
  GameFunction run = nullptr;
  uint32_t scene = 0;
};
std::mutex g_step_mutex;
Step g_ready;

void Ready(const Step& step) {
  std::lock_guard<std::mutex> lock(g_step_mutex);
  g_ready = step;
}

// The game's ports: 10001 to 10003 for searches and joining, the 6000s in a match.
bool OpenTunnel(uint16_t port, std::string* error) {
  static const tunnel::Game game{{'A', 'F', 'T', '3'}, {10001, 10002, 10003, 6001, 6003, 6004, 6005}};
  tunnel::NeverDirect(!REXCVAR_GET(acfa_online_direct));
  return tunnel::Open(game, port, REXCVAR_GET(acfa_online_bind), error);
}

// The rooms a search by server went to.
struct Target {
  tunnel::Endpoint at;
  std::string id;
};
std::mutex g_targets_mutex;
std::vector<Target> g_targets;
std::string g_targets_server;

void SetTargets(std::vector<Target> targets, const std::string& server) {
  std::vector<tunnel::Endpoint> hosts;
  for (const Target& t : targets) hosts.push_back(t.at);
  {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    g_targets = std::move(targets);
    g_targets_server = server;
  }
  tunnel::SetHosts(std::move(hosts));
}

// The address of "a.b.c.d" or a name, in host order; 0 if it is neither. (A name can take a while: not on a game thread.)
uint32_t Resolve(const std::string& text) {
  if (text.empty()) return 0;  // (Windows answers an empty name with this PC's own addresses)
  in_addr address{};
  if (inet_pton(AF_INET, text.c_str(), &address) == 1) return ntohl(address.s_addr);
  addrinfo hints{}, *found = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  uint32_t ip = 0;
  if (getaddrinfo(text.c_str(), nullptr, &hints, &found) == 0 && found) {
    ip = ntohl(reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(found);
  }
  return ip;
}

// "192.168.001.5", as the form's numpad writes it, without the leading zeros (some readers take 010 for octal).
std::string PlainAddress(const std::string& text) {
  std::string out;
  for (size_t i = 0; i < text.size(); ++i) {
    const bool starts = out.empty() || out.back() == '.';
    const bool more = i + 1 < text.size() && text[i + 1] != '.';
    if (!(text[i] == '0' && starts && more)) out += text[i];
  }
  return out;
}

void Ask(bool host, const Step& step, const std::string& error);

// The form was answered for a search. Finding the host or the rooms waits for the network, so it is done aside.
void Search(const AcfaConnectResult& form, const Step& step, bool asked = false) {
  SaveSettings(form);
  if (form.mode == 2 && !asked) {
    AcfaWithServer(form.server, [form, step] { Search(form, step, true); }, [step](const std::string& why) { Ask(false, step, why); });
    return;
  }
  AcfaServerLeaveRoom();
  std::thread([form, step] {
    std::vector<Target> targets;
    std::string error;
    if (form.mode == 2) {
      std::vector<AcfaListedMatch> rooms;
      error = AcfaServerMatches(form.server, &rooms);
      for (const AcfaListedMatch& room : rooms) {
        if (room.at.ip) targets.push_back({room.at, room.id});
      }
      if (error.empty() && targets.empty()) error = "No rooms are listed on the server. Create one, or try again later";
    } else if (const uint32_t ip = Resolve(form.mode == 0 ? PlainAddress(form.address) : form.address)) {
      targets.push_back({{ip, uint16_t(form.port)}, ""});
    } else {
      error = "Could not find " + form.address;
    }
    if (!tunnel::IsOpen()) return;  // (ONLINE was left meanwhile)
    if (!error.empty()) {
      REXLOG_INFO("[acfa] online: search: {}", error);
      Ask(false, step, error);
      return;
    }
    REXLOG_INFO("[acfa] online: searching at {} address(es){}", targets.size(), form.mode == 2 ? " from " + form.server : std::string());
    SetTargets(std::move(targets), form.server);
    Ready(step);
  }).detach();
}

struct Hosting {
  int port = 0;         // 0: this copy does not host
  std::string server;   // "" : not listed
};
std::mutex g_hosting_mutex;
Hosting g_hosting;
std::atomic<bool> g_private{false};  // the room being made is PRIVATE

// The form was answered for a host.
void Host(const AcfaConnectResult& form, const Step& step, bool asked = false) {
  AcfaConnectResult keep = LoadSettings();  // (a host sets the port and LIST ON SERVER; the search's own settings stay)
  keep.port = form.port;
  keep.list = form.list;
  SaveSettings(keep);
  if (form.list && !asked) {
    AcfaWithServer(form.server, [form, step] { Host(form, step, true); }, [step](const std::string& why) { Ask(true, step, why); });
    return;
  }
  std::string error;
  if (!OpenTunnel(uint16_t(form.port), &error)) {
    OpenTunnel(0, nullptr);
    Ask(true, step, error);
    return;
  }
  AcfaServerLeaveRoom();
  SetTargets({}, "");
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    g_hosting = {form.port, form.list ? form.server : std::string()};
  }
  Ready(step);
}

void Ask(bool host, const Step& step, const std::string& error) {
  AcfaConnectResult form = LoadSettings();
  if (form.server.empty()) form.list = false;  // (no server to list on yet: it is typed in a search)
  if (!REXCVAR_GET(acfa_online_ask)) {
    if (!error.empty()) return;
    if (host) Host(form, step); else Search(form, step);
    return;
  }
  const bool up = AcfaConnectRequest(host, form, error, [host, step](bool accepted, const AcfaConnectResult& answer) {
    if (!accepted) return;
    if (host) Host(answer, step); else Search(answer, step);
  });
  if (!up) REXLOG_INFO("[acfa] online: the connect form is busy");
}

// A button that starts a search or a room: the form first while ONLINE is on.
void Button(PPCContext& ctx, uint8_t* base, GameFunction game, bool host, bool partner) {
  if (!g_online.load()) {
    game(ctx, base);
    return;
  }
  tunnel::SetPartner(partner);
  if (!host) {  // (a room of this player's that was left: searching needs no fixed port)
    bool hosted;
    {
      std::lock_guard<std::mutex> lock(g_hosting_mutex);
      hosted = g_hosting.port != 0;
      g_hosting = {};
    }
    if (hosted) OpenTunnel(0, nullptr);
  }
  Ready({});
  Ask(host, {game, ctx.r3.u32}, "");
}

void NeedsXboxLive(PPCContext& ctx, uint8_t* base, GameFunction game) {
  if (!g_online.load()) {
    game(ctx, base);
    return;
  }
  ctx.r3.u64 = Load32(base, ctx.r3.u32 + kScenePages);
  ctx.r4.u64 = kNeedsXboxLiveText;
  ctx.r5.u64 = kEmptyText;
  sub_823A48C0(ctx, base);
}

// --- LEADERBOARDS ------------------------------------------------------------------------------------------------------

void ShowBoard(int select);

void ShowPilot(const AcfaBoardRow& pilot, int row) {
  std::thread([pilot, row] {
    AcfaPilotStats stats;
    stats.total = pilot;
    const std::string error = AcfaServerPilot(LoadSettings().server, pilot.name, &stats);
    if (!AcfaPilotRequest(std::move(stats), error, [row](int) { ShowBoard(row); })) REXLOG_INFO("[acfa] online: the pilot page is busy");
  }).detach();
}

void ShowBoard(int select) {
  std::thread([select] {
    const std::string server = LoadSettings().server;
    std::vector<AcfaBoardRow> rows;
    std::string note;
    if (server.empty()) note = "No server set. Enter one under PLAYER MATCH, CUSTOM MATCH first.";
    else if (note = AcfaServerBoard(server, &rows); !note.empty()) note += ". REFRESH to try again.";
    REXLOG_INFO("[acfa] online: leaderboards: {} rows{}{}", rows.size(), note.empty() ? "" : ": ", note);
    const bool up = AcfaBoardRequest(rows, note, [rows](int pick) {
      if (pick == -2) ShowBoard(0);
      else if (pick >= 0 && pick < int(rows.size())) ShowPilot(rows[size_t(pick)], pick);
    }, select);
    if (!up) REXLOG_INFO("[acfa] online: the leaderboards are busy");
  }).detach();
}

std::function<void(const std::string&)> g_notice;

}  // namespace

void AcfaOnlineSetNotice(std::function<void(const std::string&)> show) { g_notice = std::move(show); }
void AcfaOnlineNotice(const std::string& news) {
  REXLOG_INFO("[acfa] online: told the player: {}", news);
  if (g_notice) g_notice(news);
}

void AcfaOnlineTick(PPCContext& ctx, uint8_t* base) {
  if (AcfaKeyboardActive()) return;
  Step step;
  {
    std::lock_guard<std::mutex> lock(g_step_mutex);
    std::swap(step, g_ready);
  }
  if (!step.run || !g_online.load()) return;
  ctx.r3.u64 = step.scene;
  ctx.lr = 0;
  step.run(ctx, base);
}

void AcfaOnlineJoining(uint32_t address) {
  tunnel::Join(address);
  const tunnel::Endpoint at = tunnel::Where(address);
  if (at.ip == 0) return;
  std::lock_guard<std::mutex> lock(g_targets_mutex);
  for (const Target& t : g_targets) {
    if (t.at == at && !t.id.empty()) AcfaServerJoinRoom(g_targets_server, t.id);
  }
}

REX_HOOK_RAW(sub_823F6408) {
  const uint32_t caller = uint32_t(ctx.lr), out = ctx.r3.u32;
  __imp__sub_823F6408(ctx, base);
  if (!REXCVAR_GET(acfa_online)) return;
  for (uint32_t reader : kLiveStateReaders)
    if (caller == reader) Store32(base, out, 2);
}

REX_HOOK_RAW(sub_823F5878) {
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_823F5878(ctx, base);
  if (!REXCVAR_GET(acfa_online)) return;
  for (uint32_t reader : kPrivilegeReaders)
    if (caller == reader) ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_8266B4C0) {
  const uint32_t manager = ctx.r3.u32;
  const bool online = REXCVAR_GET(acfa_online) && (ctx.r4.u32 & 0xFF) != 0;
  if (online != g_online.load()) {
    // (a change of sides while the network runs: the game tells the two apart by a flag that now reads SYSTEM LINK for both)
    if (base[manager + kManagerStarted]) {
      const AcfaKeepRegisters keep(ctx);
      ctx.r3.u64 = manager;
      sub_8266AD38(ctx, base);
    }
    if (online) {
      if (!OpenTunnel(0, nullptr)) {
        ctx.r3.u64 = 0;  // the network did not start
        return;
      }
      g_online = true;
    }
    REXLOG_INFO("[acfa] online: {}", online ? "on" : "off");
  }
  if (online) ctx.r4.u64 = 0;
  __imp__sub_8266B4C0(ctx, base);
}

REX_HOOK_RAW(sub_8266AD38) {
  __imp__sub_8266AD38(ctx, base);
  if (!g_online.exchange(false)) return;
  Ready({});
  AcfaServerLeaveRoom();
  AcfaRankingClose();
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    g_hosting = {};
  }
  tunnel::Close();
}

REX_HOOK_RAW(sub_823A3CB0) { Button(ctx, base, __imp__sub_823A3CB0, false, false); }
REX_HOOK_RAW(sub_823A7708) { Button(ctx, base, __imp__sub_823A7708, false, false); }
REX_HOOK_RAW(sub_823A7748) { Button(ctx, base, __imp__sub_823A7748, true, false); }
REX_HOOK_RAW(sub_8236B300) { Button(ctx, base, __imp__sub_8236B300, false, true); }
REX_HOOK_RAW(sub_8236B260) { Button(ctx, base, __imp__sub_8236B260, true, true); }
// The pilot's name, from the player's data: the other players and the matchmaking server are told it.
void TakePilotName(const uint8_t* base, uint32_t player) {
  constexpr uint32_t kPilotName = 0x7CD4;
  std::string plain;
  std::u16string full;
  for (uint32_t i = 0; i < kMostNameLetters; ++i) {
    const char16_t c = char16_t(Load16(base, player + kPilotName + i * 2));
    if (!c) break;
    full += c;
    plain += char(std::min<uint32_t>(c, 127));
  }
  AcfaServerPilotName(plain);
  tunnel::SetName(full);
}

// A mission taken on with a partner from the story's own mission list comes straight to the page where the room is made: the form
// is asked at that page's OK instead.
REX_HOOK_RAW(sub_82369618) {
  constexpr uint32_t kContext = 0x14, kGame = 4, kPlayerInUse = 0x1B4, kPlayer = 0x1B8;
  const uint32_t game = Load32(base, Load32(base, ctx.r3.u32 + kContext) + kGame);
  const uint32_t in_use = Load32(base, game + kPlayerInUse);
  TakePilotName(base, in_use ? in_use : Load32(base, game + kPlayer));
  bool asked;
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    asked = g_hosting.port != 0;
  }
  if (asked) __imp__sub_82369618(ctx, base);
  else Button(ctx, base, __imp__sub_82369618, true, true);
}
REX_HOOK_RAW(sub_823A6628) { NeedsXboxLive(ctx, base, __imp__sub_823A6628); }
REX_HOOK_RAW(sub_823A8740) { NeedsXboxLive(ctx, base, __imp__sub_823A8740); }
REX_HOOK_RAW(sub_823A8748) {
  if (g_online.load()) {
    const std::string server = LoadSettings().server;
    if (server.empty() || !REXCVAR_GET(acfa_online_game_board)) {
      ShowBoard(0);
      return;
    }
    AcfaRankingOpen(server);
  }
  __imp__sub_823A8748(ctx, base);
}

// The match menu: go online, or to SYSTEM LINK.
REX_HOOK_RAW(sub_82698050) {
  constexpr uint32_t kPlayerData = 0x10;
  TakePilotName(base, Load32(base, ctx.r3.u32 + kPlayerData));
  __imp__sub_82698050(ctx, base);
}

// The gamertag of a player, this one or another, from the matching library's record of them (out: a std::wstring, record): what
// ONLINE's pages, the members of a room, COOPERATION and TRADE call a player. SYSTEM LINK's records have none, but they have the
// player's address, and the connection knows the name of the pilot there.
constexpr uint32_t kPlayerAddress = 0x30;
REX_HOOK_RAW(sub_829B9DD0) {
  constexpr uint32_t kLength = 0x14;
  const uint32_t out = ctx.r3.u32, player = Load32(base, ctx.r4.u32);
  const uint32_t address = player ? Load32(base, player + kPlayerAddress) : 0;
  __imp__sub_829B9DD0(ctx, base);
  if (!g_online.load() || !address || Load32(base, out + kLength) != 0) return;
  const std::u16string name = tunnel::NameOf(address);
  if (name.empty()) return;
  const AcfaKeepRegisters keep(ctx);
  static std::mutex mutex;  // (the library's threads ask too)
  std::lock_guard<std::mutex> lock(mutex);
  static uint32_t letters = 0;
  if (!letters) letters = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x40);
  StoreName(base, letters, name);
  ctx.r3.u64 = out;
  ctx.r4.u64 = letters;
  sub_821B3310(ctx, base);
}

// STATUS on the page where a room is made: 0 OPEN, 1 PRIVATE, "if you do not want your room to be searchable". SYSTEM LINK knows no
// private rooms. Here it stays off the server's list, and those who have the address join it.
REX_HOOK_RAW(sub_82693FC0) {
  constexpr uint32_t kStatus = 0x394;
  g_private = Load32(base, ctx.r3.u32 + kStatus) != 0;
  __imp__sub_82693FC0(ctx, base);
}
REX_HOOK_RAW(sub_82690110) {
  constexpr uint32_t kStatus = 0x18;
  g_private = Load32(base, ctx.r4.u32 + kStatus) != 0;
  __imp__sub_82690110(ctx, base);
}

REX_HOOK_RAW(sub_82A002A0) {
  const uint32_t service = ctx.r3.u32;
  __imp__sub_82A002A0(ctx, base);
  if ((ctx.r3.u32 & 0xFF) == 0 || !g_online.load()) return;
  Hosting hosting;
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    hosting = g_hosting;
    if (g_private.load()) hosting.server = g_hosting.server = "";
  }
  // (no port: the host left and the game made this player the host. The others cannot reach this copy, so it is not listed.)
  REXLOG_INFO("[acfa] online: hosting on port {}{}", hosting.port, hosting.server.empty() ? "" : ", listed on " + hosting.server);
  if (hosting.port == 0) {
    AcfaOnlineNotice("The host left, and the room is yours now.\nNobody else can join it: make a room of your own for that.");
    return;
  }
  tunnel::SetRoom([base, service] { return Load32(base, service + kServiceCount); });
  if (hosting.server.empty()) return;
  AcfaServerListRoom(hosting.server, hosting.port, [base, service] {
    AcfaRoomState room;
    room.max_players = int(Load32(base, service + kServiceMost));
    room.players = int(Load32(base, service + kServiceCount));
    room.open = base[service + kServiceOpen] != 0;
    return room;
  });
}

REX_HOOK_RAW(sub_829FF500) {
  if (g_online.load()) {
    AcfaServerUnlistRoom();
    tunnel::SetRoom(nullptr);
  }
  __imp__sub_829FF500(ctx, base);
}

// The rooms a search with conditions found, made ready for the list on the screen (search, out: 0x12C bytes a room) -> how many.
// Each came with the host's address in its session (the results are 0x60 bytes each, from search + 0x88 on).
constexpr uint32_t kResultSession = 0x30, kSessionHostAddress = 0x18;
REX_HOOK_RAW(sub_8269DE50) {
  constexpr uint32_t kFound = 0x88, kFoundSize = 0x60;
  constexpr uint32_t kRoomSize = 0x12C, kRoomPilots = 0x60, kRoomHost = 0x64;
  const uint32_t found = Load32(base, ctx.r3.u32 + kFound), out = ctx.r4.u32;
  __imp__sub_8269DE50(ctx, base);
  if (!g_online.load() || !out) return;
  for (uint32_t i = 0; i < ctx.r3.u32; ++i) {
    const uint32_t session = Load32(base, found + i * kFoundSize + kResultSession), room = out + i * kRoomSize;
    if (!session) continue;
    const uint32_t host = Load32(base, session + kSessionHostAddress), pilots = tunnel::PilotsOf(host);
    if (pilots == 0) continue;
    Store32(base, room + kRoomPilots, pilots);
    StoreName(base, room + kRoomHost, tunnel::NameOf(host));
  }
}
// COOPERATION's list, one room at a time (out, result).
REX_HOOK_RAW(sub_826917B8) {
  constexpr uint32_t kRoomHost = 0x7C, kRoomPilots = 0x17C;
  const uint32_t room = ctx.r3.u32, result = ctx.r4.u32;
  __imp__sub_826917B8(ctx, base);
  if (!g_online.load()) return;
  const uint32_t session = Load32(base, result + kResultSession);
  if (!session) return;
  const uint32_t host = Load32(base, session + kSessionHostAddress), pilots = tunnel::PilotsOf(host);
  if (pilots == 0) return;
  Store32(base, room + kRoomPilots, pilots);
  StorePlainName(base, room + kRoomHost, tunnel::NameOf(host));
}

// INVITE opened the console's friends list. What a friend needs here is said instead.
void Invite() {
  Hosting hosting;
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    hosting = g_hosting;
  }
  std::string how;
  if (hosting.port == 0) how = "Friends join this room as you did: by its host's address, or from the server's list.";
  else if (hosting.server.empty()) how = "Friends join this room by your address, port " + std::to_string(hosting.port) + ".";
  else how = "Friends find this room with CUSTOM MATCH on\n" + hosting.server + ",\nor join it by your address, port " + std::to_string(hosting.port) + ".";
  AcfaOnlineNotice(how);
}
REX_HOOK_RAW(sub_8239F150) {
  if (g_online.load()) Invite();
  else __imp__sub_8239F150(ctx, base);
}
REX_HOOK_RAW(sub_82361E08) {
  if (g_online.load()) Invite();
  else __imp__sub_82361E08(ctx, base);
}
// SHOW GAMER CARD opened the console's page of a player: here it is the pilot's record on the server.
REX_HOOK_RAW(sub_829BB9E8) {
  const uint32_t player = Load32(base, ctx.r3.u32), address = player ? Load32(base, player + kPlayerAddress) : 0;
  if (!g_online.load()) {
    __imp__sub_829BB9E8(ctx, base);
    return;
  }
  ctx.r3.u64 = 0;
  std::string name;
  for (char16_t c : tunnel::NameOf(address)) name += c < 128 ? char(c) : '?';
  const std::string server = LoadSettings().server;
  if (name.empty() || server.empty()) {
    AcfaOnlineNotice("A pilot's record is kept by a matchmaking server, and none is set.");
    return;
  }
  std::thread([name, server] {
    AcfaPilotStats stats;
    stats.total.name = name;
    const std::string error = AcfaServerPilot(server, name, &stats);
    AcfaPilotRequest(std::move(stats), error, [](int) {});
  }).detach();
}

// What the MATCH RESULTS screen (scene +0x409E4) shows: the number of pilots, the match's time, and a record for each.
REX_HOOK_RAW(sub_823A7268) {
  constexpr uint32_t kResultsScene = 0x409E4, kPilots = 0x720, kSeconds = 0x724, kRecords = 0x780, kRecordSize = 0x1D8;
  constexpr uint32_t kOutcome = 0x04, kAp = 0x68, kDeaths = 0x178, kKills = 0x17C;
  constexpr uint32_t kMembers = 0x58 + 0x424;                          // in the scene: its session object's members
  constexpr uint32_t kMemberFlags = 0x36, kMemberIsLocal = 0x2000;
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_823A7268(ctx, base);
  if (!g_online.load()) return;
  const uint32_t results = Load32(base, scene + kResultsScene), pilots = Load32(base, results + kPilots);
  if (pilots < 2 || pilots > 8) return;
  const AcfaKeepRegisters keep(ctx);
  static uint32_t member = 0;
  if (!member) member = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x40);
  for (uint32_t i = 0; i < pilots; ++i) {
    ctx = keep.saved;
    ctx.r3.u64 = member;
    ctx.r4.u64 = scene + kMembers;
    ctx.r5.u64 = i;
    sub_826A10A8(ctx, base);
    if (!(Load16(base, member + kMemberFlags) & kMemberIsLocal)) continue;
    const uint32_t record = results + kRecords + i * kRecordSize, outcome = Load32(base, record + kOutcome);
    AcfaMatchResult mine;
    mine.outcome = outcome == 0 ? "win" : outcome == 2 ? "draw" : "loss";
    mine.kills = Load32(base, record + kKills);
    mine.deaths = Load32(base, record + kDeaths);
    mine.ap = Load32(base, record + kAp);
    mine.seconds = Load32(base, results + kSeconds);
    mine.players = pilots;
    REXLOG_INFO("[acfa] online: match over: pilot {} of {}: {}, AP {}, kills {}, deaths {}, {} s", i + 1, pilots, mine.outcome, mine.ap, mine.kills,
                mine.deaths, mine.seconds);
    AcfaServerReport(mine);
    return;
  }
  REXLOG_INFO("[acfa] online: match over: this copy's own record was not found, nothing reported");
}

