// Armored Core For Answer - the matchmaking and leaderboard server's client (JSON over server_http.h).
//
// The server is the Armored Core 4 port's (server/ac4_server.py in its repository), which keeps a list and a ranking for each game;
// this port's are "acfa". A room is listed for as long as its host answers searches, with the number of pilots in it, and is
// hidden while it is full or a match is on. It stays the same listing for several matches ("rematch"): the server sorts the results
// it is sent into rounds.

#include "acfa_match_server.h"

#include <algorithm>
#include <atomic>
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
#include "match_watch.h"
#include "server_http.h"
#include "tunnel.h"

REXCVAR_DEFINE_STRING(acfa_online_directory, server_http::kCentral, "ACFA", "ONLINE: the server that keeps the list of servers which SERVER LIST shows (a name or an IP address; empty: none)");
REXCVAR_DEFINE_INT32(acfa_test_ping, 0, "ACFA", "Testing: this copy's ping to the server is this many milliseconds longer than measured");
REXCVAR_DEFINE_STRING(acfa_online_name, "", "ACFA", "ONLINE: the name the matchmaking server knows this player by (1 to 24 letters, digits, space . _ -; empty: the pilot's name)");

namespace {

constexpr const char* kGame = "acfa";
constexpr const char* kProtocol = "6";  // both sides of a match must run the same one (and speak the same tunnel_core.h): rooms are found by it

using server_http::Reply;
using server_http::Trouble;

// The server's address from what the player typed, which can have its fingerprint behind it.
std::string Address(const std::string& typed) {
  const std::filesystem::path root = AcfaPlayerFolder();
  server_http::TrustFile(root.empty() ? root : root / "online_servers.txt");
  return server_http::Address(typed);
}

Reply Http(const std::string& method, const std::string& server, const std::string& path, const std::string& key, const std::string& body) {
  return server_http::Request("acfa", method, Address(server), path, key, body);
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
  const std::string base = Address(server);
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
  const std::string given = Value(r.body, "name");  // (with a number, if somebody has this name already)
  REXLOG_INFO("[acfa] server: registered with {} as '{}'", base, given.empty() ? name : given);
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

// This copy's ping to the server, in milliseconds (-1: it does not answer).
int PingTo(const std::string& server) {
  const int ms = server_http::Ping(Address(server));
  return ms < 0 ? ms : ms + std::max(0, REXCVAR_GET(acfa_test_ping));
}

// The room this copy is in, as the server knows it.
struct Room {
  std::string server, key, id;
};
std::mutex g_room_mutex;
Room g_room;
int g_listing = 0;  // which ListRoom is the latest (0: none)
std::string g_password;  // the hosted PRIVATE room's
constexpr char kPartner[] = "partnership";  // (a listing's rules: COOPERATION's rooms)

// This copy's way to the hosts of these rooms, whose keys the server gave: fills in their addresses. "" or what went wrong.
std::string Reach(const std::string& server, const std::string& key, const std::vector<std::string>& keys, std::vector<AcfaListedMatch>* rooms) {
  const Reply t = Http("POST", server, "/v1/relay", key, "{\"sealed\": 2}");
  const std::string token = Value(t.body, "token");
  if (t.status == 404) return "The server is too old for this version of the game";
  if (t.status != 200 || token.empty()) return Trouble(t);
  std::vector<std::string> ids;
  for (const AcfaListedMatch& m : *rooms) ids.push_back(m.id);
  if (!tunnel::UseServer(Address(server), token)) return "The server could not be used to reach the rooms";
  const std::vector<tunnel::Endpoint> at = tunnel::SetRooms(ids, keys, 4000);
  if (!tunnel::ServerAnswers()) return "The server does not answer over UDP: its port has to be open for UDP as well";
  for (size_t i = 0; i < rooms->size(); ++i) (*rooms)[i].at = at[i];
  return "";
}

}  // namespace

void AcfaServerPilotName(const std::string& name) {
  std::lock_guard<std::mutex> lock(g_pilot_mutex);
  g_pilot = name;
}

void AcfaWithServer(const std::string& typed, std::function<void()> go, std::function<void(const std::string&)> stop) {
  std::thread([typed, go = std::move(go), stop = std::move(stop)] {
    const std::string server = Address(typed);
    const Reply r = Http("GET", server, "/v1/health", "", "");
    if (r.unknown.empty()) {
      go();
      return;
    }
    if (r.changed) {
      REXLOG_WARN("[acfa] server: {} has another certificate than the accepted one: {}", server, r.unknown);
      stop(Trouble(r));
      return;
    }
    REXLOG_INFO("[acfa] server: {} has a certificate of its own: asking about {}", server, r.unknown);
    const bool up = AcfaTrustRequest(server, server_http::Grouped(r.unknown), [server, print = r.unknown, go, stop](int pick) {
      if (pick != 0) {
        stop("The server was not trusted");
        return;
      }
      server_http::Trust(server, print);
      REXLOG_INFO("[acfa] server: {} is trusted from now on", server);
      go();
    });
    if (!up) REXLOG_INFO("[acfa] server: the server question is busy");
  }).detach();
}

std::string AcfaServerMatches(const std::string& server, std::vector<AcfaListedMatch>* out, std::vector<AcfaLockedMatch>* locked) {
  std::vector<std::string> keys;
  std::string key, error;  // (the list is for registered players only: it has the hosts' addresses)
  const Reply r = WithKey("GET", server, std::string("/v1/matches?game=") + kGame + "&version=" + kProtocol + "&private=1", "", &key, &error);
  if (key.empty()) return error;
  if (r.status != 200) return Trouble(r);
  for (const std::string& o : Objects(r.body, 0, 50)) {
    AcfaListedMatch m;
    m.id = Value(o, "id");
    if (!Value(o, "host_ping").empty()) m.ping = Number(o, "host_ping");
    if (!m.id.empty() && Value(o, "private") == "true") {
      locked->push_back({m.id, Value(o, "host_name"), Number(o, "players"), Number(o, "max_players"), Value(o, "rules") == kPartner, m.ping});
    } else if (!m.id.empty()) {
      out->push_back(std::move(m));
      keys.push_back(Value(o, "key"));  // (what the match is sealed with: tunnel_core.h)
    }
  }
  return out->empty() ? "" : Reach(server, key, keys, out);
}

std::string AcfaServerUnlock(const std::string& server, const std::string& id, const std::string& password, AcfaListedMatch* out) {
  std::string plain, key, error;  // (letters and digits only: what is typed goes into the request as it is)
  for (char c : password)
    if (isalnum(uint8_t(c))) plain += char(toupper(uint8_t(c)));
  const Reply r = WithKey("POST", server, "/v1/matches/" + id + "/join", "{\"password\": \"" + plain + "\"}", &key, &error);
  if (key.empty()) return error;
  REXLOG_INFO("[acfa] server: private room {}: the password was answered with {}", id, r.status);
  if (r.status == 403) return "Wrong password.";
  if (r.status == 429) return "Too many wrong passwords.\nWait a minute.";
  if (r.status == 404 || r.status == 410) return "The room is gone.";
  if (r.status == 409) return "The room is full.";
  if (r.status != 200) return Trouble(r);
  out->id = id;
  std::vector<AcfaListedMatch> rooms{*out};
  error = Reach(server, key, {Value(r.body, "key")}, &rooms);
  *out = rooms[0];
  return error.empty() && !out->at.ip ? "The host's game could not be reached." : error;
}

std::string AcfaServerRanked(const std::string& server, int pilots, std::function<bool()> stop, AcfaRankedMatch* out) {
  constexpr int kAskEvery = 6, kMostSilent = 5;  // (in half seconds; how many questions in a row may go unanswered)
  std::string ticket, key, error;
  for (int silent = 0;;) {
    if (ticket.empty()) {
      const Reply r = WithKey("POST", server, "/v1/ranked", std::string("{\"game\": \"") + kGame + "\", \"version\": \"" + kProtocol +
                                  "\", \"size\": " + std::to_string(pilots) + ", \"sealed\": 2}", &key, &error);
      if (key.empty()) return error;
      if (r.status == 404) return "The server is too old for RANKED MATCH";
      ticket = Value(r.body, "ticket");
      if (r.status != 201 || ticket.empty()) return Trouble(r);
      REXLOG_INFO("[acfa] server: waiting for a ranked match of {} on {}", pilots, server);
    }
    const Reply r = Http("GET", server, "/v1/ranked/" + ticket, key, "");
    if (r.status == 404) {  // (the server was started again, or heard nothing of this copy for too long: in the queue again)
      ticket.clear();
    } else if (r.status != 200) {
      if (++silent > kMostSilent) return Trouble(r);
    } else {
      silent = 0;
      const std::string state = Value(r.body, "state");
      if (!stop() && (state == "host" || state == "join")) {
        out->host = state == "host";
        out->ticket = ticket;
        out->match.id = Value(r.body, "id");
        REXLOG_INFO("[acfa] server: opponents found: this copy {}", out->host ? "hosts the match" : "joins match " + out->match.id);
        if (out->host) return "";
        std::vector<AcfaListedMatch> rooms{out->match};
        error = Reach(server, key, {Value(r.body, "key")}, &rooms);
        out->match = rooms[0];
        return error.empty() && !out->match.at.ip ? "The opponent's game could not be reached" : error;
      }
    }
    for (int i = 0; i < kAskEvery; ++i) {
      if (stop()) {
        if (!ticket.empty()) Http("DELETE", server, "/v1/ranked/" + ticket, key, "");
        REXLOG_INFO("[acfa] server: no longer waiting for a ranked match");
        return "";
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  }
}

void AcfaServerRankedLeave(const std::string& server, const std::string& ticket) {
  std::string key, error;
  const Reply r = WithKey("DELETE", server, "/v1/ranked/" + ticket, "", &key, &error);
  REXLOG_INFO("[acfa] server: the ranked match cannot be hosted here: left it, {} {}", r.status, error);
}

std::string AcfaServerServers(std::vector<AcfaServerEntry>* out) {
  const std::string from = REXCVAR_GET(acfa_online_directory);
  if (from.empty()) return "No server list is set in the settings file";
  const Reply r = Http("GET", Address(from), "/v1/servers", "", "");
  if (r.status == 404) return "The server at " + from + " keeps no list of servers";
  if (r.status != 200) return Trouble(r);
  for (const std::string& o : Objects(r.body, 0, 500)) {
    AcfaServerEntry e{Value(o, "name"), Value(o, "address"), -1};
    if (e.address.empty()) continue;
    if (const std::string print = Value(o, "fingerprint"); !print.empty()) e.address += "#" + print;
    out->push_back(std::move(e));
  }
  std::vector<std::thread> asking;
  constexpr size_t kAtOnce = 32;
  std::atomic<size_t> next{0};
  for (size_t i = 0; i < std::min(kAtOnce, out->size()); ++i)
    asking.emplace_back([&] {
      for (size_t n; (n = next++) < out->size();) (*out)[n].ping = server_http::Ping(server_http::Base((*out)[n].address));
    });
  for (std::thread& t : asking) t.join();
  std::stable_sort(out->begin(), out->end(), [](const AcfaServerEntry& a, const AcfaServerEntry& b) { return unsigned(a.ping) < unsigned(b.ping); });
  REXLOG_INFO("[acfa] server: {} servers on the list of {}", out->size(), from);
  return "";
}

std::string AcfaServerBoard(const std::string& server, bool multi, std::vector<AcfaBoardRow>* out) {
  const Reply r = Http("GET", server, std::string("/v1/leaderboard?limit=100&game=") + kGame + "&board=" + (multi ? "multi" : "duel"), "", "");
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
  out->rating_multi = Number(r.body.substr(0, recent), "rating_multi");
  if (const Reply s = Http("GET", server, path + "/statistics?game=" + kGame, "", ""); s.status == 200) {
    const size_t parts = s.body.find("\"parts\""), schematics = s.body.find("\"schematics\"");
    out->shots = Number(s.body, "shots");
    out->average_ap = Number(s.body, "average_ap");
    if (parts != std::string::npos && schematics != std::string::npos) {
      for (const std::string& o : Objects(s.body.substr(0, schematics), parts, 5)) out->parts.push_back({Value(o, "name"), Number(o, "count")});
      for (const std::string& o : Objects(s.body, schematics, 5)) out->schematics.push_back({Value(o, "name"), Number(o, "count")});
    }
  }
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

std::string AcfaServerRoomPassword() {
  std::lock_guard<std::mutex> lock(g_room_mutex);
  return g_password;
}

void AcfaServerListRoom(const AcfaListing& listing, std::function<AcfaRoomState()> look) {
  static int last = 0;
  int mine;
  std::string room_id;  // the room to take over ("": none, or the server does not know it)
  {
    std::lock_guard<std::mutex> lock(g_room_mutex);
    room_id = listing.take_over ? g_room.id : "";
    if (!listing.take_over) g_room = {};  // (else its results go on)
    g_password.clear();
    mine = g_listing = ++last;
  }
  std::thread([listing, look = std::move(look), mine, room_id] {
    const std::string &server = listing.server, &ranked = listing.ranked;
    auto current = [mine] {
      std::lock_guard<std::mutex> lock(g_room_mutex);
      return g_listing == mine;
    };
    constexpr int kTicks = 40;  // of half a second: how often a listing is renewed, or a failed one tried again
    bool told_player = false;
    auto failed = [&](const std::string& why) {
      REXLOG_INFO("[acfa] server: room not listed: {}", why);
      if (!told_player) AcfaOnlineNotice("Your room is not on the server's list.\n" + why + ".\nNobody new can join until it is. Trying again every 20 seconds.");
      told_player = true;
      for (int i = 0; i < kTicks && current(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(500));
    };
    // This copy's ping to the server, for the others' lists of rooms: measured when the room is listed, and whenever that is renewed while
    // others can join.
    std::string host_ping;
    auto measure = [&] {
      const int ms = PingTo(server);
      if (ms < 0) return;
      host_ping = ", \"host_ping\": " + std::to_string(ms);
      REXLOG_INFO("[acfa] server: this host's ping to it is {} ms", ms);
    };
    bool take_over = !room_id.empty();
    while (current()) {
      measure();
      AcfaRoomState room = look();
      std::string key, error, id, password;
      int before = 0;  // the matches of the room that this copy's count does not have
      const bool taken = take_over;
      if (take_over) {
        // The server gives the room to this copy once the old host has said that it left, or has been silent for long enough.
        constexpr int kTries = 30;  // (one every two seconds)
        Reply r;
        for (int i = 0; i < kTries && current(); ++i) {
          if (i) std::this_thread::sleep_for(std::chrono::seconds(2));
          r = WithKey("POST", server, "/v1/matches/" + room_id + "/host", "{" + (host_ping.empty() ? "" : host_ping.substr(2)) + "}", &key, &error);
          if (r.status != 409 && r.status != 429 && r.status != 0) break;
        }
        if (r.status != 200 && !current()) return;
        take_over = false;
        if (r.status == 200 && tunnel::TakeRoom(room_id, Value(r.body, "room_key"))) {
          id = room_id;
          password = Value(r.body, "password");
          before = Number(r.body, "round") - look().battles;
          REXLOG_INFO("[acfa] server: room {} is this copy's now", id);
        } else {
          REXLOG_INFO("[acfa] server: room {} cannot be taken over: {} {}", room_id, r.status, error);
          if (listing.ranked_room) return;  // (its match has been played, or its pilots are gone)
          continue;                         // listed anew
        }
      } else {
      const Reply r = WithKey("POST", server, "/v1/matches",
                           "{\"port\": " + std::to_string(listing.port) + ", \"version\": \"" + kProtocol + "\", \"game\": \"" + kGame +
                               "\", " + (ranked.empty() ? "\"rematch\": true" : "\"ranked\": \"" + ranked + "\"") + ", \"vouches\": true" + (listing.locked ? ", \"private\": true" : "") +
                               (listing.partner ? std::string(", \"rules\": \"") + kPartner + "\"" : "") + ", \"relay\": true, \"sealed\": 2, \"max_players\": " + std::to_string(room.max_players) + host_ping + "}",
                           &key, &error);
      if (key.empty()) {
        failed(error);
        continue;
      }
      id = Value(r.body, "id");
      if (!ranked.empty() && r.status >= 400 && r.status < 500) {  // (the others waited too long, or are gone: this ticket is worth nothing any more)
        REXLOG_INFO("[acfa] server: the ranked match was not taken: {}", Trouble(r));
        AcfaOnlineNotice("Your opponents are gone.\nLeave the lobby and choose RANKED MATCH again.");
        return;
      }
      if (r.status != 201 || id.empty()) {
        failed(Trouble(r));
        continue;
      }
      password = Value(r.body, "password");
      if (listing.locked && password.empty()) {  // (a server that knows no private rooms has listed it for everybody)
        Http("DELETE", server, "/v1/matches/" + id, key, "");
        REXLOG_INFO("[acfa] server: {} knows no private rooms: not listed", server);
        AcfaOnlineNotice("The server is too old for PRIVATE rooms:\nnobody can join this one.");
        return;
      }
      REXLOG_INFO("[acfa] server: room listed as {} on {}{}", id, server, listing.locked ? ", private" : "");
      if (!current() || !tunnel::UseServer(Address(server), Value(r.body, "relay"), Value(r.body, "room_key"))) REXLOG_WARN("[acfa] server: nobody can join through the server");
      }
      if (told_player) AcfaOnlineNotice("Your room is on the server's list now.");
      told_player = false;
      {
        std::lock_guard<std::mutex> lock(g_room_mutex);
        if (g_listing == mine) {
          g_room = {server, key, id};
          g_password = password;
        }
      }
      if (!password.empty()) AcfaOnlineNotice("The password of your room is  " + password + "\nGive it to those who may join. INVITE shows it again.");
      AcfaRoomState told;  // (what the server takes a new listing for: one pilot, open)
      if (taken) told.players = 0;  // (the server waits for the first word of the new host)
      int told_battle = look().battle;
      bool gone = false;   // (the server was started again and knows nothing of the room: it is listed anew)
      for (int quiet = 0; !gone && current(); ++quiet) {
        room = look();
        if (quiet >= kTicks && room.open) measure();
        if (quiet >= kTicks || room.players != told.players || room.open != told.open) {
          const Reply kept = Http("PUT", server, "/v1/matches/" + id, key,
                                  "{\"players\": " + std::to_string(room.players) + ", \"open\": " + (room.open ? "true" : "false") + host_ping + "}");
          gone = kept.status == 401 || kept.status == 404 || kept.status == 410;
          told = room;
          quiet = 0;
        }
        // A match is being played: the server is told who is in it, and takes its results from them alone.
        if (!gone && room.battle && room.battle != told_battle) {
          const std::vector<std::string> playing = tunnel::PlayersInBattle();
          if (int(playing.size()) + 1 == room.pilots) {
            std::string ids;
            for (const std::string& one : playing) ids += (ids.empty() ? "\"" : ", \"") + one + "\"";
            const Reply said = Http("PUT", server, "/v1/matches/" + id, key, "{\"playing\": [" + ids + "], \"round\": " + std::to_string(room.battle + before) + "}");
            REXLOG_INFO("[acfa] server: it knows the {} pilots of match {}: {}", room.pilots, room.battle + before, said.status);
            if (said.status == 200) told_battle = room.battle;
          }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
      if (gone && !ranked.empty()) return;  // (the match has been played)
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
    const Reply r = WithKey("POST", server, "/v1/matches/" + id + "/join", "{\"meet\": true}", &key, &error);
    if (key.empty()) {
      REXLOG_INFO("[acfa] server: room {} not joined there: {}", id, error);
      return;
    }
    REXLOG_INFO("[acfa] server: joined room {} (status {})", id, r.status);
    {
      std::lock_guard<std::mutex> lock(g_room_mutex);
      if (g_room.id != id) return;
      g_room.key = key;
    }
    // The other players there: this copy and they stay connected when the host leaves. And its ping to the server, measured as a host's is:
    // the player with the best one hosts next.
    if (const std::string own = Value(r.body, "own_room"); !own.empty()) {
      std::vector<tunnel::Member> members;
      const size_t from = r.body.find("\"members\"");
      if (from != std::string::npos)
        for (const std::string& o : Objects(r.body, from, 8)) members.push_back({Value(o, "room"), Value(o, "key"), Value(o, "player")});
      tunnel::Meet(own, Value(r.body, "own_key"), members);
    }
    constexpr int kTicks = 40;  // of half a second
    for (int i = 0;; i = (i + 1) % kTicks) {
      {
        std::lock_guard<std::mutex> lock(g_room_mutex);
        if (g_room.id != id || g_listing) return;  // (left, or this copy's own by now)
      }
      if (i == 0)
        if (const int ms = PingTo(server); ms >= 0) {
          tunnel::SetServerPing(uint32_t(ms));
          REXLOG_INFO("[acfa] server: this player's ping to it is {} ms", ms);
        }
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  }).detach();
}

void AcfaServerLeaveRoom() {
  std::lock_guard<std::mutex> lock(g_room_mutex);
  g_listing = 0;
  g_room = {};
  g_password.clear();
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
  // (names: letters the server takes, and nothing that would end the text)
  auto quoted = [](const std::string& s) {
    std::string out = "\"";
    for (char c : s.substr(0, 32)) out.push_back(c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?');
    return out + "\"";
  };
  std::string flown = ", \"shots\": " + std::to_string(std::min<uint32_t>(result.shots, 100000));
  if (!result.schematic.empty()) flown += ", \"schematic\": " + quoted(result.schematic);
  flown += ", \"parts\": [";
  for (size_t i = 0; i < result.parts.size() && i < 40; ++i) flown += (i ? ", " : "") + quoted(result.parts[i]);
  flown += "]";
  for (size_t i = 0; i < result.others.size(); ++i) flown += (i ? ", [\"" : ", \"others\": [[\"") + result.others[i].first + "\", " + std::to_string(result.others[i].second) + "]";
  if (!result.others.empty()) flown += "]";
  if (result.watched.place >= 0) flown += ", \"place\": " + std::to_string(result.watched.place);
  for (size_t i = 0; i < result.watched.caught.size(); ++i)
    flown += (i ? ", [" : ", \"caught\": [[") + std::to_string(result.watched.caught[i].first) + ", \"" + result.watched.caught[i].second + "\"]";
  if (!result.watched.caught.empty()) flown += "]";
  std::thread([room, result, flown] {
    // (the server asks a game to say it again while the others' reports are not in, so that everybody hears how the match was counted)
    for (int i = 0; i < 6; ++i) {
      if (i) std::this_thread::sleep_for(std::chrono::seconds(4));
      const Reply r = Http("POST", room.server, "/v1/matches/" + room.id + "/result", room.key,
                           "{\"outcome\": \"" + result.outcome + "\", \"kills\": " + std::to_string(result.kills) +
                               ", \"deaths\": " + std::to_string(result.deaths) + ", \"seconds\": " + std::to_string(result.seconds) +
                               ", \"ap\": " + std::to_string(result.ap) + ", \"players\": " + std::to_string(result.players) + flown + "}");
      if (i) REXLOG_INFO("[acfa] server: asked again about room {}: {} {}", room.id, r.status, r.body);
      else REXLOG_INFO("[acfa] server: {} reported for room {}: {} {}", result.outcome, room.id, r.status, r.body);
      if (const std::string cheat = match_watch::InWords(Value(r.body, "caught")); !cheat.empty())
        AcfaOnlineNotice("This match does not count: cheating was seen.\n" + std::string(Value(r.body, "who") == "you" ? "By your game, the others say: " : "By another pilot's game: ") + cheat + ".");
      if (r.status != 200 || Value(r.body, "again").empty()) break;
    }
  }).detach();
}
