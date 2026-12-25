// Tests of the judging behind the cheat detection (match_watch.h), without the game: honest matches on bad connections must stay clean, and
// each cheat must be seen. The same file is in both ports.

#include "match_watch.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <random>

using namespace match_watch;

namespace {

int g_failed = 0;
#define CHECK(x) \
  do { \
    if (!(x)) ++g_failed, std::printf("  line %d: %s\n", __LINE__, #x); \
  } while (0)

const Limits kOneLife{1000, 1000, false}, kRespawns{1700, 1000, true};
constexpr double kFull = 40000;

// Two minutes of a pilot who flies about and is hit now and then. `change` can falsify a message before it is sent; `late` says how late it comes.
struct Message {
  double t, clock;
  int ap;
  double x, y, z;
};
Pilot Fly(const Limits& limits, std::function<void(Message&)> change = {}, std::function<double(double)> late = {}, double seconds = 120, bool duel = true) {
  Pilot p(limits);
  double ap = kFull, x = 0, arrives = 0, side = 1;
  for (double t = 0; t < seconds; t += 1 / 30.0) {
    x += side * 400 / 30.0;
    if (x > 2000 || x < -2000) side = -side;
    if (int(t * 30) % 90 == 0) {
      ap = std::max(ap - 800, 1000.0);
      p.Hit(1000 + std::max(t, arrives), 800);
    }
    Message m{t, t, int(ap), x, 50, -300};
    if (change) change(m);
    arrives = std::max(arrives, t + (late ? late(t) : 0.05));
    p.Said(1000 + arrives, uint32_t((m.clock + 5) * 1000), m.ap, kFull, m.x, m.y, m.z);
  }
  p.Over(duel);
  return p;
}
bool Only(const Pilot& p, Cheat cheat) { return p.found().size() == 1 && p.found()[0] == cheat; }

void Honest() {
  CHECK(Fly(kOneLife).found().empty());
  CHECK(Fly(kRespawns).found().empty());
}
void BadConnections() {
  std::mt19937 r(1);
  CHECK(Fly(kOneLife, {}, [&](double) { return 0.05 + (r() % 100) / 200.0; }).found().empty());              // up to half a second, never the same
  CHECK(Fly(kOneLife, {}, [](double t) { return t > 30 && t < 38 ? 38 - t : 0.05; }).found().empty());        // eight seconds of silence, then all at once
  CHECK(Fly(kOneLife, {}, [](double t) { return t < 9 ? 9 - t : 0.05; }).found().empty());                    // ... at the very start
  CHECK(Fly(kOneLife, {}, [](double t) { return t > 60 ? 2.5 : 0.05; }).found().empty());                     // slow from the middle on
  CHECK(Fly(kOneLife, {}, [](double t) { return t < 60 ? 2.5 : 0.05; }).found().empty());                     // ... and until then
}
void StandsStill() {  // their game hangs for five seconds: the clock does too
  CHECK(Fly(kOneLife, [](Message& m) { if (m.t > 40) m.clock -= 5; }).found().empty());
}
void MoreAp() {
  CHECK(Only(Fly(kOneLife, [](Message& m) { m.ap += 20000; }), Cheat::kAp));
  CHECK(Only(Fly(kOneLife, [](Message& m) { if (m.t > 60) m.ap = 39000; }), Cheat::kAp));                     // repaired
  CHECK(Only(Fly(kRespawns, [](Message& m) { if (m.t > 60) m.ap = 39000; }), Cheat::kAp));                    // ... which is no return
}
void Returns() {
  auto twice = [](Message& m) { if (m.t > 50 && m.t < 55) m.ap = 0; else if (m.t >= 55) m.ap = 40000 - int(m.t - 55) * 10, m.x += 9000; };
  CHECK(Fly(kRespawns, twice).found().empty());                                                               // destroyed, and back elsewhere
  CHECK(Only(Fly(kOneLife, twice), Cheat::kAp));                                                              // ... which Armored Core 4 does not have
}
void NoDamage() {
  CHECK(Only(Fly(kOneLife, [](Message& m) { m.ap = 40000; }, {}, 330), Cheat::kShield));
  CHECK(Only(Fly(kOneLife, [](Message& m) { m.ap = 40000 - int(m.t) * 5; }, {}, 330), Cheat::kShield));
  CHECK(Fly(kOneLife, [](Message& m) { m.ap = 40000; }, {}, 330, false).found().empty());                     // (teams: a partner's hits take nothing)
  CHECK(Fly(kOneLife, [](Message& m) { m.ap = 40000; }, {}, 250).found().empty());                            // too few hits to say
  CHECK(Fly(kOneLife, [](Message& m) { m.ap = 40000 - int(m.t) * 15; }, {}, 330).found().empty());            // strong armour, or most missed on their copy
}
void TooFast() {
  CHECK(Only(Fly(kOneLife, [](Message& m) { m.x *= 4; }), Cheat::kSpeed));
  CHECK(Only(Fly(kOneLife, [](Message& m) { if (int(m.t) % 20 > 10) m.x += 3000; }), Cheat::kSpeed));         // here and there
  CHECK(Fly(kOneLife, [](Message& m) { if (m.t < 2) m.x += 9000; }).found().empty());                         // put in place at the start
}
void FastClock() {
  CHECK(Only(Fly(kOneLife, [](Message& m) { m.clock *= 1.25; }), Cheat::kClock));
  CHECK(Fly(kOneLife, [](Message& m) { m.clock *= 1.01; }).found().empty());                                  // two PCs' clocks are never the same
}
void Tuned() {
  Pilot p(kOneLife);
  p.Tuning(50);
  CHECK(p.found().empty());
  p.Tuning(51);
  CHECK(Only(p, Cheat::kTuning));
}
void Blades() {
  Pilot p(kOneLife);
  p.Blade(200);
  CHECK(p.found().empty());
  p.Blade(1500);
  CHECK(Only(p, Cheat::kBlade));
}
void Results() {
  const Pilot alive = Fly(kOneLife), down = Fly(kOneLife, [](Message& m) { if (m.t > 100) m.ap = 0; });
  CHECK(!HostLies(Outcome::kLoss, 0, 110, 0, false, true, alive));
  CHECK(!HostLies(Outcome::kWin, 20050, 110, 20000, false, true, down));
  CHECK(!HostLies(Outcome::kWin, 25000, 110, 20000, false, true, down));       // (the last hit is not in it)
  CHECK(!HostLies(Outcome::kLoss, 20000, 110, 20000, false, true, alive));     // on time, with less AP
  CHECK(HostLies(Outcome::kLoss, 0, 110, 20000, false, true, alive));          // "destroyed", but flying
  CHECK(HostLies(Outcome::kLoss, 20000, 110, 20000, false, true, down));       // lost to a destroyed AC
  CHECK(!HostLies(Outcome::kLoss, 0, 110, 20000, true, true, down));           // (with returns the last AP says nothing)
  CHECK(!HostLies(Outcome::kLoss, 20000, 110, 20000, false, false, down));     // (a team can lose like that)
  CHECK(HostLies(Outcome::kLoss, 20000, 100.4, 20000, false, true, down));       // (destroyed at 100: that ended the match)
  CHECK(!HostLies(Outcome::kLoss, 20000, 90, 20000, false, true, down));        // destroyed after the end, by a shot still in the air
  const Pilot late = Fly(kOneLife, [](Message& m) { if (m.t > 60.5) m.ap = 0; }, {}, 70);
  CHECK(!HostLies(Outcome::kLoss, 20000, 60, 20000, false, true, late));        // ... half a second after the time ran out
  const Pilot hit = Fly(kOneLife, [](Message& m) { m.ap = m.t > 111 ? 36604 : 36846; });
  CHECK(!hit.MoreThanSaid(36846) && hit.MoreThanSaid(37000));                   // the result has the AP at the end, before the last shots landed
  CHECK(!alive.MoreThanSaid(alive.ap()) && !alive.MoreThanSaid(0) && alive.MoreThanSaid(alive.ap() + 5000));
  CHECK(down.MoreThanSaid(5000));
}
void NothingHeard() {
  Pilot p(kOneLife);
  p.Said(1000, 0, 0, kFull, 0, 0, 0);
  p.Hit(1000, 90000);
  p.Over(true);
  CHECK(!p.heard() && p.found().empty() && !p.MoreThanSaid(5000));
}
void Nonsense() {  // damaged messages: any number may come, and nothing may break
  std::mt19937 r(2);
  Pilot p(kRespawns);
  const double odd[] = {0, -1, 1e30, -1e30, 1e308 * 10, 0.0 / 1e-300, std::nan("")};
  for (int i = 0; i < 20000; ++i) {
    p.Said(1000 + i / 30.0, r(), int(r() & 0xFFFF), odd[r() % 7], odd[r() % 7], odd[r() % 7], odd[r() % 7]);
    p.Hit(1000 + i / 30.0, odd[r() % 7]);
  }
  p.Over(true);
  CHECK(!p.Measured().empty());
}
void Words() {
  for (const Cheat c : {Cheat::kAp, Cheat::kShield, Cheat::kSpeed, Cheat::kClock, Cheat::kResult, Cheat::kTuning, Cheat::kBlade}) CHECK(*Name(c) && *InWords(Name(c)));
  CHECK(!*InWords("") && !*InWords("nothing"));
}

}  // namespace

int main() {
  const struct {
    const char* name;
    void (*run)();
  } tests[] = {{"an honest match", Honest}, {"honest, on bad connections", BadConnections}, {"honest, a game that stood still", StandsStill},
               {"more AP", MoreAp}, {"returns", Returns}, {"hits that take nothing", NoDamage}, {"too fast", TooFast}, {"a fast clock", FastClock},
               {"tuning", Tuned}, {"blades", Blades}, {"false results", Results}, {"nobody heard", NothingHeard}, {"nonsense", Nonsense}, {"words", Words}};
  for (const auto& t : tests) {
    const int before = g_failed;
    t.run();
    std::printf("%s: %s\n", g_failed == before ? "ok    " : "FAILED", t.name);
  }
  return g_failed != 0;
}
