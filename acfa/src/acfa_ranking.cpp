// Armored Core For Answer - LEADERBOARDS: the game's own ranking screens, with the matchmaking server's ranking.
//
// The screens ask the game's class system manager, which asks Xbox Live's leaderboards through a small request object (manager + 8)
// and gets the answers as events. While ONLINE is on, the requests are answered here from the server:
//
//   log in            sub_82664080 gets ready (sub_82673A40 registers with Xbox Live's ranking, sub_82661B10 takes its clock) and
//                     asks for the player's own row (sub_826723A0). The answer is "no such row", which is what a new player gets.
//   a page of rows    the manager's list machine (sub_82664230, state at + 0x178C: 2 = a list was asked for). The server has one
//                     ranking, not one for each class, so every class shows all of it.
//   one player's row  (with the AC they ranked with): "no such row"; the screen says that nothing was uploaded.
//
// Answers are handed over on the game's main thread, from the function the manager calls on the request object every frame
// (sub_82672378), to the functions the events would have gone to (sub_82662950 for one row, sub_82664A38 for a list).
//
// A row names its player by an Xbox Live identity, and the screens take the name from that. All our rows carry this player's own
// identity; the name is put in where it is read (sub_821DB078) by which row it is read for.

#include "acfa_ranking.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>

#include "acfa_keep_registers.h"
#include "acfa_match_server.h"

REX_EXTERN(__imp__sub_82673A40);  // the request object: register (requests, properties)
REX_EXTERN(__imp__sub_82661B10);  // the manager: how far this clock is from Xbox Live's (manager)
REX_EXTERN(__imp__sub_826723A0);  // the request object: one player's row (requests, view, player, with the AC)
REX_EXTERN(__imp__sub_82664230);  // the manager: its list machine, every frame (manager)
REX_EXTERN(__imp__sub_82672378);  // the request object: every frame (requests)
REX_EXTERN(__imp__sub_821DB078);  // a player's name (out: a string, the player)
REX_EXTERN(__imp__sub_823BB900);  // the ranking screen: logged in (listener, ok, a new season has begun)
REX_EXTERN(__imp__sub_823BC1B8);  // the ranking screen: A on a row (scene)
REX_EXTERN(__imp__sub_823BC350);  // the ranking screen: X on a row (scene)
REX_EXTERN(sub_82662950);         // the manager: one row has come (manager, ok, row, view, total, the AC, its size)
REX_EXTERN(sub_82664A38);         // the manager: a list has come (manager, ok, rows, view, total)
REX_EXTERN(sub_82361150);         // a string: assign (string, UTF-16 text)

namespace {

// The manager.
constexpr uint32_t kRequests = 0x08, kOwnPlayer = 0xE8, kRows = 0x18C, kRatingScale = 0x1424, kRatingBase = 0x1428, kClockOffset = 0x1770,
                   kListFirst = 0x1784, kListLast = 0x1788, kListState = 0x178C;
constexpr uint32_t kListAsked = 2, kListWaiting = 9;  // (9: the answer is taken as it is, without sorting it into classes)
// The request object: registered, and the state it is in while a request is out.
constexpr uint32_t kRegistered = 0x1D, kRequestState = 0x18, kRequestOut = 2, kRequestNone = 3;
// A row as it comes: the player (0x28 bytes), rating, rank, numbers. And as the manager keeps it.
constexpr uint32_t kRowSize = 0x38, kRowRating = 0x28, kRowRank = 0x2C, kRowNumbers = 0x30, kRowNumberCount = 0x34, kNumbers = 11;
constexpr uint32_t kKeptSize = 0xA4, kKeptPlace = 0x38;
constexpr uint32_t kMostRows = 50;

std::atomic<bool> g_on{false};
std::mutex g_mutex;  // the three below
std::string g_server;
bool g_multi = false;                          // the leaderboard of matches with more than two pilots
bool g_row_asked = false;                      // an answer for "one player's row" is due
std::vector<std::vector<AcfaBoardRow>> g_lists;  // lists that came, for the main thread
std::string g_error;
std::atomic<int> g_failed{0};

std::vector<AcfaBoardRow> g_shown;  // (main thread) the rows the manager has

uint32_t Load32(const uint8_t* base, uint32_t a) {
  return (uint32_t(base[a]) << 24) | (uint32_t(base[a + 1]) << 16) | (uint32_t(base[a + 2]) << 8) | base[a + 3];
}
void Store32(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24);
  base[a + 1] = uint8_t(v >> 16);
  base[a + 2] = uint8_t(v >> 8);
  base[a + 3] = uint8_t(v);
}
float LoadFloat(const uint8_t* base, uint32_t a) {
  const uint32_t v = Load32(base, a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void StoreFloat(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  Store32(base, a, v);
}

// Gives the manager a list: an array object (allocator, first, end, capacity) with the rows and their numbers behind it.
void Deliver(PPCContext& ctx, uint8_t* base, uint32_t manager, std::vector<AcfaBoardRow> rows) {
  static uint32_t memory = 0;
  if (!memory) memory = REX_KERNEL_MEMORY()->SystemHeapAlloc(0x10 + kMostRows * (kRowSize + kNumbers * 4));
  if (rows.size() > kMostRows) rows.resize(kMostRows);
  const uint32_t first = memory + 0x10, numbers = first + kMostRows * kRowSize, count = uint32_t(rows.size());
  Store32(base, memory, 0);
  Store32(base, memory + 4, first);
  Store32(base, memory + 8, first + count * kRowSize);
  Store32(base, memory + 12, first + kMostRows * kRowSize);
  for (uint32_t i = 0; i < count; ++i) {
    const AcfaBoardRow& row = rows[i];
    const uint32_t at = first + i * kRowSize, n = numbers + i * kNumbers * 4;
    std::memcpy(base + at, base + manager + kOwnPlayer, kRowRating);
    StoreFloat(base, at + kRowRating, float(row.rating) * LoadFloat(base, manager + kRatingScale) + LoadFloat(base, manager + kRatingBase));
    Store32(base, at + kRowRank, uint32_t(row.rank));
    Store32(base, at + kRowNumbers, n);
    Store32(base, at + kRowNumberCount, kNumbers);
    std::memset(base + n, 0, kNumbers * 4);
    Store32(base, n, uint32_t(row.wins));          // 1 ON 1: won, fought (the server does not tell the kinds of match apart)
    Store32(base, n + 4, uint32_t(row.battles));
    Store32(base, n + 40, uint32_t(row.kills));
  }
  ctx.r3.u64 = manager;
  ctx.r4.u64 = 1;
  ctx.r5.u64 = memory;
  ctx.r6.u64 = 0;
  ctx.r7.u64 = count;
  sub_82664A38(ctx, base);
  // ("Ranker No. 7" beside the name: the place among the best of all classes. With one ranking it would say the rank twice.)
  const uint32_t kept = Load32(base, manager + kRows + 4), end = Load32(base, manager + kRows + 8);
  for (uint32_t i = 0; i < count && kept && kept + (i + 1) * kKeptSize <= end; ++i) Store32(base, kept + i * kKeptSize + kKeptPlace, 0x7FFFFFFF);
  g_shown = std::move(rows);
  REXLOG_INFO("[acfa] ranking: {} rows given to the game, it keeps {}", count, kept ? (end - kept) / kKeptSize : 0);
}

}  // namespace

void AcfaRankingOpen(const std::string& server, bool multi) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_multi = multi;
  g_server = server;
  g_row_asked = false;
  g_lists.clear();
  g_failed = 0;
  g_on = true;
}
void AcfaRankingClose() { g_on = false; }

REX_HOOK_RAW(sub_82673A40) {
  const uint32_t requests = ctx.r3.u32;
  __imp__sub_82673A40(ctx, base);
  if (!g_on.load()) return;
  REXLOG_INFO("[acfa] ranking: registering said {}", ctx.r3.u32 & 0xFF);
  base[requests + kRegistered] = 1;
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_82661B10) {
  if (!g_on.load()) {
    __imp__sub_82661B10(ctx, base);
    return;
  }
  std::memset(base + ctx.r3.u32 + kClockOffset, 0, 8);  // (this PC's clock is as good as any)
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_826723A0) {
  if (!g_on.load()) {
    __imp__sub_826723A0(ctx, base);
    return;
  }
  Store32(base, ctx.r3.u32 + kRequestState, kRequestOut);
  std::lock_guard<std::mutex> lock(g_mutex);
  g_row_asked = true;
  ctx.r3.u64 = 1;
}

REX_HOOK_RAW(sub_82664230) {
  const uint32_t manager = ctx.r3.u32;
  if (!g_on.load() || Load32(base, manager + kListState) != kListAsked) {
    __imp__sub_82664230(ctx, base);
    return;
  }
  Store32(base, manager + kListState, kListWaiting);
  const int first = std::max(int(Load32(base, manager + kListFirst)), 1), last = int(Load32(base, manager + kListLast));
  REXLOG_INFO("[acfa] ranking: the game asks for ranks {} to {}", first, last);
  std::string server;
  bool multi;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    server = g_server;
    multi = g_multi;
  }
  std::thread([server, multi, first, last] {
    std::vector<AcfaBoardRow> all, wanted;
    const std::string error = AcfaServerBoard(server, multi, &all);
    if (!error.empty()) {
      REXLOG_INFO("[acfa] ranking: {}", error);
      ++g_failed;
      return;
    }
    for (AcfaBoardRow& row : all)
      if (row.rank >= first && row.rank <= last) wanted.push_back(std::move(row));
    std::lock_guard<std::mutex> lock(g_mutex);
    g_lists.push_back(std::move(wanted));
  }).detach();
}

REX_HOOK_RAW(sub_82672378) {
  const uint32_t requests = ctx.r3.u32, manager = requests - kRequests;
  __imp__sub_82672378(ctx, base);
  if (!g_on.load()) return;
  bool row = false;
  std::vector<std::vector<AcfaBoardRow>> lists;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::swap(row, g_row_asked);
    lists.swap(g_lists);
  }
  const AcfaKeepRegisters keep(ctx);
  if (row) {
    Store32(base, requests + kRequestState, kRequestNone);
    ctx.r3.u64 = manager;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = manager + kOwnPlayer;
    ctx.r6.u64 = 0;
    ctx.r7.u64 = 0;
    ctx.r8.u64 = 0;
    ctx.r9.u64 = 0;
    sub_82662950(ctx, base);
  }
  for (auto& list : lists) {
    if (Load32(base, manager + kListState) != kListWaiting) break;
    ctx = keep.saved;
    Deliver(ctx, base, manager, std::move(list));
  }
  if (g_failed.exchange(0) && Load32(base, manager + kListState) == kListWaiting) {
    ctx = keep.saved;
    ctx.r3.u64 = manager;
    ctx.r4.u64 = 0;
    ctx.r5.u64 = manager + kOwnPlayer;
    sub_82664A38(ctx, base);
  }
}

// A on a row (the player's record and the AC they ranked with, kept on Xbox Live) and X (their gamer card): the pilot's page.
void ShowPilot(const uint8_t* base, uint32_t scene) {
  constexpr uint32_t kListDialog = 0x228, kSelected = 0x138 + 0x34;
  const uint32_t row = Load32(base, Load32(base, scene + kListDialog) + kSelected);
  if (row >= g_shown.size()) return;
  std::string server;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    server = g_server;
  }
  std::thread([server, pilot = g_shown[row]] {
    AcfaPilotStats stats;
    stats.total = pilot;
    const std::string error = AcfaServerPilot(server, pilot.name, &stats);
    if (!AcfaPilotRequest(std::move(stats), error, [](int) {})) REXLOG_INFO("[acfa] ranking: the pilot's page is busy");
  }).detach();
}
REX_HOOK_RAW(sub_823BC1B8) {
  if (g_on.load()) ShowPilot(base, ctx.r3.u32); else __imp__sub_823BC1B8(ctx, base);
}
REX_HOOK_RAW(sub_823BC350) {
  if (g_on.load()) ShowPilot(base, ctx.r3.u32); else __imp__sub_823BC350(ctx, base);
}

// ("The season has been updated. Your class may have changed." would come every time: there are no seasons here to log in for.)
REX_HOOK_RAW(sub_823BB900) {
  if (g_on.load()) ctx.r5.u64 = 0;
  __imp__sub_823BB900(ctx, base);
}

REX_HOOK_RAW(sub_821DB078) {
  const uint32_t out = ctx.r3.u32, player = ctx.r4.u32;
  __imp__sub_821DB078(ctx, base);
  if (!g_on.load() || g_shown.empty()) return;
  constexpr uint32_t kAdmin = 0x82C93E34;
  const uint32_t admin = Load32(base, kAdmin), manager = admin ? Load32(base, admin + 4) : 0;
  if (!manager) return;
  const uint32_t kept = Load32(base, manager + kRows + 4), end = Load32(base, manager + kRows + 8);
  if (!kept || player < kept || player >= end) return;
  const uint32_t i = (player - kept) / kKeptSize;
  if (i >= g_shown.size()) return;
  static uint32_t text = 0;
  if (!text) text = REX_KERNEL_MEMORY()->SystemHeapAlloc(64);
  const std::string& name = g_shown[i].name;
  uint32_t n = 0;
  for (; n < name.size() && n < 31; ++n) {
    base[text + n * 2] = 0;
    base[text + n * 2 + 1] = uint8_t(name[n]);
  }
  base[text + n * 2] = base[text + n * 2 + 1] = 0;
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = out;
  ctx.r4.u64 = text;
  sub_82361150(ctx, base);
}
