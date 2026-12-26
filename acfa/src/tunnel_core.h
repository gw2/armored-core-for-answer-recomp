// The protocol of ONLINE's one-port connection (tunnel.h), without sockets, threads or clocks, so that it can be tested by itself
// (tests/tunnel/test_core.cpp). The same file serves the Armored Core 4 port and the For Answer port.
//
// Every copy of the game gets an address that only the game sees (from 100.64.0.0/10, which is never used on the internet). The
// game's datagrams travel inside this protocol's, through one UDP port: each player who joins has a session with the host, and the
// host passes on what two such players have for each other. The players are brought together by the matchmaking server
// (relay_core.h), so nobody forwards a port. The games let nobody connect by address alone (tunnel.cpp gives such a copy no Trust); this
// file still can, for its tests.
//
// A game that wants its players to keep each other when the host leaves (Game::meets) has more: each two players of a room also have a
// session of their own (Meet), which their datagrams for each other take. The matchmaking server brings those together too, and nobody
// else may have one. They measure their pings to the server, tell the host, and the host tells everybody who is to host next, the best ping first
// (OrderNext). Whom the game makes the host says so (HostNow), and is the one through which newcomers and names come from then on.
//
// The host's port is open to the whole internet, and the game's own network code was written for a living room. So nothing is taken
// on trust:
//   - Nobody reaches the game, or gets more out of the host than they put in, without showing first that they receive what is sent to
//     the address they send from: HELLO is answered with a CHALLENGE smaller than itself that the host does not remember, and only a
//     JOIN that returns its cookie makes a session.
//   - Everything after that is sealed (match_crypto.h: AES-256-GCM): nobody on the way reads it, and what was changed, made up or sent
//     again is refused. JOIN and WELCOME carry the two copies' halves of a key exchange (ECDH, P-256); the keys are made of its secret
//     and, through the matchmaking server, of a key the server gave both copies over HTTPS (Trust). Then nobody but the two copies has
//     the keys: not who watches, not the server that passes the datagrams on, and not who sits in the middle either (that one cannot
//     know the server's key, so WELCOME's proof fails). (Copies that found each other by address alone would have no such key: nobody
//     who watches could read or change the match, but who was in the middle from the first datagram on could. The games refuse that.)
//   - A player speaks for their own address only: not for another player's, nor the host's.
//   - Datagrams reach the game's own ports only, no larger than the game's are, so many a second and so many waiting.
//
// All numbers are big-endian. Every datagram starts with the game's four letters and a type:
//   1 HELLO      nonce 8, zeros up to kHelloSize                                      player to host
//   2 CHALLENGE  nonce 8, cookie 16                                                   host to player
//   3 JOIN       nonce 8, cookie 16, address 4, key share 64, zeros up to kJoinSize   player to host
//   4 WELCOME    nonce 8, session 16, the host's address 4, key share 64, proof 16     host to player
//   5 REFUSED    nonce 8, reason 1                                                    host to player (to a right cookie only)
//   6 SEALED     session 16, number 8, then sealed: a type below and what it carries, and the tag 16
// Inside SEALED (the session's 16 bytes stand for nothing there):
//   6 DATA       flags 1, from 4, to 4, from port 2, to port 2, the game's data
//   7 NAME       address 4, letters 1, the pilot's name (UTF-16)
//   8 ROOM       pilots in the host's room 1                                          host to player
//   9 ALIVE      (nothing)                                                            either way, when there was nothing else to say
//  10 BYE        (nothing)                                                            either way
//  11 SURE, 12 SURE ACK: see kSureForMs
//  13 PING       (nothing)                                                            either way: is somebody there?
//  14 PONG       (nothing)                                                            the answer
//  15 SCORE      the ping to the server 2 (ms; 0xFFFF: not known)                     player to host
//  16 ORDER      number 4, how many 1, their addresses 4 each: who hosts next         host to player, and between players without a host
//  17 HOST NOW   (nothing)                                                            the new host to the others
//  18 HOST OVER  (nothing)                                                            a host whose game has left its room, to the others
// The proof is WELCOME's tag, sealed with the host's key as datagram 0 (the session's own datagrams count from 1). The session's keys,
// one for each way: HKDF-SHA256 of the exchange's secret, salt: the server's key (or zeros), info: "ONLINE keys", the letters, the
// nonce, both shares, both addresses and the session.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "match_crypto.h"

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
  bool meets = false;                   // the players of a room have sessions with each other too, and one of them can host it next
};

constexpr uint32_t kBroadcast = 0xFFFFFFFFu;
constexpr uint32_t kMostData = 1200;       // of the game in one datagram (the largest seen is about 300)
constexpr size_t kMostLetters = 31;        // of a name
// While a match is played the game sends each other pilot what its own is doing, on this port: 60 datagrams a second in Armored Core 4, 23 in
// For Answer (measured, 2026-12-22). To anybody else, a copy that is connected but not in the match too, it sends nothing there.
constexpr uint16_t kBattlePort = 6001;
constexpr uint32_t kBattlePerSecond = 8;   // (fewer: not in the match)
constexpr size_t kHelloSize = 64;
constexpr size_t kJoinSize = 113;          // (no smaller than WELCOME, its answer)
constexpr size_t kMostSessions = 64;
constexpr size_t kMostSessionsPerIp = 8;   // (friends behind one router)
constexpr size_t kMostWaiting = 256;       // datagrams for one game port: what the game does not fetch is dropped, as a socket would
constexpr uint32_t kMostPerSecond = 1000;  // datagrams of one session
constexpr uint64_t kQuietMs = 30000;       // without a word for this long, a session is over
constexpr uint64_t kAliveMs = 5000;        // how often a session that has nothing to say says so
constexpr uint64_t kRetryMs = 400;         // a HELLO or JOIN without an answer
constexpr uint64_t kSearchMs = 10000;      // a host that does not answer is tried for this long after the game's last search
// The game sends a search once (twice, 10 ms apart) and shows "No rooms found" if no answer comes: one lost, changed or replayed datagram
// either way (refused, sealed) was enough. So a player's copy sends its latest search again to every host it has a session with that has
// not answered since, this often, for this long.
constexpr uint64_t kSearchAgainMs = 250, kSearchAgainForMs = 2000;
// The game opens a connection (a join's, on its own ports) with a handshake each way and gives up 2 s later: it never sends any of
// those datagrams again (its send code takes a datagram off its queue once it is out). One lost, changed or replayed ended the join with
// "communication failure". So in a connection's first kSureForMs (a pair of ports with nothing heard or sent for kConnQuietMs before),
// every game datagram goes as SURE: the other copy's tunnel answers SURE ACK with its number, and it is sent again every kSureAgainMs
// until that comes, for kSureForMs. A SURE that comes again is answered again and not given to the game twice.
constexpr uint64_t kSureAgainMs = 250, kSureForMs = 2000, kConnQuietMs = 5000;
constexpr size_t kMostConns = 64;   // pairs of ports remembered for one session
constexpr size_t kMostSure = 128;   // SUREs of one session not answered yet
constexpr size_t kSureSeen = 128;   // numbers of SUREs taken, remembered for one session
constexpr uint64_t kMeetForMs = 60000;     // another player of the room who does not answer is tried for this long
constexpr uint64_t kPingEveryMs = 2000;    // between the copies of a room
constexpr uint64_t kSilentMs = 5000;       // a copy of the room that has not even answered a PING for this long is not there
constexpr uint64_t kSettleMs = 5000;       // what is still on its way through the host when two players have met
constexpr uint32_t kNoRank = 0xFFFFFFFFu;
constexpr uint64_t kCookieMs = 10000;      // a cookie is good for one to two of these

// The time since then, never less than nothing: a time stored a moment ago may come from a later reading of the clock than the one a
// caller passes in (the tunnel's sends read the clock themselves). now - then would then wrap around to a huge number: a path or a
// session just used looked forgotten long ago and was dropped (2026-12-17: the match's channel through the server, gone at random).
inline uint64_t Since(uint64_t now, uint64_t then) { return now > then ? now - then : 0; }

class Core {
 public:
  using Send = std::function<void(const Endpoint&, const uint8_t*, size_t)>;
  using Random = std::function<void(uint8_t*, size_t)>;  // unpredictable bytes
  using Log = std::function<void(const std::string&)>;
  // Who may have a session with this copy from or at an address, and the key the server gave both for it (none: found by address).
  struct Trust {
    bool allowed = true;
    std::optional<crypto::Key> key;
    std::string player;   // who it is, as the server knows them ("": not told)
    bool comes = false;   // the server brought them to this player's own room: they may start a session with a copy that does not host
  };
  using KeyFor = std::function<Trust(const Endpoint&)>;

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
  void SetKeys(KeyFor keys) { keys_ = std::move(keys); }
  // Where a SURE sent again also goes (relay_core.h: through the matchmaking server, whatever way the first went): a direct way that
  // stopped working as a connection opened lost its handshake for the 2 s it takes to notice, and the game gave up (a 0:00 draw).
  void SetSureAlso(Send also) { sure_also_ = std::move(also); }
  // The other players of the room this copy has joined, for a session with each. (A search ends them: who searches is in no room.)
  void Meet(const std::vector<Endpoint>& members, uint64_t now);
  // The game has made this copy the host of the room it is in; or it hosted a room and has left it.
  void HostNow(uint64_t now);
  void HostOver(uint64_t now);
  // Which place the copy with this address has among those who host next, from 1 (kNoRank: the host has not said). 0: it is the host already.
  // (The games do not all choose at the same moment: one that is a little late, when the new host has said so and sent a list of its own,
  // must choose that host too. 2026-12-25: it chose the first of the new list, and the room had two hosts.)
  uint32_t RankOf(uint32_t address, uint64_t now) const;
  void SetServerPing(std::optional<uint32_t> ms) { server_ping_ = ms; }  // this copy's, by which it is chosen
  bool Meets(uint32_t address) const;  // there is a session with this other player of the room
  void Join(uint32_t address);  // what cannot be sent to a player directly goes through this host from now on

  Endpoint Where(uint32_t address) const;
  std::u16string NameOf(uint32_t address) const;
  // A host's: where the pilots are that its game is playing a match with (kBattlePort), by what it sent in the last whole second.
  std::vector<Endpoint> InBattle(uint64_t now) const;
  uint32_t PilotsOf(uint32_t address) const;
  uint32_t address() const { return address_; }
  size_t sessions() const { return sessions_.size(); }
  // Sealed datagrams of a known session that were refused: changed on the way, sent again, or made without its keys.
  uint64_t refused() const { return refused_; }
  // Testing: the datagram of `type` (DATA, NAME ...) and `body` that this copy would send the copy known by `address` (one whose player
  // changed it can send anything). Empty: no session.
  std::vector<uint8_t> SealedFor(uint32_t address, uint8_t type, const std::vector<uint8_t>& body, uint64_t now);

 private:
  using Secret = std::array<uint8_t, 16>;
  using Nonce = std::array<uint8_t, 8>;

  struct Session {
    Endpoint at;
    Nonce nonce{};
    uint32_t address = 0;   // of the copy at the other end
    uint64_t heard = 0, told = 0, told_names = 0;
    uint64_t data_heard = 0;                    // (a player's) the last of the game's own datagrams from this host
    struct Conn {                               // a pair of game ports: this side's, the other's
      uint64_t heard = 0, sent = 0, started = 0;
    };
    std::map<uint32_t, Conn> conns;             // by this side's port << 16 | the other side's
    struct Sure {                               // a SURE not answered yet (kSureAgainMs)
      std::vector<uint8_t> datagram;
      uint64_t first = 0, again = 0;
    };
    uint32_t sure_number = 0;
    std::map<uint32_t, Sure> sure;              // by its number
    std::deque<uint32_t> sure_taken;            // the numbers of the last SUREs taken (kSureSeen)
    uint64_t second = 0;    // the second being counted, and the datagrams in it
    uint32_t count = 0;
    uint64_t battle_second = 0;                 // the same for what this copy's game sends it on kBattlePort,
    uint32_t battle_count = 0, battle_before = 0;  // in that second and in the one before
    uint32_t pilots = 0;
    std::u16string name;
    std::map<uint32_t, std::u16string> others;  // (a player's) the names of the other players in the room, as its host told them
    std::unique_ptr<crypto::Aead> out, in;      // the keys of the two ways
    uint64_t sent = 0;                          // the number of the last datagram sealed
    crypto::Replay replay;
    crypto::Share share{};                      // (a host's) the player's half of the exchange
    std::string player;                         // (Trust::player)
    bool member = false;                        // another player of the room this copy has joined (not its host)
    bool proved = false;                        // the other copy has the session too: something sealed has come
    bool over = false;                          // it was the host, and its game has left the room
    uint64_t since = 0, pinged = 0;
    std::optional<uint32_t> to_server;          // (a host's) the player's SCORE
    std::vector<uint8_t> welcome;               // (a host's) WELCOME, again for a JOIN whose answer was lost
  };
  // A host this copy wants to reach, until there is a session.
  struct Call {
    Nonce nonce{};
    Secret cookie{};
    bool challenged = false;
    bool member = false;  // (Meet)
    uint64_t wanted = 0, tried = 0;
    std::vector<uint8_t> search;  // the game's latest, sent as soon as there is a session
    std::shared_ptr<crypto::Exchange> exchange;
  };

  std::vector<uint8_t> Start(uint8_t type) const;
  Secret Cookie(const Endpoint& at, const Nonce& nonce, uint64_t period) const;
  bool CookieIsGood(const Endpoint& at, const Nonce& nonce, const uint8_t* cookie, uint64_t now) const;
  void Try(const Endpoint& at, Call& call, uint64_t now);
  // The keys of a session (joiner to host, host to joiner), or nothing if the shares make no secret.
  std::optional<std::pair<crypto::Key, crypto::Key>> Keys(const crypto::Exchange& mine, const uint8_t* theirs, const Trust& trust,
                                                          const Nonce& nonce, const uint8_t* joiner_share, const uint8_t* host_share,
                                                          uint32_t joiner, uint32_t host, const Secret& secret) const;

  void OnHello(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnChallenge(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnJoin(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnWelcome(const uint8_t* p, size_t size, const Endpoint& at, uint64_t now);
  void OnRefused(const uint8_t* p, size_t size, const Endpoint& at);
  void OnOrder(Session& from, const uint8_t* p, size_t size, uint64_t now);
  void OrderNext(uint64_t now);
  void Leave(uint64_t now);          // the players met in the last room
  void TellShort(const Secret& secret, Session& s, uint8_t type, uint64_t now);
  void TellOrder(const Secret& secret, Session& s, uint64_t now);
  void TickRoom(uint64_t now);
  bool Away(const Session& s, uint64_t now) const { return Since(now, s.heard) > kSilentMs; }
  bool HostIsGone(uint64_t now) const;
  void OnData(Session& from, const uint8_t* p, size_t size, uint64_t now);
  void OnName(Session& from, const uint8_t* p, size_t size, uint64_t now);

  void Welcome(const Secret& secret, const Session& s);
  void Refuse(const Endpoint& at, const Nonce& nonce, uint8_t reason);
  std::vector<uint8_t> Seal(const Secret& secret, Session& s, const std::vector<uint8_t>& datagram);  // (empty: could not)
  void Tell(const Secret& secret, Session& s, std::vector<uint8_t> datagram, uint64_t now);  // seals it and sends it
  void TellName(const Secret& secret, Session& s, uint32_t address, const std::u16string& name, uint64_t now);
  void TellNames(const Secret& secret, Session& s, uint64_t now);
  void TellRoom(const Secret& secret, Session& s, uint64_t now);
  void Queue(uint32_t from, uint16_t from_port, uint16_t to_port, const uint8_t* data, size_t size);
  bool IsGamePort(uint16_t port) const;
  std::map<Secret, Session>::iterator ByAddress(uint32_t address);
  std::map<Secret, Session>::const_iterator ByAddress(uint32_t address) const;

  const Game game_;
  bool hosting_;
  const uint32_t address_;
  const Send send_;
  const Random random_;
  const Log log_;
  std::array<uint64_t, 4> cookie_key_{};
  bool partner_ = false;
  std::u16string name_;
  std::function<uint32_t()> room_;
  KeyFor keys_;
  Send sure_also_;
  uint64_t refused_ = 0, refused_told_ = 0, refused_at_ = 0;
  std::map<Secret, Session> sessions_;
  std::map<Endpoint, Call> calls_;
  std::vector<Endpoint> hosts_;
  std::vector<uint8_t> search_;  // (a player's) the game's latest search, and when it was sent and last sent again
  uint64_t search_at_ = 0, search_again_ = 0;
  Endpoint hub_{};  // the host this copy joined
  std::optional<uint32_t> server_ping_;
  uint32_t order_number_ = 0;    // who hosts next, and which such list it is: the later one is right
  std::vector<uint32_t> order_;
  uint64_t ordered_ = 0, host_since_ = 0, over_since_ = 0, gone_since_ = 0, room_told_ = 0;
  std::map<uint16_t, std::deque<Packet>> waiting_;
};

std::string Text(const Endpoint& e);
std::string AddressText(uint32_t address);

}  // namespace tunnel
