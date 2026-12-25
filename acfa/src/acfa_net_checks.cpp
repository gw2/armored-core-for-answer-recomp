// Armored Core: For Answer - checks the game's own network code lacks. It was written for a living room: it believes the lengths, numbers and
// texts in what other players send, so a changed copy of the game could write over another player's memory. Found with
// tests/tunnel/fuzz_proxy.py, with acfa_net_fuzz.cpp, and by reading the code that takes messages apart.
//
// Between the sockets and the game's pages is one layer, a list of streams (one for each player and port). A stream is a row of records:
//   type 2 (its top bit: the rest is deflated), length of the whole record 2, [the length once inflated 2], the message
// and the readers work in three steps: FindRecord or FirstRecord says whether there is one and how large its message is, then ReadRecord
// copies it to the reader's array, or SkipRecord drops it.

#include <atomic>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#ifdef ACFA_NET_FUZZ
#include "acfa_cheat_test.h"
#include "acfa_net_fuzz.h"
#endif

REX_EXTERN(__imp__sub_826763B0);  // SetMotion(machine, player, state): what another player's AC is doing
REX_EXTERN(__imp__sub_82670760);  // Streams::Advance(stream): receives, and sees whether the record at the front is complete
REX_EXTERN(__imp__sub_8266F078);  // Streams::FindRecord(stream, type, size*)
REX_EXTERN(__imp__sub_8266E920);  // Streams::FirstRecord(stream, type*, size*)
REX_EXTERN(__imp__sub_8266EF88);  // Streams::SkipRecord(stream)
REX_EXTERN(__imp__sub_8266EDF8);  // Streams::ReadRecord(stream, to)
REX_EXTERN(__imp__sub_8266E7E0);  // Unpack(to, record)
REX_EXTERN(__imp__sub_8265D980);  // Match::Receive(type, player, to, size*)
REX_EXTERN(__imp__sub_8265CBF0);
REX_EXTERN(__imp__sub_82694868);  // Lobby::Item(which, to, size*): what it sends of itself
REX_EXTERN(sub_821B1838);         // std::string::erase(from, count)
REX_EXTERN(sub_8265E278);         // std::list::erase(iterator*, list, iterator)

REX_EXTERN(__imp__sub_829C43E0);  // ReadProperties(message, list): a session's properties (numbers and texts)
REX_EXTERN(__imp__sub_82AAB768);  // BinaryReader::ReadChar(): a UTF-16 letter, 0 past the end
REX_EXTERN(__imp__sub_829D2C10);  // ArrayPtr<wchar_t>::ArrayPtr(letters)

namespace {

uint32_t Be16(const uint8_t* base, uint32_t a) { return (uint32_t(base[a]) << 8) | base[a + 1]; }
uint32_t Be32(const uint8_t* base, uint32_t a) { return (Be16(base, a) << 16) | Be16(base, a + 2); }
void Put32(uint8_t* base, uint32_t a, uint32_t v) {
  for (int i = 0; i < 4; ++i) base[a + i] = uint8_t(v >> (24 - 8 * i));
}

// A stream.
constexpr uint32_t kPort = 0x28;         // which of the game's ports it is for (0x400 and on)
constexpr uint32_t kBytes = 0x30;        // std::string: what was received and not yet read
constexpr uint32_t kBytesSize = kBytes + 0x14, kBytesRoom = kBytes + 0x18;
constexpr uint32_t kState = 0x4C;        // 0 nothing, 1 the start of a record, 2 a whole one
constexpr uint32_t kSetAside = 0x50;     // std::list of records of types the reader did not ask for: the end's node at +0xC, the count at +0x10
constexpr uint32_t kFoundNode = 0x68;    // the record found there; the end's node: it is the one at the front of the bytes
constexpr uint32_t kMostSetAside = 512;  // (a whole match leaves a handful)

constexpr uint32_t kDeflated = 0x8000;

#ifdef ACFA_NET_FUZZ
thread_local uint32_t t_stream = 0, t_reader = 0;
#endif

uint32_t Front(const uint8_t* base, uint32_t stream) {
  return Be32(base, stream + kBytesRoom) < 16 ? stream + kBytes + 4 : Be32(base, stream + kBytes + 4);
}

// How large a message the reader that asks has room for. All of them hand their array's size to FindRecord or keep it nearby, and nearly none
// look at the size they get back.
constexpr uint32_t kAnySize = 0xFFFFFFFFu;
uint32_t Room(const PPCContext& ctx, const uint8_t* base) {
  switch (uint32_t(ctx.lr)) {
    case 0x8265D948: return Be32(base, ctx.r6.u32);   // in a match, from one player: the size is asked with the room in it
    case 0x8265DA54: return Be32(base, ctx.r28.u32);  // a room's reliable messages, from one player
    case 0x8265DB88: return Be32(base, ctx.r21.u32);  // and from any
    case 0x826695D0: return ctx.r28.u32;
    case 0x826696C0: return Be32(base, ctx.r29.u32);
    case 0x82671D5C: return 8;
    case 0x8268727C: case 0x826872C0:                 // arrays of 10000 bytes on the stack
    case 0x826920E8: case 0x82692184:
    case 0x8269FB00: case 0x8269FB60: case 0x8269FB9C: case 0x8269FBFC:
    case 0x8269FD1C: case 0x8269FDB8: case 0x8269FDF4: case 0x8269FE90: return 10000;
    default: return kAnySize;                         // (the others have room for the largest there can be, 65535)
  }
}

// A record its reader has no room for is dropped, and the next one looked for.
template <typename Look>
void LookForOneThatFits(PPCContext& ctx, uint8_t* base, Look look) {
  const PPCContext asked = ctx;
  const uint32_t room = Room(ctx, base);
  for (;;) {
    look(ctx, base);
    if (ctx.r3.u32 == 0) return;
    const uint32_t size = Be32(base, asked.r6.u32);
    if (size <= room) return;
    REXLOG_WARN("[acfa] net: a message of {} bytes dropped, there is room for {} (reader {:08X})", size, room, uint32_t(asked.lr));
    ctx = asked;
    __imp__sub_8266EF88(ctx, base);
    ctx = asked;
  }
}

}  // namespace

// A record that says it is shorter than its own start makes no sense, and neither does what follows it. (The game takes a length of 0 for a
// record that never ends: it sets empty ones aside until its memory is full.) Records nobody asks for have an end too.
REX_HOOK_RAW(sub_82670760) {
  const PPCContext asked = ctx;
  const uint32_t stream = ctx.r4.u32;
#ifdef ACFA_NET_FUZZ
  if (Be32(base, stream + kState) == 0 && Be32(base, stream + kBytesSize) == 0) {
    AcfaFuzzForge(ctx, base, stream + kBytes, Be32(base, stream + kPort));
    ctx = asked;
  }
#endif
  __imp__sub_82670760(ctx, base);
  const PPCContext done = ctx;
  if (Be32(base, stream + kState) == 2) {
    const uint32_t record = Front(base, stream), length = Be16(base, record + 2);
    if (length < ((Be16(base, record) & kDeflated) ? 8u : 4u)) {
      REXLOG_WARN("[acfa] net: a record of {} bytes makes no sense, {} bytes dropped", length, Be32(base, stream + kBytesSize));
      ctx = asked;
      ctx.r3.u64 = stream + kBytes;
      ctx.r4.u64 = 0;
      ctx.r5.u64 = Be32(base, stream + kBytesSize);
      sub_821B1838(ctx, base);
      Put32(base, stream + kState, 0);
    }
  }
  while (Be32(base, stream + kSetAside + 0x10) > kMostSetAside) {
    const uint32_t end = Be32(base, stream + kSetAside + 0xC);
    if (Be32(base, stream + kFoundNode) != end) break;  // (one of them is being read)
    ctx = asked;
    ctx.r1.u32 = asked.r1.u32 - 0x80;
    ctx.r3.u64 = ctx.r1.u32 + 0x70;
    ctx.r4.u64 = stream + kSetAside;
    ctx.r5.u64 = (uint64_t(stream + kSetAside) << 32) | Be32(base, end);
    sub_8265E278(ctx, base);
  }
  ctx = done;
}

REX_HOOK_RAW(sub_8266F078) { LookForOneThatFits(ctx, base, __imp__sub_8266F078); }
REX_HOOK_RAW(sub_8266E920) { LookForOneThatFits(ctx, base, __imp__sub_8266E920); }

// --- what a message says ------------------------------------------------------------------------------------------------------------------

namespace {

// The pages read every message into one array of 10000 bytes on their stack, with the type and the size beside it, and take it for whole.
enum class Page { kOther, kLobby, kPartners, kTrade };
Page PageOf(uint32_t reader) {
  switch (reader) {
    case 0x8269FB1C: case 0x8269FBB8: case 0x8269FD38: case 0x8269FE10: return Page::kLobby;
    case 0x82687298: return Page::kPartners;
    case 0x82692104: return Page::kTrade;
    default: return Page::kOther;
  }
}
constexpr uint32_t kPageArray = 10000;

// The texts in a message are copied as far as the 0 at their end, so the last letter there is room for has to be one.
void EndText(uint8_t* base, uint32_t message, std::initializer_list<uint32_t> last_letters) {
  for (uint32_t at : last_letters) base[message + at] = base[message + at + 1] = 0;
}
void EndTexts(uint8_t* base, Page page, uint32_t type, uint32_t message) {
  if (page == Page::kLobby) {
    if (type == 0) EndText(base, message, {0x2E});                  // a player in the room: the name
    if (type == 3 || type == 4) EndText(base, message, {0x6A});     // the rules, and the match's: the regulation's name
    if (type == 5) EndText(base, message, {0x1DEC + 0x2E});         // an AC: its name
  } else if (page == Page::kPartners) {
    if (type == 0) EndText(base, message, {0x112});                 // a player in the room: the name
    if (type == 2) EndText(base, message, {0x1E76, 0x1EC2, 0x1EE2});
    if (type == 3) EndText(base, message, {0x116});
    if (type == 6) EndText(base, message, {0x66});                  // the rules: the regulation's name
  } else if (page == Page::kTrade) {
    if (type == 0) EndText(base, message, {0x1E76, 0x1EC2, 0x1EE2});  // a schematic: its name, its designer's, and the file's
    if (type == 1) EndText(base, message, {0x116});                 // an answer, with a text
  }
}

}  // namespace

REX_HOOK_RAW(sub_8266EDF8) {
  const uint32_t reader = uint32_t(ctx.lr), frame = ctx.r1.u32, to = ctx.r5.u32;
#ifdef ACFA_NET_FUZZ
  t_stream = ctx.r4.u32;
  t_reader = reader;
#endif
  const Page page = PageOf(reader);
  if (page != Page::kOther) std::memset(base + to, 0, kPageArray);  // (what a short message leaves out is 0, not what the last one said)
  __imp__sub_8266EDF8(ctx, base);
  if (page != Page::kOther) EndTexts(base, page, Be32(base, frame + 0x50), to);
  // Type 3 for this reader is "player N is at this address", and N is written with (type at +0x50 of its frame, 0 is none).
  if (reader == 0x826A43B8 && Be32(base, frame + 0x50) == 3 && Be32(base, to) >= 8) {
    REXLOG_WARN("[acfa] net: there is no player {}", Be32(base, to));
    Put32(base, frame + 0x50, 0);
  }
}

// Another player may ask for anything the lobby has to send, also the last match's results (6) when there was none.
REX_HOOK_RAW(sub_82694868) {
  if (ctx.r4.u32 == 6 && Be32(base, ctx.r3.u32 + 0x314) == 0) {
    ctx.r3.u64 = 0;
    return;
  }
#ifdef ACFA_NET_FUZZ
  const uint32_t which = ctx.r4.u32, to = ctx.r6.u32, size = ctx.r7.u32;
  __imp__sub_82694868(ctx, base);
  if (ctx.r3.u32 && to && size) AcfaCheatItem(base + to, which, Be32(base, size));
#else
  __imp__sub_82694868(ctx, base);
#endif
}

// In a match. Type 0x83 is the result one player worked out: how many players, and 32 bytes for each with the place of another at +16. The
// reader has room for 8 and believes both numbers.
REX_HOOK_RAW(sub_8265D980) {
  constexpr uint32_t kResult = 0x83, kResultSize = 0x108, kPlayers = 8;
  const uint32_t type = ctx.r4.u32, to = ctx.r6.u32, size = ctx.r7.u32, room = Be32(base, size);
  __imp__sub_8265D980(ctx, base);
  if (ctx.r3.u32 == 0 || type != kResult || room != kResultSize) return;
  const uint32_t players = Be32(base, to);
  if (Be32(base, size) != kResultSize || players > kPlayers) {
    REXLOG_WARN("[acfa] net: a result of {} bytes for {} players dropped", Be32(base, size), players);
    Put32(base, to, 0);  // (none yet)
    ctx.r3.u64 = 0;
    return;
  }
  for (uint32_t i = 0; i < players; ++i)
    if (const uint32_t place = to + 4 + i * 32 + 16; Be32(base, place) >= kPlayers) Put32(base, place, i);
}

// Match::PlayerAt(place): some messages name a player by it.
REX_HOOK_RAW(sub_8265CBF0) {
  if (ctx.r4.u32 >= 8) ctx.r4.u64 = 0;
  __imp__sub_8265CBF0(ctx, base);
}

// A message that cannot be inflated is an empty one, not what happened to be in the reader's array.
REX_HOOK_RAW(sub_8266E7E0) {
  const uint32_t to = ctx.r3.u32, record = ctx.r4.u32;
  const uint32_t type = Be16(base, record), length = Be16(base, record + 2);
  const uint32_t size = (type & kDeflated) ? Be16(base, record + 4) : length - 4;
  __imp__sub_8266E7E0(ctx, base);
  if ((type & kDeflated) && (ctx.r3.u32 & 0xFF) == 0) std::memset(base + to, 0, size);
#ifdef ACFA_NET_FUZZ
  AcfaFuzzReceived(base + to, size, type & ~kDeflated, Be32(base, t_stream + kPort), t_reader);
#endif
}

// --- a session's properties, a player's record --------------------------------------------------------------------------------------------

namespace {
constexpr uint32_t kPropertyLetters = 1024;  // ReadProperties copies a text to an array of this size on its stack, as far as the next 0
thread_local uint32_t t_letters_left = 0;    // of that array; 0: not in ReadProperties
}  // namespace

REX_HOOK_RAW(sub_829C43E0) {
  const uint32_t before = t_letters_left;
  t_letters_left = kPropertyLetters;
  __imp__sub_829C43E0(ctx, base);
  t_letters_left = before;
}

// A message may be 64 KB long, and so could a text in it. It ends where the array does; what follows is then not a property, and the message
// is refused as any other that makes no sense.
REX_HOOK_RAW(sub_82AAB768) {
  __imp__sub_82AAB768(ctx, base);
  if (t_letters_left == 0) return;
  if ((ctx.r3.u32 & 0xFFFF) == 0) {
    t_letters_left = kPropertyLetters;
  } else if (--t_letters_left == 0) {
    REXLOG_WARN("[acfa] net: a property's text without an end was cut");
    t_letters_left = kPropertyLetters;
    ctx.r3.u64 = 0;
  }
}

// The two readers of a player's record (their only use) make an array of as many letters as the message says, fill it, and then look for the
// 0 at its end, which the other copy of the game may not have sent. There is always one now.
REX_HOOK_RAW(sub_829D2C10) {
  const uint32_t self = ctx.r3.u32, letters = ctx.r4.u32;
  ctx.r4.u64 = letters + 1;
  __imp__sub_829D2C10(ctx, base);
  if (const uint32_t array = Be32(base, self)) std::memset(base + array, 0, size_t(letters + 1) * 2);
}

// What another player's AC is doing (walking, boosting, falling, ...) comes as a number, and the game takes it for a place in its table of
// 28 states (at +0x2C of the machine, as far as +0x9C). With one that is not there, the AC goes on with what it does.
REX_HOOK_RAW(sub_826763B0) {
  constexpr uint32_t kStates = 28;
  if (ctx.r5.u32 >= kStates) {
    static std::atomic<int> told{0};
    if (told.fetch_add(1) < 5) REXLOG_WARN("[acfa] net: there is no state {} for an AC", ctx.r5.u32);
    return;
  }
  __imp__sub_826763B0(ctx, base);
}
