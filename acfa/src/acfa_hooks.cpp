// Armored Core For Answer - game-specific hooks.
//
// Movie aspect handling: every movie on the disc is 1280x720, but the game
// stretches it over the whole back buffer, which is wrong on an ultrawide
// guest mode (e.g. 1720x720). While a full-screen movie is playing we tell the
// host presenter that the display is 16:9, so it pillarboxes the (stretched)
// frame back to its real proportions, then restore the configured mode.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <map>
#include <set>
#include <mutex>
#include <set>
#include <thread>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>
#include "acfa_keep_registers.h"

#include "acfa_controllers.h"
#include "acfa_hooks.h"
#include "acfa_input_menu.h"
#include "acfa_keyboard.h"
#include "acfa_mission_log.h"
#include "acfa_mouse_menu.h"
#include "acfa_online.h"
#include "acfa_regulations.h"
#include "acfa_userdata.h"
#include "acfa_video_menu.h"
#include "acfa_voice.h"

REXCVAR_DECLARE(int32_t, video_mode_width);
REXCVAR_DECLARE(int32_t, video_mode_height);
REXCVAR_DECLARE(double, video_mode_refresh_rate);

// Developer aid: log the commands the menu system routes (control id and code),
// to find out what a button press sends. Housekeeping notifications are left out.
// For the test tools: one line each time the top dialog or its highlighted
// control changes ("[acfa] state: dialog 41265930 focus 2401"), so a script
// can press until it is where it wants to be instead of counting presses.
REXCVAR_DEFINE_BOOL(acfa_log_state, false, "ACFA",
                    "Testing aid: log the id of the menu control the highlight moves to");

REXCVAR_DEFINE_BOOL(acfa_log_pad, false, "ACFA",
                    "Testing aid: log player 1's controller, as the game reads it, whenever it changes (keyboard tests)");

REXCVAR_DEFINE_BOOL(acfa_log_commands, false, "ACFA",
                    "Developer aid: log the menu commands the game receives (id and code)");

namespace {

// --- Picture shape: 16:9 everywhere except gameplay ---
//
// The game draws everything into a 1280x720 picture; the host decides how
// wide to show it from video_mode_width, which it reads every frame. Menus
// and movies were made for 16:9, so they are shown that way with bars at the
// sides, and only gameplay uses the wider shape chosen in VIDEO OPTIONS.
//
// "Gameplay" means the player's HUD exists: PlayerFrontend is set up by
// sub_82478588 when a mission, arena match or versus round starts and
// released by sub_82477B88 when it ends (pausing keeps it).
std::atomic<bool> g_movie_active{false};
std::atomic<bool> g_in_gameplay{false};
std::atomic<int32_t> g_gameplay_width{0};  // the configured width; 0 = not read yet

// Reads a short printable guest string for logging; empty if it isn't one.
std::string GuestString(uint8_t* base, uint32_t addr) {
  if (addr < 0x40000000u || addr >= 0xC0000000u) {
    return {};
  }
  const char* p = reinterpret_cast<const char*>(base + addr);
  std::string out;
  for (int i = 0; i < 96 && p[i]; ++i) {
    if (p[i] < 0x20 || p[i] > 0x7E) {
      return {};
    }
    out.push_back(p[i]);
  }
  return out.size() >= 3 ? out : std::string{};
}

int32_t SixteenByNine() { return REXCVAR_GET(video_mode_height) * 16 / 9; }

void ApplyPictureShape();

// Other code can put video_mode_width back to its configured value behind our
// back (changing the window's resolution from VIDEO OPTIONS does), which
// would leave a menu stretched across an ultrawide display until the next
// mission. A small background thread keeps the width where it should be.
void StartPictureShapeKeeper() {
  static std::once_flag once;
  std::call_once(once, [] {
    std::thread([] {
      for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        ApplyPictureShape();
      }
    }).detach();
  });
}

void ApplyPictureShape() {
  if (g_gameplay_width.load() == 0) {
    g_gameplay_width.store(REXCVAR_GET(video_mode_width));
    StartPictureShapeKeeper();
  }
  const int32_t wide = g_gameplay_width.load();
  const int32_t narrow = std::min(wide, SixteenByNine());
  const int32_t target = g_in_gameplay.load() && !g_movie_active.load() ? wide : narrow;
  if (REXCVAR_GET(video_mode_width) != target) {
    REXCVAR_SET(video_mode_width, target);
  }
}

void SetMovieMode(bool active) {
  g_movie_active.store(active);
  ApplyPictureShape();
}

void SetGameplay(bool active, const char* why) {
  if (g_in_gameplay.exchange(active) != active) {
    REXLOG_INFO("[acfa] picture: {} ({})", active ? "gameplay, full width" : "menus, 16:9", why);
  }
  ApplyPictureShape();
}

}  // namespace

// --- Field of view ---
//
// sub_821DD3A8 is the camera's SetPerspective(camera, source, fov, ...): fov
// (radians, vertical; the horizontal view follows from the picture's shape, so
// ultrawide already shows more at the sides) arrives in f1. The game uses
// 60 degrees as its default. FIELD OF VIEW in VIDEO OPTIONS scales it during
// missions only, so the garage and videos are left alone.
REXCVAR_DEFINE_INT32(acfa_frame_rate, 60, "ACFA",
                     "Frames a second in a mission (60 = the game's own pace; menus and videos are always 60)");

REXCVAR_DEFINE_INT32(acfa_fov_percent, 100, "ACFA",
                     "Field of view during missions as a percentage of the game's own (80 to 150)");
REX_EXTERN(__imp__sub_821DD3A8);

// The game re-applies a camera's stored field of view whenever its viewport
// changes (its caller passes the camera's own value back in), so scaling
// every call would compound. Remember, per camera, the value it was last given
// and what that was scaled from, and recognise our own output coming back.
REX_HOOK_RAW(sub_821DD3A8) {
  static std::mutex mutex;
  struct Applied {
    double original;
    double scaled;
  };
  static std::map<uint32_t, Applied> applied;

  const int percent = std::clamp(REXCVAR_GET(acfa_fov_percent), 80, 150);
  const uint32_t camera = ctx.r3.u32;
  const double fov = ctx.f1.f64;
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (percent != 100 && g_in_gameplay.load() && !g_movie_active.load() && fov > 0.2 && fov < 2.0) {
      auto it = applied.find(camera);
      const double original =
          it != applied.end() && std::abs(fov - it->second.scaled) < 1e-6 ? it->second.original : fov;
      const double scaled = std::min(original * percent / 100.0, 2.4);
      applied[camera] = {original, scaled};
      ctx.f1.f64 = scaled;
    } else {
      applied.erase(camera);
    }
  }
  __imp__sub_821DD3A8(ctx, base);
}

// --- Title screen: skip the Xbox Live regulation check ---
//
// After START is pressed, TitleScene step sub_823E05C0 decides whether to look
// for a newer Regulations file on Xbox Live:
//   - regulation manager says no check is needed  -> state 8 (title menu)
//   - not signed in to Xbox Live                   -> an OK-only notice, "You
//     cannot check the regulations file because you are not registered with
//     Xbox LIVE ..." (message 0x5280), then state 8
//   - signed in                                    -> the check and download,
//     which can only fail now that the service is gone.
// So always take the game's own "no check needed" path: advance the scene
// straight to state 8, as its branch at 0x823E06B8 does.
//
// Which regulations the game then uses is the regulation manager's flag at
// +0x190 (sub_823FF700 sets it): 1 = the standard ones on the disc (1.00 to
// 1.20), 0 = the downloaded file, which the console kept as a save
// ("Regulations Data vX.XX", content REGULAT0000 holding REGU.DAT) and which
// brings 1.30 and 1.40. The game reads that save when a game is loaded and on
// OPTION > REGULATIONS > X. If the port has downloaded it, or the player has
// put the save in their folder (tools/fa_regulation.py does it from a console's
// copy), the flag is cleared so that it is used; if not, it is set, so that the
// game does not complain about a missing file. A download that ends after the
// title clears it too, before the game's next load (sub_824027C0 below). Seen 2026-12-06: with the save present and X pressed
// on REGULATIONS, the list gained 1.40.
// The "+0x188" flag (latest file downloaded from Xbox Live, which gates the
// online menus) is left alone unless ONLINE is on.
REXCVAR_DECLARE(bool, acfa_online);
REX_EXTERN(sub_823DFB50);  // TitleScene::SetState(this, state)

namespace {
constexpr uint32_t kRegulationManagerPtr = 0x82C98960;
constexpr uint32_t kUseStandardFlagOffset = 0x190;
std::atomic<bool> g_title_passed{false};
std::atomic<bool> g_regulations_landed{false};

uint32_t RegulationManager(const uint8_t* base) {
  const uint8_t* p = base + kRegulationManagerPtr;
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

// Is there a downloaded regulation file, or a regulation save in any profile of the player's folder?
bool RegulationSaveInstalled() {
  std::error_code ec;
  const std::filesystem::path root = AcfaPlayerFolder();
  if (root.empty()) return false;
  if (std::filesystem::is_regular_file(AcfaRegulationDir(root) / "REGU.DAT", ec)) return true;
  for (const auto& profile : std::filesystem::directory_iterator(root, ec)) {
    if (std::filesystem::is_regular_file(profile.path() / "465307DA" / "00000001" / "REGULAT0000" / "REGU.DAT", ec)) {
      return true;
    }
  }
  return false;
}
}  // namespace

void AcfaRegulationsLanded() { g_regulations_landed.store(true); }

// The start of every load of the regulations after the title (LOAD GAME, OPTION, a match): it looks at the flag to choose between
// the disc's and the downloaded file. A download that ended after the title is used from here on.
REX_EXTERN(__imp__sub_824027C0);
REX_HOOK_RAW(sub_824027C0) {
  if (g_title_passed.load() && g_regulations_landed.exchange(false)) {
    if (const uint32_t manager = RegulationManager(base)) {
      std::memset(base + manager + kUseStandardFlagOffset, 0, 4);
      REXLOG_INFO("[acfa] regulations: the downloaded file is used from now on (it came while running)");
    }
  }
  __imp__sub_824027C0(ctx, base);
}

REX_HOOK_RAW(sub_823E05C0) {
  const uint32_t manager = RegulationManager(base);
  g_regulations_landed.store(false);   // (before the look at the folder: one that lands after it is not missed)
  g_title_passed.store(true);
  const bool downloaded = RegulationSaveInstalled();
  if (manager != 0) {
    const uint8_t one_be[4] = {0, 0, 0, 1}, zero_be[4] = {0, 0, 0, 0};
    std::memcpy(base + manager + kUseStandardFlagOffset, downloaded ? zero_be : one_be, 4);
    // ONLINE: the Xbox Live submenu refuses with "the regulations file has not been checked or downloaded" unless the
    // "latest file downloaded" flag (+0x188) is set.
    if (REXCVAR_GET(acfa_online)) std::memcpy(base + manager + 0x188, one_be, sizeof(one_be));
  }
  REXLOG_INFO("[acfa] title: skipping the Xbox Live regulation check (manager {:08X}); regulations: {}", manager,
              downloaded ? "the downloaded file in the player's folder" : "the disc's (no downloaded file installed)");
  AcfaKeysTitlePassed();
  ctx.r4.u64 = 8;
  sub_823DFB50(ctx, base);
}

// --- Title screen: skip the "select a storage device" notice ---
//
// The first time START is pressed no storage device has been chosen, so
// TitleScene step sub_823E06E0 posts an OK-only notice (message 0x52D0,
// "Select a storage device to use for gameplay") and, once it is dismissed,
// runs sub_823E01F0, which opens the system device selector. On this port
// there is only ever one device and the selector answers by itself, so the
// notice tells the player nothing. Intercept that one post and go straight to
// the step that follows it.
//
// The post is made through the scene's generic message helper sub_823F59C0,
// so match on the call site and message id; r30 still holds the scene pointer
// at that point in sub_823E06E0.
REX_EXTERN(__imp__sub_823F59C0);
REX_EXTERN(sub_823E01F0);  // TitleScene: open the storage device selector
REX_EXTERN(sub_826BD1E0);  // a save object's "create new" (the first button of its "no data" question)
REXCVAR_DEFINE_BOOL(acfa_create_paint_data, true, "ACFA",
                    "PAINT makes its paint data when there is none yet, without asking (false: the game's question)");
REXCVAR_DEFINE_BOOL(acfa_create_schematic_data, true, "ACFA",
                    "DESIGN makes its schematic data when there is none yet, without asking (false: the game's question)");

REX_HOOK_RAW(sub_823F59C0) {
  constexpr uint32_t kStorageNoticeCaller = 0x823E07B4;
  constexpr uint32_t kStorageNoticeMessage = 0x52D0;
  if (static_cast<uint32_t>(ctx.lr) == kStorageNoticeCaller &&
      ctx.r3.u32 == kStorageNoticeMessage) {
    REXLOG_INFO("[acfa] title: skipping the storage device notice");
    ctx.r3.u64 = ctx.r30.u32;
    sub_823E01F0(ctx, base);
    return;
  }
  // PAINT with no paint data yet: the game asks "No paint data found. Create
  // new paint data?" (message 15705, tag 0x327) from the step that takes the
  // load's result, sub_826BCD80 (r31 = the paint data's save object, already
  // in its "question up" state). On a PC there is nothing to decide, so the
  // question is not put up and the object gets CREATE NEW's answer at once
  // (sub_826BD1E0, what the first button runs). DESIGN's schematic data is a
  // save object of the same class and asks from the same place ("No AC
  // schematic data found", message 17608); it gets the same answer.
  constexpr uint32_t kNoDataCaller = 0x826BCEE0, kNoPaintData = 15705, kNoSchematicData = 17608, kNoDataTag = 0x327;
  if (static_cast<uint32_t>(ctx.lr) == kNoDataCaller && ctx.r5.u32 == kNoDataTag) {
    const bool paint = ctx.r3.u32 == kNoPaintData && REXCVAR_GET(acfa_create_paint_data);
    const bool schematic = ctx.r3.u32 == kNoSchematicData && REXCVAR_GET(acfa_create_schematic_data);
    if (paint || schematic) {
      REXLOG_INFO("[acfa] {}: no {} data yet; creating it without asking", paint ? "paint" : "design",
                  paint ? "paint" : "schematic");
      ctx.r3.u64 = ctx.r31.u32;
      sub_826BD1E0(ctx, base);
      return;
    }
  }
  __imp__sub_823F59C0(ctx, base);
}

// --- Regulation loader: log each time the game (re)loads regulation.bin ---
//
// sub_823FFD20 is the regulation manager's "load game:/param\regulation.bin"
// routine. It has many callers, so the game reloads the file at several
// points. Logging the caller shows when, which is what decides how late the
// file can be put in place.
REX_EXTERN(__imp__sub_823FFD20);

REX_HOOK_RAW(sub_823FFD20) {
  const uint32_t lr = static_cast<uint32_t>(ctx.lr);
  __imp__sub_823FFD20(ctx, base);
  REXLOG_INFO("[acfa] regulations: game loaded the regulation file (caller {:08X}) -> {}", lr,
              ctx.r3.u32);
}

// --- Storage device hint ---
//
// The save/load screens list a "CHANGE STORAGE" key hint. A PC has one
// device, so the hint is hidden. Hints are set one slot at a time by
// sub_82441C28(guide, slot, icon text, label text), with UTF-16BE strings; an
// empty string hides the half it is given for. (The storage buttons in GAME
// OPTIONS are removed from the layout instead, see acfa_menu_patch.cpp.)
REX_EXTERN(__imp__sub_82441C28);

REX_HOOK_RAW(sub_82441C28) {
  // A guest address that holds a zero halfword (it is in read-only data).
  constexpr uint32_t kEmptyString = 0x82001098;
  static constexpr char16_t kHint[] = u"CHANGE STORAGE";
  const uint32_t label = ctx.r6.u32;
  if (label >= 0x10000 && label < 0xC0000000u) {
    const uint8_t* p = base + label;
    bool match = true;
    for (size_t i = 0; i <= 14 && match; ++i) {
      const char16_t c = char16_t((p[i * 2] << 8) | p[i * 2 + 1]);
      match = c == kHint[i];
    }
    if (match) {
      static std::atomic<bool> logged{false};
      if (!logged.exchange(true)) {
        REXLOG_INFO("[acfa] menu: hiding the CHANGE STORAGE key hint (slot {})", ctx.r4.u32);
      }
      ctx.r5.u32 = kEmptyString;
      ctx.r6.u32 = kEmptyString;
    }
  }
  __imp__sub_82441C28(ctx, base);
}

// --- Physical memory: allocations that ask for no access rights ---
//
// sub_827356D8(size, address, alignment, protect) is the game's wrapper around
// MmAllocatePhysicalMemoryEx. When it creates its Direct3D device (twice at
// startup) the game allocates its own command ring buffers, 256 KB and 4 MB,
// with protect = 0x20000400: large pages + write-combine, but neither the
// read-only nor the read-write bit. The console's kernel accepts that; the
// SDK's rejects it ("bad protection bits") and returns null, after which
// Direct3D quietly allocates the same two buffers itself, so the only symptom
// was four error lines per launch. Add the read-write bit so the request
// succeeds as it does on the console.
REX_EXTERN(__imp__sub_827356D8);

REX_HOOK_RAW(sub_827356D8) {
  constexpr uint32_t kPageReadOnly = 0x02;
  constexpr uint32_t kPageReadWrite = 0x04;
  if ((ctx.r6.u32 & (kPageReadOnly | kPageReadWrite)) == 0) {
    ctx.r6.u64 = ctx.r6.u32 | kPageReadWrite;
  }
  __imp__sub_827356D8(ctx, base);
}

// --- System menu: the added buttons ---
//
// The System menu layout is patched to carry one more button (see
// tools/drb_patch.py), with a control id no screen in the game uses. Menu
// screens route button presses through sub_826E8880(this, control id, code,
// ...), an MFC-style OnCmdMsg that looks the id up in the screen's message
// map and calls the handler. The game has no entries for our ids, so they
// are answered here and reported as handled.
REX_EXTERN(__imp__sub_826E8880);

namespace {
std::function<void()> g_quit_to_desktop;
std::function<void()> g_restart;
}  // namespace

void AcfaSetRestartHandler(std::function<void()> handler) { g_restart = std::move(handler); }
void AcfaRestartNow() {
  if (g_restart) g_restart();
}

void AcfaSetQuitToDesktopHandler(std::function<void()> handler) {
  g_quit_to_desktop = std::move(handler);
}

// QUIT TO DESKTOP asks first, the way QUIT TO TITLE does. The game raises
// its own prompt with sub_823F5B30(message id, 0x101, tag): a sound, then
// sub_823F59C0 posts a yes/no prompt whose text comes from the message table.
// sub_823F5960(text, type, tag) is the same thing with the text given
// directly, which is what we need for wording the game does not have. The
// answer comes back through sub_826E8880 as message 0x800E with the tag in the
// low half of the code and the result as the id (1 = yes; "no" is simply not
// routed anywhere). The game's own tags on this screen are 1-8 and 0x64.
REX_EXTERN(sub_821D0790);  // operator new(size, file, line)
REX_EXTERN(sub_8241E840);  // play a menu sound(id)
REX_EXTERN(sub_823F5960);  // post a prompt with literal text(text, type, tag)

namespace {
constexpr uint32_t kQuitToDesktopPromptTag = 0x7E01, kRestartPromptTag = 0x7E02, kAbandonPromptTag = kAcfaAbandonPromptTag;
constexpr char16_t kQuitToDesktopPrompt[] =
    u"Returning to the desktop. Any unsaved game data will be lost.  \nContinue?";
constexpr char16_t kRestartPrompt[] =
    u"Some of these changes need the game to restart to take effect.  \nAny unsaved game data will be lost.  \nRestart now?";
uint32_t g_quit_prompt_text = 0;  // the prompts' text, in guest memory
uint32_t g_restart_prompt_text = 0;
uint32_t g_abandon_prompt_text = 0;
constexpr char16_t kAbandonPrompt[] =
    u"You have changed some settings.  \nLeaving now will abandon those changes.  \nLeave anyway?";

// Posts a yes/no prompt with the given text (copied into guest memory the
// first time, in `cache`). Returns false if there was no memory for the text.
bool AskYesNo(PPCContext& ctx, uint8_t* base, uint32_t& cache, const char16_t* text, size_t bytes,
              uint32_t tag) {
  if (!cache) {
    ctx.r3.u64 = bytes;
    ctx.r4.u64 = 0x82059020;  // the SystemSettingScene.cpp path, for the allocator's records
    ctx.r5.u64 = 1;
    sub_821D0790(ctx, base);
    cache = ctx.r3.u32;
    if (!cache) {
      return false;
    }
    uint8_t* p = base + cache;
    for (size_t i = 0; i < bytes / 2; ++i) {  // includes the terminator; big-endian
      *p++ = uint8_t(text[i] >> 8);
      *p++ = uint8_t(text[i]);
    }
  }
  ctx.r3.u64 = 0x27;  // the sound QUIT TO TITLE's prompt opens with
  sub_8241E840(ctx, base);
  ctx.r3.u64 = cache;
  ctx.r4.u64 = 0x101;  // yes / no
  ctx.r5.u64 = tag;
  sub_823F5960(ctx, base);
  return true;
}

void AskQuitToDesktop(PPCContext& ctx, uint8_t* base) {
  if (!AskYesNo(ctx, base, g_quit_prompt_text, kQuitToDesktopPrompt, sizeof(kQuitToDesktopPrompt),
                kQuitToDesktopPromptTag)) {
    if (g_quit_to_desktop) g_quit_to_desktop();  // no memory for a prompt: just quit
  }
}
}  // namespace

void AcfaAskQuitToDesktop(PPCContext& ctx, uint8_t* base) {
  REXLOG_INFO("[acfa] menu: QUIT TO DESKTOP selected; asking for confirmation");
  AskQuitToDesktop(ctx, base);
}

void AcfaAskAbandonChanges(PPCContext& ctx, uint8_t* base) {
  AskYesNo(ctx, base, g_abandon_prompt_text, kAbandonPrompt, sizeof(kAbandonPrompt), kAbandonPromptTag);
}

void AcfaAskRestart(PPCContext& ctx, uint8_t* base) {
  AskYesNo(ctx, base, g_restart_prompt_text, kRestartPrompt, sizeof(kRestartPrompt), kRestartPromptTag);
}

REX_HOOK_RAW(sub_826E8880) {
  // For Answer's codes are not Armored Core 4's. A control's notifications
  // are small numbers with nothing in the high half: 0x100 and 0x101 as the
  // highlight arrives and leaves, 0x102 when the button is pressed (seen for
  // our own button: id 0x2400, code 0x102, first to the dialog, then to the
  // scene). Everything else has the message in the high half: a prompt's
  // answer is 0x800E with the prompt's tag in the low half and the result as
  // the id (1 = the first button, YES; 2 = NO, which Armored Core 4 did not
  // send at all), and every open screen gets an idle command
  // each frame (0x8010, 0x802C, 0x83EA ... with id 0 and nothing in the low
  // half).
  constexpr uint32_t kButtonPressedCode = 0x102, kPromptAnswered = 0x800E, kAnswerYes = 1;
  const uint32_t message = ctx.r5.u32 >> 16, detail = ctx.r5.u32 & 0xFFFF;
  const bool pressed = ctx.r5.u32 == kButtonPressedCode;
    if (REXCVAR_GET(acfa_log_commands) && !(ctx.r4.u32 == 0 && detail == 0) && ctx.r5.u32 != 0x100 &&
      ctx.r5.u32 != 0x101) {
    REXLOG_INFO("[acfa] command: id {:08X} code {:08X} (this {:08X}, lr {:08X})", ctx.r4.u32, ctx.r5.u32,
                ctx.r3.u32, uint32_t(ctx.lr));
  }
  // (QUIT TO DESKTOP's press is answered by the System menu's script, which
  // asks for the prompt: acfa_scripts.cpp. A press made with the game's own
  // "press this control" call, as the mouse makes it, reaches the scripts but
  // does not come through here as code 0x102.)
  (void)pressed;
  if (message == kPromptAnswered && detail == kQuitToDesktopPromptTag) {
    if (ctx.r4.u32 == kAnswerYes) {
      REXLOG_INFO("[acfa] menu: QUIT TO DESKTOP confirmed");
      if (g_quit_to_desktop) g_quit_to_desktop();
    }
    ctx.r3.u64 = 1;
    return;
  }
  if (message == kPromptAnswered && detail == kRestartPromptTag) {
    if (ctx.r4.u32 == kAnswerYes) {
      REXLOG_INFO("[acfa] menu: restart confirmed");
      if (g_restart) g_restart();
    }
    ctx.r3.u64 = 1;
    return;
  }
  if (!AcfaKeyboardActive()) {
    const AcfaKeepRegisters keep(ctx);
    AcfaMouseMenuTick(ctx, base);
  }
  __imp__sub_826E8880(ctx, base);
}

int AcfaGameplayWidth() {
  ApplyPictureShape();  // makes sure the configured width has been read
  return g_gameplay_width.load();
}

void AcfaSetGameplayWidth(int width) {
  g_gameplay_width.store(width);
  ApplyPictureShape();
}

void AcfaApplyPictureShape() { ApplyPictureShape(); }

// FRAME RATE above 60.
//
// For Answer holds itself to 60 frames a second in two places, and neither
// follows the refresh rate the SDK is given (Armored Core 4's does), so the
// rate here is a setting of the port's own (acfa_frame_rate) and the SDK's
// stays 60:
//
// 1. Its frame function (the one that ends at 0x823F7058, called by the main
//    loop with the time step) reads the clock when it starts, does the frame,
//    then loops: read the clock again (sub_827353E8, called from 0x823F6FC4),
//    and while less than 1/60 s has passed, sleep for the rest
//    (sub_828BD6C8). The clock's ticks per second are at 0x82C99010.
// 2. Direct3D counts a frame as shown at the first vertical blank after the
//    graphics processor reaches its swap, and lets only two frames wait; the
//    SDK's vertical blank comes 60 times a second.
//
// With a higher rate chosen, in a mission:
// 1. the clock read in that loop is answered from a schedule of the port's
//    own, one frame every 1 / rate seconds, and the loop's sleep waits for
//    the next time on it (the loop ends at nine tenths of 1/60 s by itself,
//    and some of a frame is spent outside what it measures, so shifting its
//    clock by a fixed amount gave 97 or 83 a second for 90);
// 2. the vertical-blank handler is run right behind each swap (below).
// The time step the game works with is measured, so its speed stays as it is.
// Menus and videos are left at the game's 60.
REX_EXTERN(sub_82753588);
REX_EXTERN(__imp__sub_82751D20);
REX_EXTERN(__imp__sub_827353E8);

namespace {
// What Direct3D's interrupt handler is called with (the device, as its vertical-blank part knows it).
std::atomic<uint32_t> g_d3d_interrupt_device{0};

bool FastFrames() { return REXCVAR_GET(acfa_frame_rate) > 60 && g_in_gameplay.load() && !g_movie_active.load(); }
}  // namespace

// Direct3D's graphics interrupt handler (source, device): source 0 is the vertical blank.
REX_HOOK_RAW(sub_82751D20) {
  if (ctx.r3.u32 == 0) g_d3d_interrupt_device.store(ctx.r4.u32);
  __imp__sub_82751D20(ctx, base);
}

namespace {
// When the frame in hand should end, on the port's own schedule (one every 1 / rate seconds).
std::chrono::steady_clock::time_point g_frame_deadline{};
}  // namespace

// The clock (out: a 64-bit count of ticks). The read in the frame function's
// loop is answered from the port's schedule: "the frame's time is up" once
// its deadline has come, "no time has passed" before (the loop then sleeps,
// and AcfaFrameLimiterSleep below waits for the deadline). The deadlines
// follow each other at the chosen rate whatever a frame took, so the rate
// holds on average; a frame more than four behind starts the schedule again.
REX_HOOK_RAW(sub_827353E8) {
  constexpr uint32_t kFrameLimiterRead = 0x823F6FC8;  // the return address of the read in the frame function's loop
  constexpr uint32_t kTicksPerSecond = 0x82C99010;
  const bool limiter = uint32_t(ctx.lr) == kFrameLimiterRead;
  const uint32_t out = ctx.r3.u32;
  __imp__sub_827353E8(ctx, base);
  if (!limiter || out < 0x10000) return;
  if (!FastFrames()) {
    g_frame_deadline = {};
    return;
  }
  using clock = std::chrono::steady_clock;
  const double rate = std::clamp(REXCVAR_GET(acfa_frame_rate), 61, 480);
  const auto interval = std::chrono::nanoseconds(int64_t(1e9 / rate));
  const auto now = clock::now();
  if (g_frame_deadline == clock::time_point{} || now - g_frame_deadline > interval * 4) g_frame_deadline = now;
  // (The frame function read the clock at its start into the 64 bits 32 bytes above this one.)
  uint8_t* start = base + out + 32;
  uint64_t ticks = 0;
  for (int i = 0; i < 8; ++i) ticks = (ticks << 8) | start[i];
  if (now >= g_frame_deadline) {
    g_frame_deadline += interval;
    const uint8_t* f = base + kTicksPerSecond;
    ticks += uint64_t(uint32_t((f[0] << 24) | (f[1] << 16) | (f[2] << 8) | f[3])) / 50;  // a fiftieth of a second: past the limit
  }
  uint8_t* p = base + out;
  for (int i = 7; i >= 0; --i) {
    p[i] = uint8_t(ticks);
    ticks >>= 8;
  }
}

// The frame function's sleep (sub_82887EC0, microseconds, reached from
// 0x823F7038): with a higher rate the port waits for the frame's deadline
// instead (sleeps to a millisecond and a half before it, then spins; the
// game's own sleep rounds up to whole milliseconds).
bool AcfaFrameLimiterSleep(uint32_t lr, uint32_t) {
  constexpr uint32_t kFrameLimiterSleep = 0x823F7038;
  if (lr != kFrameLimiterSleep || !FastFrames()) return false;
  using clock = std::chrono::steady_clock;
  const auto until = g_frame_deadline;
  if (until == clock::time_point{} || until - clock::now() > std::chrono::milliseconds(50)) return false;
  const auto spin_from = until - std::chrono::microseconds(1500);
  if (clock::now() < spin_from) std::this_thread::sleep_until(spin_from);
  while (clock::now() < until) {
  }
  return true;
}

// Direct3D's handler for "the graphics processor reached a swap" (sub_82753688,
// part of its interrupt handling, source 1): it calls the game's swap callback
// (sub_823FA1C0, which lets the next frame start) and queues the frame to be
// counted as shown at a coming vertical blank. With a higher rate in a mission
// that vertical blank is given at once, by running the vertical-blank handler
// right behind it.
REX_EXTERN(__imp__sub_82753688);

REX_HOOK_RAW(sub_82753688) {
  __imp__sub_82753688(ctx, base);
  const uint32_t device = g_d3d_interrupt_device.load();
  if (device < 0x10000 || !FastFrames()) return;
  const AcfaKeepRegisters keep(ctx);
  ctx.r3.u64 = device;
  sub_82753588(ctx, base);
}

REX_EXTERN(__imp__sub_82478588);  // PlayerFrontend set-up
REX_EXTERN(__imp__sub_82477B88);  // PlayerFrontend release (also the first thing set-up does)

REX_HOOK_RAW(sub_82478588) {
  __imp__sub_82478588(ctx, base);
  SetGameplay(true, "HUD set up");
}

REX_HOOK_RAW(sub_82477B88) {
  __imp__sub_82477B88(ctx, base);
  SetGameplay(false, "HUD released");
}

REX_EXTERN(__imp__sub_823FE9E8);
REX_EXTERN(__imp__sub_823FE7C8);
static std::atomic<bool> g_briefing_movie{false};

// AppMoviePlayer open/start.
REX_HOOK_RAW(sub_823FE9E8) {
  uint32_t lr = static_cast<uint32_t>(ctx.lr);
  uint32_t r4 = ctx.r4.u32, r5 = ctx.r5.u32, r6 = ctx.r6.u32;
  std::string s4 = GuestString(base, r4);
  __imp__sub_823FE9E8(ctx, base);
  // Only the generic movie-scene wrapper (sub_823B7440: opening, chapter and
  // other full-screen movies) gets pillarboxed. The title screen opens its
  // looping background (title_nosound.wmv) from its own call site and draws
  // menus over it, so that one stays at the full display width.
  // Mission briefings (brf_*.wmv) and chapter movies (chap_*.wmv) are opened
  // from a second wrapper and are full-screen too.
  constexpr uint32_t kFullScreenMovieCaller = 0x823B74BC;
  constexpr uint32_t kBriefingMovieCaller = 0x82603804;
  bool full_screen =
      (lr == kFullScreenMovieCaller || lr == kBriefingMovieCaller) && ctx.r3.u32 != 0;
  REXLOG_INFO("[acfa] movie open: caller={:08X} '{}' {}x{} -> {}{}", lr, s4, r5, r6, ctx.r3.u32,
              full_screen ? " (16:9 pillarbox on)" : "");
  g_briefing_movie = full_screen && lr == kBriefingMovieCaller;
  SetMovieMode(full_screen);
}

// AppMoviePlayer close/stop.
REX_HOOK_RAW(sub_823FE7C8) {
  uint32_t lr = static_cast<uint32_t>(ctx.lr);
  bool was_active = g_movie_active.load();
  __imp__sub_823FE7C8(ctx, base);
  if (was_active) {
    REXLOG_INFO("[acfa] movie close: caller={:08X} (pillarbox off)", lr);
  }
  SetMovieMode(false);
}

// --- X on the SAVE, LOAD and DELETE screens ---
//
// On the console, X there ("CHANGE STORAGE") lets the player pick another
// storage device. A PC has one, so the hint is blanked in the layout (see
// acfa_menu_patch.cpp) and the button is hidden from the game while one of
// those screens is on top.
//
// The request itself cannot just be skipped: pressing X starts a wait in the
// screen that only the request's completion ends, so skipping it leaves the
// menu dimmed and frozen (see the notes in ROADMAP.md). The path from X to the
// device selector is left untouched, so setting acfa_block_change_storage to
// false brings the button back.
//
// "On top" is told by the highlight: the list of saves, the same on all three
// screens, is the only control with the id 0x23F0. (Armored Core 4's screens
// have a dialog class of their own; For Answer's have not.) Looked at once a
// frame, before the game gets the buttons.
REXCVAR_DEFINE_BOOL(acfa_block_change_storage, true, "ACFA",
                    "Hide the X button (CHANGE STORAGE) from the game on the SAVE, LOAD and DELETE screens");
REX_EXTERN(__imp__sub_82418960);
REX_EXTERN(__imp__sub_82418A18);
REX_EXTERN(__imp__sub_82736DB0);
REX_EXTERN(__imp__sub_82736E88);

// Whether a dialog is still one: the mouse menus' own check, safe on any address (acfa_mouse_menu.cpp).
bool AcfaDialogLive(const uint8_t* base, uint32_t dialog);

namespace {
constexpr uint32_t kSaveList = 0x23F0;
std::mutex g_dialog_mutex;
std::map<uint32_t, std::vector<uint32_t>> g_dialog_stacks;  // list -> open dialogs, top last
std::atomic<bool> g_on_save_list{false};                     // the highlight is on SAVE, LOAD or DELETE GAME's list
std::set<uint32_t> g_closed_dialogs;                         // closed and not opened again since

uint32_t GuestWord(const uint8_t* base, uint32_t addr) {
  return uint32_t(base[addr] << 24) | uint32_t(base[addr + 1] << 16) | uint32_t(base[addr + 2] << 8) |
         uint32_t(base[addr + 3]);
}

}  // namespace

bool AcfaMovieActive() { return g_movie_active.load(); }
bool AcfaMovieIsBriefing() { return g_movie_active.load() && g_briefing_movie.load(); }
bool AcfaInGameplay() { return g_in_gameplay.load(); }

uint32_t g_last_list = 0;  // the dialog list that was last opened on (guarded by g_dialog_mutex)

// The dialog on top (0 if none is open). For Answer's screens each keep
// dialog lists of their own and take dialogs off them in more ways than the
// one close call hooked here, so the answer is read from the game's lists
// themselves: a list holds its dialogs from +4, bottom first, and their count
// at +0x84. The lists are the ones dialogs have been opened on, the most
// recently used first.
std::vector<uint32_t> g_lists;  // most recently used last (guarded by g_dialog_mutex)

// Some screens (PAINT's EMBLEM, DECAL and EDIT IMAGE) are scenes that keep
// one dialog of their own and never put it on a list: the scene has it at
// + 0x24, and the dialog has its scene at + 8. Such a dialog is noted when it
// is given its highlight (AcfaNoteDialog), and counts as the one on top,
// when no list has one, for as long as the two still point at each other and
// are still the classes they were. Only for the scenes known to be of this
// kind: other owners point at dialogs that are not up (the system's own
// dialogs, the title menu before PRESS START), and a dialog taken for "up"
// during a mission would free the pointer and stop the mouse look.
struct NotedDialog {
  uint32_t dialog, dialog_class, owner, owner_class;
  uint32_t at = 0;  // where the owner points at the dialog (0: not found yet)
};
bool SceneWithOwnDialog(uint32_t owner_class) {
  return owner_class == 0x8204FBA8u    // PAINT > EMBLEM
         || owner_class == 0x8204D648u  // PAINT > DECAL
         || owner_class == 0x8204F300u  // PAINT > EDIT IMAGE
         || owner_class == 0x8204DB20u  // PAINT > DECAL > a layer's SELECT: the images
         || owner_class == 0x8205C000u; // MATCH RESULTS, after a match
}
std::vector<NotedDialog> g_noted;  // the newest last (guarded by g_dialog_mutex)

// The dialog on top of a list (0: none).
uint32_t TopOfList(const uint8_t* base, uint32_t list) {
  if (list < 0x10000 || list >= 0xF0000000u) return 0;
  const uint32_t n = GuestWord(base, list + 0x84);
  if (n == 0 || n > 32) return 0;
  const uint32_t dialog = GuestWord(base, list + 4 + (n - 1) * 4);
  return dialog >= 0x10000 && dialog < 0xF0000000u ? dialog : 0;
}

// The list with the dialog on top (0: none has one). A message or question
// (class 0x8206D238) stands over every other list's dialogs, also when a
// screen behind it is opened after it: ONLINE's lobby is made anew just after
// "Trade completed successfully." has come up.
uint32_t ListOnTop(const uint8_t* base) {
  uint32_t first = 0;
  for (auto list = g_lists.rbegin(); list != g_lists.rend(); ++list) {
    const uint32_t dialog = TopOfList(base, *list);
    if (dialog == 0) continue;
    if (!AcfaDialogLive(base, dialog)) {
      // (no menu. Either one without controls, which the game opened on this list: the on-screen keyboard has one, and it stands over the
      // menus behind it. Or the list is gone and its memory in use for something else: the "dialog" in it can be no address at all - the
      // game crashed on that when ONLINE's search was left and after QUIT TO TITLE, 2026-12-26 - and it must not stand before the menus
      // that are up: PAINT's EMBLEM, on no list itself, was then not seen, and the mouse did nothing there, 2026-12-27)
      const auto opened = g_dialog_stacks.find(*list);
      if (opened == g_dialog_stacks.end() || std::find(opened->second.begin(), opened->second.end(), dialog) == opened->second.end()) continue;
    } else if (GuestWord(base, dialog) == 0x8206D238u) {
      return *list;
    }
    if (first == 0) first = *list;
  }
  return first;
}

uint32_t AcfaTopDialog(const uint8_t* base) {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  if (const uint32_t list = ListOnTop(base)) return TopOfList(base, list);
  for (auto noted = g_noted.rbegin(); noted != g_noted.rend(); ++noted) {
    if (GuestWord(base, noted->dialog) != noted->dialog_class || GuestWord(base, noted->dialog + 8) != noted->owner ||
        GuestWord(base, noted->owner) != noted->owner_class) {
      continue;
    }
    if (noted->at == 0) {
      // (PAINT's scenes have it at + 0x20 to + 0x28; the others are further in.)
      for (uint32_t o = 0x10; o < 0x600 && noted->at == 0; o += 4) {
        if (GuestWord(base, noted->owner + o) == noted->dialog) noted->at = o;
      }
      if (noted->at != 0 && REXCVAR_GET(acfa_log_state)) {
        REXLOG_INFO("[acfa] state: scene {:08X} (class {:08X}) has its dialog {:08X} at +{:X}", noted->owner, noted->owner_class,
                    noted->dialog, noted->at);
      }
    }
    if (noted->at != 0 && GuestWord(base, noted->owner + noted->at) == noted->dialog) return noted->dialog;
  }
  return 0;
}

void AcfaNoteDialog(const uint8_t* base, uint32_t dialog) {
  auto pointer = [](uint32_t p) { return p >= 0x40000000u && p < 0xC0000000u && (p & 3) == 0; };
  if (!pointer(dialog)) return;
  const uint32_t owner = GuestWord(base, dialog + 8);
  // (The scripts' dialogs and the questions are on lists. The scene does not
  // point at its dialog yet when the dialog is first given its highlight, as
  // it is made: that is looked at when the dialog is asked for.)
  const uint32_t cls = GuestWord(base, dialog);
  if (!pointer(owner) || cls == 0x82059078u || cls == 0x8206D238u) return;
  NotedDialog noted = {dialog, cls, owner, GuestWord(base, owner)};
  if (REXCVAR_GET(acfa_log_state) && !SceneWithOwnDialog(noted.owner_class)) {
    static uint32_t last = 0;
    if (last != dialog) {
      last = dialog;
      REXLOG_INFO("[acfa] state: (dialog {:08X} class {:08X}, owner {:08X} class {:08X}: not a scene the port takes dialogs from)", dialog,
                  cls, owner, noted.owner_class);
    }
  }
  if (!SceneWithOwnDialog(noted.owner_class)) return;
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  for (size_t i = 0; i < g_noted.size(); ++i) {
    if (g_noted[i].dialog == dialog) {
      // (noted before: where its scene points at it is kept, if it is the same dialog of the same scene)
      if (g_noted[i].dialog_class == noted.dialog_class && g_noted[i].owner == noted.owner && g_noted[i].owner_class == noted.owner_class) {
        noted.at = g_noted[i].at;
      }
      g_noted.erase(g_noted.begin() + i);
      break;
    }
  }
  g_noted.push_back(noted);
  if (g_noted.size() > 8) g_noted.erase(g_noted.begin());

}

// The dialogs of the list the top dialog is on, bottom first.
std::vector<uint32_t> AcfaTopDialogs(const uint8_t* base) {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  std::vector<uint32_t> all;
  const uint32_t list = ListOnTop(base);
  if (list == 0) return all;
  const uint32_t n = GuestWord(base, list + 0x84);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t dialog = GuestWord(base, list + 4 + i * 4);
    if (dialog >= 0x10000 && dialog < 0xF0000000u) all.push_back(dialog);
  }
  return all;
}

bool AcfaDialogClosed(uint32_t dialog) {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  return g_closed_dialogs.count(dialog) != 0;
}

void AcfaDialogInUse(uint32_t dialog) {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  g_closed_dialogs.erase(dialog);
}

std::vector<std::pair<uint32_t, uint32_t>> AcfaAllDialogs() {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  std::vector<std::pair<uint32_t, uint32_t>> all;
  for (auto& [list, stack] : g_dialog_stacks)
    for (uint32_t d : stack) all.push_back({list, d});
  return all;
}

void AcfaResetDialogTracking() {
  std::lock_guard<std::mutex> lock(g_dialog_mutex);
  g_dialog_stacks.clear();
  g_closed_dialogs.clear();
  g_on_save_list.store(false);
}

REX_HOOK_RAW(sub_82418960) {
  const uint32_t opened = ctx.r4.u32;
  {
    std::lock_guard<std::mutex> lock(g_dialog_mutex);
    g_dialog_stacks[ctx.r3.u32].push_back(ctx.r4.u32);
    g_closed_dialogs.erase(ctx.r4.u32);
    g_last_list = ctx.r3.u32;
    g_lists.erase(std::remove(g_lists.begin(), g_lists.end(), ctx.r3.u32), g_lists.end());
    g_lists.push_back(ctx.r3.u32);
    if (g_lists.size() > 24) g_lists.erase(g_lists.begin());
  }
  const uint32_t list = ctx.r3.u32;
  __imp__sub_82418960(ctx, base);
  if (REXCVAR_GET(acfa_log_state)) {
    REXLOG_INFO("[acfa] state: opened dialog {:08X} on list {:08X} (now {} on it)", opened, list,
                GuestWord(base, list + 0x84));
  }
}

REX_HOOK_RAW(sub_82418A18) {
  uint32_t closed = 0;
  {
    std::lock_guard<std::mutex> lock(g_dialog_mutex);
    auto it = g_dialog_stacks.find(ctx.r3.u32);
    if (it != g_dialog_stacks.end() && !it->second.empty()) {
      closed = it->second.back();
      it->second.pop_back();
    }
  }
  __imp__sub_82418A18(ctx, base);
  // (marked after the game's close, so that focus calls made while it closes do not take the mark off again)
  if (closed != 0) {
    std::lock_guard<std::mutex> lock(g_dialog_mutex);
    g_closed_dialogs.insert(closed);
  }
}

uint32_t AcfaTitleDialog(const uint8_t* base);  // acfa_mouse_menu.cpp
// The highlighted control of a dialog (0: none, or the dialog is gone). Same file.
uint32_t AcfaLiveHighlight(const uint8_t* base, uint32_t dialog);

// For the test tools (acfa_log_state): which dialog is on top and which of
// its controls has the highlight, logged when either changes. As in Armored
// Core 4, a dialog keeps its highlighted control at +0x68 and a control its id
// at +4.
namespace {
// The id of the control the top dialog has its highlight on (0: none).
uint32_t TopDialogHighlight(const uint8_t* base, uint32_t* dialog_out = nullptr) {
  uint32_t dialog = AcfaTopDialog(base);
  // (a list can still name a dialog whose screen has closed and whose memory holds something else by now: following its
  // "highlight" read an address that is no memory, and the game crashed; 2026-12-18, backing out of MULTIPLAYER quickly)
  if (!AcfaDialogLive(base, dialog)) dialog = AcfaTitleDialog(base);  // (the title menu is in no list of dialogs; 0: it is not up)
  const uint32_t control = AcfaLiveHighlight(base, dialog);
  const uint32_t id = control ? GuestWord(base, control + 4) : 0;
  if (dialog_out) *dialog_out = dialog;
  return id;
}
// Whether the game gives a dialog the buttons pressed now, worked out as the game does it (sub_82418430): not while the dialog's own
// opening or closing animation plays (sub_82642420: +0xE4 is the animation, bit 0x40 of +0xE0 says it has stopped), and only when its
// entry in its scene's table says "active". A new page's entry waits (3) until the page before it has finished closing (2). The table
// has up to 32 pairs of state and dialog, and their count at +0x100; a dialog list has it at +0x10C, other scenes somewhere inside them.
bool Animating(const uint8_t* base, uint32_t dialog) {
  return (GuestWord(base, dialog + 0xE0) >> 24 & 0x40) == 0 && GuestWord(base, dialog + 0xE4) != 0;
}
bool GuestPointer(uint32_t p) { return p >= 0x40000000u && p < 0xC0000000u && (p & 3) == 0; }
// The dialog's state in the table at `table` (-1: that is no such table, or the dialog is not in it).
int StateInTable(const uint8_t* base, uint32_t table, uint32_t dialog) {
  const uint32_t count = GuestWord(base, table + 0x100);
  if (count == 0 || count > 32) return -1;
  int state = -1;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t s = GuestWord(base, table + i * 8), d = GuestWord(base, table + i * 8 + 4);
    if (s > 3 || !GuestPointer(d)) return -1;
    if (d == dialog) state = int(s);
  }
  return state;
}
bool DialogTakesInput(const uint8_t* base, uint32_t dialog) {
  if (dialog == 0) return true;  // (no menu is up: nothing to wait for)
  if (Animating(base, dialog)) return false;
  // (one class of dialog also waits for the dialog inside it: sub_82438970)
  if (GuestWord(base, GuestWord(base, dialog) + 17 * 4) == 0x82438970u) {
    const uint32_t inner = GuestWord(base, dialog + 0x138);
    if (GuestPointer(inner) && Animating(base, inner)) return false;
  }
  {
    std::lock_guard<std::mutex> lock(g_dialog_mutex);
    for (auto list = g_lists.rbegin(); list != g_lists.rend(); ++list) {
      if (!GuestPointer(*list)) continue;
      const int state = StateInTable(base, *list + 0x10C, dialog);
      if (state >= 0) return state == 1;
    }
  }
  const uint32_t owner = GuestWord(base, dialog + 8);
  if (GuestPointer(owner)) {
    for (uint32_t o = 0x10; o < 0x600; o += 4) {
      const int state = StateInTable(base, owner + o, dialog);
      if (state >= 0) return state == 1;
    }
  }
  return true;
}
void LogMenuState(const uint8_t* base) {
  static uint32_t last_dialog = 0, last_id = 0xFFFFFFFFu;
  uint32_t dialog = 0;
  const uint32_t id = TopDialogHighlight(base, &dialog);
  // (written before the highlight's line, so that a test that sees the highlight also knows whether to wait. Not a "state:" line: the
  // tests take any of those as the game's answer to a press)
  static uint32_t input_dialog = 0;
  static bool last_takes = true;
  const bool takes = DialogTakesInput(base, dialog);
  if (dialog != input_dialog || takes != last_takes) {
    input_dialog = dialog;
    last_takes = takes;
    REXLOG_INFO("[acfa] menu input: dialog {:08X} {}", dialog, takes ? "ready" : "busy");
  }
  if (dialog != last_dialog || id != last_id) {
    last_dialog = dialog;
    last_id = id;
    REXLOG_INFO("[acfa] state: dialog {:08X} focus {:04X}", dialog, id);
  }
}
}  // namespace

// sub_82736DB0(user, state): XamInputGetState. wButtons is a big-endian word
// at offset 4 of the state; X is 0x4000.
void AcfaCrashLogInstall();

REX_HOOK_RAW(sub_82736DB0) {
  AcfaCrashLogInstall();
  const uint32_t state = ctx.r4.u32;
  const uint32_t user = ctx.r3.u32;
  // While the on-screen keyboard or an ONLINE form is open it reads the PC keyboard itself: the keyboard emulation is left out of this read,
  // or each key would act twice, typed and as its pad button (Backspace typed and B closed the keyboard). With no pad connected the
  // game is told of an idle one, not of one pulled out.
  const bool typing = AcfaKeyboardOpen();
  AcfaSetKeyboardAside(typing);
  __imp__sub_82736DB0(ctx, base);
  AcfaSetKeyboardAside(false);
  if (typing && user == 0 && state && ctx.r3.u32 != 0) {
    std::memset(base + state, 0, 16);
    ctx.r3.u64 = 0;
  }
  if (user == 0 && state && ctx.r3.u32 == 0) {
    const uint16_t buttons = AcfaVoicePad(uint16_t(base[state + 4] << 8 | base[state + 5]));
    base[state + 4] = uint8_t(buttons >> 8);
    base[state + 5] = uint8_t(buttons);
  }
  // (diagnostic: did the game get player 2's buttons? Split-screen's SYSTEM page has not always closed on their B)
  if (user == 1 && state && ctx.r3.u32 == 0) {
    static std::atomic<uint16_t> last_two{0};
    const uint16_t buttons = uint16_t(base[state + 4] << 8 | base[state + 5]);
    if (last_two.exchange(buttons) != buttons) REXLOG_INFO("[acfa] pad 2 buttons {:04X}", buttons);
  }
  // (testing, acfa_log_pad: the game reads player 1's controller every frame; a second or more without a read is a stall, a freeze or a
  // load, which a fixed wait in a test would hide)
  if (user == 0 && REXCVAR_GET(acfa_log_pad)) {
    static std::atomic<int64_t> last_read{0};
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const int64_t before = last_read.exchange(ms);
    if (before && ms - before >= 1000) REXLOG_INFO("[acfa] stall: the game read no controller for {} ms", ms - before);
  }
  // (testing, acfa_log_pad: the game told that player 1 has no controller, and that there is one again. Without this line a test's pilot that
  // is cut off looks the same in the log as one that holds still)
  if (user == 0 && state && REXCVAR_GET(acfa_log_pad)) {
    static std::atomic<uint32_t> last_result{0};
    const uint32_t result = ctx.r3.u32;
    if (last_result.exchange(result) != result) REXLOG_INFO("[acfa] controller 1: {} (result {})", result ? "the game is told there is none" : "there", result);
  }
  // (testing, acfa_log_pad: what player 1's controller, the keyboard emulation included, gives the game, one line for each change; the
  // sticks as -1, 0 or 1, the triggers as 0 or 1. As Armored Core 4's ac4_log_pad. Not a "state:" line: the pad steps of the tests take
  // any of those as the game's answer to a press)
  if (user == 0 && state && ctx.r3.u32 == 0 && REXCVAR_GET(acfa_log_pad)) {
    auto axis = [&](uint32_t o) { const int16_t v = int16_t(base[state + o] << 8 | base[state + o + 1]); return v > 16000 ? 1 : v < -16000 ? -1 : 0; };
    const std::array<int, 7> now = {base[state + 4] << 8 | base[state + 5], base[state + 6] > 100, base[state + 7] > 100,
                                    axis(8), axis(10), axis(12), axis(14)};
    static std::mutex pad_mutex;
    static std::array<int, 7> last{};
    std::lock_guard<std::mutex> lock(pad_mutex);
    if (now != last) {
      last = now;
      REXLOG_INFO("[acfa] pad 1: buttons={:04X} lt={} rt={} l={},{} r={},{}", now[0], now[1], now[2], now[3], now[4], now[5], now[6]);
    }
  }
  {
    const AcfaKeepRegisters keep(ctx);  // (the read's result is in r3)
    if (user == 0 && REXCVAR_GET(acfa_log_state)) LogMenuState(base);
    if (user == 0) g_on_save_list.store(TopDialogHighlight(base) == kSaveList);
    ctx = keep.saved;
    AcfaKeyboardFilterPad(base, user, state);  // while the on-screen keyboard is up, the pad is its own
    if (user == 0) AcfaOnlineTick(ctx, base);
    ctx = keep.saved;
    if (user == 0) AcfaMissionLogTick(ctx, base);
    ctx = keep.saved;
    if (user == 0 && !AcfaKeyboardActive()) AcfaMouseMenuTick(ctx, base);  // also from here: the router is not called while a prompt is up
  }
  if (state && g_on_save_list.load() && REXCVAR_GET(acfa_block_change_storage)) {
    base[state + 4] &= uint8_t(~0x40);
  }
}

// sub_82736E88(user, flags, keystroke): XamInputGetKeystrokeEx. X is virtual
// key 0x5802 (a big-endian word at offset 0).
REX_HOOK_RAW(sub_82736E88) {
  const uint32_t stroke = ctx.r5.u32;
  __imp__sub_82736E88(ctx, base);
  if (AcfaKeyboardActive()) ctx.r3.u64 = 4306;  // ERROR_EMPTY: no key presses for the game while the keyboard is up
  if (stroke && ctx.r3.u32 == 0 && g_on_save_list.load() && REXCVAR_GET(acfa_block_change_storage) &&
      base[stroke] == 0x58 && base[stroke + 1] == 0x02) {
    base[stroke] = base[stroke + 1] = 0;
  }
}

// sub_821D3338(pad, seconds): once a frame for each of the four pads (Armored Core 4's sub_821F8790). +4 the buttons held, +8 those pressed
// in this frame, +0xC those that act now: pressed, or held so long that they repeat. A count for each of the 26 buttons (+0x2C) starts at 15
// and goes down by one a FRAME; below 0 the button acts again, every second frame from then on. That is a quarter of a second, then 30 times
// a second, at the console's 60 frames. Faster frames (VSYNC off, FRAME RATE above 60) made a held button repeat sooner and faster, and an
// ordinary press act more than once (as in Armored Core 4 with VSYNC off, found 2026-12-20). The count goes down with the clock now, at
// most once in a sixtieth of a second: the same at any frame rate, and as before at 60 and below.
REX_EXTERN(__imp__sub_821D3338);
REX_HOOK_RAW(sub_821D3338) {
  using clock = std::chrono::steady_clock;
  constexpr uint32_t kButtons = 26, kHeld = 0x4, kPressed = 0x8, kActs = 0xC, kCounts = 0x2C;
  constexpr auto kStep = std::chrono::microseconds(16667), kEarly = std::chrono::microseconds(1500);  // (a 60 Hz frame can come a little early)
  auto Load32 = [base](uint32_t a) { return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3]; };
  auto Store32 = [base](uint32_t a, uint32_t v) { for (int i = 0; i < 4; ++i) base[a + i] = uint8_t(v >> (24 - 8 * i)); };
  const uint32_t pad = ctx.r3.u32;
  std::array<uint32_t, kButtons> before;
  for (uint32_t i = 0; i < kButtons; ++i) before[i] = Load32(pad + kCounts + 4 * i);
  __imp__sub_821D3338(ctx, base);

  static std::mutex mutex;
  static std::map<uint32_t, clock::time_point> next;
  bool counts = false;
  {
    std::lock_guard<std::mutex> lock(mutex);
    const auto now = clock::now();
    auto& due = next[pad];
    if (now + kEarly >= due) {
      counts = true;
      due = std::max(due + kStep, now);  // (after a stall it goes on from now: the time lost is not made up)
    }
  }
  if (counts) return;
  const uint32_t held = Load32(pad + kHeld), pressed = Load32(pad + kPressed);
  uint32_t acts = Load32(pad + kActs);
  for (uint32_t i = 0; i < kButtons; ++i) {
    const uint32_t bit = 1u << i;
    if (!(held & bit) || (pressed & bit)) continue;
    Store32(pad + kCounts + 4 * i, before[i]);
    acts &= ~bit;
  }
  Store32(pad + kActs, acts);
}

// sub_823F5620(application, pad state): once a frame, a message to the game for each button newly pressed. The mouse's menu keys follow them.
REX_EXTERN(__imp__sub_823F5620);
REX_HOOK_RAW(sub_823F5620) {
  const uint32_t app = ctx.r3.u32;
  __imp__sub_823F5620(ctx, base);
  if (!AcfaKeyboardActive()) AcfaMouseMenuFrameKeys(ctx, base, app);
}
