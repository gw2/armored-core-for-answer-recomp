// Armored Core For Answer - each player's own saves.
//
// The SDK keeps one profile, player 1's: it says that nobody else is signed in,
// and its save-data calls ignore the player number they are given. SPLIT-SCREEN
// then runs player 2 as a guest: their DESIGN and SYSTEM read and write player
// 1's saves, and PLAYER 02 may not save at all.
//
// Here players 2 to 4 count as signed in on this console (not to Xbox Live),
// each with a profile ID of their own, so the game itself asks for the right
// player's saves, everywhere.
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
//   sub_827355E8  XamContentSetThumbnail(user, content data, picture, size, overlapped)
//   sub_827355F0  XamContentGetThumbnail(user, content data, picture, size, overlapped)
//   sub_82737310  XamUserGetSigninState(user)
//   sub_827374F8  XamUserGetXUID(user, 7, out)
//   sub_82A5B270  XamUserGetSigninInfo(user, flags, out)

#include <atomic>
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
#include "acfa_keep_registers.h"
#include "acfa_regulations.h"

REXCVAR_DEFINE_BOOL(acfa_player_saves, true, "ACFA",
                    "Players 2 to 4 keep saves of their own, in folders beside player 1's (false: everyone uses player 1's)");
REXCVAR_DEFINE_BOOL(acfa_log_users, false, "ACFA", "Developer aid: log the sign-in and save calls of each player");
REXCVAR_DECLARE(int32_t, acfa_xuid_offset);

REX_EXTERN(__imp__sub_82735570);
REX_EXTERN(__imp__sub_82735600);
REX_EXTERN(__imp__sub_827355D8);
REX_EXTERN(__imp__sub_827355F8);
REX_EXTERN(__imp__sub_827355E8);
REX_EXTERN(__imp__sub_827355F0);
REX_EXTERN(__imp__sub_82737310);
REX_EXTERN(__imp__sub_827374F8);
REX_EXTERN(__imp__sub_82A5B270);

namespace {

constexpr uint64_t kPlayer1Xuid = 0xB13EBABEBABEBABE;

// The profile's ID is a private member of the SDK's profile object; it is
// found by value (acfa_xuid_offset, which acfa_netlog.cpp applies at boot,
// has moved it by then).
uint64_t Player1Xuid() { return kPlayer1Xuid + uint64_t(int64_t(REXCVAR_GET(acfa_xuid_offset))); }
uint64_t* ProfileXuidField() {
  static uint64_t* field = []() -> uint64_t* {
    auto* state = REX_KERNEL_STATE();
    if (!state || !state->user_profile()) return nullptr;
    const uint64_t want = Player1Xuid();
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

// The downloaded regulations are read from the asking player's save: it is put there before the game opens it or lists the
// saves. (Inside AsPlayer too.)
void PublishRegulations(uint32_t content_type) {
  if (content_type != uint32_t(rex::system::XContentType::kSavedGame)) return;
  if (const uint64_t* xuid = ProfileXuidField()) AcfaPublishRegulations(*xuid);
}

}  // namespace

REX_HOOK_RAW(sub_82735570) {
  const uint32_t user = ctx.r3.u32, data = ctx.r5.u32, flags = ctx.r6.u32, lr = uint32_t(ctx.lr);
  g_active_user.store(user);
  {
    AsPlayer as(user);
    if (data) PublishSharedContent(Load32(base, data + 4));
    if (ContentName(base, data) == "REGULAT0000") PublishRegulations(Load32(base, data + 4));
    __imp__sub_82735570(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) {
    REXLOG_INFO("[acfa] users: ContentOpen(user {}, '{}', flags {:X}) -> {:X} (lr {:08X})", user, ContentName(base, data), flags,
                ctx.r3.u32, lr);
  }
}

REX_HOOK_RAW(sub_82735600) {
  const uint32_t user = ctx.r3.u32, lr = uint32_t(ctx.lr);
  g_active_user.store(user);
  {
    AsPlayer as(user);
    PublishSharedContent(ctx.r5.u32);
    PublishRegulations(ctx.r5.u32);
    __imp__sub_82735600(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: ContentEnumerate(user {}) -> {:X} (lr {:08X})", user, ctx.r3.u32, lr);
}

REX_HOOK_RAW(sub_827355D8) {
  const uint32_t user = ctx.r3.u32, data = ctx.r4.u32;
  {
    AsPlayer as(user <= 3 ? user : g_active_user.load());
    __imp__sub_827355D8(ctx, base);
  }
  if (REXCVAR_GET(acfa_log_users)) REXLOG_INFO("[acfa] users: ContentDelete(user {}, '{}') -> {:X}", user, ContentName(base, data), ctx.r3.u32);
}

REX_HOOK_RAW(sub_827355F8) {
  const uint32_t user = ctx.r3.u32;
  AsPlayer as(user <= 3 ? user : g_active_user.load());
  __imp__sub_827355F8(ctx, base);
}

REX_HOOK_RAW(sub_827355E8) {
  const uint32_t user = ctx.r3.u32;
  AsPlayer as(user <= 3 ? user : g_active_user.load());
  __imp__sub_827355E8(ctx, base);
}

REX_HOOK_RAW(sub_827355F0) {
  const uint32_t user = ctx.r3.u32;
  AsPlayer as(user <= 3 ? user : g_active_user.load());
  __imp__sub_827355F0(ctx, base);
}

// --- players 2 to 4 are signed in ---

namespace {
bool OwnProfile(uint32_t user) { return REXCVAR_GET(acfa_player_saves) && user >= 1 && user <= 3; }

void Store64(uint8_t* base, uint32_t addr, uint64_t value) {
  for (int i = 0; i < 8; ++i) base[addr + i] = uint8_t(value >> (56 - 8 * i));
}
}  // namespace

REX_HOOK_RAW(sub_82737310) {
  const uint32_t user = ctx.r3.u32;
  __imp__sub_82737310(ctx, base);
  if (OwnProfile(user)) ctx.r3.u64 = 1;  // (1: on this console only; 2 would be Xbox Live)
}

// The profile's IDs. Player 1's is given here too: the SDK's own answer is another player's while a save-data call of
// theirs runs on another thread (AsPlayer), and the game watches the IDs for a change of profile.
REX_HOOK_RAW(sub_827374F8) {
  const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
  if (OwnProfile(user)) ctx.r3.u64 = 0;
  __imp__sub_827374F8(ctx, base);
  if (REXCVAR_GET(acfa_player_saves) && user <= 3 && ctx.r3.u32 == 0 && out) Store64(base, out, Player1Xuid() + user);
}
// (this one gives no ID to a player who is not on Xbox Live, if the Live ID is asked for: that stays)
REX_HOOK_RAW(sub_82A5B270) {
  const uint32_t user = ctx.r3.u32, out = ctx.r5.u32;
  if (OwnProfile(user)) ctx.r3.u64 = 0;
  __imp__sub_82A5B270(ctx, base);
  if (REXCVAR_GET(acfa_player_saves) && user <= 3 && ctx.r3.u32 == 0 && out && (Load32(base, out) || Load32(base, out + 4))) Store64(base, out, Player1Xuid() + user);
}

// --- The save scene's requests (each names the player, scene + 0x224), logged with acfa_log_users ---
#define ACFA_SAVE_REQUEST(addr, reg)                                                                                   \
  REX_EXTERN(__imp__sub_##addr);                                                                                       \
  REX_HOOK_RAW(sub_##addr) {                                                                                           \
    const uint32_t user = ctx.reg.u32, lr = uint32_t(ctx.lr);                                                          \
    __imp__sub_##addr(ctx, base);                                                                                      \
    if (REXCVAR_GET(acfa_log_users)) {                                                                                 \
      REXLOG_INFO("[acfa] users: save request " #addr " for user {} -> {} (lr {:08X})", user, ctx.r3.u32, lr);         \
    }                                                                                                                  \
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

// --- A storage device for each player ---
//
// The save manager (0x82D81670) works for one player at a time, whom the game names with sub_826B5E78(manager, pad):
// SPLIT-SCREEN does so for "Load P1 data?", "Load P2 data?", DESIGN and SYSTEM. Each player has a storage device of
// their own, and only player 1's is chosen (on the title screen, without the notice: acfa_hooks.cpp), so player 2's
// first request came to "No storage device for saving game data is selected". There is only ever one device here and
// its selector answers by itself, so it is chosen without that question, by the save scene's own step for it
// (sub_826B7BF0, the title screen's), before the player's first request goes its way (sub_826B6FC8 sends each to its
// first step).
REX_EXTERN(__imp__sub_826B5E78);
REX_HOOK_RAW(sub_826B5E78) {
  const uint32_t manager = ctx.r3.u32, pad = ctx.r4.u32 & 0xFF, lr = uint32_t(ctx.lr);
  __imp__sub_826B5E78(ctx, base);
  if (REXCVAR_GET(acfa_log_users)) {
    REXLOG_INFO("[acfa] users: the saves are now user {}'s (pad {}, guest {}, lr {:08X})", Load32(base, manager + 0x20), pad, Load32(base, manager + 0x1C), lr);
  }
}

namespace {
void Store32(uint8_t* base, uint32_t addr, uint32_t value) {
  for (int i = 0; i < 4; ++i) base[addr + i] = uint8_t(value >> (24 - 8 * i));
}
bool g_device_chosen[4] = {};  // (these two: the save scene's own thread only)
uint32_t g_device_for = 0;       // the request that waits while its player's device is chosen (0: none)
}  // namespace

REX_EXTERN(__imp__sub_826B6FC8);
REX_EXTERN(sub_826B7BF0);
REX_HOOK_RAW(sub_826B6FC8) {
  const uint32_t scene = ctx.r3.u32, step = ctx.r4.u32;  // (step: which, whether it has just begun, its result; 3 = none yet)
  const uint32_t request = Load32(base, scene + 42192), user = Load32(base, scene + 548);
  constexpr uint32_t kChooseDevice = 0x80008, kFirstDeviceRequest = 0x80000;
  if (!g_device_for) {
    if (request == kChooseDevice && user < 4) g_device_chosen[user] = true;
    if (!REXCVAR_GET(acfa_player_saves) || !request || request >= kFirstDeviceRequest || user > 3 || g_device_chosen[user]) {
      __imp__sub_826B6FC8(ctx, base);
      return;
    }
    // Until the device is chosen this is a request to choose one: for any other the game first says that there is none.
    g_device_for = request;
    Store32(base, scene + 42192, kChooseDevice);
    Store32(base, step + 4, 1);
    Store32(base, step + 8, 3);
    const AcfaKeepRegisters keep(ctx);
    sub_826B7BF0(ctx, base);
    Store32(base, step + 4, 0);
  } else {
    const AcfaKeepRegisters keep(ctx);
    sub_826B7BF0(ctx, base);
  }
  if (Load32(base, step) == 0) return;  // (still choosing)
  Store32(base, scene + 42192, g_device_for);
  g_device_for = 0;
  const bool chosen = Load32(base, step) == 13;
  REXLOG_INFO("[acfa] users: player {}'s storage device {}", user + 1, chosen ? "is chosen" : "could not be chosen");
  if (!chosen) return;  // (the game says so)
  g_device_chosen[user] = true;
  Store32(base, step, 0);
  Store32(base, step + 4, 0);
  Store32(base, step + 8, 3);
  __imp__sub_826B6FC8(ctx, base);
}
