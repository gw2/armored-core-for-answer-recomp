// The protocol of ONLINE's one-port connection (tunnel.h), without sockets, threads or clocks, so that it can be tested by itself
// (tests/tunnel/test_core.cpp). The same file serves the Armored Core 4 port and the For Answer port.
//
// Every copy of the game gets an address that only the game sees (from 100.64.0.0/10, which is never used on the internet). The
// game's datagrams travel inside this protocol's, through one UDP port: each player who joins has a session with the host, and the
// host passes on what two such players have for each other. Who joins by the
// host's address needs the host's port forwarded; through the matchmaking server nobody does (relay_core.h).
//
// The host's port is open to the whole internet, and the game's own network code was written for a living room. So nothing is taken
// on trust:
//   - Nobody reaches the game, or gets more out of the host than they put in, without showing first that they receive what is sent to
//     the address they send from: HELLO is answered with a CHALLENGE smaller than itself that the host does not remember, and only a
//     JOIN that returns its cookie makes a session.
//   - A session has a secret of 128 random bits, carried by everything that belongs to it. Who does not see the traffic cannot add to
//     it, whatever address they write on their datagrams.
//   - A player speaks for their own address only: not for another player's, nor the host's.
//   - Datagrams reach the game's own ports only, no larger than the game's are, so many a second and so many waiting.
// What it does not do is hide the traffic from somebody on the way between the players.
//
// All numbers are big-endian. Every datagram starts with the game's four letters and a type:
//   1 HELLO      nonce 8, zeros up to kHelloSize                            player to host
//   2 CHALLENGE  nonce 8, cookie 16                                         host to player
//   3 JOIN       nonce 8, cookie 16, address 4                              player to host
//   4 WELCOME    nonce 8, secret 16, the host's address 4                   host to player
//   5 REFUSED    nonce 8, reason 1                                          host to player (to a right cookie only)
//   6 DATA       secret 16, flags 1, from 4, to 4, from port 2, to port 2, the game's data
//   7 NAME       secret 16, address 4, letters 1, the pilot's name (UTF-16)
//   8 ROOM       secret 16, pilots in the host's room 1                     host to player
//   9 ALIVE      secret 16                                                  either way, when there was nothing else to say
//  10 BYE        secret 16                                                  either way

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace tunnel {

// An address on the real network (host order, a.b.c.d = 0xAABBCCDD).
struct Endpoint {
  uint32_t ip = 0;
  uint16_t port = 0;
  auto operator<=>(const Endpoint&) const = default;
};

struct Packet {
  uint32_t from = 0;
  uint16_t from_port = 0;
  std::vector<uint8_t> data;
};

struct Game {
  std::array<char, 4> letters{};        // what its datagrams start with: copies of different games or versions do not talk
  std::vector<uint16_t> ports;          // the game's own UDP ports
  bool host_answers_by_broadcast = false;  // a host's broadcast goes to everybody connected (else nowhere)
};

constexpr uint32_t kBroadcast = 0xFFFFFFFFu;
constexpr uint32_t kMostData = 1200;       // of the game in one datagram (the largest seen is about 300)
constexpr size_t kMostLetters = 31;        // of a name
constexpr size_t kHelloSize = 64;
constexpr size_t kMostSessions = 64;
constexpr size_t kMostSessionsPerIp = 8;   // (friends behind one router)
constexpr size_t kMostWaiting = 256;       // datagrams for one game port: what the game does not fetch is dropped, as a socket would
constexpr uint32_t kMostPerSecond = 1000;  // datagrams of one session
constexpr uint64_t kQuietMs = 30000;       // without a word for this long, a session is over
constexpr uint64_t kAliveMs = 5000;        // how often a session that has nothing to say says so
constexpr uint64_t kRetryMs = 400;         // a HELLO or JOIN without an answer
constexpr uint64_t kSearchMs = 10000;      // a host that does not answer is tried for this long after the game's last search
constexpr uint64_t kCookieMs = 10000;      // a cookie is good for one to two of these

class Core {
 public:
  using Send = std::function<void(const Endpoint&, const uint8_t*, size_t)>;
  using Random = std::function<void(uint8_t*, size_t)>;  // unpredictable bytes
  using Log = std::function<void(const std::string&)>;

  // address: this copy's, as the game sees it (RandomAddress).
  Core(Game game, bool hosting, uint32_t address, Send send, Random random, Log log);

  static uint32_t RandomAddress(const Random& random);
  static bool IsAddress(uint32_t address);

  // From the real network. Times are milliseconds of a clock that only goes forward.
  void Arrived(const uint8_t* data, size_t size, const Endpoint& at, uint64_t now);
  // Call it several times a second.
  void Tick(uint64_t now);
  // Says goodbye to everybody.
  void Close();

  // From and to the game.
  void SendData(uint16_t from_port, uint32_t to, uint16_t to_port, const uint8_t* data, size_t size, uint64_t now);
  bool Receive(uint16_t port, Packet* out);

  void SetHosts(std::vector<Endpoint> hosts, uint64_t now);  // where a player's searches go
  void SetPartner(bool partner) { partner_ = partner; }
  void SetName(const std::u16string& name, uint64_t now);
  void SetRoom(std::function<uint32_t()> pilots) { room_ = std::move(pilots); }
  void Join(uint32_t address);  // what cannot be sent to a player directly goes through this host from now on

  Endpoint Where(uint32_t address) const;
  std::u16string NameOf(uint32_t address) const;
  uint32_t PilotsOf(uint32_t address) const;
  uint32_t address() const { return address_; }
  size_t sessions() const { return sessions_.size(); }

 private:
  using Secret = std::array<uint8_t, 16>;
  using Nonce = std::array<uint8_t, 8>;

  struct Session {
    Endpoint at;
    Nonce nonce{};
    uint32_t address = 0;   // of the copy at the other end
    uint64_t heard = 0, told = 0, told_names = 0;
    uint64_t second = 0;    // the second being counted, and the datagrams in it
    uint32_t count = 0;
    uint32_t pilots = 0;
    std::u16string name;
    std::map<uint32_t, std::u16string> others;  // (a player's) the names of the other players in the room, as its host told them
  };
  // A host this copy wants to reach, until there is a session.
  struct Call {
    Nonce nonce{};
    Secret cookie{};
    bool challenged = false;
    uint64_t wanted = 0, tried = 0;
    std::vector<uint8_t> search;  // the game's latest, sent as soon as there is a session
  };

  std::vector<uint8_t> Start(uint8_t type) const;
  Secret Cookie(const Endpoint& at, const Nonce& nonce, uint64_t period) const;
  bool CookieIsGood(const Endpoint& at, const Nonce& nonce, const uint8_t* cookie, uint64_t now) const;
  void Try(const Endpoint& at, Call& call, uint64_t now);

  void OnHello(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnChallenge(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnJoin(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnWelcome(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnRefused(const uint8_t* p, size_t size, const Endpoint& at);
  void OnData(Session& from, const uint8_t* p, size_t size, uint64_t now);
  void OnName(Session& from, const uint8_t* p, size_t size, uint64_t now);

  void Welcome(const Secret& secret, const Session& s);
  void Refuse(const Endpoint& at, const Nonce& nonce, uint8_t reason);
  void Tell(const Secret& secret, Session& s, std::vector<uint8_t> datagram, uint64_t now);  // writes the secret into it
  void TellName(const Secret& secret, Session& s, uint32_t address, const std::u16string& name, uint64_t now);
  void TellNames(const Secret& secret, Session& s, uint64_t now);
  void TellRoom(const Secret& secret, Session& s, uint64_t now);
  void Queue(uint32_t from, uint16_t from_port, uint16_t to_port, const uint8_t* data, size_t size);
  bool IsGamePort(uint16_t port) const;
  std::map<Secret, Session>::iterator ByAddress(uint32_t address);
  std::map<Secret, Session>::const_iterator ByAddress(uint32_t address) const;

  const Game game_;
  const bool hosting_;
  const uint32_t address_;
  const Send send_;
  const Random random_;
  const Log log_;
  std::array<uint64_t, 4> cookie_key_{};
  bool partner_ = false;
  std::u16string name_;
  std::function<uint32_t()> room_;
  std::map<Secret, Session> sessions_;
  std::map<Endpoint, Call> calls_;
  std::vector<Endpoint> hosts_;
  Endpoint hub_{};  // the host this copy joined
  std::map<uint16_t, std::deque<Packet>> waiting_;
};

std::string Text(const Endpoint& e);
std::string AddressText(uint32_t address);

}  // namespace tunnel
