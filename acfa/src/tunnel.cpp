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
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include <rex/logging.h>

namespace tunnel {
namespace {

constexpr DWORD kTickMs = 100;

std::mutex g_mutex;  // everything below
std::unique_ptr<Core> g_core;
SOCKET g_socket = INVALID_SOCKET;
std::thread g_thread;
uint32_t g_address = 0;
bool g_partner = false;
std::u16string g_name;
std::atomic<bool> g_open{false};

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
    // (WSAETIMEDOUT: time for a Tick. The others are one datagram's trouble, not the socket's. Anything else: it was closed.)
    if (n < 0 && e != WSAETIMEDOUT && e != WSAEMSGSIZE && e != WSAECONNRESET && e != WSAENETRESET) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_socket != s) return;
    const uint64_t now = Now();
    if (n > 0) g_core->Arrived(buffer.data(), size_t(n), {ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)}, now);
    if (now - ticked >= kTickMs) {
      g_core->Tick(now);
      ticked = now;
    }
  }
}

}  // namespace

bool Open(const Game& game, uint16_t port, const std::string& bind_to, std::string* error) {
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
      game, port != 0, g_address, [s](const Endpoint& to, const uint8_t* p, size_t n) { SendTo(s, to, p, n); }, Random,
      [](const std::string& text) { REXLOG_INFO("[tunnel] {}", text); });
  g_core->SetPartner(g_partner);
  g_core->SetName(g_name, Now());
  g_socket = s;
  g_thread = std::thread(Listen, s);
  g_open = true;
  REXLOG_INFO("[tunnel] open on port {}{}, this copy is {}", ntohs(me.sin_port), port ? " (host)" : "", AddressText(g_address));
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
