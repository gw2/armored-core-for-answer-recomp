// Cheat detection in the match itself. Every copy plays the whole match, so every copy can see whether what another pilot's game says can be
// true: what AP it says it has left, where it says its AC is, how fast its clock runs, and what the host says the result was. This is only
// the judging, without the game: ac4_match_watch.cpp and acfa_match_watch.cpp feed it from the match. The same file is in both ports.
//
// The limits are wide on purpose: a slow connection, a lost message or a game that stands still for a while must never look like cheating.
// What nobody else can see (aim helpers, energy that never ends) is not looked for.

#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace match_watch {

enum class Cheat { kAp, kShield, kSpeed, kClock, kResult, kTuning, kBlade };
const char* Name(Cheat cheat);      // what the server is told: "ap", "shield", ...
const char* InWords(const std::string& name);  // for the players ("": no such cheat)

struct Limits {
  double most_speed = 1000;   // metres a second, over a second
  double blade_reach = 1000;  // metres
  bool respawns = false;      // a pilot can come back with full AP
};

// How a match ended for one pilot, as the host tells it.
enum class Outcome { kWin, kLoss, kDraw };

// Another pilot, as this copy sees them. All times in seconds of this copy's own clock.
class Pilot {
 public:
  explicit Pilot(const Limits& limits) : limits_(limits) {}

  // A message of theirs came: their clock (milliseconds), the AP they say they have, the most their AC can have as this copy knows it, and
  // where they are.
  void Said(double now, uint32_t clock_ms, int ap, double full_ap, double x, double y, double z);
  // This copy saw them hit, for this much AP.
  void Hit(double now, double damage);
  // They say that they hit this copy's pilot with a blade, from this far away.
  void Blade(double distance);
  // The highest value of their AC's tuning (0 to 50 in the garage).
  void Tuning(int highest);
  // Whether what the host says they had left in the end is more than anything they said near the end. The host takes it when the match ends;
  // until its result comes, shots that were still in the air go on taking AP.
  bool MoreThanSaid(int ap) const;
  // The match is over: what only its whole shows. `duel`: a match of two, in which nobody's hits are taken back by the rules of teams.
  void Over(bool duel);

  bool heard() const { return heard_; }
  int ap() const { return ap_; }
  double down_at() const { return down_at_; }  // destroyed: when, in seconds since the first message (-1: flying)
  const std::vector<Cheat>& found() const { return found_; }
  void Found(Cheat cheat);
  std::string Measured() const;  // for the log: what the limits are compared with

 private:
  Limits limits_;
  std::vector<Cheat> found_;
  bool heard_ = false;
  int ap_ = 0;
  std::deque<std::pair<double, int>> said_;  // what they said lately: from when on, and the AP
  double down_at_ = -1;
  double full_ = 0, most_over_ = 0, most_rise_ = 0, lost_ = 0, hits_ = 0;
  double last_ = 0;                      // when the last message came
  int returns_ = 0;                      // came back with full AP
  double first_ = 0;                     // their clock's start, by this copy's
  uint32_t first_clock_ = 0;
  double ahead_ = -1e18, gain_ = 0;      // how far their clock was ahead at the start, and what it gained since
  double at_ = -1, x_ = 0, y_ = 0, z_ = 0, still_until_ = 0, speed_ = 0;  // where they were, by their clock
  double blade_ = 0;
  int tuning_ = 0;
};

// What the host's result says of this copy's own pilot, who knows better. `seconds`: how long the match took. `duel`: a match of two, `other`:
// the opponent as seen.
bool HostLies(Outcome said, int said_ap, double seconds, int own_ap, bool came_back, bool duel, const Pilot& other);

}  // namespace match_watch
