// Armored Core: For Answer - messages that talk about the console's storage
// devices, and the few about Xbox Live that ONLINE shows, reworded.
//
// A PC has one place for the game's data (the Saved Games folder), and the
// port takes away the buttons that opened the console's storage device
// selector. Some of the game's messages still told the player to "select
// another storage device"; those are given a text without it.
//
// The game finds a text with sub_826158C0 (table, id), which returns a pointer
// to the UTF-16 string inside the table it loaded from bind\boot.bnd. The new
// text is written over the old one in place, which works because each new
// text is shorter. Only a text that still reads as the English original is
// touched (the French and Spanish ones stay as they are; ids are per table,
// so the check also keeps the other tables' texts with the same number safe).

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

REX_EXTERN(__imp__sub_826158C0);
REX_EXTERN(__imp__sub_8241EC00);
REXCVAR_DECLARE(bool, acfa_log_state);

namespace {

struct Reworded {
  uint32_t id;
  std::u16string_view starts;  // how the game's English text begins
  std::u16string_view text;
};

// In order of id.
constexpr Reworded kReworded[] = {
    // ONLINE (acfa_online.cpp): the help lines of its buttons. (The button of TRADE answers with message 50089.)
    {7000, u"Play a multiplayer game using Xbox LIVE.", u"Play a match over the internet."},
    {7022, u"Invite a friend to your own private trading room.", u"Not available: this needs Xbox LIVE."},
    {15700, u"Paint data is corrupted and could not be loaded.\nPlease create new paint data or select",
     u"Paint data is corrupted and could not be loaded.\nPlease create new paint data.\n\nCreating new paint data will overwrite "
     u"the old paint data."},
    {15702, u"A storage device containing paint data could not be found.", u"Paint data could not be found."},
    {15703, u"Storage device containing paint data is unusable.", u"Paint data could not be read."},
    {15705, u"No paint data found.\nPlease create new paint data or select",
     u"No paint data found.\nCreate new paint data?\n\nPaint data is saved automatically."},
    {15706, u"Paint data could not be loaded.\nPlease create new paint data or select",
     u"Paint data could not be loaded.\nPlease create new paint data.\n\nCreating new paint data will overwrite the old paint "
     u"data."},
    {15708, u"Insufficient space to create paint data.\n\nPlease select", u"Insufficient space to create paint data."},
    {15710, u"Paint data already exists on the selected storage device.", u"Paint data already exists.\nOverwrite?"},
    {16054, u"Connecting to Xbox LIVE", u"Connecting"},
    {16055, u"Leaving Xbox LIVE", u"Leaving ONLINE"},
    {17602, u"Insufficient space to create AC schematic data.\n\nPlease select", u"Insufficient space to create AC schematic data."},
    {17604, u"The selected storage device already contains AC schematic data.", u"AC schematic data already exists.\nOverwrite?"},
    {17608, u"No AC schematic data found.\nCreate new AC schematic data or select",
     u"No AC schematic data found.\nCreate new AC schematic data?\n\nAC schematic data is saved automatically."},
    {17702, u"No AC schematic data found.\nPlease select", u"No AC schematic data found."},
    {17703, u"Load failed: AC schematic data is corrupted.\nPlease select", u"Load failed: AC schematic data is corrupted."},
    {17704, u"Unable to load AC schematic data.\nPlease select", u"Unable to load AC schematic data."},
    // SYSTEM > IMPORT DATA (acfa_ac4_saves.cpp): the data comes straight from Armored Core 4's saves.
    {43306, u"No ARMORED CORE 4 AC schematic data found in the selected", u"No ARMORED CORE 4 AC schematic data found."},
    {43336, u"No ARMORED CORE 4 paint data found in the selected", u"No ARMORED CORE 4 paint data found."},
    {43368, u"No conversion data found.\n\nSelect RETRY to select",
     u"No ARMORED CORE 4 data found.\n\nSelect RETRY to look again.\nSelect CANCEL to stop importing."},
    {43370, u"Load failed: Conversion data is corrupted.\nPlease select", u"Load failed: ARMORED CORE 4 data is corrupted."},
    {43371, u"Import failed.\n\nSelect RETRY to change storage devices",
     u"Import failed.\n\nSelect RETRY to try again.\nSelect CANCEL to stop importing."},
    {43372, u"Please select the storage device containing conversion data.", u"ARMORED CORE 4's save data will be read."},
    {43373, u"Import?\n\nIf conversion data has been created with ARMORED CORE 4",
     u"Import?\n\nAC schematic data and paint data from ARMORED CORE 4 can be transferred to\nARMORED CORE for Answer."},
    // ONLINE
    {50009, u"QUIT XBOX LIVE?", u"LEAVE ONLINE?"},
    {50089, u"You cannot play online matches through Xbox LIVE because the regulations",
     u"This needs Xbox LIVE, which this version of the game does not have.\n\nPLAYER MATCH plays over the internet without it."},
};

bool Readable(uint32_t address) { return address >= 0x40000000u && address < 0xA0000000u; }

}  // namespace

// The text lookup (table, id) -> UTF-16 string, big-endian.
REX_HOOK_RAW(sub_826158C0) {
  const uint32_t id = ctx.r4.u32;
  __imp__sub_826158C0(ctx, base);
  if (id < kReworded[0].id || id > std::end(kReworded)[-1].id) return;
  const uint32_t at = ctx.r3.u32;
  if (!Readable(at)) return;
  for (const Reworded& r : kReworded) {
    if (r.id != id) continue;
    uint8_t* p = base + at;
    size_t length = 0;
    while (length < 1024 && (p[length * 2] || p[length * 2 + 1])) ++length;
    if (length < r.starts.size() || r.text.size() > length) return;
    for (size_t i = 0; i < r.starts.size(); ++i) {
      if (char16_t((p[i * 2] << 8) | p[i * 2 + 1]) != r.starts[i]) return;
    }
    for (size_t i = 0; i < r.text.size(); ++i) {
      p[i * 2] = uint8_t(r.text[i] >> 8);
      p[i * 2 + 1] = uint8_t(r.text[i]);
    }
    p[r.text.size() * 2] = p[r.text.size() * 2 + 1] = 0;
    REXLOG_INFO("[acfa] texts: message {} reworded", id);
    return;
  }
}

// For the tests (acfa_log_state): which message the game puts up. sub_8241EC00(texts, table, id) gives the text; table 0 is the messages.
REX_HOOK_RAW(sub_8241EC00) {
  static std::atomic<uint64_t> last{0};  // (number, and the second it was asked for: a message that is up may be asked for again and again)
  const uint32_t table = ctx.r4.u32, id = ctx.r5.u32;
  __imp__sub_8241EC00(ctx, base);
  if (table != 0 || !REXCVAR_GET(acfa_log_state) || !Readable(ctx.r3.u32)) return;
  const uint64_t second = uint64_t(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
  const uint64_t before = last.exchange(uint64_t(id) << 32 | (second & 0xFFFFFFFFu));
  if (before >> 32 == id && second - (before & 0xFFFFFFFFu) <= 1) return;
  const uint8_t* p = base + ctx.r3.u32;
  std::string text;
  for (size_t i = 0; i < 100 && (p[i * 2] || p[i * 2 + 1]); ++i) text += p[i * 2] == 0 && p[i * 2 + 1] >= 32 && p[i * 2 + 1] < 127 ? char(p[i * 2 + 1]) : ' ';
  REXLOG_INFO("[acfa] message: {} '{}'", id, text);
}
