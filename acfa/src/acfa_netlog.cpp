// Armored Core: For Answer - network call trace and SYSTEM LINK fixes (from the Armored Core 4 port) (testing). With acfa_log_net on, every socket and XNet call the game makes is logged
// (arguments and result), so SYSTEM LINK can be worked out from facts: what a created match sends, what the game waits for.
// Read-only: each hook calls the original unchanged.

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "ws2_32.lib")

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <random>
#include <vector>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/function_dispatcher.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xsocket.h>

#include "acfa_online.h"
#include "tunnel.h"

REXCVAR_DEFINE_BOOL(acfa_log_net, false, "ACFA", "Log every socket and XNet call the game makes (testing)");

REXCVAR_DEFINE_BOOL(acfa_net_link, true, "ACFA", "SYSTEM LINK: report an Ethernet link to the game (the SDK reports none, so the game never tried the network)");

REXCVAR_DEFINE_BOOL(acfa_net_reuse, true, "ACFA", "SYSTEM LINK: bind sockets with address reuse so two copies of the game on one PC can both listen on the game's ports");

REXCVAR_DEFINE_STRING(acfa_net_ip, "", "ACFA",
                      "SYSTEM LINK: this copy's own IPv4 address (empty: the PC's LAN address). Two copies on one PC use 127.0.0.2 and 127.0.0.3 (never 127.0.0.1: the game takes it for no address)");
REXCVAR_DEFINE_STRING(acfa_net_announce, "", "ACFA",
                      "SYSTEM LINK: the address this copy announces in its XNADDR instead of its own (testing: a host behind NAT announces a private address)");
REXCVAR_DEFINE_STRING(acfa_net_peers, "", "ACFA",
                      "SYSTEM LINK: comma-separated addresses the session search is sent to instead of a LAN broadcast (empty: broadcast), e.g. 127.0.0.2,127.0.0.3");

void AcfaEarlyProfileId();

REX_EXTERN(__imp__sub_82881A50);  // the game's fatal-assert (formats a message, then stores to address 0)
REX_EXTERN(__imp__sub_829639B0);  // socket(owner, af, type, proto)
REX_EXTERN(__imp__sub_829639C8);  // closesocket(owner, s)
REX_EXTERN(__imp__sub_829639E8);  // ioctlsocket(owner, s, cmd, argp)
REX_EXTERN(__imp__sub_82963A00);  // setsockopt(owner, s, level, name, val, len)
REX_EXTERN(__imp__sub_82963A40);  // getsockname(owner, s, addr, lenp)
REX_EXTERN(__imp__sub_82963A58);  // bind(owner, s, addr, len)
REX_EXTERN(__imp__sub_82963A80);  // recvfrom(owner, s, buf, len, flags, from, fromlenp)
REX_EXTERN(__imp__sub_82963AA0);  // sendto(owner, s, buf, len, flags, to, tolen)
REX_EXTERN(__imp__sub_82779F40);  // XNetStartup(params)
REX_EXTERN(__imp__sub_8277A010);  // XNetCreateKey(kid, key)
REX_EXTERN(__imp__sub_8277A020);  // XNetRegisterKey(kid, key)
REX_EXTERN(__imp__sub_8277A040);  // XNetXnAddrToInAddr(xnaddr, kid, inaddr)
REX_EXTERN(__imp__sub_8277A058);  // XNetInAddrToXnAddr(inaddr, xnaddr, kid)
REX_EXTERN(__imp__sub_8277A0C0);  // XNetGetTitleXnAddr(xnaddr)
REX_EXTERN(__imp__sub_8277A0D0);  // XNetGetEthernetLinkStatus()

namespace {
bool On() { return REXCVAR_GET(acfa_log_net); }

uint32_t Be32(const uint8_t* base, uint32_t a) {
  return (uint32_t(base[a]) << 24) | (uint32_t(base[a + 1]) << 16) | (uint32_t(base[a + 2]) << 8) | base[a + 3];
}

// "AF 2 port 3074 addr 192.168.1.5" for a guest sockaddr_in.
std::string Addr(const uint8_t* base, uint32_t a) {
  if (!a) return "(null)";
  char b[96];
  std::snprintf(b, sizeof b, "af %u port %u addr %u.%u.%u.%u", (base[a] << 8) | base[a + 1], (base[a + 2] << 8) | base[a + 3],
                base[a + 4], base[a + 5], base[a + 6], base[a + 7]);
  return b;
}

std::string Hex(const uint8_t* base, uint32_t a, uint32_t n) {
  if (!a) return "";
  if (n > 48) n = 48;
  std::string s;
  char b[4];
  for (uint32_t i = 0; i < n; ++i) { std::snprintf(b, sizeof b, "%02X", base[a + i]); s += b; if ((i & 3) == 3) s += ' '; }
  return s;
}

// The host socket behind a guest socket handle (the SDK keeps it in an XSocket object).
uint64_t HostSocket(uint32_t handle) {
  auto sock = REX_KERNEL_OBJECTS()->LookupObject<rex::system::XSocket>(handle);
  return sock ? sock->native_handle() : ~0ull;
}
void HostOption(uint32_t handle, int level, int name, int value) {
  const uint64_t h = HostSocket(handle);
  if (h == ~0ull) return;
  const int r = setsockopt(static_cast<SOCKET>(h), level, name, reinterpret_cast<const char*>(&value), sizeof value);
  if (On()) REXLOG_INFO("[acfa] net: host setsockopt(socket {}, level {}, name {}, {}) = {}", handle, level, name, value, r);
}
// Where a guest socket really listens on this PC (not what the game asked for), for the log.
std::string ListensOn(uint32_t handle) {
  sockaddr_in me{};
  int length = sizeof me;
  char ip[INET_ADDRSTRLEN] = "";
  if (getsockname(static_cast<SOCKET>(HostSocket(handle)), reinterpret_cast<sockaddr*>(&me), &length) != 0) return "nothing";
  inet_ntop(AF_INET, &me.sin_addr, ip, sizeof ip);
  return std::string(ip) + ":" + std::to_string(ntohs(me.sin_port));
}

// This copy's IPv4 address (network byte order bytes as a host-order u32, a.b.c.d = 0xAABBCCDD): acfa_net_ip, else the address of
// the interface the PC would use to reach the LAN, else 127.0.0.2.
uint32_t ParseIp(const std::string& t) {
  in_addr a{};
  if (inet_pton(AF_INET, t.c_str(), &a) == 1) return ntohl(a.s_addr);
  return 0;
}
uint32_t LocalIp() {
  if (tunnel::IsOpen()) return tunnel::LocalAddress();  // ONLINE
  const std::string cfg = REXCVAR_GET(acfa_net_ip);
  if (!cfg.empty()) { if (uint32_t v = ParseIp(cfg)) return v; }
  static uint32_t detected = 0;
  if (!detected) {
    SOCKET t = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in to{};
    to.sin_family = AF_INET;
    to.sin_port = htons(53);
    inet_pton(AF_INET, "192.0.2.1", &to.sin_addr);  // nothing is sent: connect only picks the interface
    if (connect(t, reinterpret_cast<sockaddr*>(&to), sizeof to) == 0) {
      sockaddr_in me{};
      int ml = sizeof me;
      if (getsockname(t, reinterpret_cast<sockaddr*>(&me), &ml) == 0) detected = ntohl(me.sin_addr.s_addr);
    }
    closesocket(t);
    if (!detected) detected = 0x7F000002;  // (not 127.0.0.1: see "local station" below)
  }
  return detected;
}
// An address or a name (looked up once and remembered, a name that is not found included).
uint32_t ResolveHost(const std::string& text) {
  if (text.empty()) return 0;
  if (uint32_t v = ParseIp(text)) return v;
  static std::mutex mutex;
  static std::vector<std::pair<std::string, uint32_t>> known;
  std::lock_guard<std::mutex> lock(mutex);
  for (const auto& [name, ip] : known) if (name == text) return ip;
  uint32_t found = 0;
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_DGRAM;
  addrinfo* res = nullptr;
  if (getaddrinfo(text.c_str(), nullptr, &hints, &res) == 0 && res) {
    found = ntohl(reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr);
    freeaddrinfo(res);
  }
  REXLOG_INFO("[acfa] net: {} is {}.{}.{}.{}", text, found >> 24, (found >> 16) & 255, (found >> 8) & 255, found & 255);
  known.push_back({text, found});
  return found;
}
std::vector<uint32_t> Peers() {
  std::vector<uint32_t> out;
  const std::string cfg = REXCVAR_GET(acfa_net_peers);
  size_t i = 0;
  while (i <= cfg.size()) {
    size_t j = cfg.find(',', i);
    if (j == std::string::npos) j = cfg.size();
    if (uint32_t v = ResolveHost(cfg.substr(i, j - i))) out.push_back(v);
    i = j + 1;
  }
  return out;
}
// The port each of the game's sockets is bound to. While ONLINE is on, what the game sends and fetches goes through
// tunnel.cpp by these numbers, and its own sockets carry nothing.
std::mutex g_ports_mutex;
std::map<uint32_t, uint16_t> g_ports;
void NotePort(uint32_t socket, uint16_t port) {
  std::lock_guard<std::mutex> lock(g_ports_mutex);
  if (port) g_ports[socket] = port; else g_ports.erase(socket);
}
uint16_t PortOf(uint32_t socket) {
  std::lock_guard<std::mutex> lock(g_ports_mutex);
  const auto it = g_ports.find(socket);
  return it == g_ports.end() ? 0 : it->second;
}
uint16_t AddrPort(const uint8_t* base, uint32_t addr) { return uint16_t((base[addr + 2] << 8) | base[addr + 3]); }
void PutIp(uint8_t* base, uint32_t a, uint32_t ip) {
  base[a] = uint8_t(ip >> 24); base[a + 1] = uint8_t(ip >> 16); base[a + 2] = uint8_t(ip >> 8); base[a + 3] = uint8_t(ip);
}
// Fills a guest XNADDR (ina, inaOnline, wPortOnline, abEnet[6], abOnline[20]) for this copy: the SDK leaves the address at
// 127.0.0.1 and the MAC uninitialised, so two copies (or two PCs) would look identical to each other.
void FillXnAddr(uint8_t* base, uint32_t xn, uint32_t ip) {
  std::memset(base + xn, 0, 36);
  PutIp(base, xn, ip);
  base[xn + 10] = 0x02; base[xn + 11] = 0x00;
  PutIp(base, xn + 12, ip);
}
}  // namespace

// This PC's address as the NETWORK page shows it (what another player types to find a match hosted here).
std::string AcfaNetLocalAddressText() {
  const uint32_t ip = LocalIp();
  char b[32];
  std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
  return b;
}

REX_HOOK_RAW(sub_829639B0) {
  const uint32_t af = ctx.r3.u32, type = ctx.r4.u32, proto = ctx.r5.u32;
  __imp__sub_829639B0(ctx, base);
  if (On()) REXLOG_INFO("[acfa] net: socket(af {}, type {}, proto {}) = {}", af, type, proto, ctx.r3.s32);
}

REX_HOOK_RAW(sub_829639C8) {
  const uint32_t s = ctx.r3.u32;
  NotePort(s, 0);
  __imp__sub_829639C8(ctx, base);
  if (On()) REXLOG_INFO("[acfa] net: closesocket({}) = {}", s, ctx.r3.s32);
}

REX_HOOK_RAW(sub_82963A00) {
  const uint32_t s = ctx.r3.u32, level = ctx.r4.u32, name = ctx.r5.u32, val = ctx.r6.u32, len = ctx.r7.u32;
  __imp__sub_82963A00(ctx, base);
  // The SDK accepts SO_BROADCAST (Xbox 0xFFFF / 0x20) but never sets it on the host socket, so a broadcast send fails with
  // WSAEACCES (10013). Set it here.
  if (level == 0xFFFF && name == 0x20 && val && Be32(base, val)) HostOption(s, SOL_SOCKET, SO_BROADCAST, 1);
  if (On()) REXLOG_INFO("[acfa] net: setsockopt({}, level {:X}, name {}, value {}, len {}) = {}", s, level, name,
                        (val && len >= 4) ? Be32(base, val) : 0, len, ctx.r3.s32);
}

REX_HOOK_RAW(sub_829639E8) {
  const uint32_t s = ctx.r3.u32, cmd = ctx.r4.u32, argp = ctx.r5.u32;
  __imp__sub_829639E8(ctx, base);
  if (On()) REXLOG_INFO("[acfa] net: ioctlsocket({}, cmd {:X}, arg {}) = {}", s, cmd, argp ? Be32(base, argp) : 0, ctx.r3.s32);
}

REX_HOOK_RAW(sub_82963A58) {
  const uint32_t s = ctx.r3.u32, addr = ctx.r4.u32;
  if (REXCVAR_GET(acfa_net_reuse)) HostOption(s, SOL_SOCKET, SO_REUSEADDR, 1);
  // With an explicit address for this copy, sockets bound to "any" are bound to it instead, so two copies on one PC (127.0.0.2 and
  // 127.0.0.3) each get their own datagrams on the same port numbers.
  // While ONLINE is on they carry nothing (see the tunnel), so they do not listen on the network either: any free port of 127.0.0.1.
  const uint32_t ip = Be32(base, addr + 4);
  const uint16_t port = AddrPort(base, addr);
  const bool online = tunnel::IsOpen();
  if (online) {
    PutIp(base, addr + 4, 0x7F000001);
    base[addr + 2] = base[addr + 3] = 0;
  } else if (!REXCVAR_GET(acfa_net_ip).empty() && ip == 0) {
    PutIp(base, addr + 4, ParseIp(REXCVAR_GET(acfa_net_ip)));
  }
  __imp__sub_82963A58(ctx, base);
  PutIp(base, addr + 4, ip);
  base[addr + 2] = uint8_t(port >> 8);
  base[addr + 3] = uint8_t(port);
  if (ctx.r3.s32 == 0) NotePort(s, port);
  if (On()) REXLOG_INFO("[acfa] net: bind({}, {}) = {}, it listens on {}", s, Addr(base, addr), ctx.r3.s32, ListensOn(s));
}

REX_HOOK_RAW(sub_82963A40) {
  const uint32_t s = ctx.r3.u32, addr = ctx.r4.u32;
  __imp__sub_82963A40(ctx, base);
  if (const uint16_t port = PortOf(s); port && addr && ctx.r3.s32 >= 0 && tunnel::IsOpen()) {  // (the port it asked for, not the stand-in)
    base[addr + 2] = uint8_t(port >> 8);
    base[addr + 3] = uint8_t(port);
  }
  if (On()) REXLOG_INFO("[acfa] net: getsockname({}) = {} ({})", s, ctx.r3.s32, Addr(base, addr));
}

REX_HOOK_RAW(sub_82963AA0) {
  const uint32_t s = ctx.r3.u32, buf = ctx.r4.u32, len = ctx.r5.u32, flags = ctx.r6.u32, to = ctx.r7.u32;
  const bool is_broadcast = to && Be32(base, to + 4) == 0xFFFFFFFFu;
  if (to && tunnel::IsOpen()) {  // ONLINE
    tunnel::Send(PortOf(s), Be32(base, to + 4), AddrPort(base, to), base + buf, len);
    if (On()) REXLOG_INFO("[acfa] net: sendto({}, {} bytes to {}) through the tunnel : {}", s, len, Addr(base, to), Hex(base, buf, len));
    ctx.r3.s64 = len;
    return;
  }
  // (For Answer: a list of peers alone is enough. Its search carries the searcher's own address and the host answers that address
  // directly, so a player who lists the host's address in acfa_net_peers finds a match that is not on their LAN.)
  // A copy with its own LAN address (acfa_net_ip, e.g. a second address on a test LAN adapter) and no peer list sends the way a PC
  // with that address does: real broadcasts, below. Only a loopback address (127.x, which cannot broadcast) or a peer list takes
  // this way.
  const std::string own = REXCVAR_GET(acfa_net_ip);
  if (to && ((!own.empty() && (ParseIp(own) >> 24) == 127) || !Peers().empty())) {
    // This copy has its own address (two copies on one PC): the SDK turns the destination of every datagram on a socket flagged for
    // broadcast into the broadcast address (the send then fails as unreachable from a loopback address), so the datagram is sent
    // straight from the host socket: to the peers instead of a broadcast, to the given address otherwise.
    const uint64_t h = HostSocket(s);
    sockaddr_in to_in{};
    to_in.sin_family = AF_INET;
    to_in.sin_port = htons(uint16_t((base[to + 2] << 8) | base[to + 3]));
    int sent = -1, e = 0;
    const uint16_t to_port = AddrPort(base, to);
    std::vector<std::pair<uint32_t, uint16_t>> dests;
    if (is_broadcast) { for (uint32_t d : Peers()) dests.push_back({d, to_port}); }
    else dests.push_back({Be32(base, to + 4), to_port});
    for (const auto& [d, port] : dests) {
      to_in.sin_addr.s_addr = htonl(d);
      to_in.sin_port = htons(port);
      const int r = sendto(static_cast<SOCKET>(h), reinterpret_cast<const char*>(base + buf), int(len), int(flags), reinterpret_cast<sockaddr*>(&to_in), sizeof to_in);
      if (r >= 0) sent = r; else e = WSAGetLastError();
      if (On()) REXLOG_INFO("[acfa] net: sendto({}, {} bytes to {}.{}.{}.{}:{}{}) = {} (host error {}) : {}", s, len, d >> 24, (d >> 16) & 255, (d >> 8) & 255, d & 255,
                            port, is_broadcast ? " [broadcast sent to a peer]" : "", r, r < 0 ? e : 0, Hex(base, buf, len));
    }
    if (dests.empty() && is_broadcast) sent = int(len);  // nobody to tell: the broadcast is "sent"
    ctx.r3.s64 = sent >= 0 ? sent : -1;
    return;
  }
  if (to && !is_broadcast) {
    // A datagram to one address goes straight from the host socket to it. The SDK's own send fails on a socket flagged for
    // broadcast (WSAENETUNREACH, 10051: the join after a LAN search never reached the host).
    sockaddr_in to_in{};
    to_in.sin_family = AF_INET;
    to_in.sin_port = htons(AddrPort(base, to));
    std::memcpy(&to_in.sin_addr, base + to + 4, 4);
    const int r = sendto(static_cast<SOCKET>(HostSocket(s)), reinterpret_cast<const char*>(base + buf), int(len), int(flags),
                         reinterpret_cast<sockaddr*>(&to_in), sizeof to_in);
    const int e = r < 0 ? WSAGetLastError() : 0;
    ctx.r3.s64 = r;
    if (On()) REXLOG_INFO("[acfa] net: sendto({}, {} bytes to {}) = {} (host error {}) : {}", s, len, Addr(base, to), r, e, Hex(base, buf, len));
    return;
  }
  __imp__sub_82963AA0(ctx, base);
  int err = ctx.r3.s32 < 0 ? WSAGetLastError() : 0;
  bool proxied = false;
  if (err == WSAEACCES && to) {
    // The game's host socket refuses broadcast datagrams with WSAEACCES (10013) although SO_BROADCAST reads back as set (a fresh
    // socket sends them fine; the cause was not found). Send from a short-lived socket bound to the same local port instead, so
    // the datagram carries the same source port, and report the send as done.
    const uint64_t h = HostSocket(s);
    sockaddr_in me{};
    int ml = sizeof me;
    getsockname(static_cast<SOCKET>(h), reinterpret_cast<sockaddr*>(&me), &ml);
    sockaddr_in to_in{};
    to_in.sin_family = AF_INET;
    to_in.sin_port = htons(uint16_t((base[to + 2] << 8) | base[to + 3]));
    std::memcpy(&to_in.sin_addr, base + to + 4, 4);
    SOCKET t = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int one = 1;
    setsockopt(t, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&one), sizeof one);
    setsockopt(t, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
    bind(t, reinterpret_cast<sockaddr*>(&me), sizeof me);
    const int r2 = sendto(t, reinterpret_cast<const char*>(base + buf), int(len), int(flags), reinterpret_cast<sockaddr*>(&to_in), sizeof to_in);
    err = r2 < 0 ? WSAGetLastError() : 0;
    closesocket(t);
    if (r2 >= 0) { ctx.r3.s64 = r2; proxied = true; }
  }
  if (On()) REXLOG_INFO("[acfa] net: sendto({}, {} bytes to {}) = {}{} (host error {}) : {}", s, len, Addr(base, to), ctx.r3.s32, proxied ? " via proxy socket" : "", err, Hex(base, buf, len));
}

REX_HOOK_RAW(sub_82963A80) {
  const uint32_t s = ctx.r3.u32, buf = ctx.r4.u32, size = ctx.r5.u32, from = ctx.r7.u32;
  if (tunnel::IsOpen()) {  // ONLINE
    uint32_t ip = 0;
    uint16_t port = 0;
    const int n = tunnel::Receive(PortOf(s), base + buf, size, &ip, &port);
    if (n >= 0) {
      if (from) {
        std::memset(base + from, 0, 16);
        base[from + 1] = AF_INET;
        base[from + 2] = uint8_t(port >> 8);
        base[from + 3] = uint8_t(port);
        PutIp(base, from + 4, ip);
      }
      ctx.r3.s64 = n;
      if (On()) REXLOG_INFO("[acfa] net: recvfrom({}) = {} bytes from {} through the tunnel : {}", s, n, Addr(base, from), Hex(base, buf, uint32_t(n)));
      return;
    }
    // Nothing waiting: the game's own socket says so the way the game expects. (What does arrive on it is not ONLINE's: a SYSTEM LINK search
    // on this network. It is dropped.)
    const PPCContext asked = ctx;
    for (int i = 0; i < 16; ++i) {
      ctx = asked;
      __imp__sub_82963A80(ctx, base);
      if (ctx.r3.s32 < 0) return;
    }
    ctx.r3.s64 = -1;
    return;
  }
  // An empty datagram is dropped: the game sends none, and takes one for a connection that ended. From an address it does not know, that is a
  // fatal error ("Got completion from unknown destination").
  const PPCContext asked = ctx;
  do {
    ctx = asked;
    __imp__sub_82963A80(ctx, base);
  } while (ctx.r3.s32 == 0 && size != 0);
  const int32_t r = ctx.r3.s32;
  // The SDK stores the sender's port already in network order into a big-endian field, so the game would read it byte-swapped
  // (5003 as 35603). Swap it back.
  if (r > 0 && from) std::swap(base[from + 2], base[from + 3]);
  if (On() && r > 0) REXLOG_INFO("[acfa] net: recvfrom({}) = {} bytes from {} : {}", s, r, Addr(base, from), Hex(base, buf, uint32_t(r)));
}

// The parameters the game last started the network with (XNetStartupParams, 13 bytes), for XNetGetOpt below.
namespace {
uint8_t g_startup_params[13] = {13};
}  // namespace

REX_HOOK_RAW(sub_82779F40) {
  AcfaEarlyProfileId();
  const uint32_t p = ctx.r4.u32;
  if (p) std::memcpy(g_startup_params, base + p, sizeof g_startup_params);
  __imp__sub_82779F40(ctx, base);
  if (On()) REXLOG_INFO("[acfa] net: XNetStartup(params {:X}: {}) = {}", p, Hex(base, p, 12), ctx.r3.s32);
}

// XNetCreateKey(kid, key): the SDK returns 1 (failure) and leaves both buffers alone, and the game then gives up starting the
// SYSTEM LINK host ("Failed to start host service", Xbox360SystemLinkSession.cpp line 2395). Fill them with random bytes (a
// system-link key id has the top nibble 0) and report success.
REX_HOOK_RAW(sub_8277A010) {
  const uint32_t kid = ctx.r3.u32, key = ctx.r4.u32;
  const int32_t sdk = ctx.r3.s32;
  if (REXCVAR_GET(acfa_net_link) && kid && key) {
    std::random_device rd;
    for (int i = 0; i < 8; ++i) base[kid + i] = uint8_t(rd());
    base[kid] &= 0x0F;
    for (int i = 0; i < 16; ++i) base[key + i] = uint8_t(rd());
    ctx.r3.s64 = 0;
  } else {
    __imp__sub_8277A010(ctx, base);
  }
  if (On()) REXLOG_INFO("[acfa] net: XNetCreateKey() = {} (kid {}, key {})", ctx.r3.s32, Hex(base, kid, 8), Hex(base, key, 16));
  (void)sdk;
}

REX_HOOK_RAW(sub_8277A020) {
  const uint32_t kid = ctx.r3.u32, key = ctx.r4.u32;
  __imp__sub_8277A020(ctx, base);
  if (REXCVAR_GET(acfa_net_link)) ctx.r3.s64 = 0;
  if (On()) REXLOG_INFO("[acfa] net: XNetRegisterKey(kid {}, key {}) = {}", Hex(base, kid, 8), Hex(base, key, 16), ctx.r3.s32);
}

REX_HOOK_RAW(sub_8277A040) {
  const uint32_t xn = ctx.r3.u32, kid = ctx.r4.u32, ina = ctx.r5.u32;
  __imp__sub_8277A040(ctx, base);
  // The SDK reports failure (1) and leaves the output alone; the address is the XNADDR's own (a LAN or loopback address).
  if (REXCVAR_GET(acfa_net_link) && xn && ina) {
    std::memcpy(base + ina, base + xn, 4);
    if (tunnel::IsOpen()) AcfaOnlineJoining(Be32(base, ina));
    ctx.r3.s64 = 0;
  }
  if (On()) REXLOG_INFO("[acfa] net: XNetXnAddrToInAddr(xnaddr {}, kid {}) = {} (in_addr {})", Hex(base, xn, 36), Hex(base, kid, 8), ctx.r3.s32, ina ? Hex(base, ina, 4) : "");
}

REX_HOOK_RAW(sub_8277A058) {
  const uint32_t ina = ctx.r3.u32, xn = ctx.r4.u32;
  __imp__sub_8277A058(ctx, base);
  if (REXCVAR_GET(acfa_net_link) && xn) { FillXnAddr(base, xn, ina); ctx.r3.s64 = 0; }
  if (On()) REXLOG_INFO("[acfa] net: XNetInAddrToXnAddr(in_addr {:08X}) = {} (xnaddr {})", ina, ctx.r3.s32, Hex(base, xn, 36));
}

REX_HOOK_RAW(sub_8277A0C0) {
  const uint32_t xn = ctx.r3.u32;
  __imp__sub_8277A0C0(ctx, base);
  if (REXCVAR_GET(acfa_net_link) && xn) {
    const uint32_t announce = ParseIp(REXCVAR_GET(acfa_net_announce));
    FillXnAddr(base, xn, announce ? announce : LocalIp());
  }
  if (On()) REXLOG_INFO("[acfa] net: XNetGetTitleXnAddr() = {:X} (xnaddr {})", ctx.r3.u32, Hex(base, xn, 36));
}

REX_HOOK_RAW(sub_8277A0D0) {
  __imp__sub_8277A0D0(ctx, base);
  const uint32_t sdk = ctx.r3.u32;
  // The SDK answers 0 (no cable) and the game then never opens a socket for SYSTEM LINK. Report an active 100 Mbit full-duplex
  // link (XNET_ETHERNET_LINK_ACTIVE 1 | 100MBPS 2 | FULL_DUPLEX 8).
  if (REXCVAR_GET(acfa_net_link) && sdk == 0) ctx.r3.u64 = 0x0B;
  if (On()) REXLOG_INFO("[acfa] net: XNetGetEthernetLinkStatus() = {:X} (SDK said {:X})", ctx.r3.u32, sdk);
}

// With acfa_log_net on: when the game reads or writes a guest address below 0x1000 (a null-ish pointer), log the host call stack
// (the game's recompiled functions show up as sub_XXXXXXXX) before the SDK reports the unhandled fault.
namespace {
LONG CALLBACK NullDerefLogger(PEXCEPTION_POINTERS ep) {
  if (!REXCVAR_GET(acfa_log_net)) return EXCEPTION_CONTINUE_SEARCH;
  if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || ep->ExceptionRecord->NumberParameters < 2)
    return EXCEPTION_CONTINUE_SEARCH;
  const uint64_t addr = ep->ExceptionRecord->ExceptionInformation[1];
  if ((addr & 0xFFFFFFFF) >= 0x1000 || (addr >> 32) == 0) return EXCEPTION_CONTINUE_SEARCH;
  static bool once = false;
  if (once) return EXCEPTION_CONTINUE_SEARCH;
  once = true;
  HANDLE proc = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(proc, nullptr, TRUE);
  void* frames[48];
  const USHORT n = CaptureStackBackTrace(0, 48, frames, nullptr);
  REXLOG_ERROR("[acfa] null deref at {:X}, host stack:", addr);
  alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 256];
  for (USHORT i = 0; i < n; ++i) {
    auto* sym = reinterpret_cast<SYMBOL_INFO*>(buf);
    sym->SizeOfStruct = sizeof(SYMBOL_INFO);
    sym->MaxNameLen = 255;
    DWORD64 disp = 0;
    if (SymFromAddr(proc, reinterpret_cast<DWORD64>(frames[i]), &disp, sym))
      REXLOG_ERROR("[acfa]   {} {}+{:X}", i, sym->Name, disp);
    else
      REXLOG_ERROR("[acfa]   {} {}", i, frames[i]);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
const bool g_veh = (AddVectoredExceptionHandler(1, NullDerefLogger), true);
}  // namespace

namespace {
std::string GuestStr(const uint8_t* base, uint32_t a) {
  if (a < 0x10000 || a > 0xBFFFFFFF) { char b[16]; std::snprintf(b, sizeof b, "%X", a); return b; }
  std::string r;
  for (int i = 0; i < 200 && base[a + i]; ++i) r += char(base[a + i]);
  return r;
}
}  // namespace

REX_HOOK_RAW(sub_82881A50) {
  if (REXCVAR_GET(acfa_log_net)) {
    REXLOG_ERROR("[acfa] game assert: format \"{}\" args {} | {} | {}", std::string("(format not looked up)"), GuestStr(base, ctx.r3.u32),
                 GuestStr(base, ctx.r4.u32), GuestStr(base, ctx.r5.u32));
  }
  __imp__sub_82881A50(ctx, base);
}

// --- From the Armored Core 4 port's profile code: the parts SYSTEM LINK needs ---

// WSAEventSelect(socket, event, mask): on the console this also puts the socket in non-blocking mode (the events say when to
// read). The SDK's version is an empty stub, so the game's sockets stayed blocking, and a recvfrom with no data waited for ever
// while holding the network lock the main thread needs. This sets non-blocking mode (blocking again for an empty mask) and
// reports success.
REX_EXTERN(__imp__sub_82963AC0);  // WSAEventSelect(socket, event, mask)
REX_EXTERN(__imp__sub_82963AF8);  // WSAWaitForMultipleEvents(count, events, wait_all, timeout, alertable)
REX_EXTERN(__imp__NetDll_ioctlsocket);
REX_HOOK_RAW(sub_82963AC0) {
  const uint32_t socket = ctx.r3.u32, event = ctx.r4.u32, mask = ctx.r5.u32;
  if (On()) REXLOG_INFO("[acfa] net: WSAEventSelect(socket {:X}, event {:X}, mask {:X})", socket, event, mask);
  const uint64_t lr = ctx.lr, sp = ctx.r1.u64;
  const uint32_t scratch = uint32_t(sp) - 0x40;  // below the stack pointer: free while this runs
  const uint32_t value = mask ? 1 : 0;
  base[scratch] = uint8_t(value >> 24);
  base[scratch + 1] = uint8_t(value >> 16);
  base[scratch + 2] = uint8_t(value >> 8);
  base[scratch + 3] = uint8_t(value);
  ctx.r3.u64 = 1;          // caller id
  ctx.r4.u64 = socket;
  ctx.r5.u64 = 0x8004667E;  // FIONBIO
  ctx.r6.u64 = scratch;
  __imp__NetDll_ioctlsocket(ctx, base);
  ctx.r1.u64 = sp;
  ctx.lr = lr;
  ctx.r3.u64 = 0;          // success
}
// WSAWaitForMultipleEvents: the game's network thread polls with a zero timeout in a tight loop, so give the processor a moment
// each time (the events are never signalled by sockets here anyway).
REX_HOOK_RAW(sub_82963AF8) {
  const uint32_t timeout = ctx.r6.u32;
  __imp__sub_82963AF8(ctx, base);
  if (timeout == 0) Sleep(2);
}

// Player 1's profile ID is moved by this much: a second copy of the game on the same PC for SYSTEM LINK tests needs a different
// one, or the lobby sees the same player twice. The save folder follows the ID. The ID is a private member of the SDK's profile
// object; it is found by value once, when the network starts.
REXCVAR_DEFINE_INT32(acfa_xuid_offset, 0, "ACFA", "Added to player 1's profile ID (testing SYSTEM LINK with two copies on one PC)");
void AcfaEarlyProfileId() {
  static bool done = false;
  if (done) return;
  auto* state = REX_KERNEL_STATE();
  if (!state || !state->user_profile()) return;
  done = true;
  if (!REXCVAR_GET(acfa_xuid_offset)) return;
  constexpr uint64_t kPlayer1Xuid = 0xB13EBABEBABEBABE;
  auto* bytes = reinterpret_cast<uint8_t*>(state->user_profile());
  for (size_t off = 0; off + 8 <= 256; off += 8) {
    uint64_t value;
    std::memcpy(&value, bytes + off, 8);
    if (value == kPlayer1Xuid) {
      value += uint64_t(int64_t(REXCVAR_GET(acfa_xuid_offset)));
      std::memcpy(bytes + off, &value, 8);
      REXLOG_INFO("[acfa] profiles: profile ID moved to {:X}", value);
      return;
    }
  }
  REXLOG_WARN("[acfa] profiles: could not find the profile ID to move");
}

// --- Call trace of the session calls (testing; each calls the original unchanged) ---
#define ACFA_TRACE(addr, name)                                                                                             REX_EXTERN(__imp__sub_##addr);                                                                                           REX_HOOK_RAW(sub_##addr) {                                                                                                 const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, c = ctx.r5.u32, d = ctx.r6.u32, lr = uint32_t(ctx.lr);                   __imp__sub_##addr(ctx, base);                                                                                            if (On()) REXLOG_INFO("[acfa] net: " name "({:X}, {:X}, {:X}, {:X}) = {:X} (lr {:08X})", a, b, c, d, ctx.r3.u32, lr);   }
// The matching layer (NexusRevolution2; nothing of it pairs with Armored Core 4's code):
ACFA_TRACE(826940E0, "match: join start")     // ENTER MATCH ("Joining Session")
ACFA_TRACE(829EF148, "link session: make key")  // Xbox360SystemLinkSession: XNetCreateKey, then the host service
ACFA_TRACE(829EF6F0, "link session: start")
// The session's start (sub_829EB130, on its own thread) first waits in sub_829E8DD8 for the "local station" the
// matching manager (0x82DFF840, +0x14) keeps, checking every 1/60 s for ever. The manager makes that object when the
// SYSTEM LINK screen starts the network (sub_829E4790 > sub_829CDED0 > sub_829CDBB8), and sub_829CDBB8 makes none
// when this console's address is 127.0.0.1: the wait then never ends and "..Create Session.." stays up with no
// socket opened. So a copy of the game must not be given 127.0.0.1 (LocalIp above falls back to 127.0.0.2, and the
// two-copy test uses 127.0.0.2 and 127.0.0.3).
ACFA_TRACE(829CDED0, "match: local station set")

// XNetGetOpt(option, buffer, length). For Answer's matching library asks for option 1 (the startup parameters) before
// it will host or join anything, raises the number of keys in them and starts the network again with them
// (sub_829E4790); until the call works its session start waits for ever ("..Create Session.." stays up, with no
// socket opened). The SDK does not answer it, so the parameters the game last started the network with are given back.
REX_EXTERN(__imp__sub_8277A0D8);  // XNetGetOpt
REX_HOOK_RAW(sub_8277A0D8) {
  const uint32_t option = ctx.r3.u32, buffer = ctx.r4.u32, length = ctx.r5.u32;
  __imp__sub_8277A0D8(ctx, base);
  const int32_t sdk = ctx.r3.s32;
  if (REXCVAR_GET(acfa_net_link) && sdk != 0 && option == 1 && buffer) {
    std::memcpy(base + buffer, g_startup_params, sizeof g_startup_params);
    if (length) { base[length] = 0; base[length + 1] = 0; base[length + 2] = 0; base[length + 3] = sizeof g_startup_params; }
    ctx.r3.s64 = 0;
  }
  if (On()) REXLOG_INFO("[acfa] net: XNetGetOpt(option {}) = {} (SDK said {}; {})", option, ctx.r3.s32, sdk, Hex(base, buffer, 13));
}

// A search is sent twice, in two versions of the protocol, one right after the other. The socket's buffer holds one search with
// conditions (CUSTOM MATCH: nearly 300 bytes) but not two, and when the second does not fit the whole search is given up at once:
// "No rooms found". (SYSTEM LINK, which this code is for, searches without conditions: 125 bytes.) The network's own thread empties
// the buffer within milliseconds, so the second one waits for that.
REX_EXTERN(__imp__sub_829F0D38);  // the search: write it (search, stream, conditions, protocol)
REX_HOOK_RAW(sub_829F0D38) {
  constexpr uint32_t kSpaceLeft = 2 * 4;  // (in the stream's function table)
  static uint32_t most = 0;
  const PPCContext asked = ctx;
  const uint32_t stream = ctx.r4.u32;
  uint32_t space = 0, waited = 0;
  for (; waited < 250; waited += 5) {
    ctx = asked;
    ctx.r3.u64 = stream;
    const uint32_t function = Be32(base, Be32(base, stream) + kSpaceLeft);
    PPCFunc* const call = REX_KERNEL_STATE()->function_dispatcher()->GetFunction(function);
    if (!call) break;
    call(ctx, base);
    space = ctx.r3.u32;
    if (space >= most) break;
    Sleep(5);
  }
  most = std::max(most, space);
  ctx = asked;
  __imp__sub_829F0D38(ctx, base);
  if (On()) REXLOG_INFO("[acfa] net: search written = {} (room for {} bytes after {} ms)", ctx.r3.u32 & 0xFF, space, waited);
}
