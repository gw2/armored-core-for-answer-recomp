// Armored Core For Answer - the matchmaking and leaderboard server's client (HTTP and JSON through WinINet).
//
// The server is the Armored Core 4 port's (server/ac4_server.py in its repository), which keeps a list and a ranking for each game;
// this port's are "acfa". A room is listed for as long as its host answers searches, with the number of pilots in it, and is
// hidden while it is full or a match is on. It stays the same listing for several matches ("rematch"): the server sorts the results
// it is sent into rounds.

#include "acfa_match_server.h"

#include <windows.h>
#include <wininet.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "acfa_online.h"
#include "acfa_userdata.h"

REXCVAR_DEFINE_STRING(acfa_online_name, "", "ACFA", "ONLINE: the name the matchmaking server knows this player by (1 to 24 letters, digits, space . _ -; empty: the pilot's name)");

namespace {

constexpr const char* kGame = "acfa";
constexpr const char* kProtocol = "1";  // both sides of a match must run the same one: rooms are found by it

struct Reply {
  int status = 0;  // 0: no answer
  std::string body;
};

std::string Base(std::string s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '/')) s.pop_back();
  s.erase(0, s.find_first_not_of(' '));
  if (!s.empty() && s.find("://") == std::string::npos) s = "http://" + s;
  return s;
}

Reply Http(const std::string& method, const std::string& server, const std::string& path, const std::string& key, const std::string& body) {
  Reply reply;
  const std::string base = Base(server);
  URL_COMPONENTSA url{};
  char host[256] = {}, rest[256] = {};
  url.dwStructSize = sizeof url;
  url.lpszHostName = host;
  url.dwHostNameLength = sizeof host;
  url.lpszUrlPath = rest;
  url.dwUrlPathLength = sizeof rest;
  if (base.empty() || !InternetCrackUrlA(base.c_str(), 0, 0, &url)) return reply;
  HINTERNET net = InternetOpenA("acfa", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
  if (!net) return reply;
  DWORD timeout = 5000;
  InternetSetOptionA(net, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof timeout);
  InternetSetOptionA(net, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof timeout);
  InternetSetOptionA(net, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof timeout);
  const DWORD secure = url.nScheme == INTERNET_SCHEME_HTTPS ? INTERNET_FLAG_SECURE : 0;
  if (HINTERNET connection = InternetConnectA(net, host, url.nPort, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0)) {
    const std::string full = std::string(rest) + path;
    if (HINTERNET request = HttpOpenRequestA(connection, method.c_str(), full.c_str(), nullptr, nullptr, nullptr,
                                             INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | secure, 0)) {
      std::string headers = "Content-Type: application/json\r\n";
      if (!key.empty()) headers += "X-Key: " + key + "\r\n";
      if (HttpSendRequestA(request, headers.c_str(), DWORD(headers.size()), body.empty() ? nullptr : const_cast<char*>(body.data()),
                           DWORD(body.size()))) {
        DWORD code = 0, length = sizeof code;
        HttpQueryInfoA(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &length, nullptr);
        reply.status = int(code);
        char buffer[2048];
        DWORD n = 0;
        while (reply.body.size() < 65536 && InternetReadFile(request, buffer, sizeof buffer, &n) && n) reply.body.append(buffer, n);
      }
      InternetCloseHandle(request);
    }
    InternetCloseHandle(connection);
  }
  InternetCloseHandle(net);
  return reply;
}

// The value of "key" in the JSON text (a string without escapes or a number); empty if there is none. The server strips everything
// that would need an escape from the texts it passes on.
std::string Value(const std::string& json, const std::string& key) {
  const std::string quoted = "\"" + key + "\"";
  size_t i = json.find(quoted);
  if (i == std::string::npos) return "";
  i += quoted.size();
  while (i < json.size() && (json[i] == ' ' || json[i] == ':')) ++i;
  std::string v;
  if (i < json.size() && json[i] == '"') {
    for (++i; i < json.size() && json[i] != '"'; ++i) v.push_back(json[i]);
  } else {
    for (; i < json.size() && (isalnum(uint8_t(json[i])) || json[i] == '-' || json[i] == '.'); ++i) v.push_back(json[i]);
  }
  return v;
}
int Number(const std::string& json, const std::string& key) { return std::atoi(Value(json, key).c_str()); }

std::string Trouble(const Reply& r) {
  if (r.status == 0) return "The server did not answer";
  const std::string why = Value(r.body, "error");
  return "The server answered " + std::to_string(r.status) + (why.empty() ? "" : " (" + why + ")");
}

// The flat objects of a JSON array.
std::vector<std::string> Objects(const std::string& json, size_t from, size_t most) {
  std::vector<std::string> out;
  for (size_t i = from; (i = json.find('{', i)) != std::string::npos && out.size() < most;) {
    const size_t end = json.find('}', i);
    if (end == std::string::npos) break;
    out.push_back(json.substr(i, end - i + 1));
    i = end + 1;
  }
  return out;
}

void ReadTotals(const std::string& json, AcfaBoardRow* row) {
  row->rating = Number(json, "rating");
  row->battles = Number(json, "battles");
  row->wins = Number(json, "wins");
  row->losses = Number(json, "losses");
  row->draws = Number(json, "draws");
  row->kills = Number(json, "kills");
  row->deaths = Number(json, "deaths");
  row->seconds = Number(json, "seconds");
  row->best_ap = Number(json, "best_ap");
}

std::mutex g_pilot_mutex;
std::string g_pilot;  // the pilot's name in the game

// This player's key on the server: registered on first use, kept in online_key.txt next to the saves, for that server.
std::string PlayerKey(const std::string& server, std::string* error) {
  static std::mutex mutex;
  std::lock_guard<std::mutex> lock(mutex);
  const std::string base = Base(server);
  const std::filesystem::path root = AcfaPlayerFolder();
  const std::filesystem::path file = root.empty() ? std::filesystem::path() : root / "online_key.txt";
  std::string kept_for, key, line;
  if (!file.empty()) {
    std::ifstream in(file);
    while (std::getline(in, line)) {
      if (line.rfind("server=", 0) == 0) kept_for = line.substr(7);
      else if (line.rfind("key=", 0) == 0) key = line.substr(4);
    }
  }
  if (!key.empty() && kept_for == base) return key;
  std::string name, wanted = REXCVAR_GET(acfa_online_name);
  if (wanted.empty()) {
    std::lock_guard<std::mutex> pilot(g_pilot_mutex);
    wanted = g_pilot;
  }
  for (char c : wanted)
    if (isalnum(uint8_t(c)) || c == ' ' || c == '.' || c == '_' || c == '-') name.push_back(c);
  if (name.find_first_not_of(' ') == std::string::npos) name = "Pilot";
  const Reply r = Http("POST", base, "/v1/players", "", "{\"name\": \"" + name.substr(0, 24) + "\"}");
  key = Value(r.body, "key");
  if (r.status != 201 || key.empty()) {
    if (error) *error = Trouble(r);
    return "";
  }
  if (!file.empty()) {
    std::ofstream out(file, std::ios::trunc);
    out << "server=" << base << "\nkey=" << key << "\n";
  }
  REXLOG_INFO("[acfa] server: registered with {} as '{}'", base, name);
  return key;
}

// The server does not know this player's key (its data was reset): the next PlayerKey registers again.
void ForgetKey() {
  const std::filesystem::path root = AcfaPlayerFolder();
  std::error_code ec;
  if (!root.empty()) std::filesystem::remove(root / "online_key.txt", ec);
}

// A request with this player's key, which is left in *key. A key the server does not know any more is replaced and the request
// made once more. Status 0 and *error set: there is no key to be had.
Reply WithKey(const std::string& method, const std::string& server, const std::string& path, const std::string& body, std::string* key,
              std::string* error) {
  *key = PlayerKey(server, error);
  if (key->empty()) return {};
  Reply r = Http(method, server, path, *key, body);
  if (r.status != 401) return r;
  REXLOG_INFO("[acfa] server: {} does not know this player any more: registering again", server);
  ForgetKey();
  *key = PlayerKey(server, error);
  return key->empty() ? Reply{} : Http(method, server, path, *key, body);
}

// The room this copy is in, as the server knows it.
struct Room {
  std::string server, key, id;
};
std::mutex g_room_mutex;
Room g_room;
int g_listing = 0;  // which ListRoom is the latest (0: none)

}  // namespace

void AcfaServerPilotName(const std::string& name) {
  std::lock_guard<std::mutex> lock(g_pilot_mutex);
  g_pilot = name;
}

std::string AcfaServerMatches(const std::string& server, std::vector<AcfaListedMatch>* out) {
  std::string key, error;  // (the list is for registered players only: it has the hosts' addresses)
  const Reply r = WithKey("GET", server, std::string("/v1/matches?game=") + kGame + "&version=" + kProtocol, "", &key, &error);
  if (key.empty()) return error;
  if (r.status != 200) return Trouble(r);
  for (const std::string& o : Objects(r.body, 0, 50)) {
    AcfaListedMatch m;
    m.id = Value(o, "id");
    m.host = Value(o, "host");
    m.port = Number(o, "port");
    if (!m.id.empty() && !m.host.empty() && m.port >= 1 && m.port <= 65535) out->push_back(std::move(m));
  }
  return "";
}

std::string AcfaServerBoard(const std::string& server, std::vector<AcfaBoardRow>* out) {
  const Reply r = Http("GET", server, std::string("/v1/leaderboard?limit=100&game=") + kGame, "", "");
  if (r.status != 200) return Trouble(r);
  for (const std::string& o : Objects(r.body, 0, 100)) {
    AcfaBoardRow row;
    row.name = Value(o, "name");
    if (row.name.empty()) continue;
    row.rank = Number(o, "rank");
    ReadTotals(o, &row);
    out->push_back(std::move(row));
  }
  return "";
}

std::string AcfaServerPilot(const std::string& server, const std::string& name, AcfaPilotStats* out) {
  std::string path = "/v1/pilots/";
  for (char c : name) path += c == ' ' ? std::string("%20") : std::string(1, c);  // (a name is letters, digits, space . _ -)
  const Reply r = Http("GET", server, path + "?limit=4&game=" + kGame, "", "");
  if (r.status == 404) return "This pilot has no record on the server yet";
  if (r.status != 200) return Trouble(r);
  const size_t recent = r.body.find("\"recent\"");
  ReadTotals(r.body.substr(0, recent), &out->total);
  if (recent == std::string::npos) return "";
  for (const std::string& o : Objects(r.body, recent, 4)) {
    AcfaPilotMatch m;
    m.opponent = Value(o, "opponent");
    m.outcome = Value(o, "outcome");
    m.kills = Number(o, "kills");
    m.deaths = Number(o, "deaths");
    m.seconds = Number(o, "seconds");
    m.ap = Number(o, "ap");
    out->recent.push_back(std::move(m));
  }
  return "";
}

void AcfaServerListRoom(const std::string& server, int port, std::function<AcfaRoomState()> look) {
  static int last = 0;
  int mine;
  {
    std::lock_guard<std::mutex> lock(g_room_mutex);
    g_room = {};
    mine = g_listing = ++last;
  }
  std::thread([server, port, look = std::move(look), mine] {
    auto current = [mine] {
      std::lock_guard<std::mutex> lock(g_room_mutex);
      return g_listing == mine;
    };
    constexpr int kTicks = 40;  // of half a second: how often a listing is renewed, or a failed one tried again
    bool told_player = false;
    auto failed = [&](const std::string& why) {
      REXLOG_INFO("[acfa] server: room not listed: {}", why);
      if (!told_player) AcfaOnlineNotice("Your room is not on the server's list.\n" + why + ".\nTrying again every 20 seconds. Others can still join by address.");
      told_player = true;
      for (int i = 0; i < kTicks && current(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(500));
    };
    while (current()) {
      AcfaRoomState room = look();
      std::string key, error;
      const Reply r = WithKey("POST", server, "/v1/matches",
                           "{\"port\": " + std::to_string(port) + ", \"version\": \"" + kProtocol + "\", \"game\": \"" + kGame +
                               "\", \"rematch\": true, \"max_players\": " + std::to_string(room.max_players) + "}",
                           &key, &error);
      if (key.empty()) {
        failed(error);
        continue;
      }
      const std::string id = Value(r.body, "id");
      if (r.status != 201 || id.empty()) {
        failed(Trouble(r));
        continue;
      }
      REXLOG_INFO("[acfa] server: room listed as {} on {}", id, server);
      if (told_player) AcfaOnlineNotice("Your room is on the server's list now.");
      told_player = false;
      {
        std::lock_guard<std::mutex> lock(g_room_mutex);
        if (g_listing == mine) g_room = {server, key, id};
      }
      AcfaRoomState told;  // (what the server takes a new listing for: one pilot, open)
      bool gone = false;   // (the server was started again and knows nothing of the room: it is listed anew)
      for (int quiet = 0; !gone && current(); ++quiet) {
        room = look();
        if (quiet >= kTicks || room.players != told.players || room.open != told.open) {
          const Reply kept = Http("PUT", server, "/v1/matches/" + id, key,
                                  "{\"players\": " + std::to_string(room.players) + ", \"open\": " + (room.open ? "true" : "false") + "}");
          gone = kept.status == 401 || kept.status == 404 || kept.status == 410;
          told = room;
          quiet = 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
      if (gone) {
        REXLOG_INFO("[acfa] server: room {} is no longer known there", id);
        continue;
      }
      Http("DELETE", server, "/v1/matches/" + id, key, "");
      REXLOG_INFO("[acfa] server: room {} taken off the list", id);
    }
  }).detach();
}

void AcfaServerUnlistRoom() {
  std::lock_guard<std::mutex> lock(g_room_mutex);
  g_listing = 0;
}

void AcfaServerJoinRoom(const std::string& server, const std::string& id) {
  {
    std::lock_guard<std::mutex> lock(g_room_mutex);
    if (g_room.id == id) return;
    g_room = {server, "", id};
  }
  std::thread([server, id] {
    std::string key, error;
    const Reply r = WithKey("POST", server, "/v1/matches/" + id + "/join", "", &key, &error);
    if (key.empty()) {
      REXLOG_INFO("[acfa] server: room {} not joined there: {}", id, error);
      return;
    }
    REXLOG_INFO("[acfa] server: joined room {} (status {})", id, r.status);
    std::lock_guard<std::mutex> lock(g_room_mutex);
    if (g_room.id == id) g_room.key = key;
  }).detach();
}

void AcfaServerLeaveRoom() {
  std::lock_guard<std::mutex> lock(g_room_mutex);
  g_listing = 0;
  g_room = {};
}

void AcfaServerReport(const AcfaMatchResult& result) {
  Room room;
  {
    std::lock_guard<std::mutex> lock(g_room_mutex);
    room = g_room;
  }
  if (room.id.empty() || room.key.empty()) {
    REXLOG_INFO("[acfa] server: {}: not a listed room, nothing reported", result.outcome);
    return;
  }
  std::thread([room, result] {
    const Reply r = Http("POST", room.server, "/v1/matches/" + room.id + "/result", room.key,
                         "{\"outcome\": \"" + result.outcome + "\", \"kills\": " + std::to_string(result.kills) +
                             ", \"deaths\": " + std::to_string(result.deaths) + ", \"seconds\": " + std::to_string(result.seconds) +
                             ", \"ap\": " + std::to_string(result.ap) + ", \"players\": " + std::to_string(result.players) + "}");
    REXLOG_INFO("[acfa] server: {} reported for room {}: {} {}", result.outcome, room.id, r.status, r.body);
  }).detach();
}
