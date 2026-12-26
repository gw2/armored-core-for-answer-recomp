// How two players reach each other without a port forwarded by either: the player's side of server/ac4_relay.py (of the Armored Core 4
// port), which describes the idea and the datagrams to and from the server. Below tunnel_core.h: that protocol goes over a path from
// here as it goes over a real address. Without sockets, threads or clocks, so that it can be tested by itself
// (tests/tunnel/test_relay.cpp). The same file serves the Armored Core 4 port and the For Answer port.
//
// Each player on the other side of the server is known by a stand-in address (0.x.y.z, which is never used on a network). Datagrams for
// it go through the server from the start, so a match can begin at once; meanwhile both sides send to each other directly, and once
// each has had an answer that way, the datagrams go directly. When the direct way falls silent they go through the server again.
//
// Between the players:
//   8 PUNCH   punch key 16, side 1, answer 1, number 4        "can you hear me" (answer 0) and "yes" (answer 1)
//   9 DIRECT  punch key 16, side 1, data
// Every room has a key that the server gave both players over HTTPS (never over UDP): the player has it with the server's list, the
// host works it out from the room's key and the player's id (which PEER brings it): HMAC-SHA256(room key, player id). tunnel_core.h
// makes the match's keys with it, so nobody but the two can read or change the match, the server included unless it sits in the middle
// on purpose. The punch key is made of it too (HMAC-SHA256(key, "ONLINE punch")), so nobody who does not have it can take part.

#pragma once

#include <map>
#include <optional>

#include "match_crypto.h"
#include "tunnel_core.h"

namespace tunnel {

class Paths {
 public:
  using Token = std::array<uint8_t, 16>;
  using Match = std::array<uint8_t, 6>;

  Paths(Core::Send send, Core::Random random, Core::Log log) : send_(std::move(send)), random_(std::move(random)), log_(std::move(log)) {}

  // The server to be known to from now on (its UDP side), with the token it gave over HTTPS; local: this PC's own address and port.
  // room_key: a host's, the key of its room that came with the token (without it, nobody reaches the host through the server).
  void UseServer(const Endpoint& server, const Token& token, const Endpoint& local, uint64_t now,
                 const std::optional<crypto::Key>& room_key = std::nullopt);
  // Rooms to reach, each with the key the server's list gave for it. Their stand-in addresses, in the same order (the same room keeps
  // its address).
  std::vector<Endpoint> Call(const std::vector<std::pair<Match, crypto::Key>>& rooms, uint64_t now);
  // This player's own room, by which the others in the room it has joined reach it; or a room whose host has left and which this copy hosts
  // now: the key that goes with the id.
  void AddRoomKey(const Match& room, const crypto::Key& key);
  // The called room at this stand-in address is that of this player (an id in hex digits, as PlayerAt gives it).
  void SetPlayer(const Endpoint& e, const Token& player);
  // The player at this stand-in address was brought here by the server (this copy did not call them).
  bool Came(const Endpoint& e) const;
  // The key of the match with the player at this stand-in address (none: not known, and nobody may have a session there).
  std::optional<crypto::Key> KeyOf(const Endpoint& e) const;
  // The id by which the server told of the player at this stand-in address, in hex digits ("": none is known there).
  std::string PlayerAt(const Endpoint& e) const;

  // A datagram from the real network. Not for here: false. Else true, and if it carries something for tunnel_core.h, *from and *data
  // (inside the datagram) say what.
  bool Arrived(const uint8_t* data, size_t size, const Endpoint& at, uint64_t now, Endpoint* from, const uint8_t** inner, size_t* inner_size);
  // Is this a stand-in address?
  static bool IsStandIn(const Endpoint& e) { return e.ip != 0 && e.ip < 0x01000000u; }
  void Send(const Endpoint& to, const uint8_t* data, size_t size, uint64_t now);
  void SendThroughServer(const Endpoint& to, const uint8_t* data, size_t size, uint64_t now);  // (even when there is a direct way)
  void Tick(uint64_t now);  // several times a second

  // How many of the called rooms are still without a path (or a reason why there is none).
  size_t Waiting() const;
  bool IsDirect(const Endpoint& e, uint64_t now) const;
  bool known() const { return seen_at_ != 0; }  // the server has answered
  // Testing: everything through the server, as between routers that let nothing through directly.
  void NeverDirect() { never_direct_ = true; }

  static std::optional<Token> TokenFrom(const std::string& hex);
  static std::optional<Match> MatchFrom(const std::string& hex);
  static std::optional<crypto::Key> KeyFrom(const std::string& hex);

 private:
  using Key = std::array<uint8_t, 16>;
  struct Path {
    Match match{};
    bool called = false;       // this copy wants to join (else: is the host, and was told of a player)
    bool refused = false;
    bool peer = false;         // the server has told where the other is
    bool passed = false;       // something has come through the server
    uint64_t call_tried = 0, used = 0;
    uint32_t channel = 0;
    Key key{}, punch{};        // the server's, to pass datagrams on; the punch key
    crypto::Key match_key{};   // what the match's keys are made of
    bool keyed = false;
    Token player{};            // the server's id of the other (zeros: a called room's host, which the server does not name)
    uint8_t side = 0;
    std::vector<Endpoint> told, tries;  // where the other may be reached directly: as the server said, and with what was seen since
    uint64_t punching_since = 0, punched = 0;
    uint32_t number = 0;
    Endpoint direct{};         // answered from there
    uint64_t direct_heard = 0;
  };

  std::vector<uint8_t> Start(uint8_t type) const;
  void Here(uint64_t now);
  void Punch(Path& p, uint64_t now);
  void OnPeer(const uint8_t* p, uint64_t now);
  void OnPunch(const uint8_t* p, const Endpoint& at, uint64_t now);
  uint32_t NewStandIn();

  const Core::Send send_;
  const Core::Random random_;
  const Core::Log log_;
  Endpoint server_{}, local_{};
  Token token_{};
  std::optional<crypto::Key> room_key_;
  std::map<Match, crypto::Key> more_keys_;  // (AddRoomKey)
  std::array<uint8_t, 8> nonce_{}, cookie_{};
  uint64_t here_tried_ = 0, seen_at_ = 0;
  std::map<uint32_t, Path> paths_;  // by stand-in address
  uint32_t last_ = 0;
  bool never_direct_ = false;
};

}  // namespace tunnel
