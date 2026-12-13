// Armored Core For Answer - each player's own saves.
//
// The SDK keeps one profile, player 1's, and its save-data calls ignore the
// player number they are given: every player would read and write player 1's
// saves. SPLIT-SCREEN asks "Load P2 data?" and then reads the saves of the
// controller that joined as P2, so without this P2 got P1's.
//
// As in the Armored Core 4 port (ac4_profiles.cpp), the save-data calls see
// the asking player's profile ID for the length of the call: player 1 keeps
// the SDK's (B13EBABEBABEBABE), players 2 to 4 get the next numbers, so their
// saves live in folders of their own beside player 1's:
//
//   Saved Games\Armored Core For Answer\B13EBABEBABEBABF\465307DA\...   player 2
//
// The wrappers (found with tools\imports.py):
//   sub_82735570  XamContentCreateEx(user, root name, content data, flags, ...)
//   sub_82735600  XamContentCreateEnumerator(user, device, type, flags, ...)
//   sub_827355D8  XamContentDelete(user, content data, overlapped)
//   sub_827355F8  XamContentGetCreator(user, content data, ...)

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/user_profile.h>

#include "acfa_ac4_saves.h"

REXCVAR_DEFINE_BOOL(acfa_player_saves, true, "ACFA",
                    "Players 2 to 4 keep saves of their own, in folders beside player 1's (false: everyone uses player 1's)");
REXCVAR_DEFINE_BOOL(acfa_log_users, false, "ACFA", "Developer aid: log the sign-in and save calls of each player");
REXCVAR_DECLARE(int32_t, acfa_xuid_offset);

REX_EXTERN(__imp__sub_82735570);
REX_EXTERN(__imp__sub_82735600);
REX_EXTERN(__imp__sub_827355D8);
REX_EXTERN(__imp__sub_827355F8);

namespace {

constexpr uint64_t kPlayer1Xuid = 0xB13EBABEBABEBABE;

// The profile's ID is a private member of the SDK's profile object; it is
// found by value (acfa_xuid_offset, which acfa_netlog.cpp applies at boot,
// has moved it by then).
uint64_t* ProfileXuidField() {
  static uint64_t* field = []() -> uint64_t* {
    auto* state = REX_KERNEL_STATE();
    if (!state || !state->user_profile()) return nullptr;
    const uint64_t want = kPlayer1Xuid + uint64_t(int64_t(REXCVAR_GET(acfa_xuid_offset)));
    auto* bytes = reinterpret_cast<uint8_t*>(state->user_profile());
    for (size_t off = 0; off + 8 <= 256; off += 8) {
      uint64_t value;
      std::memcpy(&value, bytes + off, 8);
      if (value == want) return reinterpret_cast<uint64_t*>(bytes + off);
    }
    REXLOG_WARN("[acfa] players: could not find the profile ID; players 2 to 4 share player 1's saves");
    return nullptr;
  }();
  return field;
}

std::atomic<uint32_t> g_active_user{0};  // the player the game last opened or listed saves for
std::atomic<bool> g_p2_question{false};      // inside SPLIT-SCREEN's "Load P2 data?" request call
std::atomic<uint32_t> g_request_player{0};   // whose the save request in hand is (0 = player 1)

std::atomic<uint32_t> g_design_player{0};    // whose DESIGN is open in SPLIT-SCREEN (0 = player 1's, or none)

// The player a save-data call is for: the one the game names, or, as the game
// only ever names the signed-in one, the one the request in hand belongs to,
// or, for schematics and paint data (never game progress), the one
// SPLIT-SCREEN's DESIGN is open for.
uint32_t SavePlayer(uint32_t user, const std::string& name = {}) {
  if (user) return user;
  const uint32_t request = g_request_player.load();
  if (request) return request;
  if (name.rfind("ASSMBLY", 0) == 0 || name.rfind("PAINT", 0) == 0) return g_design_player.load();
  return 0;
}

class AsPlayer {
 public:
  explicit AsPlayer(uint32_t user) {
    if (!REXCVAR_GET(acfa_player_saves) || user == 0 || user > 3) return;
    field_ = ProfileXuidField();
    if (!field_) return;
    saved_ = *field_;
    *field_ = saved_ + user;
  }
  ~AsPlayer() {
    if (field_) *field_ = saved_;
  }
  AsPlayer(const AsPlayer&) = delete;
  AsPlayer& operator=(const AsPlayer&) = delete;

 private:
  uint64_t* field_ = nullptr;
  uint64_t saved_ = 0;
};

uint32_t Load32(const uint8_t* base, uint32_t addr) {
  return (uint32_t(base[addr]) << 24) | (uint32_t(base[addr + 1]) << 16) | (uint32_t(base[addr + 2]) << 8) | base[addr + 3];
}

std::string ContentName(const uint8_t* base, uint32_t data) {
  std::string name;
  if (data) {
    for (uint32_t i = 0; i < 42 && base[data + 264 + i]; ++i) name.push_back(char(base[data + 264 + i]));
  }
  return name;
}

// Content the publisher's games share is Armored Core 4's data (acfa_ac4_saves.cpp): it is brought up to date
// before the game opens or lists it. (Inside AsPlayer, so it is the asking player's.)
void PublishSharedContent(uint32_t content_type) {
  if (content_type != uint32_t(rex::system::XContentType::kPublisher)) return;
  if (const uint64_t* xuid = ProfileXuidField()) AcfaPublishAc4Saves(*xuid);
}

}  // namespace

REX_HOOK_RAW(sub_82735570) {
  const uint32_t user = ctx.r3.u32, data = ctx.r5.u32, flags = ctx.r6.u32, lr = uint32_t(ctx.lr);
  g_active_user.store(user);
  {
    AsPlayer as(SavePlayer(user, ContentName(base, data)));
    if (data) PublishSharedContent(Load32(base, data + 4));
    __imp__sub_82735570(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) {
    REXLOG_INFO("[acfa] users: ContentOpen(user {}, '{}', flags {:X}) -> {:X} (lr {:08X})", SavePlayer(user, ContentName(base, data)), ContentName(base, data), flags,
                ctx.r3.u32, lr);
  }
}

REX_HOOK_RAW(sub_82735600) {
  const uint32_t user = ctx.r3.u32, lr = uint32_t(ctx.lr);
  g_active_user.store(user);
  {
    AsPlayer as(SavePlayer(user));
    PublishSharedContent(ctx.r5.u32);
    __imp__sub_82735600(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: ContentEnumerate(user {}) -> {:X} (lr {:08X})", user, ctx.r3.u32, lr);
}

REX_HOOK_RAW(sub_827355D8) {
  const uint32_t user = ctx.r3.u32, data = ctx.r4.u32;
  {
    AsPlayer as(SavePlayer(user <= 3 ? user : g_active_user.load(), ContentName(base, data)));
    __imp__sub_827355D8(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: ContentDelete(user {}, '{}') -> {:X}", user, ContentName(base, data), ctx.r3.u32);
}

REX_HOOK_RAW(sub_827355F8) {
  const uint32_t user = ctx.r3.u32;
  AsPlayer as(SavePlayer(user <= 3 ? user : g_active_user.load()));
  __imp__sub_827355F8(ctx, base);
}

// --- The save scene's requests (each names the player, scene + 0x224). Every one starts a new request, which is
// player 1's unless it is made from SPLIT-SCREEN's "Load P2 data?". With acfa_log_users they are logged. ---
#define ACFA_SAVE_REQUEST(addr, reg)                                                                                   \
  REX_EXTERN(__imp__sub_##addr);                                                                                       \
  REX_HOOK_RAW(sub_##addr) {                                                                                           \
    g_request_player.store(g_p2_question.load() ? 1 : 0);                                                              \
    if (REXCVAR_GET(acfa_log_users)) {                                                                                 \
      REXLOG_INFO("[acfa] users: save request " #addr " for user {} (lr {:08X})", ctx.reg.u32, uint32_t(ctx.lr));     \
    }                                                                                                                  \
    __imp__sub_##addr(ctx, base);                                                                                      \
  }
ACFA_SAVE_REQUEST(826B7910, r4)
ACFA_SAVE_REQUEST(826B7950, r4)
ACFA_SAVE_REQUEST(826B7990, r4)
ACFA_SAVE_REQUEST(826B79D0, r4)
ACFA_SAVE_REQUEST(826B7A08, r4)
ACFA_SAVE_REQUEST(826B7A48, r4)
ACFA_SAVE_REQUEST(826B7A88, r4)
ACFA_SAVE_REQUEST(826B7AC0, r4)
ACFA_SAVE_REQUEST(826B7B00, r4)
ACFA_SAVE_REQUEST(826B7B40, r4)
ACFA_SAVE_REQUEST(826B7B78, r4)
ACFA_SAVE_REQUEST(826B7BB8, r4)
ACFA_SAVE_REQUEST(826B82B8, r5)

// --- SPLIT-SCREEN: "Load P2 data?" reads player 2's saves ---
//
// The game has one save player: the save manager (0x82D81670) keeps the
// signed-in player's number at +0x20, and every request takes it from there
// (sub_826B5D08), SPLIT-SCREEN's two questions too: on the console both
// players pick from the one profile's saves. "Load P1 data?" and "Load P2
// data?" both end in sub_821BFD38(data), which opens the LOAD GAME list for
// the player's data object (P1's from sub_8238D440, P2's from sub_8238D488,
// return address 0x8238D4A4) with one request (sub_826B7A48) that covers the
// list, the choice and the load.
//
// Naming player 2 in that request does not work: the save library has a
// storage device for the signed-in player only, and the request ends in
// "Unable to load game progress." So the game keeps asking as player 1, and
// the port remembers that the request in hand is player 2's: the save-data
// calls the worker thread makes for it go to player 2's folder. The next
// request of any kind ends that.
REX_EXTERN(__imp__sub_821BFD38);
REX_HOOK_RAW(sub_821BFD38) {
  const bool p2 = REXCVAR_GET(acfa_player_saves) && uint32_t(ctx.lr) == 0x8238D4A4;
  g_p2_question.store(p2);
  g_design_player.store(0);
  __imp__sub_821BFD38(ctx, base);
  g_p2_question.store(false);
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: SPLIT-SCREEN opens the load list for {}", p2 ? "player 2" : "player 1");
}

// SPLIT-SCREEN's DESIGN asks whose: PLAYER 01 (button 0x1C34) or PLAYER 02 (0x1C35), and then reads and writes that
// player's schematics and paint data with requests that name the signed-in player like all the others. The press
// itself does not come past the port, so it goes by the highlight (called every frame with the id of the control
// the top dialog has it on, acfa_hooks.cpp): the button it was on last when the question went away is the one that
// was chosen. Between the question and DESIGN the highlight is on the setup screen's DESIGN button for a moment
// (the schematics are read just then), and it is there again after DESIGN is left, so the choice only stops
// counting once the highlight has stayed on the setup screen's own buttons (START 0x1C2A, DESIGN, RULES, SYSTEM
// 0x1C2D) for four seconds, or is on the MULTIPLAYER menu (0x1B58 to 0x1B5A) or the ACSIS menu (0x0385 to 0x038C).
void AcfaPlayersOnHighlight(uint32_t id) {
  if (!REXCVAR_GET(acfa_player_saves)) return;
  static std::chrono::steady_clock::time_point on_setup{};
  const uint32_t before = g_design_player.load();
  uint32_t now = before;
  const bool setup = id >= 0x1C2A && id <= 0x1C2D;
  if (!setup) on_setup = {};
  if (id == 0x1C35) now = 1;
  else if (id == 0x1C34 || (id >= 0x1B58 && id <= 0x1B5A) || (id >= 0x0385 && id <= 0x038C)) now = 0;
  else if (setup && before) {
    const auto t = std::chrono::steady_clock::now();
    if (on_setup == std::chrono::steady_clock::time_point{}) on_setup = t;
    else if (t - on_setup > std::chrono::seconds(4)) now = 0;
  }
  if (now != before) {
    g_design_player.store(now);
    if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: SPLIT-SCREEN's DESIGN is player {}'s", now + 1);
  }
}
