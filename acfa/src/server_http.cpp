// Requests to the matchmaking server. See server_http.h.

#include "server_http.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>

namespace server_http {
namespace {

struct Closer {
  void operator()(void* h) const { WinHttpCloseHandle(h); }
};
using Handle = std::unique_ptr<void, Closer>;

constexpr int kTimeoutMs = 5000;
constexpr auto kMostTime = std::chrono::seconds(20);  // (for the whole answer: a server may not keep the game waiting by dripping it)
constexpr size_t kMostBody = 65536;

std::mutex g_mutex;
std::filesystem::path g_file;
std::map<std::string, std::string> g_trusted;  // base -> fingerprint

std::wstring Wide(const std::string& s) { return std::wstring(s.begin(), s.end()); }  // (addresses and JSON keys: plain ASCII)

std::string Words(DWORD error) {
  switch (error) {
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return "The server's name was not found";
    case ERROR_WINHTTP_TIMEOUT: return "The server did not answer in time";
    case ERROR_WINHTTP_CANNOT_CONNECT: return "Nothing answers at the server's address";
    case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
    case ERROR_WINHTTP_CONNECTION_ERROR: return "The server does not speak HTTPS there";
    default: return "The server did not answer (" + std::to_string(error) + ")";
  }
}

std::string CertificateWords(DWORD flags) {
  if (flags & WINHTTP_CALLBACK_STATUS_FLAG_CERT_REVOKED) return "The server's certificate was withdrawn";
  if (flags & WINHTTP_CALLBACK_STATUS_FLAG_CERT_DATE_INVALID) return "The server's certificate has run out (or this PC's clock is wrong)";
  if (flags & WINHTTP_CALLBACK_STATUS_FLAG_CERT_CN_INVALID) return "The server's certificate is for another name";
  return "The server's certificate is not valid";
}

std::string Hex(std::string s) {
  std::string out;
  for (char c : s) {
    if (c == ' ' || c == ':' || c == '-') continue;
    if (!std::isxdigit(uint8_t(c))) return "";
    out.push_back(char(std::toupper(uint8_t(c))));
  }
  return out.size() == 64 ? out : "";
}

std::string Fingerprint(const CERT_CONTEXT* cert) {
  BYTE hash[32];
  DWORD size = sizeof hash;
  if (!CertGetCertificateContextProperty(cert, CERT_SHA256_HASH_PROP_ID, hash, &size) || size != sizeof hash) return "";
  std::string out;
  for (BYTE b : hash) {
    out.push_back("0123456789ABCDEF"[b >> 4]);
    out.push_back("0123456789ABCDEF"[b & 15]);
  }
  return out;
}

// What WinHTTP says during one request.
struct Watch {
  std::string expected;   // pinned: the only fingerprint the server may have
  bool pinned = false;
  bool checked = false;   // the certificate was looked at, and is the expected one
  bool refused = false;
  std::string seen;
  DWORD flags = 0;        // what Windows found wrong with the certificate
};

// Pinned: Windows' own checks are off, so this is the check. It runs when the connection is encrypted and before the request goes out;
// closing the request here is how WinHTTP lets a program stop it (the sending call fails, and nothing was sent).
void CALLBACK Status(HINTERNET handle, DWORD_PTR context, DWORD status, void* info, DWORD) {
  Watch* w = reinterpret_cast<Watch*>(context);
  if (!w) return;
  if (status == WINHTTP_CALLBACK_STATUS_SECURE_FAILURE && info) w->flags = *static_cast<DWORD*>(info);
  if (status != WINHTTP_CALLBACK_STATUS_SENDING_REQUEST || !w->pinned || w->refused) return;
  const CERT_CONTEXT* cert = nullptr;
  DWORD size = sizeof cert;
  if (WinHttpQueryOption(handle, WINHTTP_OPTION_SERVER_CERT_CONTEXT, &cert, &size) && cert) {
    w->seen = Fingerprint(cert);
    CertFreeCertificateContext(cert);
  }
  w->checked = !w->expected.empty() && w->seen == w->expected;
  if (!w->checked) {
    w->refused = true;
    WinHttpCloseHandle(handle);
  }
}

struct Parts {
  std::wstring host, path;
  INTERNET_PORT port = 0;
};

Reply Once(const Parts& to, const std::string& agent, const std::string& method, const std::string& path, const std::string& key,
           const std::string& body, Watch* watch) {
  Reply reply;
  const auto until = std::chrono::steady_clock::now() + kMostTime;
  auto failed = [&reply](DWORD error) {
    reply.status = 0;
    reply.body.clear();
    reply.trouble = Words(error);
    return reply;
  };
  const Handle net(WinHttpOpen(Wide(agent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
  if (!net) return failed(GetLastError());
  WinHttpSetTimeouts(net.get(), kTimeoutMs, kTimeoutMs, kTimeoutMs, kTimeoutMs);
  DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
  if (!WinHttpSetOption(net.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) {  // (a Windows 10 without TLS 1.3)
    tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    if (!WinHttpSetOption(net.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) return failed(GetLastError());
  }
  const Handle connection(WinHttpConnect(net.get(), to.host.c_str(), to.port, 0));
  if (!connection) return failed(GetLastError());
  Handle request(WinHttpOpenRequest(connection.get(), Wide(method).c_str(), Wide(path).c_str(), nullptr, WINHTTP_NO_REFERER,
                                    WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH));
  if (!request) return failed(GetLastError());
  DWORD off = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
  if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off)) return failed(GetLastError());
  DWORD_PTR context = reinterpret_cast<DWORD_PTR>(watch);
  if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof context)) return failed(GetLastError());
  if (WinHttpSetStatusCallback(request.get(), Status, WINHTTP_CALLBACK_FLAG_SEND_REQUEST | WINHTTP_CALLBACK_FLAG_SECURE_FAILURE, 0) ==
      WINHTTP_INVALID_STATUS_CALLBACK)
    return failed(GetLastError());
  if (watch->pinned) {  // (only now that Status is in place to check instead)
    DWORD ignore = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                   SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
    if (!WinHttpSetOption(request.get(), WINHTTP_OPTION_SECURITY_FLAGS, &ignore, sizeof ignore)) return failed(GetLastError());
  }
  std::string headers = "Content-Type: application/json\r\n";
  if (!key.empty()) headers += "X-Key: " + key + "\r\n";
  const BOOL sent = WinHttpSendRequest(request.get(), Wide(headers).c_str(), DWORD(-1), body.empty() ? nullptr : const_cast<char*>(body.data()),
                                       DWORD(body.size()), DWORD(body.size()), context);
  const DWORD send_error = GetLastError();
  if (watch->refused) {
    request.release();  // (closed in Status)
    return failed(send_error);
  }
  if (!sent) return failed(send_error);
  if (watch->pinned && !watch->checked) return failed(ERROR_WINHTTP_SECURE_FAILURE);  // (never seen: Status was not asked)
  if (!WinHttpReceiveResponse(request.get(), nullptr)) return failed(GetLastError());
  DWORD code = 0, length = sizeof code;
  if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &length,
                           WINHTTP_NO_HEADER_INDEX))
    return failed(GetLastError());
  char buffer[2048];
  DWORD n = 0;
  while (reply.body.size() < kMostBody) {
    if (std::chrono::steady_clock::now() > until) return failed(ERROR_WINHTTP_TIMEOUT);
    if (!WinHttpReadData(request.get(), buffer, sizeof buffer, &n)) return failed(GetLastError());
    if (n == 0) break;
    reply.body.append(buffer, n);
  }
  reply.status = int(code);
  if (code >= 300 && code < 400) {
    wchar_t where[256] = {};
    length = sizeof where - sizeof(wchar_t);
    if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX, where, &length, WINHTTP_NO_HEADER_INDEX)) {
      std::string there;  // (its scheme and name; the rest is a page of that server's)
      for (const wchar_t* c = where; *c; ++c) there.push_back(*c > 32 && *c < 127 ? char(*c) : '?');
      const size_t name = there.find("://");
      if (name != std::string::npos) reply.trouble = there.substr(0, there.find('/', name + 3));
    }
  }
  return reply;
}

void Load() {  // (g_mutex held)
  g_trusted.clear();
  std::ifstream in(g_file);
  std::string line;
  while (in && std::getline(in, line)) {
    const size_t space = line.find(' ');
    if (space == std::string::npos) continue;
    const std::string print = Hex(line.substr(space + 1));
    if (!print.empty()) g_trusted[line.substr(0, space)] = print;
  }
}

}  // namespace

std::string Base(std::string s) {
  if (!TypedFingerprint(s).empty()) s.resize(s.find('#'));
  s.erase(0, s.find_first_not_of(' '));
  while (!s.empty() && (s.back() == ' ' || s.back() == '/')) s.pop_back();
  if (s.empty()) return s;
  for (char& c : s) c = char(std::tolower(uint8_t(c)));  // (a name is the same in any case, and is what the key is kept for)
  if (s.find("://") == std::string::npos) s = "https://" + s;
  if (s.starts_with("https://") && s.ends_with(":443")) s.resize(s.size() - 4);
  return s;
}

std::string TypedFingerprint(const std::string& typed) {
  const size_t at = typed.find('#');
  return at == std::string::npos ? "" : Hex(typed.substr(at + 1));
}

std::string Address(const std::string& typed) {
  const std::string base = Base(typed);
  if (const std::string print = TypedFingerprint(typed); !print.empty()) Trust(base, print);
  return base;
}

void TrustFile(const std::filesystem::path& file) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (file == g_file) return;
  g_file = file;
  if (!file.empty()) Load();
}

void Trust(const std::string& base, const std::string& fingerprint) {
  const std::string print = Hex(fingerprint);
  if (print.empty() || base.empty() || base.find_first_of(" \r\n") != std::string::npos) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_trusted[base] == print) return;
  g_trusted[base] = print;
  if (g_file.empty()) return;
  std::ofstream out(g_file, std::ios::trunc);
  for (const auto& [server, p] : g_trusted) out << server << " " << p << "\n";
}

std::string Trusted(const std::string& base) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto it = g_trusted.find(base);
  return it == g_trusted.end() ? "" : it->second;
}

std::string Grouped(const std::string& fingerprint) {
  std::string out;
  for (size_t i = 0; i < fingerprint.size(); i += 4) out += (i ? " " : "") + fingerprint.substr(i, 4);
  return out;
}

Reply Request(const std::string& agent, const std::string& method, const std::string& base, const std::string& path, const std::string& key,
              const std::string& body) {
  Reply reply;
  if (base.starts_with("http://")) {
    reply.trouble = "Plain HTTP is not used any more: type the address without http://";
    return reply;
  }
  if (base.find('#') != std::string::npos) {
    reply.trouble = "The fingerprint after the # must be 64 digits and letters A to F";
    return reply;
  }
  const std::wstring wide = Wide(base);
  URL_COMPONENTS url{};
  url.dwStructSize = sizeof url;
  url.dwHostNameLength = url.dwUrlPathLength = url.dwUserNameLength = url.dwExtraInfoLength = DWORD(-1);
  if (base.empty() || !WinHttpCrackUrl(wide.c_str(), 0, 0, &url) || url.nScheme != INTERNET_SCHEME_HTTPS || !url.dwHostNameLength ||
      url.dwUserNameLength || url.dwExtraInfoLength) {
    reply.trouble = "Not a server's address";
    return reply;
  }
  Parts to;
  to.host.assign(url.lpszHostName, url.dwHostNameLength);
  to.port = url.nPort;
  std::string full;
  for (DWORD i = 0; i < url.dwUrlPathLength; ++i) full.push_back(char(url.lpszUrlPath[i]));
  full += path;

  Watch pinned;
  pinned.pinned = true;
  pinned.expected = Trusted(base);
  if (!pinned.expected.empty()) {
    reply = Once(to, agent, method, full, key, body, &pinned);
    if (!pinned.refused) return reply;
    // another certificate than the accepted one: fine if it is one Windows knows (the host has got a real one since)
  }
  Watch known;
  reply = Once(to, agent, method, full, key, body, &known);
  if (reply.status || !known.flags) return reply;
  reply.trouble = CertificateWords(known.flags);
  if (!(known.flags & WINHTTP_CALLBACK_STATUS_FLAG_INVALID_CA)) return reply;
  // No authority Windows knows: the host's own certificate. Look at it (without sending anything) for its fingerprint.
  Watch look;
  look.pinned = true;
  Once(to, agent, "GET", "/v1/health", "", "", &look);
  reply.unknown = look.seen;
  reply.changed = !pinned.expected.empty();
  reply.trouble = reply.changed ? "The server's certificate is not the one you accepted before" : "The server's certificate is not from a known authority";
  return reply;
}

int Ping(const std::string& base) {
  const std::wstring wide = Wide(base);
  URL_COMPONENTS url{};
  url.dwStructSize = sizeof url;
  url.dwHostNameLength = DWORD(-1);
  if (base.empty() || !WinHttpCrackUrl(wide.c_str(), 0, 0, &url) || !url.dwHostNameLength) return -1;
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return -1;
  ADDRINFOW hints{}, *found = nullptr;
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  int ms = -1;
  if (GetAddrInfoW(std::wstring(url.lpszHostName, url.dwHostNameLength).c_str(), std::to_wstring(url.nPort).c_str(), &hints, &found) == 0 && found) {
    // (the best of three: the first may have waited for something else)
    for (int i = 0; i < 3; ++i) {
      const SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
      if (s == INVALID_SOCKET) break;
      u_long no_wait = 1;
      ioctlsocket(s, FIONBIO, &no_wait);
      const auto start = std::chrono::steady_clock::now();
      connect(s, found->ai_addr, int(found->ai_addrlen));
      fd_set open, failed;
      FD_ZERO(&open);
      FD_ZERO(&failed);
      FD_SET(s, &open);
      FD_SET(s, &failed);
      timeval most{2, 0};
      const bool answered = select(0, nullptr, &open, &failed, &most) > 0 && FD_ISSET(s, &open);
      const int took = int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
      closesocket(s);
      if (!answered) break;
      ms = ms < 0 ? took : (std::min)(ms, took);
    }
  }
  if (found) FreeAddrInfoW(found);
  WSACleanup();
  return ms;
}

std::string Trouble(const Reply& r) {
  if (r.status == 0) return r.trouble;
  if (r.status >= 300 && r.status < 400) return r.trouble.empty() ? "The address leads to another server" : "The server asks to be reached at " + r.trouble;
  // (the server's own words: {"error": "..."})
  const std::string mark = "\"error\": \"";
  const size_t from = r.body.find(mark);
  const size_t to = from == std::string::npos ? from : r.body.find('"', from + mark.size());
  std::string why;
  if (to != std::string::npos) why = " (" + r.body.substr(from + mark.size(), (std::min<size_t>)(to - from - mark.size(), 80)) + ")";
  return "The server answered " + std::to_string(r.status) + why;
}

}  // namespace server_http
