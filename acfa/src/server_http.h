// Requests to the matchmaking server (server/ac4_server.py of the Armored Core 4 port), over HTTPS or, on a local network, HTTP.
// The same file serves the Armored Core 4 port and the For Answer port.

#pragma once

#include <string>

namespace server_http {

struct Reply {
  int status = 0;       // 0: no answer
  std::string body;
  std::string trouble;  // why there was no answer, for the player; of a redirection, where to
};

// The server's address from what the player typed. Without http:// or https:// in front, a name (play.example.com) is asked over
// HTTPS, so that nobody on the way reads the player's key; an IP address or a name of a home network (no dot, .local, .lan, .home,
// .home.arpa, .internal) has no certificate and is asked over HTTP.
std::string Base(std::string typed);

// path begins with a slash; key may be empty; body is JSON. Waits for the network: not on a game thread. Redirections are not
// followed: the player's key is for this server only.
Reply Request(const std::string& agent, const std::string& method, const std::string& base, const std::string& path, const std::string& key,
              const std::string& body);

// What went wrong, for the player (a reply other than the one hoped for).
std::string Trouble(const Reply& reply);

}  // namespace server_http
