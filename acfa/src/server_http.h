// Requests to the matchmaking server (server/ac4_server.py of the Armored Core 4 port), over HTTPS only.
// The same file serves the Armored Core 4 port and the For Answer port.

#pragma once

#include <filesystem>
#include <string>

namespace server_http {

// The server for everybody: the forms start with it until the player chooses another, and it keeps the list of all servers.
inline constexpr char kCentral[] = "acmp.duckdns.org";

struct Reply {
  int status = 0;        // 0: no answer
  std::string body;
  std::string trouble;   // why there was no answer, for the player; of a redirection, where to
  std::string unknown;   // set: the server's own certificate, which no authority knows and the player has not accepted (its fingerprint)
  bool changed = false;  // ...and the player has accepted another one for this address before
};

// The server's address from what the player typed: always https://. What follows a # is the server's fingerprint, as its host gave it
// to the player, and is not part of the address (a wrong one stays, and Request refuses it, as it does an address with http:// in front).
std::string Base(std::string typed);

// The fingerprint in what the player typed (after the #), as 64 hexadecimal digits; empty if there is none or it is not one.
std::string TypedFingerprint(const std::string& typed);

// Base, and a fingerprint typed behind the address is accepted from now on (it replaces an older one).
std::string Address(const std::string& typed);

// Where the fingerprints of accepted servers are kept (a text file next to the saves). Until it is set they are kept in memory.
void TrustFile(const std::filesystem::path& file);

// From now on the server at base (from Base) may use the certificate with this fingerprint, and no other that Windows does not know.
void Trust(const std::string& base, const std::string& fingerprint);

// The accepted fingerprint of the server at base; empty if there is none.
std::string Trusted(const std::string& base);

// A fingerprint for the player to read: in groups of four.
std::string Grouped(const std::string& fingerprint);

// path begins with a slash; key may be empty; body is JSON. Waits for the network: not on a game thread. Redirections are not
// followed: the player's key is for this server only. Nothing is sent before the server's certificate has been checked: either
// Windows trusts it for this address, or it is the one accepted with Trust.
Reply Request(const std::string& agent, const std::string& method, const std::string& base, const std::string& path, const std::string& key,
              const std::string& body);

// How long the way to the server at base and back takes, in milliseconds (what opening a connection takes); -1: it does not answer.
int Ping(const std::string& base);

// What went wrong, for the player (a reply other than the one hoped for).
std::string Trouble(const Reply& reply);

}  // namespace server_http
