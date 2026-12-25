// See match_watch.h. The same file is in both ports.

#include "match_watch.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace match_watch {
namespace {

constexpr double kApSlack = 100;          // AP: rounding, and a hit on its way
constexpr double kStart = 3;              // seconds after a start or a return in which an AC may be put anywhere
constexpr double kSpeedOver = 1;          // seconds a speed is measured over
constexpr double kClockStart = 10;        // seconds in which the two clocks are compared for the first time
constexpr double kClockGain = 3, kClockShare = 0.05;  // seconds, and of the time since
constexpr double kFresh = 1;              // seconds: hits on a pilot who has not been heard for longer do not count
constexpr double kShieldShare = 0.1;      // of the AP that was shot off, what has to be gone
constexpr int kMostTuning = 50;

const struct {
  Cheat cheat;
  const char *name, *words;
} kCheats[] = {{Cheat::kAp, "ap", "more AP than the AC can have"},
               {Cheat::kShield, "shield", "hits that take no AP"},
               {Cheat::kSpeed, "speed", "moving faster than any AC"},
               {Cheat::kClock, "clock", "a game that runs too fast"},
               {Cheat::kResult, "result", "a false result"},
               {Cheat::kTuning, "tuning", "tuning above the limit"},
               {Cheat::kBlade, "blade", "blade hits from far away"}};

}  // namespace

const char* Name(Cheat cheat) {
  for (const auto& c : kCheats)
    if (c.cheat == cheat) return c.name;
  return "";
}

const char* InWords(const std::string& name) {
  for (const auto& c : kCheats)
    if (name == c.name) return c.words;
  return "";
}

void Pilot::Found(Cheat cheat) {
  if (std::find(found_.begin(), found_.end(), cheat) == found_.end()) found_.push_back(cheat);
}

void Pilot::Said(double now, uint32_t clock_ms, int ap, double full_ap, double x, double y, double z) {
  const double clock = clock_ms / 1000.0;
  if (!heard_) {
    if (ap <= 0) return;  // (nothing said yet)
    heard_ = true;
    ap_ = ap;
    first_ = now;
    first_clock_ = clock_ms;
    still_until_ = clock + kStart;
  }
  last_ = now;

  // AP: never more than the AC has, and never more than before, but for a return after the AC was destroyed.
  full_ = std::max(full_, full_ap);
  if (full_ap > 0) {
    most_over_ = std::max(most_over_, ap - full_ap);
    if (ap > full_ap + std::max(kApSlack, full_ap * 0.01)) Found(Cheat::kAp);
  }
  if (ap > ap_) {
    if (limits_.respawns && ap_ == 0) {
      ++returns_;
      still_until_ = clock + kStart;
      at_ = -1;
    } else {
      most_rise_ = std::max(most_rise_, double(ap - ap_));
      if (ap - ap_ > kApSlack) Found(Cheat::kAp);
    }
  } else {
    lost_ += ap_ - ap;
  }
  ap_ = ap;

  // The clocks: theirs may fall behind (a message is late, their game stood still) and catch up again, but not get ahead.
  const double ahead = (clock - first_clock_ / 1000.0) - (now - first_), since = now - first_;
  if (since < kClockStart) ahead_ = std::max(ahead_, ahead);
  else {
    gain_ = std::max(gain_, ahead - ahead_);
    if (ahead - ahead_ > kClockGain && ahead - ahead_ > since * kClockShare) Found(Cheat::kClock);
  }

  // The speed, by their own clock, so that late messages change nothing. A destroyed AC is not flown.
  if (clock < still_until_ || ap <= 0) {
    at_ = -1;
    return;
  }
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return;
  if (at_ < 0 || clock < at_) {
    at_ = clock, x_ = x, y_ = y, z_ = z;
  } else if (clock - at_ >= kSpeedOver) {
    const double speed = std::sqrt((x - x_) * (x - x_) + (y - y_) * (y - y_) + (z - z_) * (z - z_)) / (clock - at_);
    speed_ = std::max(speed_, speed);
    if (speed > limits_.most_speed) Found(Cheat::kSpeed);
    at_ = clock, x_ = x, y_ = y, z_ = z;
  }
}

void Pilot::Hit(double now, double damage) {
  if (heard_ && ap_ > 0 && damage > 0 && std::isfinite(damage) && now - last_ < kFresh) hits_ += damage;
}

void Pilot::Blade(double distance) {
  blade_ = std::max(blade_, distance);
  if (distance > limits_.blade_reach) Found(Cheat::kBlade);
}

void Pilot::Tuning(int highest) {
  tuning_ = std::max(tuning_, highest);
  if (highest > kMostTuning) Found(Cheat::kTuning);
}

bool Pilot::MoreThanSaid(int ap) const {
  if (limits_.respawns && ap_ == 0) return false;  // (they may be back since)
  return heard_ && ap > ap_ + kApSlack;
}

void Pilot::Over(bool duel) {
  if (duel && full_ > 0 && hits_ >= full_ && lost_ < hits_ * kShieldShare) Found(Cheat::kShield);
}

std::string Pilot::Measured() const {
  char b[256];
  std::snprintf(b, sizeof b, "AP %d of %.0f (at most %.0f over, %.0f up, %d returns), hits seen %.0f, AP lost %.0f, top speed %.0f m/s, clock %.2f s ahead, "
                "blade from %.0f m, tuning %d", ap_, full_, most_over_, most_rise_, returns_, hits_, lost_, speed_, gain_, blade_, tuning_);
  return b;
}

bool HostLies(Outcome said, int said_ap, int own_ap, bool came_back, bool duel, const Pilot& other) {
  if (!came_back && said_ap < own_ap - kApSlack) return true;  // (AP only falls: the host cannot have seen less than there is now)
  return duel && !came_back && said == Outcome::kLoss && own_ap > 0 && other.heard() && other.ap() == 0;
}

}  // namespace match_watch
