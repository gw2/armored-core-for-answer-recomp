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
//   - The matchmaking server is asked with the connect form (acfa_keyboard.cpp) before the game's own page: at QUICK MATCH, CUSTOM
//     MATCH and CREATE MATCH, and at the two buttons of COOPERATION's online menu. Every match goes through the server: a search goes to
//     every room listed there, and the rooms that meet the conditions answer themselves, so the game's list shows what it would show on
//     the console. Nobody connects by address (tunnel.cpp refuses it).
//   - A host is listed for as long as the game's host service (which answers searches) is there; a PRIVATE room is not listed.
//   - After a match the result is sent to the server. It is read where the game hands the match's results to its MATCH RESULTS screen.
//   - RANKED MATCH asks the server for opponents (a form with the number of pilots, then a message until there are enough). The server picks one
//     of them to host: there the room is made as CREATE MATCH's OK makes it, with the conditions of a new room and any area; the others get in
//     with QUICK MATCH's own search, which goes to that room alone. The game's own RANKED MATCH needs Xbox Live's leaderboards for that.
//   - LEADERBOARDS shows the server's ranking. TRADE needs Xbox Live and says so.
//
// The hooks are on the functions the buttons' commands run (the menu's message table, 0x82BA5D58), so the pad, the keyboard and the
// mouse all come through them.

#include "acfa_online.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <bit>
#include <map>
#include <memory>
#include <mutex>
#include <random>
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
#include "server_http.h"
#include "tunnel.h"
#include "acfa_userdata.h"
#include "acfa_voice.h"

REXCVAR_DEFINE_BOOL(acfa_online_direct, true, "ACFA",
                    "Testing: false sends everything of a match through the matchmaking server, as between routers that let nothing through directly");
REXCVAR_DEFINE_STRING(acfa_online_bind, "", "ACFA",
                      "Testing: ONLINE listens on this address only (two copies on one PC use 127.0.0.1, which Windows Firewall does not ask about)");
REXCVAR_DEFINE_BOOL(acfa_online, true, "ACFA", "MULTIPLAYER: ONLINE plays over the internet through a matchmaking server (false: it stays dark, as without Xbox Live)");
REXCVAR_DEFINE_BOOL(acfa_online_ask, true, "ACFA", "ONLINE: ask for the matchmaking server with the connect form (false: use the settings below and online.txt at once, for tests)");
REXCVAR_DEFINE_INT32(acfa_online_port, 0, "ACFA", "ONLINE: the port the form starts with (0: the last one used, 5003 at first)");
REXCVAR_DEFINE_STRING(acfa_online_server, "", "ACFA", "ONLINE: the matchmaking server the form starts with, a name or an IP address, asked over HTTPS; :port if it is not 443; #fingerprint for a server with a certificate of its own (empty: the last one used, at first the server for everybody)");
REXCVAR_DEFINE_BOOL(acfa_online_game_board, true, "ACFA", "LEADERBOARDS shows the game's own ranking screen (false: the port's list, with a page for each pilot)");

REX_EXTERN(__imp__sub_823F6408);  // the signed-in state of the game's user (out, users)
REX_EXTERN(__imp__sub_823F5878);  // whether a user may play online (users, user)
REX_EXTERN(__imp__sub_8266B4C0);  // the network manager: start (manager, on Xbox Live)
REX_EXTERN(__imp__sub_8266AD38);  // the network manager: stop (manager)
REX_EXTERN(sub_8266AD38);
REX_EXTERN(__imp__sub_823A6628);  // RANKED MATCH (scene)
REX_EXTERN(sub_823A56A8);         // PLAYER MATCH: look for any room and enter it (scene)
REX_EXTERN(sub_82692E80);         // the session object: making a room or looking for one (session, making, looking)
REX_EXTERN(sub_82692E70);         // the session object: a ranked match or not (session, 0: ranked)
REX_EXTERN(sub_82693490);         // the session object: start it, if it is not (session); without it no room is made or found
REX_EXTERN(sub_826941A8);         // the session object: the conditions of a new room (session)
REX_EXTERN(sub_82693FC0);         // CREATE MATCH's OK: make the room (session, conditions)
REX_EXTERN(sub_826E7F78);         // the list of areas
REX_EXTERN(sub_826E7630);         // how many areas it has (list)
REX_EXTERN(sub_823F5D40);         // a text of the game (table, id)
REX_EXTERN(__imp__sub_823A37D0);  // CUSTOM MATCH: a room of the list was chosen: enter it (what the list's page keeps)
REX_EXTERN(sub_823A31D0);         // the list's page: the room the highlight is on (out: 0x12C bytes, pages)
REX_EXTERN(sub_829BB1B0);         // a room of the list: done with (room)
REX_EXTERN(__imp__sub_823699A8);  // COOPERATION: a room of the list was chosen: enter it (scene)
REX_EXTERN(sub_82446670);         // COOPERATION's list: the room the highlight is on (list)
REX_EXTERN(__imp__sub_826905F8);  // COOPERATION: may this player play the mission? (the player's missions, mission)
REX_EXTERN(sub_82369F20);         // COOPERATION: a search with no conditions (scene)
REX_EXTERN(sub_8268FFB0);         // COOPERATION: search (session, conditions, on Xbox Live)
REX_EXTERN(sub_8268D820);         // COOPERATION's session: the mission (choice, mission, difficulty)
REX_EXTERN(sub_8268D7E0);         // COOPERATION's session: any mission (choice, mode)
REX_EXTERN(sub_826907A0);         // COOPERATION: a room's conditions, for the lobby (out, room)
REX_EXTERN(sub_826901E0);         // COOPERATION: enter the room (session, its number among the found ones)
REX_EXTERN(__imp__sub_8268C6F0);  // COOPERATION: the search is over: the rooms for the list (search, failed)
REX_EXTERN(__imp__sub_82449018);  // a list of COOPERATION's rooms: take rooms out (out, list, from, to)
REX_EXTERN(sub_8268D1B8);         // a list of COOPERATION's rooms: one more (list, room)
REX_EXTERN(sub_826911E0);         // a room of COOPERATION's: made (room)
REX_EXTERN(sub_82690A98);         // a room of COOPERATION's: done with (room)
REX_EXTERN(sub_823A32B8);         // the match menu: show a message while the network works (pages, text)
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
REX_EXTERN(__imp__sub_8269EB78);  // CUSTOM MATCH: what a search asks for (search, list of attributes)
REX_EXTERN(__imp__sub_8269F188);  // QUICK MATCH: the same
REX_EXTERN(__imp__sub_8268BAF8);  // COOPERATION: the same, for a mission of the story
REX_EXTERN(__imp__sub_8268BF08);  // COOPERATION: the same, with conditions
REX_EXTERN(__imp__sub_8269D1F8);  // a search with conditions is over (search, whether nothing was found)
REX_EXTERN(__imp__sub_8269DE50);  // the rooms a search found, for the list (search, out)
REX_EXTERN(__imp__sub_823A7268);  // the match is over: fill the MATCH RESULTS screen (scene, results, match)
REX_EXTERN(__imp__sub_82698050);  // the match menu's session object: go online or to SYSTEM LINK (session, online)
REX_EXTERN(__imp__sub_829B9DD0);  // the matching library: a player's gamertag (out: a std::wstring, player)
REX_EXTERN(__imp__sub_82737308);  // XamUserGetName(user, buffer, length): the gamertag the matching library tells the others
REX_EXTERN(__imp__sub_8239F150);  // a match's lobby: INVITE (pages)
REX_EXTERN(__imp__sub_82361E08);  // COOPERATION's lobby: INVITE (scene)
REX_EXTERN(__imp__sub_829BB9E8);  // a player's gamer card (player)
REX_EXTERN(sub_821B3310);         // std::wstring: made of these letters (string, letters)
REX_EXTERN(__imp__sub_826917B8);  // COOPERATION: a room a search found, made ready for the list (out, result)
REX_EXTERN(sub_826A10A8);         // a room's member by number (out: 0x38 bytes, members, number)
REX_EXTERN(__imp__sub_826A0F38);  // ... its record, or 0 (members, number)
REX_EXTERN(__imp__sub_82446348);  // CUSTOM MATCH's list: draw a row (list, its number, where)
REX_EXTERN(__imp__sub_824471A8);  // COOPERATION's list: the same
REX_EXTERN(sub_82645970);         // a dialog: its object with this name, or 0 (dialog, name)
REX_EXTERN(sub_82645D08);         // a dialog: the text of one (dialog, name, text)
REX_EXTERN(__imp__sub_824264A8);  // a text of a dialog: draw it (its shape, the painter)
REX_EXTERN(__imp__sub_821CE428);  // the text painter: draw a line (painter, x1 y1 x2 y2, text)
REX_EXTERN(sub_821CE268);         // the text painter: how wide and high a line is (to, painter, text)

REXCVAR_DECLARE(bool, acfa_log_state);  // (the multiplayer tests: the result of a SYSTEM LINK match in the log)

namespace {

constexpr uint32_t kEmptyText = 0x82093068;         // L""
constexpr uint32_t kNeedsXboxLiveText = 50089;      // (reworded in acfa_texts.cpp)

// The network manager.
constexpr uint32_t kManagerStarted = 0x61;
// The match menu's inner scene.
constexpr uint32_t kSceneSession = 0x58, kScenePages = 0x5C;
// The session object: the conditions of the room (kRoom is for how many, kRoomArea where).
constexpr uint32_t kConditions = 0x390, kRoomPlayers = kConditions + 0x0C, kRoomArea = kConditions + 0x7C;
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

// What the form starts with: the last connection, unless the settings say something. A player who has not chosen a server yet has the
// one for everybody.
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
      if (key == "port" && number >= 1 && number <= 65000) g_settings.port = number;
      else if (key == "server") g_settings.server = value;
    }
    if (!REXCVAR_GET(acfa_online_server).empty()) g_settings.server = REXCVAR_GET(acfa_online_server);
    if (REXCVAR_GET(acfa_online_port) > 0) g_settings.port = REXCVAR_GET(acfa_online_port);
    if (g_settings.server.empty()) g_settings.server = server_http::kCentral;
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
  out << "port=" << s.port << "\nserver=" << s.server << "\n";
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

// The game's ports: 10001 to 10003 for searches and joining, 10004 for voice chat, the 6000s in a match.
const tunnel::Game kTunnelGame{{'A', 'F', 'T', '4'}, {10001, 10002, 10003, 10004, 6001, 6003, 6004, 6005}, false, true};
bool OpenTunnel(uint16_t port, bool host, std::string* error) {
  tunnel::NeverDirect(!REXCVAR_GET(acfa_online_direct));
  return tunnel::Open(kTunnelGame, port, host, REXCVAR_GET(acfa_online_bind), error);
}
// To host on the form's port. *port becomes the one it is hosted on (another one if the player's is taken, tunnel::OpenHost).
bool OpenHost(int* port, const std::string& server, std::string* error) {
  tunnel::NeverDirect(!REXCVAR_GET(acfa_online_direct));
  return tunnel::OpenHost(kTunnelGame, port, !server.empty(), REXCVAR_GET(acfa_online_bind), error);
}

// The rooms a search by server went to.
struct Target {
  tunnel::Endpoint at;
  std::string id;
  int ping = -1;  // its host's to the server (AcfaListedMatch)
};
std::mutex g_targets_mutex;
std::vector<Target> g_targets;
std::string g_targets_server;
std::vector<AcfaLockedMatch> g_locked;  // the PRIVATE rooms of that server, for CUSTOM MATCH's list
// The hosts' pings and whole names (the game's own record of a room has 23 letters for one), for the rows of the two lists (under
// g_targets_mutex): CUSTOM MATCH's by the host's address, COOPERATION's in the order its rooms were found, and the PRIVATE rooms'. And what
// each row was last seen to show, for the log.
struct RowHost {
  int ping = -1;
  std::u16string name;
  std::string room;  // its number on the matchmaking server, for the log
};
std::map<uint32_t, RowHost> g_host_rows;
std::vector<RowHost> g_partner_rows, g_locked_rows;
std::map<uint32_t, std::string> g_rows_shown;

// (`same_list`: the rows on the screen stay as they are: only the way to one of its rooms was opened)
void SetTargets(std::vector<Target> targets, const std::string& server, bool same_list = false) {
  std::vector<tunnel::Endpoint> hosts;
  for (const Target& t : targets) hosts.push_back(t.at);
  {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    g_targets = std::move(targets);
    g_targets_server = server;
    g_locked.clear();
    if (!same_list) {
      g_host_rows.clear();
      g_partner_rows.clear();
      g_locked_rows.clear();
      g_rows_shown.clear();
    }
  }
  tunnel::SetHosts(std::move(hosts));
}

void Ask(bool host, const Step& step, const std::string& error);

// SERVER LIST on a form: the servers with their ping. The chosen one is in the form, which comes up `again`, as it does with BACK.
void ChooseServer(std::function<void()> again) {
  std::thread([again] {
    std::vector<AcfaServerEntry> servers;
    const std::string error = AcfaServerServers(&servers);
    if (!error.empty()) REXLOG_INFO("[acfa] online: server list: {}", error);
    AcfaListScreen screen;
    screen.title = "SERVER LIST";
    screen.about = "nearest first";
    screen.nothing = error.empty() ? "No servers are listed. REFRESH to look again." : error + ".";
    for (const AcfaServerEntry& s : servers)
      screen.rows.push_back({s.name, s.address.substr(0, s.address.find('#')), s.ping < 0 ? "no answer" : std::to_string(s.ping) + " ms"});
    const bool up = AcfaListRequest(std::move(screen), [servers, again](int pick) {
      if (pick == -2) {
        ChooseServer(again);
        return;
      }
      if (pick >= 0 && pick < int(servers.size())) {
        AcfaConnectResult keep = LoadSettings();
        keep.server = servers[size_t(pick)].address;
        SaveSettings(keep);
      }
      again();
    });
    if (!up) REXLOG_INFO("[acfa] online: the server list is busy");
  }).detach();
}

std::atomic<bool> g_private{false};  // the room this copy makes, or is in, is PRIVATE

// The form was answered for a search: it goes to every room the server lists. Asking the server waits for the network, so it is done aside.
void Search(const AcfaConnectResult& form, const Step& step, bool asked = false) {
  AcfaConnectResult keep = LoadSettings();  // (a search sets the server; the host's port stays)
  keep.server = form.server;
  SaveSettings(keep);
  if (!asked) {
    AcfaWithServer(form.server, [form, step] { Search(form, step, true); }, [step](const std::string& why) { Ask(false, step, why); });
    return;
  }
  AcfaServerLeaveRoom();
  g_private = false;
  std::thread([form, step] {
    std::vector<Target> targets;
    std::string error;
    std::vector<AcfaListedMatch> rooms;
    std::vector<AcfaLockedMatch> locked;
    error = AcfaServerMatches(form.server, &rooms, &locked);
    // (CUSTOM MATCH and COOPERATION have lists to show them in; QUICK MATCH enters the first room it finds)
    const bool partner = step.run == __imp__sub_8236B300;
    if (!partner && step.run != __imp__sub_823A7708) locked.clear();
    std::erase_if(locked, [partner](const AcfaLockedMatch& m) { return m.partner != partner; });
    for (const AcfaListedMatch& room : rooms) {
      if (room.at.ip) targets.push_back({room.at, room.id, room.ping});
    }
    if (error.empty() && targets.empty() && locked.empty()) error = "No rooms are listed on the server. Create one, or try again later";
    if (!tunnel::IsOpen()) return;  // (ONLINE was left meanwhile)
    if (!error.empty()) {
      REXLOG_INFO("[acfa] online: search: {}", error);
      Ask(false, step, error);
      return;
    }
    REXLOG_INFO("[acfa] online: searching at {} address(es) from {}, {} private", targets.size(), form.server, locked.size());
    SetTargets(std::move(targets), form.server);
    {
      std::lock_guard<std::mutex> lock(g_targets_mutex);
      g_locked = std::move(locked);
      for (const AcfaLockedMatch& m : g_locked) g_locked_rows.push_back({m.ping, std::u16string(m.host.begin(), m.host.end()), m.id});
    }
    Ready(step);
  }).detach();
}

struct Hosting {
  int port = 0;         // 0: this copy does not host
  std::string server;   // "" : not listed
  std::string ranked;   // a ranked match: the ticket it is listed with
  bool partner = false;  // COOPERATION's
};
std::mutex g_hosting_mutex;
Hosting g_hosting;
std::atomic<bool> g_ranked{false};  // the room this copy is in, or on its way to, is a ranked match

// The form was answered for a host.
std::atomic<bool> g_partner{false};  // the last button was one of COOPERATION's
void Host(const AcfaConnectResult& form, const Step& step, bool asked = false) {
  AcfaConnectResult keep = LoadSettings();  // (a host sets the port and the server)
  keep.port = form.port;
  keep.server = form.server;
  SaveSettings(keep);
  if (!asked) {
    AcfaWithServer(form.server, [form, step] { Host(form, step, true); }, [step](const std::string& why) { Ask(true, step, why); });
    return;
  }
  std::string error;
  int port = form.port;
  if (!OpenHost(&port, form.server, &error)) {
    OpenTunnel(0, false, nullptr);
    Ask(true, step, error);
    return;
  }
  AcfaServerLeaveRoom();
  SetTargets({}, "");
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    g_hosting = {port, form.server, "", g_partner.load()};
  }
  Ready(step);
}

void Ask(bool host, const Step& step, const std::string& error) {
  AcfaConnectResult form = LoadSettings();
  if (!REXCVAR_GET(acfa_online_ask)) {
    if (!error.empty()) return;
    if (host) Host(form, step); else Search(form, step);
    return;
  }
  const bool up = AcfaConnectRequest(host, form, error, [host, step](bool accepted, const AcfaConnectResult& answer) {
    if (!accepted) return;
    if (answer.list) {
      AcfaConnectResult keep = LoadSettings();
      if (host) keep.port = answer.port;
      SaveSettings(keep);
      ChooseServer([host, step] { Ask(host, step, ""); });
      return;
    }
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
  g_partner = partner;
  g_ranked = false;
  if (!host) {  // (a room of this player's that was left: searching needs no fixed port)
    bool hosted;
    {
      std::lock_guard<std::mutex> lock(g_hosting_mutex);
      hosted = g_hosting.port != 0;
      g_hosting = {};
    }
    if (hosted) OpenTunnel(0, false, nullptr);
  }
  Ready({});
  Ask(host, {game, ctx.r3.u32}, "");
}

// --- RANKED MATCH ------------------------------------------------------------------------------------------------------

std::atomic<uint32_t> g_ranked_pilots{2};

// This copy hosts the ranked match: what CREATE MATCH does (sub_823A7748, then its page's OK, sub_823A5740), without the page.
void MakeRankedRoom(PPCContext& ctx, uint8_t* base) {
  const uint32_t scene = ctx.r3.u32, session = Load32(base, scene + kSceneSession), pages = Load32(base, scene + kScenePages);
  auto call = [&](PPCFunc* f, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
    ctx.r3.u64 = a;
    ctx.r4.u64 = b;
    ctx.r5.u64 = c;
    f(ctx, base);
    return ctx.r3.u32;
  };
  call(sub_82692E80, session, 1, 1);  // (1: OPEN, and not PRIVATE as the last room may have been)
  call(sub_82692E70, session, 1);
  call(sub_826941A8, session);
  const uint32_t areas = call(sub_826E7630, call(sub_826E7F78, 0));
  static std::mt19937 any{std::random_device{}()};
  const uint32_t area = areas && areas < 1000 ? any() % areas : 0;
  Store32(base, session + kRoomPlayers, g_ranked_pilots.load());
  Store32(base, session + kRoomArea, area);
  const bool made = call(sub_82693FC0, session, session + kConditions) != 0;
  REXLOG_INFO("[acfa] online: ranked: room for {} in area {} of {}: {}", g_ranked_pilots.load(), area, areas, made ? "being made" : "not made");
  constexpr uint32_t kCreating = 0x3EBA, kFailed = 0xC35E;
  if (made) {
    call(sub_823A32B8, pages, call(sub_823F5D40, 1, kCreating));
    return;
  }
  Hosting hosting;  // (the others go on looking at once)
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    std::swap(hosting, g_hosting);
  }
  g_ranked = false;
  std::thread([hosting] { AcfaServerRankedLeave(hosting.server, hosting.ranked); }).detach();
  call(sub_823A48C0, pages, kFailed, kEmptyText);
}
void EnterRankedRoom(PPCContext& ctx, uint8_t* base) {
  REXLOG_INFO("[acfa] online: ranked: entering the match");
  sub_823A56A8(ctx, base);
}

void AskRanked(uint32_t scene, const std::string& error);

// The form was answered: a message until the server has found opponents, then into the match.
void Ranked(const AcfaConnectResult& form, uint32_t scene) {
  AcfaServerLeaveRoom();
  struct Wait {
    std::mutex mutex;
    bool cancelled = false;
    std::string error;
    AcfaRankedMatch found;
  };
  const auto wait = std::make_shared<Wait>();
  const auto cancelled = [wait] {
    std::lock_guard<std::mutex> lock(wait->mutex);
    return wait->cancelled || !tunnel::IsOpen();
  };
  const bool up = AcfaWaitRequest("RANKED MATCH", form.pilots == 2 ? "Looking for an opponent..." : "Looking for opponents...", [wait, form, scene](int pick) {
    AcfaRankedMatch found;
    std::string error;
    {
      std::lock_guard<std::mutex> lock(wait->mutex);
      if (pick != 0) {
        wait->cancelled = true;
        return;
      }
      found = wait->found;
      error = wait->error;
    }
    if (!error.empty()) {
      AskRanked(scene, error);
      return;
    }
    g_ranked_pilots = uint32_t(form.pilots);
    g_ranked = true;
    g_private = false;
    if (!found.host) {
      SetTargets({{found.match.at, found.match.id}}, form.server);
      Ready({EnterRankedRoom, scene});
      return;
    }
    int port = form.port;
    OpenHost(&port, form.server, nullptr);
    SetTargets({}, "");
    {
      std::lock_guard<std::mutex> lock(g_hosting_mutex);
      g_hosting = {port, form.server, found.ticket};
    }
    Ready({MakeRankedRoom, scene});
  });
  if (!up) {
    REXLOG_INFO("[acfa] online: ranked: another screen is up");
    return;
  }
  std::thread([wait, form, cancelled] {
    AcfaRankedMatch found;
    const std::string error = AcfaServerRanked(form.server, form.pilots, cancelled, &found);
    if (!error.empty()) REXLOG_INFO("[acfa] online: ranked: {}", error);
    {
      std::lock_guard<std::mutex> lock(wait->mutex);
      wait->error = error;
      wait->found = found;
    }
    AcfaWaitDone();
  }).detach();
}

void AskRanked(uint32_t scene, const std::string& error) {
  static std::atomic<int> s_pilots{2};  // (the last choice, for the next time)
  AcfaConnectResult form = LoadSettings();
  form.pilots = s_pilots;
  const bool up = AcfaConnectRequest(false, form, error, [scene](bool accepted, const AcfaConnectResult& answer) {
    if (!accepted) return;
    s_pilots = answer.pilots;
    if (answer.list) {
      ChooseServer([scene] { AskRanked(scene, ""); });
      return;
    }
    AcfaConnectResult keep = LoadSettings();
    keep.server = answer.server;
    SaveSettings(keep);
    AcfaWithServer(answer.server, [answer, scene] { Ranked(answer, scene); }, [scene](const std::string& why) { AskRanked(scene, why); });
  });
  if (!up) REXLOG_INFO("[acfa] online: the ranked form is busy");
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

void ShowBoard(int select, bool multi);

void ShowPilot(const AcfaBoardRow& pilot, int row, bool multi) {
  std::thread([pilot, row, multi] {
    AcfaPilotStats stats;
    stats.total = pilot;
    const std::string error = AcfaServerPilot(LoadSettings().server, pilot.name, &stats);
    if (!AcfaPilotRequest(std::move(stats), error, [row, multi](int) { ShowBoard(row, multi); })) REXLOG_INFO("[acfa] online: the pilot page is busy");
  }).detach();
}

void ShowBoard(int select, bool multi) {
  std::thread([select, multi] {
    const std::string server = LoadSettings().server;
    std::vector<AcfaBoardRow> rows;
    std::string note;
    if (server.empty()) note = "No server set. Enter one under PLAYER MATCH, CUSTOM MATCH first.";
    else if (note = AcfaServerBoard(server, multi, &rows); !note.empty()) note += ". REFRESH to try again.";
    REXLOG_INFO("[acfa] online: leaderboards: {} rows{}{}", rows.size(), note.empty() ? "" : ": ", note);
    const bool up = AcfaBoardRequest(rows, note, [rows, multi](int pick) {
      if (pick == -2) ShowBoard(0, multi);
      else if (pick >= 0 && pick < int(rows.size())) ShowPilot(rows[size_t(pick)], pick, multi);
    }, select);
    if (!up) REXLOG_INFO("[acfa] online: the leaderboards are busy");
  }).detach();
}

// The rounds this copy's pilot has fired in the match (see sub_824771F8).
struct ShotsFired {
  struct Weapon {
    bool known = false;
    int32_t left = 0, most = 0;
  };
  std::array<Weapon, 32> weapons{};
  uint32_t on_show = 0, own = 0, fired = 0;
};
ShotsFired g_shots;

// The match being played (sub_826CADD0): its number, from 1, how many pilots are in it, and when it was last seen going on (milliseconds).
std::atomic<int> g_battle{0};
std::atomic<uint32_t> g_battle_pilots{0};
std::atomic<int64_t> g_battle_at{0};
int64_t Milliseconds() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// LEADERBOARDS: which of the two. (scene: of the button)
void OpenBoard(PPCContext& ctx, uint8_t* base) { __imp__sub_823A8748(ctx, base); }
void ChooseBoard(uint32_t scene) {
  AcfaListScreen screen;
  screen.title = "LEADERBOARDS";
  screen.about = "ranked matches only";
  screen.refresh = false;
  screen.rows = {{"1 VS 1", "matches of 2 pilots", ""}, {"MORE THAN 2 PILOTS", "matches of 3 to 8", ""}};
  const bool up = AcfaListRequest(std::move(screen), [scene](int pick) {
    if (pick < 0) return;
    const std::string server = LoadSettings().server;
    REXLOG_INFO("[acfa] online: leaderboards: {}", pick == 0 ? "1 VS 1" : "more than 2 pilots");
    if (server.empty() || !REXCVAR_GET(acfa_online_game_board)) {
      ShowBoard(0, pick == 1);
      return;
    }
    AcfaRankingOpen(server, pick == 1);
    Ready({OpenBoard, scene});
  });
  if (!up) REXLOG_INFO("[acfa] online: the leaderboards are busy");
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
      if (!OpenTunnel(0, false, nullptr)) {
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
std::mutex g_pilot_mutex;
std::string g_pilot;  // the pilot's name (letters past 127 as '?')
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
  std::lock_guard<std::mutex> lock(g_pilot_mutex);
  g_pilot = plain;
}

// The player's gamertag, as the matching library asks for it to tell the other players: the SDK has no Xbox Live profile name, so
// SYSTEM LINK's lobbies called every player "Unknown". It is the pilot's name instead (letters past 127 as '?').
REX_HOOK_RAW(sub_82737308) {
  const uint32_t buffer = ctx.r4.u32, length = ctx.r5.u32;
  __imp__sub_82737308(ctx, base);
  std::string name;
  {
    std::lock_guard<std::mutex> lock(g_pilot_mutex);
    name = g_pilot;
  }
  if (name.empty() || !buffer || !length) return;
  const uint32_t n = std::min<uint32_t>(uint32_t(name.size()), length - 1);
  for (uint32_t i = 0; i < n; ++i) base[buffer + i] = uint8_t(name[i]);
  base[buffer + n] = 0;
  ctx.r3.u64 = 0;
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
REX_HOOK_RAW(sub_823A6628) {
  if (!g_online.load()) {
    __imp__sub_823A6628(ctx, base);
    return;
  }
  tunnel::SetPartner(false);
  Ready({});
  const uint32_t scene = ctx.r3.u32;
  ctx.r3.u64 = Load32(base, scene + kSceneSession);  // (as PLAYER MATCH's button does, sub_823A6730)
  sub_82693490(ctx, base);
  AskRanked(scene, "");
}
REX_HOOK_RAW(sub_823A8740) { NeedsXboxLive(ctx, base, __imp__sub_823A8740); }
REX_HOOK_RAW(sub_823A8748) {
  if (g_online.load()) {
    ChooseBoard(ctx.r3.u32);
    return;
  }
  __imp__sub_823A8748(ctx, base);
}

// A lobby's player by number. (acfa_log_state, for the multiplayer tests: the name this copy has for each, when it is new)
REX_HOOK_RAW(sub_826A0F38) {
  constexpr uint32_t kName = 0x2C, kLetters = 24;
  const uint32_t number = ctx.r4.u32;
  __imp__sub_826A0F38(ctx, base);
  const uint32_t record = ctx.r3.u32;
  if (!record || !REXCVAR_GET(acfa_log_state)) return;
  std::string name;
  for (uint32_t i = 0; i < kLetters; ++i) {
    const uint16_t c = Load16(base, record + kName + 2 * i);
    if (!c) break;
    name += c >= 0x20 && c < 0x7F ? char(c) : '?';
  }
  static std::mutex mutex;
  static std::map<uint32_t, std::string> said;
  std::lock_guard<std::mutex> lock(mutex);
  if (std::string& last = said[number]; last != name) {
    last = name;
    REXLOG_INFO("[acfa] state: the lobby's player {} is called '{}'", number, name);
  }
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
  const uint32_t out = ctx.r3.u32, player = Load32(base, ctx.r4.u32);
  const uint32_t address = player ? Load32(base, player + kPlayerAddress) : 0;
  __imp__sub_829B9DD0(ctx, base);
  // (ONLINE: the name the connection knows wins over the gamertag, which is the pilot's name cut to 15 letters, below)
  if (!g_online.load() || !address) return;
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

// STATUS on the page where a room is made: 0 OPEN, 1 PRIVATE. SYSTEM LINK knows no private rooms. Here the server lists it as private
// and makes a password for it, without which nobody gets the key its match is sealed with.
REX_HOOK_RAW(sub_82693FC0) {
  constexpr uint32_t kStatus = 4;  // (of the conditions asked for: the session has the last room's until this call)
  g_private = Load32(base, ctx.r4.u32 + kStatus) != 0;
  __imp__sub_82693FC0(ctx, base);
}
REX_HOOK_RAW(sub_82690110) {
  constexpr uint32_t kStatus = 0x18;
  g_private = Load32(base, ctx.r4.u32 + kStatus) != 0;
  __imp__sub_82690110(ctx, base);
}

// The host has left, and the matching library chooses the next one among the players (sub_829F04F0, on each copy by itself): the one with
// the lowest hardware address, which it reads from each player's record (sub_829D20F8: record, out: an XNADDR). While it chooses, that
// address begins with the player's place in the list the host kept (tunnel::RankOf), so every copy takes the one with the best ping.
REX_EXTERN(__imp__sub_829F04F0);
REX_EXTERN(__imp__sub_829D20F8);
thread_local bool t_choosing_host = false;
REX_HOOK_RAW(sub_829F04F0) {
  t_choosing_host = g_online.load();
  if (t_choosing_host) REXLOG_INFO("[acfa] online: the room has no host: the next one is chosen");
  __imp__sub_829F04F0(ctx, base);
  t_choosing_host = false;
}
REX_HOOK_RAW(sub_829D20F8) {
  constexpr uint32_t kHardwareAddress = 0x0A;
  const uint32_t out = ctx.r4.u32;
  __imp__sub_829D20F8(ctx, base);
  if (!t_choosing_host) return;
  const uint32_t address = Load32(base, out), rank = tunnel::RankOf(address);
  REXLOG_INFO("[acfa] online: next host: {} is {}", tunnel::AddressText(address), rank == tunnel::kNoRank ? "not on the list" : rank == 0 ? "the host already" : "number " + std::to_string(rank));
  base[out + kHardwareAddress] = rank == tunnel::kNoRank ? 0xFF : 0;
  base[out + kHardwareAddress + 1] = uint8_t(std::min<uint32_t>(rank, 0xFF));
  Store32(base, out + kHardwareAddress + 2, address);
}

// The host has left in the fight. The match keeps the host's place from its start, and asks here in every frame whether that player is still
// there: once the library has said that the host is gone, the answer is no and the game ends the match without a result (sub_8267F3E8). All
// else in a match asks the library who the host is, each time. So the match gets the new host's place, and goes on. While the next host is
// not known yet it waits; when there is none after all, it ends as before.
REX_EXTERN(__imp__sub_8265DDF8);  // Match::HostIsThere(session)
REX_EXTERN(sub_829BA9A8);         // the library's session is there
REX_EXTERN(sub_829BA560);         // ... its host (out: a member, session)
REX_EXTERN(sub_829B9648);         // a member: it is one
REX_EXTERN(sub_829B9750);         // ... the same as another
REX_EXTERN(sub_829B9B20);         // ... done with
REX_EXTERN(sub_8265DC18);         // the match's members (list, slot)
REX_EXTERN(sub_8265CF00);         // ... still connected (session, place)
REX_HOOK_RAW(sub_8265DDF8) {
  constexpr uint32_t kLibrarySession = 0x08, kMembers = 0xCC, kSlots = 0xDC, kPlaces = 0xF9E0, kHostPlace = 0xF9E8, kHostGone = 0xF9F4;
  constexpr uint64_t kLongestChoice = 30000;
  static uint32_t member = 0;
  static uint64_t since = 0;
  const uint32_t session = ctx.r3.u32;
  __imp__sub_8265DDF8(ctx, base);
  if (ctx.r3.u32 || !g_online.load()) {
    since = 0;
    return;
  }
  const uint64_t now = Milliseconds();
  if (!since) since = now;
  const PPCContext saved = ctx;  // (not AcfaKeepRegisters: that would put the old answer back at the end)
  auto call = [&](PPCFunc* function, uint32_t a, uint32_t b = 0) {
    ctx = saved;
    ctx.r3.u64 = a;
    ctx.r4.u64 = b;
    function(ctx, base);
    return ctx.r3.u32;
  };
  int place = -1;
  if (call(sub_829BA9A8, session + kLibrarySession) & 0xFF) {
    if (!member) member = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x40);
    call(sub_829BA560, member, session + kLibrarySession);
    if (call(sub_829B9648, member) & 0xFF) {
      const uint32_t places = std::min<uint32_t>(Load32(base, session + kPlaces), 8);
      for (uint32_t i = 0; i < places && place < 0; ++i) {
        if (!call(sub_8265CF00, session, i)) continue;
        const uint32_t one = call(sub_8265DC18, session + kMembers, Load32(base, session + kSlots + 4 * i));
        if (call(sub_829B9750, one, member) & 0xFF) place = int(i);
      }
    }
    call(sub_829B9B20, member);
  }
  ctx = saved;
  if (place >= 0) {
    REXLOG_INFO("[acfa] online: the match goes on: its host is the pilot at {} now, before {}", place, int32_t(Load32(base, session + kHostPlace)));
    Store32(base, session + kHostPlace, uint32_t(place));
    Store32(base, session + kHostGone, 0);
    since = 0;
  } else if (now - since >= kLongestChoice) {
    REXLOG_WARN("[acfa] online: the match ends: its host left, and there is no other");
    return;
  }
  ctx.r3.u64 = 1;
}

// Who adds up the results after the fight is the host, and the game expects the host it began with:
//  - the pilots' reports are marked "not here yet" at the match's start, on the host only (sub_8267F0D8). A new host's marks were never set, so
//    it took all reports as here and read none: no kills and no deaths. So they are set when it begins to collect (sub_82680968).
//  - it puts its own report in the order of the places, as the others do to send theirs, and then adds theirs up with it in the order of its
//    own list. So the host's own stays in the order of its list.
//  - the table of results (sub_8267F5E8) goes out in the order of the sender's own list of pilots, its own first, and is read by the pilots'
//    places. Both are the same for the first host only (place 0): from a new host each result came to another pilot, the win too. So it goes
//    out by places, and who brought down whom, which is kept by places, is looked up by them.
namespace match_results {
constexpr uint32_t kSession = 0x08, kSlots = 0xDC, kPlaces = 0xF9E0, kOwnPlace = 0xF9E4;            // (the last three: in the session)
constexpr uint32_t kFirstFrame = 0x1F420, kTable = 0x1F434, kReports = 0x1F53C, kReportSize = 0x288, kReportRows = 0x08;  // (in the match; a report: by whom, +4: marks)
constexpr uint32_t kTableSize = 0x108, kRows = 0x04, kRowSize = 0x20, kBroughtDownBy = 0x10;         // (the table: the number, then the rows)
constexpr uint32_t kResultsMessage = 0x83;
uint32_t g_match = 0;       // (while the game makes the table)
uint32_t g_own_report = 0;  // (while the host collects: its own report's rows)

// The own list's number of the pilot at each place. False: it is no order of all pilots, or the same as the places.
bool Slots(const uint8_t* base, uint32_t match, std::vector<uint32_t>* slots) {
  const uint32_t n = Load32(base, match + kSession + kPlaces);
  if (n < 2 || n > 8) return false;
  uint32_t seen = 0;
  bool same = true;
  for (uint32_t i = 0; i < n; ++i) {
    slots->push_back(Load32(base, match + kSession + kSlots + 4 * i));
    if (slots->back() >= n) return false;
    seen |= 1u << slots->back();
    same = same && slots->back() == i;
  }
  return !same && seen == (1u << n) - 1;
}
uint32_t PlaceOf(const std::vector<uint32_t>& slots, uint32_t slot) { return uint32_t(std::find(slots.begin(), slots.end(), slot) - slots.begin()); }
}  // namespace match_results

REX_EXTERN(sub_82681878);  // Match::IsHost(session)
REX_EXTERN(__imp__sub_82680968);
REX_HOOK_RAW(sub_82680968) {
  using namespace match_results;
  const uint32_t match = ctx.r3.u32;
  if (g_online.load() && Load32(base, match + kFirstFrame)) {
    const PPCContext saved = ctx;
    ctx.r3.u64 = match + kSession;
    sub_82681878(ctx, base);
    const bool host = ctx.r3.u32 != 0;
    ctx = saved;
    const uint32_t n = std::min<uint32_t>(Load32(base, match + kSession + kPlaces), 8), own = Load32(base, match + kSession + kOwnPlace);
    for (uint32_t i = 0; host && i < n; ++i) {
      if (i == own) continue;
      Store32(base, match + kReports + i * kReportSize, 0xFFFFFFFFu);
      Store32(base, match + kReports + i * kReportSize + 4, 0);
    }
    if (host && own < n) g_own_report = match + kReports + own * kReportSize + kReportRows;
  }
  __imp__sub_82680968(ctx, base);
  g_own_report = 0;
}

REX_EXTERN(__imp__sub_82680018);  // Match::ReportByPlaces(match, rows)
REX_HOOK_RAW(sub_82680018) {
  if (match_results::g_own_report && ctx.r4.u32 == match_results::g_own_report) return;
  __imp__sub_82680018(ctx, base);
}

REX_EXTERN(__imp__sub_8267F5E8);
REX_HOOK_RAW(sub_8267F5E8) {
  match_results::g_match = g_online.load() ? ctx.r3.u32 : 0;
  __imp__sub_8267F5E8(ctx, base);
  match_results::g_match = 0;
}

REX_EXTERN(__imp__sub_826C7D68);  // Results::BroughtDownBy(table, pilot, by)
REX_HOOK_RAW(sub_826C7D68) {
  using namespace match_results;
  if (std::vector<uint32_t> slots; g_match && ctx.r3.u32 == g_match + kTable && Slots(base, g_match, &slots) && ctx.r4.u32 < slots.size()) {
    const uint32_t by = Load32(base, g_match + kReports + PlaceOf(slots, ctx.r4.u32) * kReportSize);
    ctx.r5.u64 = by < slots.size() ? slots[by] : ctx.r4.u32;
  }
  __imp__sub_826C7D68(ctx, base);
}

// (Match::SendToAll: session, message, data, size)
void AcfaResultsByPlaces(PPCContext& ctx, uint8_t* base) {
  using namespace match_results;
  if (std::vector<uint32_t> slots; g_match && ctx.r4.u32 == kResultsMessage && ctx.r5.u32 == g_match + kTable && ctx.r6.u32 == kTableSize && Slots(base, g_match, &slots)) {
    static uint32_t by_places = 0;
    if (!by_places) by_places = REX_KERNEL_MEMORY()->SystemHeapAlloc(kTableSize);
    const uint32_t table = ctx.r5.u32;
    std::memcpy(base + by_places, base + table, kTableSize);
    for (uint32_t i = 0; i < slots.size(); ++i) {
      const uint32_t row = by_places + kRows + i * kRowSize;
      std::memcpy(base + row, base + table + kRows + slots[i] * kRowSize, kRowSize);
      if (const uint32_t by = Load32(base, row + kBroughtDownBy); by < slots.size()) Store32(base, row + kBroughtDownBy, PlaceOf(slots, by));
    }
    ctx.r5.u64 = by_places;
    REXLOG_INFO("[acfa] online: the results go out by the pilots' places: this host is not the one the match began with");
  }
}
#ifndef ACFA_NET_FUZZ  // (the test's build has its own there, which calls this too: acfa_cheat_test.cpp)
REX_EXTERN(__imp__sub_8265D040);
REX_HOOK_RAW(sub_8265D040) {
  AcfaResultsByPlaces(ctx, base);
  __imp__sub_8265D040(ctx, base);
}
#endif

REX_HOOK_RAW(sub_82A002A0) {
  const uint32_t service = ctx.r3.u32;
  __imp__sub_82A002A0(ctx, base);
  if ((ctx.r3.u32 & 0xFF) == 0 || !g_online.load()) return;
  Hosting hosting;
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    hosting = g_hosting;
  }
  // (no port: the host left and the game made this player the host. The others are connected to this copy already.)
  const bool take_over = hosting.port == 0;
  if (take_over) {
    hosting = {LoadSettings().port, "", "", g_partner.load()};
    {
      std::lock_guard<std::mutex> lock(g_targets_mutex);
      hosting.server = g_targets_server;
    }
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    g_hosting = hosting;
  }
  tunnel::HostNow();
  const bool locked = g_private.load() && hosting.ranked.empty();
  REXLOG_INFO("[acfa] online: hosting on port {}{}{}{}", hosting.port, hosting.server.empty() ? "" : ", listed on " + hosting.server,
              hosting.ranked.empty() ? "" : ", a ranked match", locked ? ", private" : "");
  if (take_over) AcfaOnlineNotice("The host left.\nYou are the host now.");
  tunnel::SetRoom([base, service] { return Load32(base, service + kServiceCount); });
  if (hosting.server.empty()) return;
  AcfaServerListRoom({hosting.server, hosting.port, hosting.ranked, locked, hosting.partner, take_over, take_over && g_ranked.load()}, [base, service] {
    AcfaRoomState room;
    room.max_players = int(Load32(base, service + kServiceMost));
    room.players = int(Load32(base, service + kServiceCount));
    room.open = base[service + kServiceOpen] != 0;
    room.battles = g_battle.load();
    if (Milliseconds() - g_battle_at.load() < 1000) {
      room.battle = g_battle.load();
      room.pilots = int(g_battle_pilots.load());
    }
    return room;
  });
}

REX_HOOK_RAW(sub_829FF500) {
  if (g_online.load()) {
    AcfaServerUnlistRoom();
    tunnel::SetRoom(nullptr);
    tunnel::HostOver();
  }
  __imp__sub_829FF500(ctx, base);
}

// A PRIVATE room in CUSTOM MATCH's list. No search finds it, so its row is written here: the pilots from the server's list, PRIVATE where
// other rooms have a word of their host's, and "not specified" for the conditions, which nobody is told. Choosing it asks for the password.
constexpr uint32_t kRoomSize = 0x12C, kRoomPilots = 0x60, kRoomHost = 0x64;
constexpr uint32_t kRoomSession = 0x30, kRoomNumber = 0x38;  // (no session, and here which of g_locked it is, from 1; 0 in other rooms)
void StoreLockedRoom(uint8_t* base, uint32_t room, const AcfaLockedMatch& m, uint32_t number) {
  constexpr uint32_t kRules = 0x94, kRulesText = kRules + 0x24, kNotSpecified = 0xFFFFFFFFu;
  base[room + kRoomNumber] = uint8_t(number >> 8);
  base[room + kRoomNumber + 1] = uint8_t(number);
  Store32(base, room + kRoomPilots, uint32_t(m.players));
  StoreName(base, room + kRoomHost, std::u16string(m.host.begin(), m.host.end()));
  Store32(base, room + kRules, 1);  // (not ranked)
  for (uint32_t at : {0x08, 0x10, 0x14, 0x18, 0x1C, 0x7C, 0x80, 0x84, 0x88}) Store32(base, room + kRules + at, kNotSpecified);
  Store32(base, room + kRules + 0x0C, uint32_t(m.max_players));
  if (const uint32_t text = Load32(base, room + kRulesText)) StoreName(base, text, u"PRIVATE");
}

// The host known by this address: its ping and its room as the server's list had them, and its pilot's name.
RowHost HostOf(uint32_t host) {
  RowHost found;
  found.name = tunnel::NameOf(host);
  const tunnel::Endpoint at = tunnel::Where(host);
  std::lock_guard<std::mutex> lock(g_targets_mutex);
  for (const Target& t : g_targets)
    if (at.ip && t.at == at) {
      found.ping = t.ping;
      found.room = t.id;
      break;
    }
  return found;
}

// A row of a list of rooms is about to be drawn: its text "Ping", which acfa_menu_patch.cpp put into the layout. (The rows share one dialog,
// so every row says its own, and in SYSTEM LINK nothing.)
constexpr uint32_t kListRow = 0x68, kListRooms = 0x1A4;  // (in the list: the dialog its rows are drawn with; its rooms, from and to)
uint32_t RoomOfRow(const uint8_t* base, uint32_t list, uint32_t number, uint32_t size) {
  const uint32_t from = Load32(base, list + kListRooms), to = Load32(base, list + kListRooms + 4);
  return from && to > from && number < (to - from) / size ? from + number * size : 0;
}
// A host's name that would run into the ping is drawn narrower, whole: the game's text painter has a scale for the width. (The row is drawn while
// its hook below runs, on that thread.)
struct NameColumn {
  const char16_t* text;  // the name's text in the row
  float width, free;     // its width in the layout, and as far as the ping leaves it free
};
constexpr NameColumn kSessionName{u"PlayerInfo", 340, 284}, kPartnerName{u"PlayerName", 377, 291};
thread_local uint32_t t_name_shape = 0;            // the name's text in the row being drawn
thread_local const NameColumn* t_column = nullptr;
thread_local bool t_drawing_name = false;
thread_local std::u16string t_whole_name;  // the name the row is to show
std::string Printable(const std::u16string& name) {
  std::string out;
  for (char16_t c : name) out += c >= 32 && c < 127 ? char(c) : '?';
  return out;
}
REX_HOOK_RAW(sub_824264A8) {
  t_drawing_name = t_name_shape && ctx.r3.u32 == t_name_shape;
  __imp__sub_824264A8(ctx, base);
  t_drawing_name = false;
}
float LoadFloat(const uint8_t* base, uint32_t a) { return std::bit_cast<float>(Load32(base, a)); }
REX_HOOK_RAW(sub_821CE428) {
  if (!t_drawing_name || !t_column) return __imp__sub_821CE428(ctx, base);
  constexpr uint32_t kScaleX = 0x10;
  static const uint32_t size = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x10);
  const uint32_t painter = ctx.r3.u32, rect = ctx.r4.u32, scale = Load32(base, painter + kScaleX);
  uint32_t text = ctx.r5.u32;
  std::u16string name;
  for (uint32_t c, i = 0; i < 64 && (c = Load16(base, text + i * 2)); ++i) name += char16_t(c);
  if (!name.empty() && name.size() < t_whole_name.size() && t_whole_name.starts_with(name)) {  // (the letters the game's record had no room for)
    static const uint32_t whole = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x80);
    name = t_whole_name.substr(0, 0x3F);
    for (uint32_t i = 0; i <= name.size(); ++i) {
      const char16_t c = i < name.size() ? name[i] : u'\0';
      base[whole + i * 2] = uint8_t(c >> 8);
      base[whole + i * 2 + 1] = uint8_t(c);
    }
    ctx.r5.u64 = text = whole;
  }
  auto width = [&] {
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.u64 = size;
    ctx.r4.u64 = painter;
    ctx.r5.u64 = text;
    sub_821CE268(ctx, base);
    return LoadFloat(base, size);
  };
  const float room = (LoadFloat(base, rect + 8) - LoadFloat(base, rect)) * t_column->free / t_column->width, wide = width();
  if (wide > room && room > 0) {
    Store32(base, painter + kScaleX, std::bit_cast<uint32_t>(std::bit_cast<float>(scale) * room / wide));
    static std::atomic<uint32_t> s_told{0};
    if (const uint32_t now = std::bit_cast<uint32_t>(wide); s_told.exchange(now) != now) {
      REXLOG_INFO("[acfa] online: list of rooms: '{}' is {:.1f} wide, drawn {:.1f}, free before the ping {:.1f}", Printable(name), wide, width(), room);
    }
  }
  __imp__sub_821CE428(ctx, base);
  Store32(base, painter + kScaleX, scale);
}

// Draws a row, with its name fitted.
template <typename Draw>
void DrawRow(PPCContext& ctx, uint8_t* base, bool online, const NameColumn& column, Draw draw) {
  if (online) {
    static std::mutex s_mutex;
    static std::map<const NameColumn*, uint32_t> s_names;
    uint32_t name;
    {
      std::lock_guard<std::mutex> lock(s_mutex);
      uint32_t& at = s_names[&column];
      if (!at) {
        at = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x20);
        StoreName(base, at, column.text);
      }
      name = at;
    }
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.u64 = ctx.r3.u32 + kListRow;
    ctx.r4.u64 = name;
    sub_82645970(ctx, base);
    constexpr uint32_t kShape = 0x10;
    t_name_shape = ctx.r3.u32 ? Load32(base, ctx.r3.u32 + kShape) : 0;
    t_column = &column;
  }
  draw(ctx, base);
  t_name_shape = 0;
  t_column = nullptr;
  t_whole_name.clear();
}

void ShowPing(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t row, bool online, const RowHost& host) {
  static const uint32_t name = [base] {
    const uint32_t at = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x10);
    StoreName(base, at, u"Ping");
    return at;
  }();
  static const uint32_t text = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x40);
  const std::string shown = !online ? "" : host.ping < 0 ? "-" : std::to_string(host.ping) + " ms";
  StoreName(base, text, std::u16string(shown.begin(), shown.end()));
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = list + kListRow;
  ctx.r4.u64 = name;
  ctx.r5.u64 = text;
  sub_82645D08(ctx, base);
  if (!online) return;
  std::lock_guard<std::mutex> lock(g_targets_mutex);
  const std::string line = "'" + Printable(host.name) + "' '" + shown + "'" + (host.room.empty() ? "" : " room " + host.room);
  if (std::string& last = g_rows_shown[row]; last != line) {
    last = line;
    ctx.r3.u64 = list + kListRow;
    ctx.r4.u64 = name;
    sub_82645970(ctx, base);
    REXLOG_INFO("[acfa] online: list of rooms, row {}: {}{}", row, line, ctx.r3.u32 ? "" : ", but the row has no place for the ping");
  }
}
REX_HOOK_RAW(sub_82446348) {
  const uint32_t list = ctx.r3.u32, row = ctx.r4.u32;
  if (const uint32_t room = RoomOfRow(base, list, row, kRoomSize)) {
    const bool online = g_online.load();
    RowHost shown;
    if (online) {
      const uint32_t session = Load32(base, room + kRoomSession), number = Load16(base, room + kRoomNumber);
      std::lock_guard<std::mutex> lock(g_targets_mutex);
      if (session) {
        constexpr uint32_t kHostAddress = 0x18;
        const auto known = g_host_rows.find(Load32(base, session + kHostAddress));
        if (known != g_host_rows.end()) shown = known->second;
      } else if (number && number <= g_locked_rows.size()) {
        shown = g_locked_rows[number - 1];
      }
      for (uint32_t i = 0; shown.name.size() == i && i < kMostNameLetters; ++i)
        if (const uint32_t c = Load16(base, room + kRoomHost + i * 2)) shown.name += char16_t(c);
    }
    ShowPing(ctx, base, list, row, online, shown);
    t_whole_name = shown.name;
  }
  DrawRow(ctx, base, g_online.load(), kSessionName, __imp__sub_82446348);
}

// The way to a PRIVATE room is open: enter it with the search for any room, which goes to that room alone.
void EnterLockedRoom(PPCContext& ctx, uint8_t* base) {
  REXLOG_INFO("[acfa] online: private: entering the room");
  sub_823A56A8(ctx, base);
}
void AskPassword(const AcfaLockedMatch& room, const std::string& server, const Step& enter, const std::string& error) {
  std::string about = error.empty() ? "" : error + " ";
  about += "The host of this private room has its password.";
  const bool up = AcfaKeyboardRequest(u"PASSWORD", std::u16string(about.begin(), about.end()), u"", 17,
                                      [room, server, enter](bool accepted, const std::u16string& typed) {
    if (!accepted) return;
    std::string password;
    for (char16_t c : typed) password += c < 128 ? char(c) : '?';
    std::thread([room, server, enter, password] {
      AcfaListedMatch found;
      const std::string why = AcfaServerUnlock(server, room.id, password, &found);
      if (!tunnel::IsOpen()) return;
      if (!why.empty()) {
        REXLOG_INFO("[acfa] online: private: {}", why);
        AskPassword(room, server, enter, why);
        return;
      }
      SetTargets({{found.at, found.id, room.ping}}, server, true);
      g_private = true;
      Ready(enter);
    }).detach();
  });
  if (!up) REXLOG_INFO("[acfa] online: private: another screen is up");
}

// The PRIVATE room of this number, from 1 (no id: there is none).
AcfaLockedMatch LockedRoom(uint32_t number, std::string* server) {
  std::lock_guard<std::mutex> lock(g_targets_mutex);
  *server = g_targets_server;
  return number && number <= g_locked.size() ? g_locked[number - 1] : AcfaLockedMatch{};
}

REX_HOOK_RAW(sub_823A37D0) {
  constexpr uint32_t kPagePages = 0x14, kPageSession = 0x18;
  const uint32_t page = ctx.r3.u32;
  uint32_t number = 0;
  if (g_online.load()) {
    const AcfaKeepRegisters keep(ctx);
    static const uint32_t room = REX_KERNEL_MEMORY()->SystemHeapAlloc(kRoomSize);
    ctx.r3.u64 = room;
    ctx.r4.u64 = Load32(base, page + kPagePages);
    sub_823A31D0(ctx, base);
    if (!Load32(base, room + kRoomSession)) number = Load16(base, room + kRoomNumber);
    ctx.r3.u64 = room;
    sub_829BB1B0(ctx, base);
  }
  std::string server;
  const AcfaLockedMatch chosen = LockedRoom(number, &server);
  if (chosen.id.empty()) {
    __imp__sub_823A37D0(ctx, base);
    return;
  }
  // (what the search for any room reads of the match menu's scene)
  static const uint32_t scene = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x60);
  Store32(base, scene + kScenePages, Load32(base, page + kPagePages));
  Store32(base, scene + kSceneSession, Load32(base, page + kPageSession));
  REXLOG_INFO("[acfa] online: private: room {} chosen", chosen.id);
  AskPassword(chosen, server, {EnterLockedRoom, scene}, "");
}

// What a search asks for. Written for Xbox Live, each condition is a lowest and a highest value under two names of the search's own, with no sign of
// comparison: Xbox Live compared them with the rooms'. A host that answers a search itself (as in SYSTEM LINK, and in ONLINE) compares only what has
// a sign, with what its room has under the same name, so every room met every condition. Here each gets the room's name and its sign: at least, at
// most. A condition on ANY (from 0 to the highest number) stays without. The kind of room (1 a versus room, 8 a partnership) must be the same.
void CompareConditions(uint8_t* base, uint32_t attributes) {
  constexpr uint32_t kFrom = 4, kTo = 8, kSize = 24, kValue = 8, kSign = 16;                 // (the list; one attribute: its name, type, value, sign)
  constexpr uint32_t kEqual = 1, kAtMost = 4, kAtLeast = 6, kHighest = 0x7FFFFFFF;
  constexpr uint32_t kKind = 0x1000001F;
  struct Pair { uint32_t lowest, room; };                                                    // (the highest is the name after the lowest)
  static constexpr Pair kPairs[] = {
      {0x1000001B, 0x1000000D}, {0x10000037, 0x1000003C}, {0x10000039, 0x1000003B}, {0x10000015, 0x1000000E}, {0x10000017, 0x10000010},
      {0x10000013, 0x1000000F}, {0x1000001D, 0x10000012}, {0x10000019, 0x10000011}, {0x10000045, 0x10000044}, {0x10000049, 0x10000048}};
  const uint32_t from = Load32(base, attributes + kFrom), to = Load32(base, attributes + kTo);
  auto find = [&](uint32_t name) {
    for (uint32_t at = from; at && at < to; at += kSize)
      if (Load32(base, at) == name) return at;
    return 0u;
  };
  if (const uint32_t kind = find(kKind)) Store32(base, kind + kSign, kEqual);
  for (const Pair& p : kPairs) {
    const uint32_t lowest = find(p.lowest), highest = find(p.lowest + 1);
    if (!lowest || !highest || (Load32(base, lowest + kValue) == 0 && Load32(base, highest + kValue) == kHighest)) continue;
    if (REXCVAR_GET(acfa_log_state))
      REXLOG_INFO("[acfa] online: the search asks for {} to {} of {:08X}", Load32(base, lowest + kValue), Load32(base, highest + kValue), p.room);
    Store32(base, lowest, p.room);
    Store32(base, lowest + kSign, kAtLeast);
    Store32(base, highest, p.room);
    Store32(base, highest + kSign, kAtMost);
  }
}
#define ACFA_SEARCH(function)                                  \
  REX_HOOK_RAW(function) {                                     \
    const uint32_t attributes = ctx.r4.u32;                    \
    __imp__##function(ctx, base);                              \
    if (g_online.load()) CompareConditions(base, attributes);  \
  }
ACFA_SEARCH(sub_8269EB78)
ACFA_SEARCH(sub_8269F188)
ACFA_SEARCH(sub_8268BAF8)
ACFA_SEARCH(sub_8268BF08)
#undef ACFA_SEARCH

// The rooms a search with conditions found, made ready for the list on the screen (search, out: 0x12C bytes a room) -> how many.
// Each came with the host's address in its session (the results are 0x60 bytes each, from search + 0x88 on).
constexpr uint32_t kResultSession = 0x30, kSessionHostAddress = 0x18;
REX_HOOK_RAW(sub_8269DE50) {
  constexpr uint32_t kFound = 0x88, kFoundSize = 0x60;
  constexpr uint32_t kForTheList = 0x82694FEC, kMostRooms = 50;  // (CUSTOM MATCH's list asks, not QUICK MATCH; what it has room for)
  const uint32_t caller = uint32_t(ctx.lr);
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
    const RowHost shown = HostOf(host);
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    g_host_rows[host] = shown;
  }
  if (caller != kForTheList) return;
  uint32_t rooms = ctx.r3.u32;
  {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    for (uint32_t i = 0; i < g_locked.size() && rooms < kMostRooms; ++i) StoreLockedRoom(base, out + rooms++ * kRoomSize, g_locked[i], i + 1);
  }
  REXLOG_INFO("[acfa] online: the list has {} rooms, {} of them private", rooms, rooms - ctx.r3.u32);
  ctx.r3.u64 = rooms;
}
// A search with conditions is over (search, r4: nothing was found). With PRIVATE rooms to show there is a list all the same, not the message
// that there is no room.
REX_HOOK_RAW(sub_8269D1F8) {
  constexpr uint32_t kWithList = 0x184;
  if (g_online.load() && Load32(base, ctx.r3.u32 + kWithList) && (ctx.r4.u32 & 0xFF)) {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    if (!g_locked.empty()) ctx.r4.u64 = 0;
  }
  __imp__sub_8269D1F8(ctx, base);
}
// COOPERATION's list, one room at a time (out, result).
REX_HOOK_RAW(sub_826917B8) {
  constexpr uint32_t kRoomHost = 0x7C, kRoomPilots = 0x17C;
  const uint32_t room = ctx.r3.u32, result = ctx.r4.u32;
  __imp__sub_826917B8(ctx, base);
  if (!g_online.load()) return;
  const uint32_t session = Load32(base, result + kResultSession);
  const uint32_t host = session ? Load32(base, session + kSessionHostAddress) : 0, pilots = session ? tunnel::PilotsOf(host) : 0;
  {
    const RowHost shown = session ? HostOf(host) : RowHost{};
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    g_partner_rows.push_back(shown);  // (a room's number in the list is its place among the found ones)
  }
  if (pilots == 0) return;
  Store32(base, room + kRoomPilots, pilots);
  StorePlainName(base, room + kRoomHost, tunnel::NameOf(host));
}

// COOPERATION's PRIVATE rooms. Its list is kept from the end of the search on; the rooms in it are 0x184 bytes, and each has its number
// among the found ones. A PRIVATE room has a number past all those. With the password, that room alone is searched for, without
// conditions, and then entered as the game enters a chosen room (sub_823699A8).
constexpr uint32_t kPartnerRoomSize = 0x184, kPartnerRoomNumber = 0x180, kPartnerRoomMission = 0x0C, kFirstLocked = 0x1000;
constexpr uint32_t kPartnerGame = 0x14, kPartnerPage = 0x28C, kPartnerMissions = 0x290, kPartnerSession = 0x2A0;  // (in the list's scene)
std::atomic<uint32_t> g_partner_scene{0};  // the search for the room whose password was typed goes on for this scene

void PushLockedPartnerRooms(PPCContext& ctx, uint8_t* base, uint32_t list) {
  constexpr uint32_t kText = 0x20, kHostName = 0x7C, kPilots = 0x17C, kNotSpecified = 0xFFFFFFFFu;
  std::vector<AcfaLockedMatch> locked;
  {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    locked = g_locked;
  }
  static const uint32_t room = REX_KERNEL_MEMORY()->SystemHeapAlloc(kPartnerRoomSize);
  for (uint32_t i = 0; i < locked.size(); ++i) {
    std::memset(base + room, 0, kPartnerRoomSize);
    ctx.r3.u64 = room;
    sub_826911E0(ctx, base);
    for (uint32_t at : {0x04, 0x08, 0x0C, 0x10, 0x14, 0x18}) Store32(base, room + at, kNotSpecified);
    if (const uint32_t text = Load32(base, room + kText)) StoreName(base, text, u"PRIVATE");
    StorePlainName(base, room + kHostName, std::u16string(locked[i].host.begin(), locked[i].host.end()));
    Store32(base, room + kPilots, uint32_t(locked[i].players));
    Store32(base, room + kPartnerRoomNumber, kFirstLocked + i);
    ctx.r3.u64 = list;
    ctx.r4.u64 = room;
    sub_8268D1B8(ctx, base);
    ctx.r3.u64 = room;
    sub_82690A98(ctx, base);
  }
  if (!locked.empty()) REXLOG_INFO("[acfa] online: PARTNERSHIP's list has {} private rooms", locked.size());
}
// The search is over, and the rooms of the one before are taken out of the list: the PRIVATE ones go in, and the game adds what it found.
REX_HOOK_RAW(sub_82449018) {
  constexpr uint32_t kForTheSearch = 0x8268C74C;
  const uint32_t caller = uint32_t(ctx.lr), list = ctx.r4.u32;
  __imp__sub_82449018(ctx, base);
  if (caller != kForTheSearch || !g_online.load()) return;
  {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    g_partner_rows.clear();
    g_rows_shown.clear();
  }
  const AcfaKeepRegisters keep(ctx);
  PushLockedPartnerRooms(ctx, base, list);
}
REX_HOOK_RAW(sub_824471A8) {
  constexpr uint32_t kHostName = 0x7C;
  const uint32_t list = ctx.r3.u32, row = ctx.r4.u32;
  if (const uint32_t room = RoomOfRow(base, list, row, kPartnerRoomSize)) {
    const bool online = g_online.load();
    RowHost shown;
    if (online) {
      const uint32_t number = Load32(base, room + kPartnerRoomNumber);
      std::lock_guard<std::mutex> lock(g_targets_mutex);
      if (number >= kFirstLocked) {
        if (number - kFirstLocked < g_locked_rows.size()) shown = g_locked_rows[number - kFirstLocked];
      } else if (number < g_partner_rows.size()) {
        shown = g_partner_rows[number];
      }
      for (char16_t& c : shown.name) c = c < 128 ? c : u'?';  // (as StorePlainName has it)
      for (uint32_t i = 0; shown.name.size() == i && i < kMostNameLetters; ++i)
        if (const uint8_t c = base[room + kHostName + i]) shown.name += char16_t(c);
    }
    ShowPing(ctx, base, list, row, online, shown);
    t_whole_name = shown.name;
  }
  DrawRow(ctx, base, g_online.load(), kPartnerName, __imp__sub_824471A8);
}
// (no mission is told of a PRIVATE room: its row is not greyed as one this player has not got to yet)
REX_HOOK_RAW(sub_826905F8) {
  constexpr uint32_t kForTheRow = 0x8244735C;
  if (uint32_t(ctx.lr) == kForTheRow && ctx.r4.s32 == -1) ctx.r3.u64 = 1;
  else __imp__sub_826905F8(ctx, base);
}

void EnterPartnerRoom(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kFoundRooms = 0x1C4, kChoice = 0x200, kLobbyConditions = 0xB0C;
  const uint32_t scene = ctx.r3.u32, session = Load32(base, scene + kPartnerSession);
  const uint32_t room = Load32(base, session + kFoundRooms), end = Load32(base, session + kFoundRooms + 4);
  if (!room || room == end) {
    AcfaOnlineNotice("The host's game could not be reached.");
    return;
  }
  const uint32_t mission = Load32(base, room + kPartnerRoomMission);
  ctx.r3.u64 = scene + kPartnerMissions;
  ctx.r4.u64 = mission;
  __imp__sub_826905F8(ctx, base);
  if ((ctx.r3.u32 & 0xFF) == 0) {
    AcfaOnlineNotice("The room is for a mission you do not have yet.");
    return;
  }
  ctx.r3.u64 = session + kChoice;
  if (mission == 0xFFFFFFFFu) {
    ctx.r4.u64 = Load32(base, room + 0x08);
    sub_8268D7E0(ctx, base);
  } else {
    ctx.r4.u64 = mission;
    ctx.r5.u64 = Load32(base, room + 0x68);
    sub_8268D820(ctx, base);
  }
  ctx.r3.u64 = Load32(base, scene + kPartnerGame) + kLobbyConditions;
  ctx.r4.u64 = room;
  sub_826907A0(ctx, base);
  ctx.r3.u64 = session;
  ctx.r4.u64 = Load32(base, room + kPartnerRoomNumber);
  sub_826901E0(ctx, base);
  REXLOG_INFO("[acfa] online: private: entering the partner's room: {}", (ctx.r3.u32 & 0xFF) ? "yes" : "no");
}
void SearchPartnerRoom(PPCContext& ctx, uint8_t* base) {
  constexpr uint32_t kConditionsAt = 0xA9C, kConditionsSize = 0x70, kLive = 0xB74;
  const uint32_t scene = ctx.r3.u32, game = Load32(base, scene + kPartnerGame), conditions = game + kConditionsAt;
  uint8_t chosen[kConditionsSize];  // (the player's own conditions stay for the next search)
  std::memcpy(chosen, base + conditions, sizeof chosen);
  sub_82369F20(ctx, base);
  ctx.r3.u64 = Load32(base, scene + kPartnerSession);
  ctx.r4.u64 = conditions;
  ctx.r5.u64 = base[game + kLive];
  g_partner_scene = scene;
  sub_8268FFB0(ctx, base);
  const bool searching = ctx.r3.u32 != 0;
  std::memcpy(base + conditions, chosen, sizeof chosen);
  REXLOG_INFO("[acfa] online: private: looking for the partner's room: {}", searching ? "yes" : "no");
  if (searching) return;
  g_partner_scene = 0;
  AcfaOnlineNotice("The room could not be searched for. Choose it again.");
}
// The co-op search is over (search, r4: nothing was found). As in the versus modes: with PRIVATE rooms to show there is a list, not the
// message that there is no room. (Not for the search for the one room whose password was typed.)
REX_HOOK_RAW(sub_8268C6F0) {
  if (g_online.load() && !g_partner_scene.load() && (ctx.r4.u32 & 0xFF)) {
    std::lock_guard<std::mutex> lock(g_targets_mutex);
    if (!g_locked.empty()) ctx.r4.u64 = 0;
  }
  __imp__sub_8268C6F0(ctx, base);
  if (const uint32_t scene = g_partner_scene.exchange(0); scene && g_online.load()) Ready({EnterPartnerRoom, scene});
}
REX_HOOK_RAW(sub_823699A8) {
  const uint32_t scene = ctx.r3.u32;
  uint32_t number = 0;
  if (g_online.load()) {
    const AcfaKeepRegisters keep(ctx);
    ctx.r3.u64 = Load32(base, scene + kPartnerPage);
    sub_82446670(ctx, base);
    number = Load32(base, ctx.r3.u32 + kPartnerRoomNumber);
  }
  std::string server;
  const AcfaLockedMatch chosen = LockedRoom(number >= kFirstLocked ? number - kFirstLocked + 1 : 0, &server);
  if (chosen.id.empty()) {
    __imp__sub_823699A8(ctx, base);
    return;
  }
  REXLOG_INFO("[acfa] online: private: room {} chosen", chosen.id);
  AskPassword(chosen, server, {SearchPartnerRoom, scene}, "");
}

// INVITE opened the console's friends list. What a friend needs here is said instead.
void Invite() {
  Hosting hosting;
  {
    std::lock_guard<std::mutex> lock(g_hosting_mutex);
    hosting = g_hosting;
  }
  std::string how;
  if (hosting.port == 0) how = "Friends find this room with CUSTOM MATCH,\non the server you joined it through.";
  else if (const std::string password = AcfaServerRoomPassword(); !password.empty())
    how = "Friends find this room with CUSTOM MATCH on\n" + hosting.server + ".\nIts password is  " + password;
  else if (hosting.server.empty()) how = "No matchmaking server is set:\nnobody can join this room.";
  else how = "Friends find this room with CUSTOM MATCH on\n" + hosting.server + ".";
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
uint32_t AcfaOnlineAddressOf(const uint8_t* base, uint32_t player) {
  const uint32_t record = player ? Load32(base, player) : 0, address = record ? Load32(base, record + kPlayerAddress) : 0;
  return address == tunnel::LocalAddress() ? 0 : address;
}
std::string AcfaOnlinePilotOf(const uint8_t* base, uint32_t player) {
  std::string name;
  if (const uint32_t address = AcfaOnlineAddressOf(base, player))
    for (char16_t c : tunnel::NameOf(address)) name += c < 128 ? char(c) : '?';
  return name;
}
// SHOW GAMER CARD opened the console's page of a player: here it is the pilot's record on the server. The console's page was also where a
// player was muted: so is this one.
REX_HOOK_RAW(sub_829BB9E8) {
  const uint32_t player = Load32(base, ctx.r3.u32), address = player ? Load32(base, player + kPlayerAddress) : 0;
  if (!g_online.load()) {
    __imp__sub_829BB9E8(ctx, base);
    return;
  }
  const std::string other = AcfaOnlinePilotOf(base, ctx.r3.u32);
  ctx.r3.u64 = 0;
  std::string name;
  for (char16_t c : tunnel::NameOf(address)) name += c < 128 ? char(c) : '?';
  const std::string server = LoadSettings().server;
  if (name.empty() || server.empty()) {
    AcfaOnlineNotice("A pilot's record is kept by a matchmaking server, and none is set.");
    return;
  }
  std::thread([name, other, server] {
    AcfaPilotStats stats;
    stats.total.name = name;
    const std::string error = AcfaServerPilot(server, name, &stats);
    stats.mute = other;
    AcfaPilotRequest(std::move(stats), error, [](int) {});
  }).detach();
}

// The versus match's judge (its object; every frame of the battle), for the multiplayer tests (acfa_log_state): the pilots' objects are at
// +0x0C on, their number at +0x5C, and a pilot's virtual method +0x5C answers the AP left (what the game itself asks for the results:
// sub_826C9F08, sub_826CA028). Every change is told, at most twice a second and always the last: "state: match AP <pilot 0> <pilot 1>", as
// in Armored Core 4. The tests see by it that shots decided the match, on both copies. Only read, and only with the setting.
// And five times a second what tools\pad_duel.ps1 flies by: "sight: <metres> <degrees>", where the other pilot (of several, the nearest still flying)
// is for this copy's own (the first): a pilot's axes are at +0x10 (left), +0x20 (up) and +0x30 (backward), the place at +0x40. In a TEAM MATCH that is
// the nearest enemy, and each partner still flying follows: " partner <metres> <degrees>".
// And what is played, once a match and when it changes: "state: match rules BATTLE ROYALE|TEAM MATCH, ALL ENEMIES|LEADER, SURVIVAL|RESPAWNING, LIMITED|UNLIMITED BULLETS, sides
// <the side of each place>, slots <this copy's slot of each place>, own place <n>": a side is 0 (none), 1 or 2, with an L for its leader. The places are the
// same on every copy, the slots (the order of the AP) are not. The judge has it at +0x166 (its first byte 1: battle royale), +0x16C (1: leader), +0x178
// (1: respawning), +0x180 (a byte for each slot: its side), +0x18C and +0x190 (the slots of the two leaders); the match it is in (at -0xBC) has
// the BULLETS at +0x7E0 (1: unlimited), as it gives them to each AC (sub_823DACB0).
REX_EXTERN(__imp__sub_826CADD0);
static std::atomic<bool> g_rules_untold{true};  // (of the match that has begun)
REX_HOOK_RAW(sub_826CADD0) {
  const uint32_t judge = ctx.r3.u32;
  {
    // (+4: the match's time, from 0. On a copy that joined, the host sets it, and it steps back a little now and then: only a time near 0
    // is another match)
    static float s_time = 0.0f;
    const uint32_t w = Load32(base, judge + 4);
    float now;
    std::memcpy(&now, &w, 4);
    if (now < 1.0f && s_time >= 1.0f) {
      g_shots = {};
      g_rules_untold = true;
      if (REXCVAR_GET(acfa_log_state)) REXLOG_INFO("[acfa] state: a match begins, the shots are counted from 0");
    }
    s_time = now;
  }
  __imp__sub_826CADD0(ctx, base);
  if (const uint32_t n = Load32(base, judge + 0x5C); n >= 2 && n <= 8) {  // (what a host tells the server: AcfaServerListRoom)
    const int64_t now = Milliseconds();
    if (now - g_battle_at.load() > 5000) ++g_battle;  // (a pause this long is the way from one match to the next)
    g_battle_pilots = n;
    g_battle_at = now;
  }
  AcfaWatchMatch(ctx, base, judge);
  if (!REXCVAR_GET(acfa_log_state)) return;
  const AcfaKeepRegisters keep(ctx);
  const uint32_t pilots = Load32(base, judge + 0x5C);
  const bool teams = base[judge + 0x166] != 1;
  auto side = [&](uint32_t slot) { return teams ? base[judge + 0x180 + slot] : uint8_t(0); };
  if (uint32_t own = 0; pilots >= 2 && pilots <= 8) {
    static std::string s_rules;
    const bool leader = teams && Load32(base, judge + 0x16C) == 1;
    std::string sides, order;
    for (const uint32_t slot : AcfaWatchSlots(base, pilots, &own)) {
      const bool leads = leader && (Load32(base, judge + 0x18C) == slot || Load32(base, judge + 0x190) == slot);
      sides += fmt::format(" {}{}", side(slot), leads ? "L" : "");
      order += fmt::format(" {}", slot);
    }
    const std::string rules = fmt::format("{}, {}, {}, {} BULLETS, sides{}, slots{}, own place {}", teams ? "TEAM MATCH" : "BATTLE ROYALE", leader ? "LEADER" : "ALL ENEMIES",
                                          Load32(base, judge + 0x178) == 1 ? "RESPAWNING" : "SURVIVAL",
                                          Load32(base, judge - 0xBC + 0x7E0) == 1 ? "UNLIMITED" : "LIMITED", sides, order, own);
    if (g_rules_untold.exchange(false)) s_rules.clear();
    if (!order.empty() && rules != s_rules) {
      s_rules = rules;
      REXLOG_INFO("[acfa] state: match rules {}", rules);
    }
  }
  std::string line;
  bool down = false;
  std::vector<int32_t> left;
  if (pilots >= 2 && pilots <= 8) {
    for (uint32_t i = 0; i < pilots; ++i) {
      const uint32_t pilot = Load32(base, judge + 0x0C + 4 * i);
      if (pilot < 0x40000000u || pilot >= 0xE0000000u) break;
      const uint32_t table = Load32(base, pilot);
      if (table < 0x82000000u || table >= 0x83000000u) break;
      const uint32_t method = Load32(base, table + 0x5C);
      PPCFunc* const ap_left = method >= 0x82000000u && method < 0x83000000u ? REX_KERNEL_STATE()->function_dispatcher()->GetFunction(method) : nullptr;
      if (!ap_left) break;
      ctx.r3.u64 = pilot;
      ap_left(ctx, base);
      const int32_t ap = ctx.r3.s32;
      down = down || ap <= 0;
      left.push_back(ap);
      line += fmt::format(" {}", ap);
    }
  }
  ctx = keep.saved;
  static std::chrono::steady_clock::time_point s_sight{};
  if (left.size() == pilots && left[0] > 0 && std::chrono::steady_clock::now() - s_sight >= std::chrono::milliseconds(200)) {
    auto number = [&](uint32_t a) { const uint32_t w = Load32(base, a); float f; std::memcpy(&f, &w, 4); return f; };
    const uint32_t me = Load32(base, judge + 0x0C);
    uint32_t other = pilots == 2 ? Load32(base, judge + 0x10) : 0;
    float nearest = 0.0f;
    std::vector<uint32_t> partners;
    for (uint32_t i = 1; pilots > 2 && i < pilots; ++i) {
      if (left[i] <= 0) continue;
      const uint32_t p = Load32(base, judge + 0x0C + 4 * i);
      if (side(i) && side(i) == side(0)) {
        partners.push_back(p);
        continue;
      }
      const float x = number(p + 0x40) - number(me + 0x40), z = number(p + 0x48) - number(me + 0x48), away = x * x + z * z;
      if (!other || away < nearest) other = p, nearest = away;
    }
    s_sight = std::chrono::steady_clock::now();
    auto seen = [&](uint32_t p) {
      const float dx = number(p + 0x40) - number(me + 0x40), dz = number(p + 0x48) - number(me + 0x48);
      const float right = -(dx * number(me + 0x10) + dz * number(me + 0x18)), ahead = -(dx * number(me + 0x30) + dz * number(me + 0x38));
      return fmt::format("{:.0f} {:.0f}", std::sqrt(dx * dx + dz * dz), std::atan2(right, ahead) * 57.29578f);
    };
    if (other) {  // (none: this copy's pilot is the last)
      std::string beside;
      for (const uint32_t p : partners) beside += " partner " + seen(p);
      REXLOG_INFO("[acfa] sight: {}{}", seen(other), beside);
    }
  }
  static std::string s_last;
  static std::chrono::steady_clock::time_point s_told{};
  const auto now = std::chrono::steady_clock::now();
  if (line.empty() || line == s_last || (!down && now - s_told < std::chrono::milliseconds(500))) return;
  s_last = line;
  s_told = now;
  REXLOG_INFO("[acfa] state: match AP{}", line);
}

// SHOTS: the game's display is given each weapon of the AC on show every frame (sub_822752F0: the AC; sub_824771F8: a weapon, its place at
// +0x69, its rounds left at +0x14 and the most it holds at +0x1C). A round less is a round fired. After its own AC is down the display can
// show another pilot's, which does not count; nor does a weapon that takes the place of one thrown away.
REX_EXTERN(__imp__sub_822752F0);
REX_HOOK_RAW(sub_822752F0) {
  g_shots.on_show = ctx.r3.u32;
  __imp__sub_822752F0(ctx, base);
}
REX_EXTERN(__imp__sub_824771F8);
REX_HOOK_RAW(sub_824771F8) {
  const uint32_t weapon = ctx.r4.u32;
  if (!g_shots.own) g_shots.own = g_shots.on_show;
  if (g_shots.own == g_shots.on_show) {
    ShotsFired::Weapon& w = g_shots.weapons[base[weapon + 0x69] & 31];
    const int32_t left = int32_t(Load32(base, weapon + 0x14)), most = int32_t(Load32(base, weapon + 0x1C));
    if (w.known && w.most == most && left < w.left) {
      g_shots.fired += uint32_t(w.left - left);
      if (REXCVAR_GET(acfa_log_state))
        REXLOG_INFO("[acfa] state: shot {} (weapon {}: {} left, before {}; of {}, {} and {})", g_shots.fired, base[weapon + 0x69], left, w.left, most,
                    Load32(base, weapon + 0x18), Load32(base, weapon + 0x20));
    }
    w = {true, left, most};
  }
  __imp__sub_824771F8(ctx, base);
}

// PARTS and SCHEMATIC: the match has a record for each pilot (sub_826C8078 reads it): the AC's name at +0x40 and the AC at +0xA0, from which
// the game puts one together. Each kind of part then has its place in it (sub_82486258), with the part's name at +0x10.
REX_EXTERN(sub_82486BB0);
REX_EXTERN(sub_82489288);
REX_EXTERN(sub_82486258);
void WhatWasFlown(PPCContext& ctx, uint8_t* base, uint32_t match, uint32_t pilot, AcfaMatchResult* out) {
  constexpr uint32_t kPilots = 0x24C, kPilotSize = 0x1EC8, kAcName = 0x40, kNoAc = 0x80, kAc = 0xA0;
  constexpr uint32_t kKinds = 0x82CD2210, kKindCount = 0x27, kParts = 0x28;
  const uint32_t record = match + kPilots + pilot * kPilotSize;
  if (base[record + kNoAc]) return;
  for (uint32_t i = 0; i < 23; ++i) {
    const uint16_t c = Load16(base, record + kAcName + 2 * i);
    if (!c) break;
    out->schematic.push_back(c >= 32 && c < 127 ? char(c) : '?');
  }
  static uint32_t ac = 0;
  if (!ac) ac = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x800);
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = ac;
  sub_82486BB0(ctx, base);
  ctx = keep.saved;
  ctx.r3.u64 = ac;
  ctx.r4.u64 = record + kAc;
  sub_82489288(ctx, base);
  for (uint32_t i = 0; i < kKindCount; ++i) {
    ctx = keep.saved;
    ctx.r3.u64 = ac + kParts;
    ctx.r4.u64 = base[kKinds + i];
    sub_82486258(ctx, base);
    const uint32_t part = Load32(base, ctx.r3.u32 + 4);
    if (!part) continue;
    std::string name;
    for (uint32_t n = 0; n < 32 && base[part + 0x10 + n]; ++n) name.push_back(char(base[part + 0x10 + n]));
    // (one of a kind on both sides is one part used, in this match)
    if (!name.empty() && std::find(out->parts.begin(), out->parts.end(), name) == out->parts.end()) out->parts.push_back(std::move(name));
  }
}

// What the MATCH RESULTS screen (scene +0x409E4) shows: the number of pilots, the match's time, and a record for each.
REX_HOOK_RAW(sub_823A7268) {
  constexpr uint32_t kResultsScene = 0x409E4, kPilots = 0x720, kSeconds = 0x724, kRecords = 0x780, kRecordSize = 0x1D8;
  constexpr uint32_t kOutcome = 0x04, kAp = 0x68, kDeaths = 0x178, kKills = 0x17C;
  constexpr uint32_t kMembers = 0x58 + 0x424;                          // in the scene: its session object's members
  constexpr uint32_t kMemberFlags = 0x36, kMemberIsLocal = 0x2000;
  const uint32_t scene = ctx.r3.u32, match = ctx.r5.u32;
  __imp__sub_823A7268(ctx, base);
  const bool online = g_online.load();
  if (!online && !REXCVAR_GET(acfa_log_state)) {
    REXLOG_INFO("[acfa] match over (SYSTEM LINK or split screen: nothing reported)");
    return;
  }
  const uint32_t results = Load32(base, scene + kResultsScene), pilots = Load32(base, results + kPilots);
  if (pilots < 2 || pilots > 8) {
    if (!online) REXLOG_INFO("[acfa] match over (SYSTEM LINK or split screen: nothing reported)");
    return;
  }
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
    mine.shots = g_shots.fired;
    std::string seen;
    for (uint32_t k = 0; k < pilots; ++k) {
      if (k == i) continue;
      const uint32_t other = results + kRecords + k * kRecordSize, their = Load32(base, other + kOutcome);
      mine.others.push_back({their == 0 ? "win" : their == 2 ? "draw" : "loss", uint32_t(std::clamp(int32_t(Load32(base, other + kAp)), 0, 999999))});
      seen += fmt::format("{}{} {}", seen.empty() ? "" : ", ", mine.others.back().first, mine.others.back().second);
    }
    REXLOG_INFO("[acfa] match over: the others: {}", seen);
    ctx = keep.saved;
    WhatWasFlown(ctx, base, match, i, &mine);
    std::vector<AcfaWatchedResult> ends;
    for (uint32_t k = 0; k < pilots; ++k) {
      const uint32_t one = results + kRecords + k * kRecordSize;
      ends.push_back({Load32(base, one + kOutcome), std::clamp(int32_t(Load32(base, one + kAp)), 0, 999999)});
    }
    mine.watched = AcfaWatchOver(base, ends, mine.seconds, match, i);
    std::string parts;
    for (const std::string& p : mine.parts) parts += (parts.empty() ? "" : ", ") + p;
    REXLOG_INFO("[acfa] match over: flown '{}', {} shots, {} parts: {}", mine.schematic, mine.shots, mine.parts.size(), parts);
    if (!online) {  // (acfa_log_state: the multiplayer tests read the result of a SYSTEM LINK match too)
      REXLOG_INFO("[acfa] match over (SYSTEM LINK or split screen: nothing reported): pilot {} of {}: {}, AP {}, kills {}, deaths {}, {} s", i + 1,
                  pilots, mine.outcome, mine.ap, mine.kills, mine.deaths, mine.seconds);
      return;
    }
    REXLOG_INFO("[acfa] online: match over: pilot {} of {}: {}, AP {}, kills {}, deaths {}, {} s", i + 1, pilots, mine.outcome, mine.ap, mine.kills,
                mine.deaths, mine.seconds);
    AcfaServerReport(mine);
    if (g_ranked.load()) AcfaOnlineNotice("This ranked match is over.\nFor the next one, leave the lobby and choose RANKED MATCH again.");
    return;
  }
  REXLOG_INFO("[acfa] online: match over: this copy's own record was not found, nothing reported");
}

