// ONLINE's connection: the socket and the thread. See tunnel.h.

#include "tunnel.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include <rex/logging.h>

#include "relay_core.h"

namespace tunnel {
namespace {

constexpr DWORD kTickMs = 100;

std::mutex g_mutex;  // everything below
std::unique_ptr<Core> g_core;
std::unique_ptr<Paths> g_paths;  // (what g_core sends to a stand-in address goes through here)
SOCKET g_socket = INVALID_SOCKET;
std::thread g_thread;
uint32_t g_address = 0;
bool g_partner = false;
std::u16string g_name;
std::atomic<bool> g_open{false};
bool g_never_direct = false;

uint64_t Now() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

void Random(uint8_t* p, size_t size) {
  // (the secrets rest on this: without it there is no connection worth having)
  if (BCryptGenRandom(nullptr, p, ULONG(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) std::terminate();
}

void SendTo(SOCKET s, const Endpoint& to, const uint8_t* data, size_t size) {
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(to.ip);
  a.sin_port = htons(to.port);
  if (sendto(s, reinterpret_cast<const char*>(data), int(size), 0, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0)
    REXLOG_DEBUG("[tunnel] sending {} bytes to {} failed ({})", size, Text(to), WSAGetLastError());
}

void Listen(SOCKET s) {
  std::vector<uint8_t> buffer(2048);  // (more than any datagram of ours)
  uint64_t ticked = 0;
  for (;;) {
    sockaddr_in from{};
    int length = sizeof from;
    const int n = recvfrom(s, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0, reinterpret_cast<sockaddr*>(&from), &length);
    const int e = n < 0 ? WSAGetLastError() : 0;
    // WSAETIMEDOUT: time for a Tick. Any other error is one datagram's trouble (an ICMP message about something sent, mostly), never a
    // reason to stop listening: that cut a match off in the middle (2026-12-14, an error that ended this thread). Only Close ends it.
    if (n < 0 && e != WSAETIMEDOUT) {
      if (g_socket != s || e == WSAENOTSOCK || e == WSAEINTR) {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_socket != s) return;
      }
      static std::atomic<int> told{0};
      if (e != WSAEMSGSIZE && e != WSAECONNRESET && e != WSAENETRESET && told++ < 10) REXLOG_INFO("[tunnel] receiving: error {} (going on)", e);
      if (e != WSAEMSGSIZE && e != WSAECONNRESET && e != WSAENETRESET) Sleep(1);  // (never a busy loop)
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_socket != s) return;
    const uint64_t now = Now();
    if (n > 0) {
      const Endpoint at{ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)};
      Endpoint player;
      const uint8_t* inner;
      size_t inner_size;
      if (!g_paths->Arrived(buffer.data(), size_t(n), at, now, &player, &inner, &inner_size)) g_core->Arrived(buffer.data(), size_t(n), at, now);
      else if (inner) g_core->Arrived(inner, inner_size, player, now);
    }
    if (now - ticked >= kTickMs) {
      g_core->Tick(now);
      g_paths->Tick(now);
      ticked = now;
    }
  }
}

}  // namespace

bool Open(const Game& game, uint16_t port, bool host, const std::string& bind_to, std::string* error) {
  Close();
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
  const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in me{};
  me.sin_family = AF_INET;
  me.sin_port = htons(port);
  if (bind_to.empty() || inet_pton(AF_INET, bind_to.c_str(), &me.sin_addr) != 1) me.sin_addr.s_addr = INADDR_ANY;
  // (nobody else on this PC may take the port along with us)
  BOOL yes = TRUE, no = FALSE;
  if (s != INVALID_SOCKET) setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof yes);
  if (s == INVALID_SOCKET || bind(s, reinterpret_cast<sockaddr*>(&me), sizeof me) != 0) {
    const int e = WSAGetLastError();
    if (s != INVALID_SOCKET) closesocket(s);
    WSACleanup();
    REXLOG_WARN("[tunnel] port {} could not be opened ({})", port, e);
    if (error) *error = e == WSAEADDRINUSE || e == WSAEACCES ? "Port " + std::to_string(port) + " is in use" : "The network could not be used";
    return false;
  }
  // A datagram that reaches nobody must not make the next receive fail.
  DWORD returned = 0;
  WSAIoctl(s, SIO_UDP_CONNRESET, &no, sizeof no, nullptr, 0, &returned, nullptr, nullptr);
  const int room = 1 << 20;
  setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room), sizeof room);
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&kTickMs), sizeof kTickMs);
  int length = sizeof me;
  getsockname(s, reinterpret_cast<sockaddr*>(&me), &length);
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_address == 0) g_address = Core::RandomAddress(Random);  // (the same for as long as the game runs: what the game built with it stays right)
  g_core = std::make_unique<Core>(
      game, host, g_address,
      [s](const Endpoint& to, const uint8_t* p, size_t n) {
        if (Paths::IsStandIn(to)) g_paths->Send(to, p, n, Now());
        else SendTo(s, to, p, n);
      },
      Random, [](const std::string& text) { REXLOG_INFO("[tunnel] {}", text); });
  g_paths = std::make_unique<Paths>([s](const Endpoint& to, const uint8_t* p, size_t n) { SendTo(s, to, p, n); }, Random,
                                    [](const std::string& text) { REXLOG_INFO("[tunnel] {}", text); });
  if (g_never_direct) g_paths->NeverDirect();
  g_core->SetSureAlso([](const Endpoint& to, const uint8_t* p, size_t n) {
    if (Paths::IsStandIn(to)) g_paths->SendThroughServer(to, p, n, Now());
  });
  // Only who the server brought, with the key it gave: nobody connects to a copy by its address.
  g_core->SetKeys([](const Endpoint& at) -> Core::Trust {
    if (!Paths::IsStandIn(at)) return {.allowed = false};
    const auto key = g_paths ? g_paths->KeyOf(at) : std::nullopt;
    if (!key) return {.allowed = false};
    return {true, key, g_paths->PlayerAt(at), g_paths->Came(at)};
  });
  g_core->SetPartner(g_partner);
  g_core->SetName(g_name, Now());
  g_socket = s;
  g_thread = std::thread(Listen, s);
  g_open = true;
  REXLOG_INFO("[tunnel] open on port {}{}, this copy is {}", ntohs(me.sin_port), host ? " (host)" : "", AddressText(g_address));
  return true;
}

bool OpenHost(const Game& game, int* port, bool server, const std::string& bind_to, std::string* error) {
  if (Open(game, uint16_t(*port), true, bind_to, error)) return true;
  if (!server || !Open(game, 0, true, bind_to, error)) return false;
  sockaddr_in me{};
  int length = sizeof me;
  std::lock_guard<std::mutex> lock(g_mutex);
  getsockname(g_socket, reinterpret_cast<sockaddr*>(&me), &length);
  REXLOG_INFO("[tunnel] port {} is taken: hosting on the free port {}", *port, ntohs(me.sin_port));
  *port = ntohs(me.sin_port);
  if (error) error->clear();
  return true;
}

void Close() {
  std::thread thread;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_socket == INVALID_SOCKET) return;
    g_open = false;
    g_core->Close();
    g_core.reset();
    g_paths.reset();
    closesocket(g_socket);  // (ends the thread's receive)
    g_socket = INVALID_SOCKET;
    thread = std::move(g_thread);
  }
  thread.join();
  WSACleanup();
  REXLOG_INFO("[tunnel] closed");
}

bool IsOpen() { return g_open.load(); }

uint32_t LocalAddress() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_address;
}

void SetHosts(std::vector<Endpoint> hosts) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->SetHosts(std::move(hosts), Now());
}

bool UseServer(const std::string& base, const std::string& token, const std::string& room_key) {
  const auto key = Paths::TokenFrom(token);
  const auto room = Paths::KeyFrom(room_key);
  if (!room_key.empty() && !room) {
    REXLOG_WARN("[tunnel] the server's key of this room cannot be read");
    return false;
  }
  std::string host = base.substr(base.find("://") == std::string::npos ? 0 : base.find("://") + 3);
  host = host.substr(0, host.find('/'));
  std::string port = "443";
  if (const size_t colon = host.rfind(':'); colon != std::string::npos) {
    port = host.substr(colon + 1);
    host.resize(colon);
  }
  addrinfo hints{}, *found = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  if (!key || getaddrinfo(host.c_str(), port.c_str(), &hints, &found) != 0 || !found) {
    REXLOG_WARN("[tunnel] the server {} cannot bring players together ({})", host, key ? "not found" : "no token");
    return false;
  }
  const sockaddr_in to = *reinterpret_cast<sockaddr_in*>(found->ai_addr);
  freeaddrinfo(found);
  // This PC's own address on the way there (for a player behind the same router).
  sockaddr_in me{};
  int length = sizeof me;
  const SOCKET probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (probe == INVALID_SOCKET || connect(probe, reinterpret_cast<const sockaddr*>(&to), sizeof to) != 0 ||
      getsockname(probe, reinterpret_cast<sockaddr*>(&me), &length) != 0)
    me = {};
  if (probe != INVALID_SOCKET) closesocket(probe);
  // Testing only (tests/tunnel/path_proxy.py, somebody on the way to the server): AC_TEST_SERVER_VIA=a.b.c.d:port takes this copy's UDP
  // for the server there instead. HTTPS still goes to the server itself.
  sockaddr_in server = to;
  if (const char* via = std::getenv("AC_TEST_SERVER_VIA"); via && *via) {
    const std::string v = via;
    const size_t colon = v.rfind(':');
    in_addr a{};
    if (colon != std::string::npos && inet_pton(AF_INET, v.substr(0, colon).c_str(), &a) == 1) {
      server.sin_addr = a;
      server.sin_port = htons(uint16_t(std::atoi(v.c_str() + colon + 1)));
      REXLOG_WARN("[tunnel] testing: UDP for the server goes through {}", v);
    }
  }
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_paths) return false;
  sockaddr_in bound{};
  length = sizeof bound;
  getsockname(g_socket, reinterpret_cast<sockaddr*>(&bound), &length);
  g_paths->UseServer({ntohl(server.sin_addr.s_addr), ntohs(server.sin_port)}, *key, {ntohl(me.sin_addr.s_addr), ntohs(bound.sin_port)}, Now(), room);
  return true;
}

void NeverDirect(bool never) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_never_direct = never;
}

bool ServerAnswers() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_paths && g_paths->known();
}

std::vector<Endpoint> SetRooms(const std::vector<std::string>& ids, const std::vector<std::string>& keys, uint32_t wait_ms) {
  std::vector<std::pair<Paths::Match, crypto::Key>> rooms;
  std::vector<Endpoint> out(ids.size());
  std::vector<size_t> which;
  for (size_t i = 0; i < ids.size(); ++i) {
    const auto room = Paths::MatchFrom(ids[i]);
    const auto key = i < keys.size() ? Paths::KeyFrom(keys[i]) : std::nullopt;
    if (room && key) {
      rooms.push_back({*room, *key});
      which.push_back(i);
    } else if (room) {
      REXLOG_WARN("[tunnel] room {}: the server gave no key for it (a server older than this game?)", ids[i]);
    }
  }
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_paths) return out;
    const std::vector<Endpoint> at = g_paths->Call(rooms, Now());
    for (size_t i = 0; i < at.size(); ++i) out[which[i]] = at[i];
  }
  for (const uint64_t until = Now() + wait_ms; Now() < until;) {
    {
      std::lock_guard<std::mutex> lock(g_mutex);
      if (!g_paths || g_paths->Waiting() == 0) break;
    }
    Sleep(20);
  }
  std::vector<Endpoint> hosts;
  for (const Endpoint& e : out)
    if (e.ip) hosts.push_back(e);
  SetHosts(std::move(hosts));
  return out;
}

void Meet(const std::string& own_room, const std::string& own_key, const std::vector<Member>& members) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto own = Paths::MatchFrom(own_room);
  const auto key = Paths::KeyFrom(own_key);
  if (!g_core || !g_paths || !own || !key) return;
  g_paths->AddRoomKey(*own, *key);
  std::vector<std::pair<Paths::Match, crypto::Key>> rooms;
  std::vector<Paths::Token> players;
  for (const Member& m : members) {
    const auto room = Paths::MatchFrom(m.room);
    const auto theirs = Paths::KeyFrom(m.key);
    const auto player = Paths::TokenFrom(m.player);
    if (!room || !theirs || !player) continue;
    rooms.push_back({*room, *theirs});
    players.push_back(*player);
  }
  const std::vector<Endpoint> at = g_paths->Call(rooms, Now());
  for (size_t i = 0; i < at.size(); ++i) g_paths->SetPlayer(at[i], players[i]);
  g_core->Meet(at, Now());
  REXLOG_INFO("[tunnel] the room has {} other player(s) to connect to", at.size());
}

void HostNow() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->HostNow(Now());
}

bool TakeRoom(const std::string& id, const std::string& room_key) {
  const auto room = Paths::MatchFrom(id);
  const auto key = Paths::KeyFrom(room_key);
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_paths || !room || !key) return false;
  g_paths->AddRoomKey(*room, *key);
  return true;
}

void HostOver() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->HostOver(Now());
}

uint32_t RankOf(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_core ? g_core->RankOf(address, Now()) : kNoRank;
}

void SetServerPing(uint32_t ms) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->SetServerPing(ms);
}

void Join(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->Join(address);
}

Endpoint Where(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_core ? g_core->Where(address) : Endpoint{};
}

void SetPartner(bool partner) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_partner = partner;
  if (g_core) g_core->SetPartner(partner);
}

void SetName(const std::u16string& name) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_name = name;
  if (g_core) g_core->SetName(name, Now());
}

std::u16string NameOf(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_core ? g_core->NameOf(address) : std::u16string();
}

void SetRoom(std::function<uint32_t()> pilots) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->SetRoom(std::move(pilots));
}

std::vector<std::string> PlayersInBattle() {
  std::lock_guard<std::mutex> lock(g_mutex);
  std::vector<std::string> out;
  if (!g_core || !g_paths) return out;
  for (const Endpoint& at : g_core->InBattle(Now()))
    if (std::string id = g_paths->PlayerAt(at); !id.empty()) out.push_back(std::move(id));
  return out;
}

uint32_t PilotsOf(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_core ? g_core->PilotsOf(address) : 0;
}

void Send(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, uint32_t size) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_core) g_core->SendData(from_port, to, to_port, data, size, Now());
}

int Receive(uint16_t port, uint8_t* data, uint32_t size, uint32_t* from, uint16_t* from_port) {
  Packet packet;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_core || !g_core->Receive(port, &packet)) return -1;
  }
  const uint32_t n = std::min<uint32_t>(uint32_t(packet.data.size()), size);
  if (n) std::memcpy(data, packet.data.data(), n);
  *from = packet.from;
  *from_port = packet.from_port;
  return int(n);
}

}  // namespace tunnel
