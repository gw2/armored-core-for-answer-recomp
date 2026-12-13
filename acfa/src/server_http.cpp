// Requests to the matchmaking server. See server_http.h.

#include "server_http.h"

#include <windows.h>
#include <wininet.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <memory>

namespace server_http {
namespace {

struct Closer {
  void operator()(void* h) const { InternetCloseHandle(h); }
};
using Handle = std::unique_ptr<void, Closer>;

constexpr DWORD kTimeoutMs = 5000;
constexpr size_t kMostBody = 65536;

void Set(const Handle& h, DWORD option, DWORD value) { InternetSetOptionA(h.get(), option, &value, sizeof value); }

std::string Words(DWORD error) {
  switch (error) {
    case ERROR_INTERNET_NAME_NOT_RESOLVED: return "The server's name was not found";
    case ERROR_INTERNET_TIMEOUT: return "The server did not answer in time";
    case ERROR_INTERNET_CANNOT_CONNECT: return "Nothing answers at the server's address";
    case ERROR_INTERNET_SEC_CERT_DATE_INVALID: return "The server's certificate has run out (or this PC's clock is wrong)";
    case ERROR_INTERNET_SEC_CERT_CN_INVALID: return "The server's certificate is for another name";
    case ERROR_INTERNET_INVALID_CA: return "The server's certificate is not from a known authority";
    case ERROR_INTERNET_SEC_CERT_REVOKED: return "The server's certificate was withdrawn";
    case ERROR_INTERNET_SEC_CERT_ERRORS:
    case ERROR_INTERNET_SEC_INVALID_CERT: return "The server's certificate is not valid";
    case ERROR_INTERNET_SECURITY_CHANNEL_ERROR:
    case ERROR_INTERNET_DECODING_FAILED: return "The server does not speak HTTPS there (type http:// in front if it is yours)";
    default: return "The server did not answer (" + std::to_string(error) + ")";
  }
}

// A server that cannot have a certificate: an IP address, or a name that exists on the player's own network only.
bool IsLocal(std::string host) {
  if (host.find('.') == std::string::npos || host.find_first_not_of("0123456789.") == std::string::npos) return true;
  for (char& c : host) c = char(std::tolower(uint8_t(c)));
  for (const char* end : {".local", ".lan", ".home", ".home.arpa", ".internal"})
    if (host.ends_with(end)) return true;
  return false;
}

}  // namespace

std::string Base(std::string s) {
  s.erase(0, s.find_first_not_of(' '));
  while (!s.empty() && (s.back() == ' ' || s.back() == '/')) s.pop_back();
  if (s.empty() || s.find("://") != std::string::npos) return s;
  return (IsLocal(s.substr(0, s.find_first_of(":/"))) ? "http://" : "https://") + s;
}

Reply Request(const std::string& agent, const std::string& method, const std::string& base, const std::string& path, const std::string& key,
              const std::string& body) {
  Reply reply;
  auto failed = [&reply] {
    reply.status = 0;
    reply.body.clear();
    reply.trouble = Words(GetLastError());
    return reply;
  };
  URL_COMPONENTSA url{};
  char host[256] = {}, rest[256] = {};
  url.dwStructSize = sizeof url;
  url.lpszHostName = host;
  url.dwHostNameLength = sizeof host;
  url.lpszUrlPath = rest;
  url.dwUrlPathLength = sizeof rest;
  if (base.empty() || !InternetCrackUrlA(base.c_str(), 0, 0, &url) || (url.nScheme != INTERNET_SCHEME_HTTP && url.nScheme != INTERNET_SCHEME_HTTPS)) {
    reply.trouble = "Not a server's address";
    return reply;
  }
  const Handle net(InternetOpenA(agent.c_str(), INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0));
  if (!net) return failed();
  Set(net, INTERNET_OPTION_CONNECT_TIMEOUT, kTimeoutMs);
  Set(net, INTERNET_OPTION_SEND_TIMEOUT, kTimeoutMs);
  Set(net, INTERNET_OPTION_RECEIVE_TIMEOUT, kTimeoutMs);
  const Handle connection(InternetConnectA(net.get(), host, url.nPort, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0));
  if (!connection) return failed();
  const std::string full = std::string(rest) + path;
  DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_AUTO_REDIRECT | INTERNET_FLAG_NO_UI;
  if (url.nScheme == INTERNET_SCHEME_HTTPS) flags |= INTERNET_FLAG_SECURE;
  const Handle request(HttpOpenRequestA(connection.get(), method.c_str(), full.c_str(), nullptr, nullptr, nullptr, flags, 0));
  if (!request) return failed();
  std::string headers = "Content-Type: application/json\r\n";
  if (!key.empty()) headers += "X-Key: " + key + "\r\n";
  if (!HttpSendRequestA(request.get(), headers.c_str(), DWORD(headers.size()), body.empty() ? nullptr : const_cast<char*>(body.data()), DWORD(body.size())))
    return failed();
  DWORD code = 0, length = sizeof code;
  if (!HttpQueryInfoA(request.get(), HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &length, nullptr)) return failed();
  char buffer[2048];
  DWORD n = 0;
  while (reply.body.size() < kMostBody) {
    if (!InternetReadFile(request.get(), buffer, sizeof buffer, &n)) return failed();
    if (n == 0) break;
    reply.body.append(buffer, n);
  }
  reply.status = int(code);
  if (code >= 300 && code < 400) {
    char to[256] = {};
    length = sizeof to - 1;
    if (HttpQueryInfoA(request.get(), HTTP_QUERY_LOCATION, to, &length, nullptr)) {
      const std::string there = to;  // (its scheme and name; the rest is a page of that server's)
      const size_t name = there.find("://");
      if (name != std::string::npos) reply.trouble = there.substr(0, there.find('/', name + 3));
    }
  }
  return reply;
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
