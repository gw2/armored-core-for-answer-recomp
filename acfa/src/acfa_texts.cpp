// Armored Core: For Answer - messages that talk about the console's storage
// devices, reworded.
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

#include <cstdint>
#include <string_view>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

REX_EXTERN(__imp__sub_826158C0);

namespace {

struct Reworded {
  uint32_t id;
  std::u16string_view starts;  // how the game's English text begins
  std::u16string_view text;
};

constexpr Reworded kReworded[] = {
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
    {17602, u"Insufficient space to create AC schematic data.\n\nPlease select", u"Insufficient space to create AC schematic data."},
    {17604, u"The selected storage device already contains AC schematic data.", u"AC schematic data already exists.\nOverwrite?"},
    {17608, u"No AC schematic data found.\nCreate new AC schematic data or select",
     u"No AC schematic data found.\nCreate new AC schematic data?\n\nAC schematic data is saved automatically."},
    {17702, u"No AC schematic data found.\nPlease select", u"No AC schematic data found."},
    {17703, u"Load failed: AC schematic data is corrupted.\nPlease select", u"Load failed: AC schematic data is corrupted."},
    {17704, u"Unable to load AC schematic data.\nPlease select", u"Unable to load AC schematic data."},
};

bool Readable(uint32_t address) { return address >= 0x40000000u && address < 0xA0000000u; }

}  // namespace

// The text lookup (table, id) -> UTF-16 string, big-endian.
REX_HOOK_RAW(sub_826158C0) {
  const uint32_t id = ctx.r4.u32;
  __imp__sub_826158C0(ctx, base);
  if (id < 15700 || id > 17704) return;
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
    REXLOG_INFO("[acfa] texts: message {} reworded (no storage devices on a PC)", id);
    return;
  }
}
