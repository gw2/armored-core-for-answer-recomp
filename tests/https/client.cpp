// The games' HTTPS client (server_http.cpp) as a small program, for tests\https\test_client.py:
//   client <trust file> <address as a player types it> <method> <path> <key or -> <body or -> [accept]
// accept: says yes to an unknown certificate and asks again, as a player does. Prints what the game would have.
#include <cstdio>
#include <string>

#include "server_http.h"

int main(int argc, char** argv) {
  namespace http = server_http;
  if (argc == 3) return std::printf("base=%s\n", http::Base(argv[2]).c_str()) < 0;  // (client base <address>)
  if (argc < 7) return 2;
  http::TrustFile(argv[1]);
  const std::string typed = argv[2], base = http::Address(typed), key = argv[5], body = argv[6];
  auto ask = [&] { return http::Request("test", argv[3], base, argv[4], key == "-" ? "" : key, body == "-" ? "" : body); };
  http::Reply r = ask();
  if (!r.unknown.empty() && argc > 7) {
    http::Trust(base, r.unknown);
    r = ask();
  }
  std::printf("base=%s\nstatus=%d\ntrouble=%s\nunknown=%s\nchanged=%d\nbody=%s\n", base.c_str(), r.status, r.status == 200 ? "" : http::Trouble(r).c_str(),
              r.unknown.c_str(), int(r.changed), r.body.c_str());
}
