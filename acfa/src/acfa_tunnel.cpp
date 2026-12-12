// Armored Core For Answer - ONLINE's connection: all of the game's network traffic through one UDP port.
//
// For Answer's SYSTEM LINK code (NexusRevolution2) uses eight UDP ports: a search goes from port 10002 to the host's 10002
// and carries the searcher's own address; the host then opens a connection of its own to that address, port 10003, to answer;
// joining uses 10001, the match 6001 and 6003 to 6005. On a local network that works. Over the internet it does not: the
// address in the search is the one behind the searcher's router, and the host's answer arrives there unasked, so both players
// would have to open all the ports.
//
// So while ONLINE is on, every copy gets an address of its own that only the game sees (from 100.64.0.0/10, which is never
// used on the internet), and the game's datagrams travel inside the port's: one socket, one port, with the game's addresses
// and ports in front of the data:
//
//   0  "AFT1"      4  from (address)     8  to (address)     12  from (port)   14  to (port)   16  the game's data
//
// (big-endian; "to" 255.255.255.255 is a search). Where a copy is on the real network is learned from what it sends. A player
// who joins has sent first, so the answers find the way back through the router; only the host needs its port forwarded.
// Players who joined the same host have never sent each other anything, so what they have for each other goes to the host,
// which passes it on.
//
// A host answers a search with a datagram of its own as well, for the list of rooms ("2 / 4", who made it), which Xbox Live knew and
// SYSTEM LINK's answer does not say: "AFTR", its address, the number of pilots, the letters in the host's name, the name (UTF-16).

#include "acfa_tunnel.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DECLARE(bool, acfa_log_net);
REXCVAR_DEFINE_STRING(acfa_online_bind, "", "ACFA",
                      "Testing: ONLINE listens on this address only (two copies on one PC use 127.0.0.1, which Windows Firewall does not ask about)");

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint8_t kMagic[4] = {'A', 'F', 'T', '1'};
constexpr uint8_t kRoomMagic[4] = {'A', 'F', 'T', 'R'};
constexpr uint32_t kRoomHeader = 10, kMostLetters = 31;
constexpr uint32_t kHeader = 16;
constexpr uint32_t kMaxDatagram = 4096;       // (the largest seen is about 300 bytes)
constexpr uint32_t kBroadcast = 0xFFFFFFFFu;
constexpr size_t kMaxQueued = 512;            // per game port: what the game does not fetch is dropped, as a socket would
constexpr size_t kMaxPeers = 64;
constexpr auto kPeerForgotten = std::chrono::seconds(60);

struct Packet {
  uint32_t from;
  uint16_t from_port;
  std::vector<uint8_t> data;
};
struct Peer {
  AcfaEndpoint at;
  Clock::time_point heard;
  AcfaTunnelRoom room;
};

std::mutex g_mutex;  // everything below
SOCKET g_socket = INVALID_SOCKET;
std::thread g_thread;
uint32_t g_address = 0;
uint32_t g_hub = 0;  // the host this copy joined
bool g_hosting = false;
std::vector<AcfaEndpoint> g_hosts;
std::map<uint32_t, Peer> g_peers;
std::map<uint16_t, std::deque<Packet>> g_waiting;
std::function<AcfaTunnelRoom()> g_room;
std::atomic<bool> g_open{false};

uint32_t Get32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
uint16_t Get16(const uint8_t* p) { return uint16_t((p[0] << 8) | p[1]); }
void Put32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}
void Put16(uint8_t* p, uint16_t v) {
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}

std::string Text(const AcfaEndpoint& e) {
  return std::to_string(e.ip >> 24) + "." + std::to_string((e.ip >> 16) & 255) + "." + std::to_string((e.ip >> 8) & 255) + "." +
         std::to_string(e.ip & 255) + ":" + std::to_string(e.port);
}

// (with g_mutex held)
void SendTo(const AcfaEndpoint& to, const uint8_t* data, size_t size) {
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(to.ip);
  a.sin_port = htons(to.port);
  if (sendto(g_socket, reinterpret_cast<const char*>(data), int(size), 0, reinterpret_cast<sockaddr*>(&a), sizeof a) < 0 &&
      REXCVAR_GET(acfa_log_net)) {
    REXLOG_INFO("[acfa] tunnel: sending {} bytes to {} failed ({})", size, Text(to), WSAGetLastError());
  }
}

// (with g_mutex held) The copy `address` was heard from at `at`. False if it cannot be remembered.
bool Heard(uint32_t address, const AcfaEndpoint& at) {
  const auto now = Clock::now();
  auto it = g_peers.find(address);
  if (it == g_peers.end()) {
    std::erase_if(g_peers, [now](const auto& p) { return now - p.second.heard > kPeerForgotten; });
    if (g_peers.size() >= kMaxPeers) return false;
    REXLOG_INFO("[acfa] tunnel: {} is at {}", Text({address, 0}), Text(at));
    g_peers[address] = {at, now, {}};
    return true;
  }
  if (!(it->second.at == at)) REXLOG_INFO("[acfa] tunnel: {} is now at {}", Text({address, 0}), Text(at));
  it->second.at = at;
  it->second.heard = now;
  return true;
}

// (with g_mutex held)
void TellRoom(const AcfaEndpoint& to) {
  const AcfaTunnelRoom room = g_room();
  const size_t letters = std::min<size_t>(room.host.size(), kMostLetters);
  std::vector<uint8_t> out(kRoomHeader + letters * 2);
  std::memcpy(out.data(), kRoomMagic, sizeof kRoomMagic);
  Put32(&out[4], g_address);
  out[8] = uint8_t(room.pilots);
  out[9] = uint8_t(letters);
  for (size_t i = 0; i < letters; ++i) Put16(&out[kRoomHeader + i * 2], uint16_t(room.host[i]));
  SendTo(to, out.data(), out.size());
}

void RoomTold(const uint8_t* p, int size, const AcfaEndpoint& at) {
  const uint32_t letters = p[9];
  if (letters > kMostLetters || size < int(kRoomHeader + letters * 2)) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  const uint32_t from = Get32(p + 4);
  if (from == g_address || !Heard(from, at)) return;
  AcfaTunnelRoom& room = g_peers[from].room;
  room.pilots = p[8];
  room.host.clear();
  for (uint32_t i = 0; i < letters; ++i) room.host.push_back(char16_t(Get16(p + kRoomHeader + i * 2)));
}

void Arrived(const uint8_t* p, int size, const AcfaEndpoint& at) {
  if (size >= int(kRoomHeader) && std::memcmp(p, kRoomMagic, sizeof kRoomMagic) == 0) {
    RoomTold(p, size, at);
    return;
  }
  if (size < int(kHeader) || std::memcmp(p, kMagic, sizeof kMagic) != 0) return;
  const uint32_t from = Get32(p + 4), to = Get32(p + 8);
  std::lock_guard<std::mutex> lock(g_mutex);
  if (from == g_address || from == 0 || from == kBroadcast) return;
  if (!Heard(from, at)) return;
  if (to != g_address && to != kBroadcast) {  // for another player: the host passes it on
    const auto it = g_peers.find(to);
    if (g_hosting && it != g_peers.end() && !(it->second.at == at)) SendTo(it->second.at, p, size_t(size));
    return;
  }
  if (to == kBroadcast && g_hosting && g_room) TellRoom(at);
  auto& queue = g_waiting[Get16(p + 14)];
  if (queue.size() >= kMaxQueued) queue.pop_front();
  queue.push_back({from, Get16(p + 12), std::vector<uint8_t>(p + kHeader, p + size)});
}

void Listen(SOCKET s) {
  std::vector<uint8_t> buffer(kMaxDatagram);
  for (;;) {
    sockaddr_in from{};
    int length = sizeof from;
    const int n = recvfrom(s, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0, reinterpret_cast<sockaddr*>(&from), &length);
    if (n < 0) {
      const int e = WSAGetLastError();
      if (e == WSAEMSGSIZE || e == WSAECONNRESET || e == WSAENETRESET) continue;  // (one datagram's trouble, not the socket's)
      return;                                                                     // closed
    }
    Arrived(buffer.data(), n, {ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)});
  }
}

}  // namespace

bool AcfaTunnelOpen(uint16_t port, std::string* error) {
  AcfaTunnelClose();
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
  const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  sockaddr_in me{};
  me.sin_family = AF_INET;
  me.sin_port = htons(port);
  const std::string bind_to = REXCVAR_GET(acfa_online_bind);
  if (bind_to.empty() || inet_pton(AF_INET, bind_to.c_str(), &me.sin_addr) != 1) me.sin_addr.s_addr = INADDR_ANY;
  if (s == INVALID_SOCKET || bind(s, reinterpret_cast<sockaddr*>(&me), sizeof me) != 0) {
    const int e = WSAGetLastError();
    if (s != INVALID_SOCKET) closesocket(s);
    WSACleanup();
    REXLOG_WARN("[acfa] tunnel: port {} could not be opened ({})", port, e);
    if (error) *error = e == WSAEADDRINUSE || e == WSAEACCES ? "Port " + std::to_string(port) + " is in use" : "The network could not be used";
    return false;
  }
  // A datagram that reaches nobody must not make the next receive fail.
  BOOL report = FALSE;
  DWORD returned = 0;
  WSAIoctl(s, SIO_UDP_CONNRESET, &report, sizeof report, nullptr, 0, &returned, nullptr, nullptr);
  int room = 1 << 20;
  setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&room), sizeof room);
  int length = sizeof me;
  getsockname(s, reinterpret_cast<sockaddr*>(&me), &length);
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_address == 0) {  // (the same one for as long as the game runs: what the game built with it stays right)
    std::random_device random;
    do {
      g_address = 0x64400000u | (random() & 0x003FFFFFu);
    } while ((g_address & 0xFF) == 0 || (g_address & 0xFF) == 0xFF);
  }
  g_socket = s;
  g_hosting = port != 0;
  g_thread = std::thread(Listen, s);
  g_open = true;
  REXLOG_INFO("[acfa] tunnel: open on port {}{}, this copy is {}", ntohs(me.sin_port), g_hosting ? " (host)" : "", Text({g_address, 0}));
  return true;
}

void AcfaTunnelClose() {
  std::thread thread;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_socket == INVALID_SOCKET) return;
    g_open = false;
    closesocket(g_socket);  // (ends the listener's receive)
    g_socket = INVALID_SOCKET;
    g_hub = 0;
    g_hosting = false;
    g_hosts.clear();
    g_peers.clear();
    g_waiting.clear();
    g_room = nullptr;
    thread = std::move(g_thread);
  }
  if (thread.joinable()) thread.join();
  WSACleanup();
  REXLOG_INFO("[acfa] tunnel: closed");
}

bool AcfaTunnelIsOpen() { return g_open.load(); }

uint32_t AcfaTunnelLocalAddress() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_address;
}

void AcfaTunnelSetHosts(std::vector<AcfaEndpoint> hosts) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_hosts = std::move(hosts);
}

void AcfaTunnelJoin(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  // (in a room the game asks for the other players' addresses too: those were never heard from, or only through the host)
  const auto it = g_peers.find(address);
  if (g_hosting || it == g_peers.end()) return;
  const auto hub = g_peers.find(g_hub);
  if (hub != g_peers.end() && hub->second.at == it->second.at) return;
  g_hub = address;
  REXLOG_INFO("[acfa] tunnel: joining {} at {}", Text({address, 0}), Text(it->second.at));
}

AcfaEndpoint AcfaTunnelWhere(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto it = g_peers.find(address);
  return it == g_peers.end() ? AcfaEndpoint{} : it->second.at;
}

void AcfaTunnelSetRoom(std::function<AcfaTunnelRoom()> look) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_room = std::move(look);
}

AcfaTunnelRoom AcfaTunnelRoomOf(uint32_t address) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto it = g_peers.find(address);
  return it == g_peers.end() ? AcfaTunnelRoom{} : it->second.room;
}

void AcfaTunnelSend(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, uint32_t size) {
  if (size > kMaxDatagram - kHeader) return;
  std::vector<uint8_t> out(kHeader + size);
  std::memcpy(out.data(), kMagic, sizeof kMagic);
  Put32(&out[8], to);
  Put16(&out[12], from_port);
  Put16(&out[14], to_port);
  if (size) std::memcpy(out.data() + kHeader, data, size);
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_socket == INVALID_SOCKET) return;
  Put32(&out[4], g_address);
  if (to == kBroadcast) {
    for (const AcfaEndpoint& host : g_hosts) SendTo(host, out.data(), out.size());
    return;
  }
  if (to == g_address) {  // (the game talking to itself)
    auto& queue = g_waiting[to_port];
    if (queue.size() < kMaxQueued) queue.push_back({g_address, from_port, std::vector<uint8_t>(data, data + size)});
    return;
  }
  auto it = g_peers.find(to);
  if (it == g_peers.end()) it = g_peers.find(g_hub);
  if (it != g_peers.end()) SendTo(it->second.at, out.data(), out.size());
}

int AcfaTunnelReceive(uint16_t port, uint8_t* data, uint32_t size, uint32_t* from, uint16_t* from_port) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto it = g_waiting.find(port);
  if (it == g_waiting.end() || it->second.empty()) return -1;
  const Packet packet = std::move(it->second.front());
  it->second.pop_front();
  const uint32_t n = std::min<uint32_t>(uint32_t(packet.data.size()), size);
  if (n) std::memcpy(data, packet.data.data(), n);
  *from = packet.from;
  *from_port = packet.from_port;
  return int(n);
}
