// Armored Core For Answer - System menu additions.
//
// The System menu (SAVE GAME ... QUIT GAME) is laid out by SystemSetting.drb,
// one of the files of bind\lang\<language>\menu.bnd. A copy of that archive
// with the changed layout is written to the player's cache folder, and the
// mounted game folder's entry for menu.bnd is pointed at the copy
// (acfa_app.h does that, the way the regulation file is swapped in Armored
// Core 4); the game folder on disk is only read.
//
// (The game also looks for loose game:\Lang\<LANGUAGE>\menu\<name>.drb files
// before some screens, but it does not use what is in them: a blanked file
// there changed nothing. Checked 2026-12-06.)
//
// The QUIT GAME row is three plain objects in the dialog "@MenuSystem_xbox":
// a button carrying a control id ("@SysBtnExit", 0x232E), its text
// ("SysTxExit") and a dark backing rectangle. The patch copies that row for
// VIDEO OPTIONS (in QUIT GAME's place, which moves down a row) and for QUIT TO
// DESKTOP (below it). The button presses are answered in acfa_hooks.cpp.
//
// File formats (all big-endian):
//
//   Archive (.bnd): "BND3", 8-char version, format byte at 0x0C, file count at
//     0x10. Formats 0x24 / 0x2C have 0x14-byte entries {flags, stored size,
//     offset, name offset, size}; format 0x26 has 0x18-byte ones with a file
//     id before the name offset. Flag bit 0 = zlib-compressed.
//     (tools/fa_bnd.py lists and extracts them.)
//
//   Layout (.drb): the same as Armored Core 4's. "\0BRD" + 12 bytes, then
//     sections: reversed 4-byte tag, size, count, 0, data. Sizes are padded to
//     16 bytes and count the padding. STR holds NUL-terminated UTF-16BE
//     strings referenced by offset. DLG (64 bytes each) lists dialogs; DLGO
//     (32 bytes each) lists their objects. SHAP / CTRL hold one (type name,
//     parameter offset) pair per dialog and per object, in dialog order: the
//     dialog's entry, then its objects'. SHPR / CTPR hold the parameter blocks
//     in that same order. Because everything runs in parallel, adding an
//     object means rebuilding all of these tables.

#include "acfa_menu_patch.h"

#include <algorithm>
#include <functional>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "acfa_hooks.h"
#include "acfa_scripts.h"
#include "acfa_port_menu.h"
#include "acfa_video_menu.h"

REXCVAR_DEFINE_INT32(acfa_menu_test, 0, "ACFA",
                     "Developer aid, for finding which menu addition breaks: 1 = leave the scripts alone, "
                     "2 = no VIDEO OPTIONS dialog in the layout, 4 = no added message handlers in the script, "
                     "8 = no added functions in the script, "
                     "16 = the added rows are left out of the opening animation (add the numbers to combine)");

namespace {

using Bytes = std::vector<uint8_t>;

uint32_t Be32(const Bytes& b, size_t off) {
  return (uint32_t(b[off]) << 24) | (uint32_t(b[off + 1]) << 16) | (uint32_t(b[off + 2]) << 8) |
         uint32_t(b[off + 3]);
}
uint16_t Be16(const Bytes& b, size_t off) { return uint16_t((b[off] << 8) | b[off + 1]); }
void Put32(Bytes& b, size_t off, uint32_t v) {
  b[off] = uint8_t(v >> 24);
  b[off + 1] = uint8_t(v >> 16);
  b[off + 2] = uint8_t(v >> 8);
  b[off + 3] = uint8_t(v);
}
void Put16(Bytes& b, size_t off, uint16_t v) {
  b[off] = uint8_t(v >> 8);
  b[off + 1] = uint8_t(v);
}
void Add32(Bytes& b, uint32_t v) {
  b.resize(b.size() + 4);
  Put32(b, b.size() - 4, v);
}
void PadTo16(Bytes& b) { b.resize((b.size() + 15) & ~size_t(15), 0); }

std::optional<Bytes> ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool WriteFile(const std::filesystem::path& path, const Bytes& data) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return out.good();
}

// ---------------------------------------------------------------------------
// zlib. Reading needs a real inflate; writing uses stored (uncompressed)
// blocks, which any inflate accepts, so no compressor is needed.
// ---------------------------------------------------------------------------

class Inflater {
 public:
  Inflater(const uint8_t* data, size_t size) : in_(data), size_(size) {}

  bool Run(Bytes& out) {
    for (;;) {
      const uint32_t last = Bits(1);
      const uint32_t type = Bits(2);
      bool ok = false;
      if (type == 0) {
        ok = Stored(out);
      } else if (type == 1) {
        BuildFixed();
        ok = Codes(out);
      } else if (type == 2) {
        ok = BuildDynamic() && Codes(out);
      }
      if (!ok || failed_) {
        return false;
      }
      if (last) {
        return true;
      }
    }
  }

 private:
  struct Huffman {
    std::array<uint16_t, 16> count{};
    std::array<uint16_t, 288> symbol{};
  };

  uint32_t Bits(int need) {
    while (bit_count_ < need) {
      if (pos_ >= size_) {
        failed_ = true;
        return 0;
      }
      bit_buf_ |= uint32_t(in_[pos_++]) << bit_count_;
      bit_count_ += 8;
    }
    const uint32_t value = bit_buf_ & ((1u << need) - 1);
    bit_buf_ >>= need;
    bit_count_ -= need;
    return value;
  }

  static bool Build(Huffman& h, const uint8_t* lengths, int n) {
    h.count.fill(0);
    for (int i = 0; i < n; ++i) {
      h.count[lengths[i]]++;
    }
    h.count[0] = 0;
    std::array<uint16_t, 16> offs{};
    for (int len = 1; len < 15; ++len) {
      offs[len + 1] = uint16_t(offs[len] + h.count[len]);
    }
    for (int i = 0; i < n; ++i) {
      if (lengths[i]) {
        h.symbol[offs[lengths[i]]++] = uint16_t(i);
      }
    }
    return true;
  }

  int Decode(const Huffman& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
      code |= int(Bits(1));
      if (failed_) {
        return -1;
      }
      const int count = h.count[len];
      if (code - count < first) {
        return h.symbol[index + (code - first)];
      }
      index += count;
      first += count;
      first <<= 1;
      code <<= 1;
    }
    return -1;
  }

  bool Stored(Bytes& out) {
    bit_buf_ = 0;
    bit_count_ = 0;
    if (pos_ + 4 > size_) {
      return false;
    }
    const uint32_t len = in_[pos_] | (uint32_t(in_[pos_ + 1]) << 8);
    const uint32_t nlen = in_[pos_ + 2] | (uint32_t(in_[pos_ + 3]) << 8);
    pos_ += 4;
    if ((len ^ 0xFFFF) != nlen || pos_ + len > size_) {
      return false;
    }
    out.insert(out.end(), in_ + pos_, in_ + pos_ + len);
    pos_ += len;
    return true;
  }

  void BuildFixed() {
    uint8_t lengths[288];
    int i = 0;
    for (; i < 144; ++i) lengths[i] = 8;
    for (; i < 256; ++i) lengths[i] = 9;
    for (; i < 280; ++i) lengths[i] = 7;
    for (; i < 288; ++i) lengths[i] = 8;
    Build(lit_, lengths, 288);
    for (i = 0; i < 30; ++i) lengths[i] = 5;
    Build(dist_, lengths, 30);
  }

  bool BuildDynamic() {
    static constexpr uint8_t kOrder[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                           11, 4,  12, 3, 13, 2, 14, 1, 15};
    const int nlen = int(Bits(5)) + 257;
    const int ndist = int(Bits(5)) + 1;
    const int ncode = int(Bits(4)) + 4;
    if (failed_ || nlen > 286 || ndist > 30) {
      return false;
    }
    uint8_t lengths[320] = {};
    for (int i = 0; i < ncode; ++i) {
      lengths[kOrder[i]] = uint8_t(Bits(3));
    }
    Huffman code_lengths;
    Build(code_lengths, lengths, 19);
    std::memset(lengths, 0, sizeof(lengths));
    int index = 0;
    while (index < nlen + ndist) {
      const int sym = Decode(code_lengths);
      if (sym < 0) {
        return false;
      }
      if (sym < 16) {
        lengths[index++] = uint8_t(sym);
        continue;
      }
      uint8_t value = 0;
      int repeat = 0;
      if (sym == 16) {
        if (index == 0) {
          return false;
        }
        value = lengths[index - 1];
        repeat = 3 + int(Bits(2));
      } else if (sym == 17) {
        repeat = 3 + int(Bits(3));
      } else {
        repeat = 11 + int(Bits(7));
      }
      if (index + repeat > nlen + ndist) {
        return false;
      }
      while (repeat--) {
        lengths[index++] = value;
      }
    }
    Build(lit_, lengths, nlen);
    Build(dist_, lengths + nlen, ndist);
    return !failed_;
  }

  bool Codes(Bytes& out) {
    static constexpr uint16_t kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,
                                              15, 17, 19, 23, 27, 31, 35, 43, 51,  59,
                                              67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                              2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t kDistBase[30] = {1,    2,    3,    4,    5,    7,    9,    13,
                                               17,   25,   33,   49,   65,   97,   129,  193,
                                               257,  385,  513,  769,  1025, 1537, 2049, 3073,
                                               4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t kDistExtra[30] = {0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
                                               4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
                                               9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
      const int sym = Decode(lit_);
      if (sym < 0) {
        return false;
      }
      if (sym < 256) {
        out.push_back(uint8_t(sym));
      } else if (sym == 256) {
        return true;
      } else {
        const int li = sym - 257;
        if (li >= 29) {
          return false;
        }
        const size_t length = kLenBase[li] + Bits(kLenExtra[li]);
        const int di = Decode(dist_);
        if (di < 0 || di >= 30) {
          return false;
        }
        const size_t distance = kDistBase[di] + Bits(kDistExtra[di]);
        if (failed_ || distance > out.size()) {
          return false;
        }
        const size_t from = out.size() - distance;
        for (size_t i = 0; i < length; ++i) {
          out.push_back(out[from + i]);
        }
      }
    }
  }

  const uint8_t* in_;
  size_t size_;
  size_t pos_ = 0;
  uint32_t bit_buf_ = 0;
  int bit_count_ = 0;
  bool failed_ = false;
  Huffman lit_, dist_;
};

uint32_t Adler32(const Bytes& data) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < data.size();) {
    const size_t end = std::min(data.size(), i + 5552);
    for (; i < end; ++i) {
      a += data[i];
      b += a;
    }
    a %= 65521;
    b %= 65521;
  }
  return (b << 16) | a;
}

std::optional<Bytes> ZlibInflate(const uint8_t* data, size_t size, size_t expected) {
  if (size < 6) {
    return std::nullopt;
  }
  Bytes out;
  out.reserve(expected);
  Inflater inflater(data + 2, size - 2);
  if (!inflater.Run(out) || out.size() != expected) {
    return std::nullopt;
  }
  return out;
}

Bytes ZlibStore(const Bytes& data) {
  Bytes out = {0x78, 0x01};
  size_t pos = 0;
  do {
    const size_t len = std::min<size_t>(65535, data.size() - pos);
    const bool last = pos + len == data.size();
    out.push_back(last ? 1 : 0);
    out.push_back(uint8_t(len));
    out.push_back(uint8_t(len >> 8));
    out.push_back(uint8_t(~len));
    out.push_back(uint8_t(~len >> 8));
    out.insert(out.end(), data.begin() + pos, data.begin() + pos + len);
    pos += len;
  } while (pos < data.size());
  Add32(out, Adler32(data));
  return out;
}

// ---------------------------------------------------------------------------
// BND3 archive (For Answer's formats)
// ---------------------------------------------------------------------------

class FaBnd {
 public:
  bool Parse(const Bytes* raw) {
    raw_ = raw;
    if (raw->size() < 0x20 || std::memcmp(raw->data(), "BND3", 4) != 0) return false;
    const uint8_t format = (*raw)[0x0C];
    if (format == 0x24 || format == 0x2C) {
      entry_size_ = 0x14;
    } else if (format == 0x26) {
      entry_size_ = 0x18;
    } else {
      return false;
    }
    count_ = Be32(*raw, 0x10);
    return 0x20 + uint64_t(count_) * entry_size_ <= raw->size();
  }

  uint32_t count() const { return count_; }

  std::string Name(uint32_t i) const {
    const size_t e = 0x20 + size_t(i) * entry_size_;
    const uint32_t name_off = Be32(*raw_, e + (entry_size_ == 0x18 ? 0x10 : 0x0C));
    std::string name;
    for (size_t p = name_off; p < raw_->size() && (*raw_)[p]; ++p) name.push_back(char((*raw_)[p]));
    return name;
  }

  // The file's bytes, decompressed.
  std::optional<Bytes> Data(uint32_t i) const {
    const size_t e = 0x20 + size_t(i) * entry_size_;
    const uint8_t flags = (*raw_)[e];
    const uint32_t stored = Be32(*raw_, e + 4), offset = Be32(*raw_, e + 8),
                   size = Be32(*raw_, e + entry_size_ - 4);
    if (uint64_t(offset) + stored > raw_->size()) return std::nullopt;
    if (flags & 1) return ZlibInflate(raw_->data() + offset, stored, size);
    return Bytes(raw_->begin() + offset, raw_->begin() + offset + stored);
  }

  // A copy of the archive in which file `i` holds `data` instead. The header,
  // the file table and the names are kept; the files' bytes are laid out
  // again in table order, each on a 16-byte boundary, the way the game's own
  // archives are. (A first version left everything in place and put the new
  // bytes at the end of the file: fine for the menu archive, but with the
  // scene archive done that way the game crashed when a script was loaded.)
  // <raw> stores the new bytes as they are (the file's "compressed" flag is
  // cleared) instead of in a zlib wrapper.
  Bytes WithFile(uint32_t i, const Bytes& data, bool raw = false) const {
    uint32_t first_data = uint32_t(raw_->size());
    for (uint32_t k = 0; k < count_; ++k) {
      first_data = std::min(first_data, Be32(*raw_, 0x20 + size_t(k) * entry_size_ + 8));
    }
    Bytes out(raw_->begin(), raw_->begin() + first_data);
    for (uint32_t k = 0; k < count_; ++k) {
      const size_t e = 0x20 + size_t(k) * entry_size_;
      out.resize((out.size() + 15) & ~size_t(15), 0);
      const uint32_t offset = uint32_t(out.size());
      if (k == i) {
        if (raw) out[e] &= uint8_t(~1);
        const Bytes stored = (out[e] & 1) ? ZlibStore(data) : data;
        Put32(out, e + 4, uint32_t(stored.size()));
        Put32(out, e + entry_size_ - 4, uint32_t(data.size()));
        out.insert(out.end(), stored.begin(), stored.end());
      } else {
        const uint32_t stored = Be32(*raw_, e + 4), old = Be32(*raw_, e + 8);
        out.insert(out.end(), raw_->begin() + old, raw_->begin() + old + stored);
      }
      Put32(out, e + 8, offset);
    }
    return out;
  }

  // Index of the file whose name ends with `suffix` (case-insensitive), or -1.
  int Find(std::string_view suffix) const {
    for (uint32_t i = 0; i < count_; ++i) {
      const std::string name = Name(i);
      if (name.size() < suffix.size()) continue;
      bool same = true;
      for (size_t k = 0; k < suffix.size() && same; ++k) {
        same = std::tolower(static_cast<unsigned char>(name[name.size() - suffix.size() + k])) ==
               std::tolower(static_cast<unsigned char>(suffix[k]));
      }
      if (same) return int(i);
    }
    return -1;
  }

 private:
  const Bytes* raw_ = nullptr;
  size_t entry_size_ = 0x14;
  uint32_t count_ = 0;
};

// ---------------------------------------------------------------------------
// Layout (.drb)
// ---------------------------------------------------------------------------

struct Section {
  std::array<uint8_t, 4> tag{};
  uint32_t count = 0;
  uint32_t pad = 0;
  Bytes data;
};

// A dialog or one of its objects: what it draws and how it behaves.
struct Object {
  uint32_t name = 0;        // STR offset
  uint32_t shape_type = 0;  // STR offset
  Bytes shape;              // SHPR block
  uint32_t ctrl_type = 0;   // STR offset
  Bytes ctrl;               // CTPR block
  std::vector<uint32_t> rest;  // the table entry's other words, kept as they are
  std::vector<Object> objects; // dialogs only
};

class Layout {
 public:
  bool Parse(const Bytes& raw) {
    if (raw.size() < 0x20 || std::memcmp(raw.data(), "\0BRD", 4) != 0) {
      return false;
    }
    header_.assign(raw.begin(), raw.begin() + 0x10);
    size_t pos = 0x10;
    while (pos + 16 <= raw.size()) {
      Section s;
      std::memcpy(s.tag.data(), raw.data() + pos, 4);
      const uint32_t size = Be32(raw, pos + 4);
      s.count = Be32(raw, pos + 8);
      s.pad = Be32(raw, pos + 12);
      if (pos + 16 + size > raw.size()) {
        return false;
      }
      s.data.assign(raw.begin() + pos + 16, raw.begin() + pos + 16 + size);
      const bool end = std::memcmp(s.tag.data(), "\0DNE", 4) == 0;
      sections_.push_back(std::move(s));
      if (end) {
        break;
      }
      pos += 16 + ((size + 15) & ~size_t(15));
    }
    for (const char* tag : {"STR", "SHAP", "CTRL", "SHPR", "CTPR", "DLGO", "DLG"}) {
      if (!Find(tag)) {
        return false;
      }
    }
    if (Find("STR")->data.empty()) {
      return false;
    }
    return ParseObjects();
  }

  Bytes Build() {
    Bytes shap, ctrl, shpr, ctpr, dlgo, dlg;
    uint32_t total = 0;
    auto emit = [&](const Object& o, uint32_t& shap_off, uint32_t& ctrl_off) {
      shap_off = uint32_t(shap.size());
      ctrl_off = uint32_t(ctrl.size());
      Add32(shap, o.shape_type);
      Add32(shap, uint32_t(shpr.size()));
      shpr.insert(shpr.end(), o.shape.begin(), o.shape.end());
      Add32(ctrl, o.ctrl_type);
      Add32(ctrl, uint32_t(ctpr.size()));
      ctpr.insert(ctpr.end(), o.ctrl.begin(), o.ctrl.end());
      ++total;
    };
    for (const Object& d : dialogs_) {
      uint32_t s = 0, c = 0;
      emit(d, s, c);
      const uint32_t first = uint32_t(dlgo.size());
      for (const Object& o : d.objects) {
        uint32_t os = 0, oc = 0;
        emit(o, os, oc);
        Add32(dlgo, o.name);
        Add32(dlgo, os);
        Add32(dlgo, oc);
        for (uint32_t w : o.rest) Add32(dlgo, w);
      }
      Add32(dlg, d.name);
      Add32(dlg, s);
      Add32(dlg, c);
      for (int i = 0; i < 5; ++i) Add32(dlg, d.rest[i]);
      Add32(dlg, uint32_t(d.objects.size()));
      Add32(dlg, first);
      for (size_t i = 5; i < d.rest.size(); ++i) Add32(dlg, d.rest[i]);
    }
    const uint32_t dialog_count = uint32_t(dialogs_.size());
    Set("SHAP", std::move(shap), total);
    Set("CTRL", std::move(ctrl), total);
    Set("SHPR", std::move(shpr), Find("SHPR")->count);
    Set("CTPR", std::move(ctpr), Find("CTPR")->count);
    Set("DLGO", std::move(dlgo), total - dialog_count);
    Set("DLG", std::move(dlg), dialog_count);

    Bytes out = header_;
    for (Section& s : sections_) {
      PadTo16(s.data);  // the size field counts the padding
      out.insert(out.end(), s.tag.begin(), s.tag.end());
      Add32(out, uint32_t(s.data.size()));
      Add32(out, s.count);
      Add32(out, s.pad);
      out.insert(out.end(), s.data.begin(), s.data.end());
    }
    return out;
  }

  std::u16string String(uint32_t off) const {
    const Bytes& d = Find("STR")->data;
    std::u16string s;
    for (size_t i = off; i + 1 < d.size(); i += 2) {
      const char16_t c = char16_t((d[i] << 8) | d[i + 1]);
      if (!c) break;
      s.push_back(c);
    }
    return s;
  }

  uint32_t AddString(std::u16string_view text) {
    Section* str = Find("STR");
    const uint32_t off = uint32_t(str->data.size());
    for (char16_t c : text) {
      str->data.push_back(uint8_t(c >> 8));
      str->data.push_back(uint8_t(c));
    }
    str->data.push_back(0);
    str->data.push_back(0);
    str->count++;
    return off;
  }

  std::vector<Object>& Dialogs() { return dialogs_; }

  // The layout's animation sections drive how a screen appears (the System
  // menu fades in, row by row). A scenario (SCDL) lists the objects it
  // animates by name (SCDO), and each has one key (SCDK, 32 bytes). An object
  // that is not listed just appears, so a copied object needs a copy of its
  // original's entry. Adds an entry named `new_name` (a STR offset) to
  // `scenario`, copied from the one named `source`. Returns false if the
  // scenario or the source entry is not there, or is not shaped as expected.
  bool CloneScenarioObject(std::u16string_view scenario, std::u16string_view source, uint32_t new_name) {
    Section* scdl = Find("SCDL");
    Section* scdo = Find("SCDO");
    Section* scdk = Find("SCDK");
    if (!scdl || !scdo || !scdk || scdl->data.size() < size_t(scdl->count) * 16 ||
        scdo->data.size() < size_t(scdo->count) * 16 || scdk->data.size() < size_t(scdk->count) * 32) {
      return false;
    }
    for (uint32_t i = 0; i < scdl->count; ++i) {
      const size_t entry = size_t(i) * 16;
      if (String(Be32(scdl->data, entry)) != scenario) continue;
      const uint32_t objects = Be32(scdl->data, entry + 4), first = Be32(scdl->data, entry + 8) / 16;
      if (uint64_t(first) + objects > scdo->count) return false;
      for (uint32_t j = first; j < first + objects; ++j) {
        const size_t at = size_t(j) * 16;
        if (String(Be32(scdo->data, at)) != source) continue;
        const uint32_t flag = Be32(scdo->data, at + 4), key = Be32(scdo->data, at + 8);
        Bytes copy(scdo->data.begin() + at, scdo->data.begin() + at + 16);
        Put32(copy, 0, new_name);
        if (flag != 0) {
          // One 32-byte key, copied to the end of the key table.
          if (uint64_t(key) + 32 > scdk->data.size()) return false;
          const uint32_t new_key = uint32_t(scdk->data.size());
          scdk->data.insert(scdk->data.end(), scdk->data.begin() + key, scdk->data.begin() + key + 32);
          scdk->count++;
          Put32(copy, 8, new_key);
        }
        // Insert after the scenario's last entry and move the scenarios
        // that follow.
        const size_t end = size_t(first + objects) * 16;
        scdo->data.insert(scdo->data.begin() + end, copy.begin(), copy.end());
        scdo->count++;
        Put32(scdl->data, entry + 4, objects + 1);
        for (uint32_t k = 0; k < scdl->count; ++k) {
          const size_t other = size_t(k) * 16 + 8;
          if (Be32(scdl->data, other) >= end) Put32(scdl->data, other, Be32(scdl->data, other) + 16);
        }
        return true;
      }
      return false;
    }
    return false;
  }

  Object* Dialog(std::u16string_view name) {
    for (Object& d : dialogs_) {
      if (String(d.name) == name) return &d;
    }
    return nullptr;
  }

 private:
  Section* Find(const char* tag) {
    return const_cast<Section*>(std::as_const(*this).Find(tag));
  }
  const Section* Find(const char* tag) const {
    // Tags are stored reversed and NUL-padded at the front: "STR" -> "\0RTS".
    std::array<uint8_t, 4> want{};
    const size_t n = std::strlen(tag);
    for (size_t i = 0; i < n; ++i) want[3 - i] = uint8_t(tag[i]);
    for (const Section& s : sections_) {
      if (s.tag == want) return &s;
    }
    return nullptr;
  }
  void Set(const char* tag, Bytes data, uint32_t count) {
    Section* s = Find(tag);
    s->data = std::move(data);
    s->count = count;
  }

  bool ParseObjects() {
    const Section& shap = *Find("SHAP");
    const Section& ctrl = *Find("CTRL");
    const Section& shpr = *Find("SHPR");
    const Section& ctpr = *Find("CTPR");
    const Section& dlgo = *Find("DLGO");
    const Section& dlg = *Find("DLG");
    if (shap.data.size() < size_t(shap.count) * 8 || ctrl.data.size() < size_t(ctrl.count) * 8 ||
        dlg.data.size() < size_t(dlg.count) * 64) {
      return false;
    }
    // A parameter block runs to the start of the next one.
    auto lengths = [](const Section& index, const Section& params) {
      std::vector<uint32_t> starts;
      for (uint32_t i = 0; i < index.count; ++i) starts.push_back(Be32(index.data, i * 8 + 4));
      starts.push_back(uint32_t(params.data.size()));
      std::sort(starts.begin(), starts.end());
      starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
      std::map<uint32_t, uint32_t> len;
      for (size_t i = 0; i + 1 < starts.size(); ++i) len[starts[i]] = starts[i + 1] - starts[i];
      return len;
    };
    const auto shape_len = lengths(shap, shpr), ctrl_len = lengths(ctrl, ctpr);
    auto fill = [&](Object& o, uint32_t shap_off, uint32_t ctrl_off) {
      if (shap_off + 8 > shap.count * 8 || ctrl_off + 8 > ctrl.count * 8) return false;
      o.shape_type = Be32(shap.data, shap_off);
      const uint32_t sp = Be32(shap.data, shap_off + 4);
      o.ctrl_type = Be32(ctrl.data, ctrl_off);
      const uint32_t cp = Be32(ctrl.data, ctrl_off + 4);
      const auto sl = shape_len.find(sp), cl = ctrl_len.find(cp);
      if (sl == shape_len.end() || cl == ctrl_len.end()) return false;
      o.shape.assign(shpr.data.begin() + sp, shpr.data.begin() + sp + sl->second);
      o.ctrl.assign(ctpr.data.begin() + cp, ctpr.data.begin() + cp + cl->second);
      return true;
    };
    for (uint32_t i = 0; i < dlg.count; ++i) {
      const size_t base = size_t(i) * 64;
      Object d;
      d.name = Be32(dlg.data, base);
      for (int w = 3; w < 8; ++w) d.rest.push_back(Be32(dlg.data, base + w * 4));
      for (int w = 10; w < 16; ++w) d.rest.push_back(Be32(dlg.data, base + w * 4));
      if (!fill(d, Be32(dlg.data, base + 4), Be32(dlg.data, base + 8))) return false;
      const uint32_t count = Be32(dlg.data, base + 32), first = Be32(dlg.data, base + 36);
      if (uint64_t(first) + uint64_t(count) * 32 > dlgo.data.size()) return false;
      for (uint32_t j = 0; j < count; ++j) {
        const size_t ob = first + size_t(j) * 32;
        Object o;
        o.name = Be32(dlgo.data, ob);
        for (int w = 3; w < 8; ++w) o.rest.push_back(Be32(dlgo.data, ob + w * 4));
        if (!fill(o, Be32(dlgo.data, ob + 4), Be32(dlgo.data, ob + 8))) return false;
        d.objects.push_back(std::move(o));
      }
      dialogs_.push_back(std::move(d));
    }
    return true;
  }

  Bytes header_;
  std::vector<Section> sections_;
  std::vector<Object> dialogs_;
};

// Where a block of an Xbox 360 texture (tiled) is stored.
uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t width, uint32_t log2_bpp) {
  width = (width + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (width >> 5)) << (log2_bpp + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bpp;
  const uint32_t off = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((off & ~0x1FFu) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F);
}

// ---------------------------------------------------------------------------
// System menu changes
// ---------------------------------------------------------------------------

class SystemMenu {
 public:
  static constexpr const char16_t* kBacking = u"黒_非選択ボタン";

  SystemMenu(Layout& layout, Object& dialog) : layout_(layout), dialog_(dialog) {}

  // Checks the dialog is the one we know and measures the row spacing.
  bool Init() {
    const int exit = Find(u"@SysBtnExit"), settings = Find(u"@SysBtnOpt");
    if (exit < 0 || settings < 0 || Find(u"SysTxExit") < 0 || Find(kBacking) < 0) return false;
    if (dialog_.objects[exit].ctrl.size() < 4 || Be32(dialog_.objects[exit].ctrl, 0) != 0x232E) return false;
    if (!IsMessageLabel(Find(u"SysTxExit"))) return false;
    row_height_ = uint16_t(Top(exit) - Top(settings));
    return row_height_ > 0 && row_height_ < 200;
  }

  // Moves the QUIT GAME row down by `rows`.
  void MoveExitRow(int rows) {
    for (const char16_t* name : {u"@SysBtnExit", u"SysTxExit", kBacking}) MoveDown(dialog_.objects[Find(name)], rows);
  }

  // Adds a copy of the QUIT GAME row `rows` rows away from it (negative =
  // above), with its own names, control id and text.
  bool CopyExitRow(int rows, const char16_t* button_name, const char16_t* text_name, const char16_t* backing_name,
                   uint32_t new_id, std::u16string_view text) {
    const uint32_t text_offset = layout_.AddString(text);
    struct Copy {
      int source;
      const char16_t* name;
    };
    Copy copies[] = {{Find(u"@SysBtnExit"), button_name}, {Find(u"SysTxExit"), text_name}, {Find(kBacking), backing_name}};
    const int button = copies[0].source, label = copies[1].source;
    // Insert each copy right after its original, last one first so the
    // earlier indices stay valid.
    std::sort(std::begin(copies), std::end(copies), [](const Copy& a, const Copy& b) { return a.source > b.source; });
    for (const Copy& copy : copies) {
      Object o = dialog_.objects[copy.source];
      const std::u16string source_name = layout_.String(o.name);
      o.name = layout_.AddString(copy.name);
      MoveDown(o, rows);
      if (copy.source == label) {
        MakeLiteral(o, text_offset);
      } else if (copy.source == button) {
        Put32(o.ctrl, 0, new_id);
      }
      // Make the copy appear with the rest of the screen. (An object the
      // opening animation does not list is simply there from the start, so a
      // missing entry is not an error.)
      if (!(REXCVAR_GET(acfa_menu_test) & 16)) layout_.CloneScenarioObject(u"Start_@MenuSystem_xbox", source_name, o.name);
      dialog_.objects.insert(dialog_.objects.begin() + copy.source + 1, std::move(o));
    }
    return true;
  }

  // Adds the row that opens the game's own import of Armored Core 4's data.
  // The disc has everything for it but the button: the script answers it
  // ("@SysBtnImportCnvData", 0x2350, which it also greys out), and the row's
  // picture is a dialog of this file ("Importdata_ps3", IMPORT DATA; the
  // PlayStation 3 menu shows it). The button is a copy of DELETE GAME's,
  // which draws its row the same way, put right after it.
  bool AddImportRow() {
    const int source = Find(u"@SysBtnDel");
    int picture = -1;
    for (size_t i = 0; i < layout_.Dialogs().size(); ++i) {
      if (layout_.String(layout_.Dialogs()[i].name) == u"Importdata_ps3") picture = int(i);
    }
    if (source < 0 || picture < 0) return false;
    Object o = dialog_.objects[source];
    if (o.shape.size() < 10 || o.ctrl.size() < 4 || Be32(o.ctrl, 0) != 0x232A) return false;
    o.name = layout_.AddString(u"@SysBtnImportCnvData");
    Put16(o.shape, 8, uint16_t(picture));
    Put32(o.ctrl, 0, kImportButtonId);
    layout_.CloneScenarioObject(u"Start_@MenuSystem_xbox", u"@SysBtnDel", o.name);
    dialog_.objects.insert(dialog_.objects.begin() + source + 1, std::move(o));
    return true;
  }

  // Stacks the rows from SAVE GAME's place down, `pitch` apart. A row is one
  // or more objects, the button first; the others keep their place in it.
  bool Stack(const std::vector<std::vector<const char16_t*>>& rows, int pitch) {
    const int first = Find(u"@SysBtnSave");
    if (first < 0) return false;
    int top = Top(first);
    for (const auto& row : rows) {
      const int button = Find(row.front());
      if (button < 0) return false;
      const int by = top - Top(button);
      for (const char16_t* name : row) {
        const int at = Find(name);
        if (at < 0) return false;
        Bytes& shape = dialog_.objects[at].shape;
        Put16(shape, 2, uint16_t(Be16(shape, 2) + by));
        Put16(shape, 6, uint16_t(Be16(shape, 6) + by));
      }
      top += pitch;
    }
    return true;
  }

  // Replaces the QUIT GAME label's text.
  bool RelabelExit(std::u16string_view text) {
    const int label = Find(u"SysTxExit");
    if (label < 0 || !IsMessageLabel(label)) return false;
    MakeLiteral(dialog_.objects[label], layout_.AddString(text));
    return true;
  }

 private:
  static constexpr uint32_t kImportButtonId = 0x2350;

  int Find(std::u16string_view name) const {
    for (size_t i = 0; i < dialog_.objects.size(); ++i) {
      if (layout_.String(dialog_.objects[i].name) == name) return int(i);
    }
    return -1;
  }
  // Shapes start with their rectangle: x1, y1, x2, y2.
  uint16_t Top(int index) const { return Be16(dialog_.objects[index].shape, 2); }
  void MoveDown(Object& o, int rows) const {
    Put16(o.shape, 2, uint16_t(Be16(o.shape, 2) + rows * row_height_));
    Put16(o.shape, 6, uint16_t(Be16(o.shape, 6) + rows * row_height_));
  }
  // A text shape is 28 common bytes, then either "1, message id" (36 bytes,
  // kind byte 1: the text comes from the game's message table) or a string
  // offset (32 bytes, kind byte 0: the text is in this file).
  bool IsMessageLabel(int index) const {
    const Bytes& shape = dialog_.objects[index].shape;
    return shape.size() == 36 && shape[0x17] == 1;
  }
  static void MakeLiteral(Object& o, uint32_t text_offset) {
    o.shape[0x17] = 0;
    o.shape.resize(32);
    Put32(o.shape, 28, text_offset);
  }

  Layout& layout_;
  Object& dialog_;
  uint16_t row_height_ = 0;
};

// The System menu becomes:
//   SAVE GAME, LOAD GAME, DELETE GAME, IMPORT DATA (the game's, see
//   AddImportRow), GAME SETTINGS, VIDEO OPTIONS (new), KEYBOARD / MOUSE (new),
//   NETWORK (new), QUIT TO TITLE (was QUIT GAME), QUIT TO DESKTOP (new)
// Ten rows do not fit at the game's spacing (54), so they stand as close as
// the ACSIS menu's (47).
// `video` is false if the port's settings screens are not there to open.
bool PatchSystemMenu(Layout& layout, bool video) {
  Object* dialog = layout.Dialog(u"@MenuSystem_xbox");
  if (!dialog) return false;
  SystemMenu menu(layout, *dialog);
  if (!menu.Init()) return false;
  if (video) {
    menu.MoveExitRow(3);
    if (!menu.CopyExitRow(-3, u"@SysBtnVideo", u"SysTxVideo", u"黒_非選択ボタンV", kAcfaVideoOptionsButtonId,
                          u"VIDEO OPTIONS") ||
        !menu.CopyExitRow(-2, u"@SysBtnInput", u"SysTxInput", u"黒_非選択ボタンI", kAcfaInputOptionsButtonId,
                          u"KEYBOARD / MOUSE") ||
        !menu.CopyExitRow(-1, u"@SysBtnNet", u"SysTxNet", u"黒_非選択ボタンN", kAcfaNetworkButtonId, u"NETWORK")) {
      return false;
    }
  }
  if (!menu.CopyExitRow(1, u"@SysBtnDesktop", u"SysTxDesktop", u"黒_非選択ボタンD", kAcfaQuitToDesktopButtonId,
                        u"QUIT TO DESKTOP") ||
      !menu.RelabelExit(u"QUIT TO TITLE") || !menu.AddImportRow()) {
    return false;
  }
  std::vector<std::vector<const char16_t*>> rows = {
      {u"@SysBtnSave"}, {u"@SysBtnLoad"}, {u"@SysBtnDel"}, {u"@SysBtnImportCnvData"}, {u"@SysBtnOpt"}};
  if (video) {
    rows.push_back({u"@SysBtnVideo", u"SysTxVideo", u"黒_非選択ボタンV"});
    rows.push_back({u"@SysBtnInput", u"SysTxInput", u"黒_非選択ボタンI"});
    rows.push_back({u"@SysBtnNet", u"SysTxNet", u"黒_非選択ボタンN"});
  }
  rows.push_back({u"@SysBtnExit", u"SysTxExit", SystemMenu::kBacking});
  rows.push_back({u"@SysBtnDesktop", u"SysTxDesktop", u"黒_非選択ボタンD"});
  return menu.Stack(rows, 47);
}

// SAVE GAME, LOAD GAME and DELETE GAME share one dialog ("SaveLoad" in
// MenuSystem.drb) whose top right corner shows two key hints: "Icon_0" /
// "Text_0" (KEY GUIDE) and "Icon_1" / "Text_1": the X button and CHANGE
// STORAGE (menu texts 0x5AA and 0x5AB). A PC has one place for saves (X there
// only reads the list again), so that hint is emptied: both become texts of
// this file, with nothing in them.
bool HideStorageHint(Layout& layout) {
  Object* dialog = layout.Dialog(u"SaveLoad");
  if (!dialog) return false;
  const uint32_t empty = layout.AddString(u"");
  int done = 0;
  for (Object& o : dialog->objects) {
    const std::u16string name = layout.String(o.name);
    if (name != u"Icon_1" && name != u"Text_1") continue;
    if (o.shape.size() != 36 || o.shape[0x17] != 1) return false;
    const uint32_t message = Be32(o.shape, 32);
    if (message != 0x5AA && message != 0x5AB) return false;
    o.shape[0x17] = 0;
    o.shape.resize(32);
    Put32(o.shape, 28, empty);
    ++done;
  }
  return done == 2;
}

// GAME SETTINGS ("@GameSettingDlg_xbox") has two buttons under its sliders,
// CHANGE DESIGN DATA STORAGE and CHANGE PAINT DATA STORAGE, which open the
// console's storage device selector. A PC has one place for its data, so
// they go, with their texts and the dark panel behind them, and OK and
// DEFAULT move up to where they were. Called after the dialogs that are made
// as copies of this one.
bool RemoveStorageButtons(Layout& layout) {
  Object* dialog = layout.Dialog(u"@GameSettingDlg_xbox");
  if (!dialog) return false;
  constexpr uint32_t kAuto = 0x96;
  constexpr int kUp = 176;  // CHANGE DESIGN DATA STORAGE's top (412) to OK's (588)
  int gone = 0, moved = 0;
  auto& objects = dialog->objects;
  objects.erase(std::remove_if(objects.begin(), objects.end(),
                               [&](const Object& o) {
                                 const std::u16string name = layout.String(o.name);
                                 for (const char16_t* n : {u"TxChgDesignStore", u"TxChgPaintStore", u"@BtnDesignStore",
                                                           u"@BtnPaintStore", u"Disable_DESIGN_Strorage",
                                                           u"Disable_PAINT_Strorage", u"黒_非選択ボタン1"}) {
                                   if (name == n) {
                                     ++gone;
                                     return true;
                                   }
                                 }
                                 return false;
                               }),
                objects.end());
  for (Object& o : objects) {
    const std::u16string name = layout.String(o.name);
    if (name != u"TxOK" && name != u"TxDefault" && name != u"@BtnOK" && name != u"@BtnDefault" && name != u"黒_非選択ボタン" &&
        name != u"@Focus") {
      continue;
    }
    if (o.shape.size() < 8 || Be16(o.shape, 2) < kUp) return false;
    Put16(o.shape, 2, uint16_t(Be16(o.shape, 2) - kUp));
    Put16(o.shape, 6, uint16_t(Be16(o.shape, 6) - kUp));
    // (DEFAULT's "up" was CHANGE PAINT DATA STORAGE by id.)
    if (name == u"@BtnDefault" && o.ctrl.size() >= 12) Put32(o.ctrl, 8, kAuto);
    ++moved;
  }
  return gone == 7 && moved == 6;
}

// The question PAINT and DESIGN ask when there is no data yet
// ("MessageBox_Storage" in MenuSystem.drb) has three buttons; the middle one,
// STORAGE DEVICE SELECTION, opens the console's selector. It goes, and the
// two that are left stand side by side in the middle of the box.
bool RemoveStorageChoice(Layout& layout) {
  Object* dialog = layout.Dialog(u"MessageBox_Storage");
  if (!dialog) return false;
  int gone = 0, moved = 0;
  auto& objects = dialog->objects;
  objects.erase(std::remove_if(objects.begin(), objects.end(),
                               [&](const Object& o) {
                                 const std::u16string name = layout.String(o.name);
                                 if (name != u"Button1" && name != u"ButtonText1") return false;
                                 ++gone;
                                 return true;
                               }),
                objects.end());
  for (Object& o : objects) {
    const std::u16string name = layout.String(o.name);
    const bool first = name == u"Button0" || name == u"ButtonText0", last = name == u"Button2" || name == u"ButtonText2";
    if (!first && !last) continue;
    if (o.shape.size() < 8) return false;
    const uint16_t width = uint16_t(Be16(o.shape, 4) - Be16(o.shape, 0));
    const uint16_t left = first ? uint16_t(462 - 18 - width) : uint16_t(462 + 18);  // the box is 924 wide
    Put16(o.shape, 0, left);
    Put16(o.shape, 4, uint16_t(left + width));
    ++moved;
  }
  return gone == 2 && moved == 4;
}

// ONLINE's two lists of rooms, CUSTOM MATCH's ("SessionListItem" in Match.drb)
// and PARTNERSHIP's ("MissionListItem" in Cooperation.drb): a row gets one more
// text, "Ping", between the host's name and the line before the next column.
// It is a copy of the row's number of pilots, and acfa_online.cpp fills it in.
struct PingPlace {
  const char* file;
  const char16_t* row;
  uint16_t left, right;
};
constexpr PingPlace kPingPlaces[] = {{"Match.drb", u"SessionListItem", 696, 784}, {"Cooperation.drb", u"MissionListItem", 714, 802}};
bool AddPingText(Layout& layout, const PingPlace& place) {
  Object* row = layout.Dialog(place.row);
  if (!row) return false;
  for (size_t i = 0; i < row->objects.size(); ++i) {
    if (layout.String(row->objects[i].name) != u"MemberNum") continue;
    Object ping = row->objects[i];
    if (ping.shape.size() != 32 || ping.shape[0x17] != 2) return false;  // (2: a text the game fills in; the last word is how long it may be)
    ping.name = layout.AddString(u"Ping");
    Put16(ping.shape, 0, place.left);
    Put16(ping.shape, 4, place.right);
    row->objects.insert(row->objects.begin() + i + 1, std::move(ping));
    return true;
  }
  return false;
}

// The key hints in a screen's top right corner come from
// lang\<language>\system\skeyguide.bin in boot.bnd: per screen, pairs of
// strings (a letter the button font draws as a button, and the hint's text).
// Four screens (the title menu, the save lists, OPTION's REGULATIONS) have the
// X button with CHANGE STORAGE DEVICE. Both strings are written over with
// spaces, which keeps every other string where it was; the hints to their
// right (KEY GUIDE) stay in place.
int BlankStorageKeyHint(Bytes& data) {
  int done = 0;
  for (std::u16string_view text : {u"CHANGE STORAGE DEVICE", u"CHANGER PERIPH. DE STOCKAGE", u"CAMBIAR DISPOSITIVO"}) {
    Bytes pattern = {0x00, 0x68, 0x00, 0x00};  // "h", the X button
    for (char16_t c : text) {
      pattern.push_back(uint8_t(c >> 8));
      pattern.push_back(uint8_t(c));
    }
    pattern.push_back(0);
    pattern.push_back(0);
    auto at = data.begin();
    while ((at = std::search(at, data.end(), pattern.begin(), pattern.end())) != data.end()) {
      at[1] = 0x20;
      for (size_t i = 0; i < text.size(); ++i) at[4 + i * 2 + 1] = 0x20, at[4 + i * 2] = 0;
      at += pattern.size();
      ++done;
    }
  }
  return done;
}

// ---------------------------------------------------------------------------
// VIDEO OPTIONS dialog
// ---------------------------------------------------------------------------

// Adds a "@VideoOptionDlg" dialog: a copy of the GAME SETTINGS dialog
// ("@GameSettingDlg_xbox": slider rows, two storage buttons, OK, DEFAULT, a
// help line) in which the slider rows are replaced by one row per video
// setting. A row is the game's own row frame (a button, which draws the two
// arrows as well), a name on the left and a value text between the arrows. The
// script in acfa_scripts.cpp opens the dialog and fills in the values.
bool AddVideoDialog(Layout& layout) {
  const Object* source = layout.Dialog(u"@GameSettingDlg_xbox");
  if (!source) return false;
  Object dialog = *source;
  dialog.name = layout.AddString(u"@VideoOptionDlg");
  // A dialog's header names its opening animation: the scenario's number in
  // the high half of this word and 0x8000 + the number in the low half
  // (0xFFFFFFFF = none). The copy must not keep the original's, which lists
  // objects by name that the copy no longer has (the game crashed on that).
  if (dialog.rest.size() < 8) return false;
  dialog.rest[7] = 0xFFFFFFFFu;

  // The row frame: the game's ("GameSettingボタン": a border, the two arrows
  // and the slider's track) without the track, as a dialog of its own.
  const Object* frame_source = layout.Dialog(u"GameSettingボタン");
  if (!frame_source) return false;
  Object frame = *frame_source;
  frame.name = layout.AddString(u"VidRowFrame");
  frame.objects.erase(std::remove_if(frame.objects.begin(), frame.objects.end(),
                                     [&](const Object& o) { return layout.String(o.name) == u"BGMFrame"; }),
                      frame.objects.end());
  if (frame.objects.size() + 1 != frame_source->objects.size()) return false;
  // (dialogs refer to each other by position, so new ones go at the end)
  const uint16_t frame_index = uint16_t(layout.Dialogs().size());
  layout.Dialogs().push_back(std::move(frame));

  auto find = [&](std::u16string_view name) -> Object* {
    for (Object& o : dialog.objects) {
      if (layout.String(o.name) == name) return &o;
    }
    return nullptr;
  };
  // The parts of the first slider row (BRIGHTNESS) that a video row is made of.
  const Object* row_button = find(u"@BtnBright");
  const Object* row_label = find(u"TxBright");
  const Object* row_min = find(u"TxBrightLow");  // "MIN", left of the slider: the value text's style
  Object* ok = find(u"@BtnOK");
  Object* fallback = find(u"@BtnDefault");
  Object* help = find(u"@SysTxHelp");
  Object* title = find(u"GAME SETTING");
  Object* divider = find(u"仕切り");
  const Object* plain = find(u"SYSTEM");  // any object with a "Static" control
  if (!row_button || !row_label || !row_min || !ok || !fallback || !help || !title || !divider || !plain) return false;
  auto is_message_text = [](const Object& o) { return o.shape.size() == 36 && o.shape[0x17] == 1; };
  if (row_button->ctrl.size() < 24 || ok->ctrl.size() < 24 || fallback->ctrl.size() < 24 ||
      row_button->shape.size() < 8 || !is_message_text(*row_label) || !is_message_text(*row_min) ||
      !is_message_text(*title) || help->shape.size() != 32 || divider->shape.size() < 8) {
    return false;
  }
  const Object button_t = *row_button, label_t = *row_label, value_t = *row_min;
  const int row_top = Be16(button_t.shape, 2);

  // The title under SYSTEM: set by the script, which shows several pages in
  // this dialog (text kind 2: filled in at run time, of at most the given
  // number of characters, as the game's own "@SysTxLinks" is).
  title->name = layout.AddString(u"@VidTitle");
  title->shape[0x17] = 2;
  title->shape.resize(32);
  Put32(title->shape, 28, 0x40);

  // The help line: the game's fills itself in from the highlighted control's
  // id, which knows nothing of our rows; make it a plain text the script sets.
  help->name = layout.AddString(u"@VidHelp");
  help->ctrl_type = plain->ctrl_type;
  help->ctrl = plain->ctrl;

  // OK and DEFAULT get ids of their own and new neighbours.
  // (Up from OK is left to the game, 0x96: a page may not use every row, and
  // it then finds the lowest one that is there.)
  const uint32_t first_row = kAcfaMenuRowButtonBase;
  constexpr uint32_t kAuto = 0x96;
  ok->name = layout.AddString(u"@VidBtnOK");
  Put32(ok->ctrl, 0, kAcfaMenuOkButtonId);
  Put32(ok->ctrl, 8, kAuto);                        // up
  Put32(ok->ctrl, 12, first_row);                   // down
  Put32(ok->ctrl, 16, kAcfaMenuDefaultButtonId);    // left
  Put32(ok->ctrl, 20, kAuto);                       // right
  fallback->name = layout.AddString(u"@VidBtnDefault");
  Put32(fallback->ctrl, 0, kAcfaMenuDefaultButtonId);
  Put32(fallback->ctrl, 8, kAuto);
  Put32(fallback->ctrl, 12, first_row);
  Put32(fallback->ctrl, 16, kAuto);
  Put32(fallback->ctrl, 20, kAcfaMenuOkButtonId);

  // Everything that belongs to the sliders and the storage buttons goes.
  auto gone = [&](const Object& o) {
    const std::u16string name = layout.String(o.name);
    for (const char16_t* prefix : {u"TxBright", u"TxBgm", u"TxSe", u"TxVoice", u"TxVib", u"TxChg", u"@Sld", u"@BtnBright",
                                   u"@BtnBgm", u"@BtnSe", u"@BtnVoice", u"@BtnVibration", u"@BtnDesignStore",
                                   u"@BtnPaintStore", u"Disable_", u"黒_非選択ボタン1"}) {
      if (name.rfind(prefix, 0) == 0) return true;
    }
    return false;
  };
  dialog.objects.erase(std::remove_if(dialog.objects.begin(), dialog.objects.end(), gone), dialog.objects.end());
  divider = find(u"仕切り");  // (the objects moved)

  // The rows: eleven fit between the title and the OK button at 41 pixels a row.
  constexpr int kFirstTop = 110, kPitch = 41;
  auto move_to = [](Object& o, int dy) {
    Put16(o.shape, 2, uint16_t(Be16(o.shape, 2) + dy));
    Put16(o.shape, 6, uint16_t(Be16(o.shape, 6) + dy));
  };
  std::vector<Object> rows;
  for (int i = 0; i < kAcfaMenuRowCount; ++i) {
    const int dy = kFirstTop + i * kPitch - row_top;
    const std::u16string n(1, char16_t(u'0' + i / 10));
    const std::u16string index = (i >= 10 ? n : std::u16string()) + char16_t(u'0' + i % 10);

    // The row's name, set by the script like the value.
    Object label = label_t;
    label.name = layout.AddString(u"@VidTx" + index);
    move_to(label, dy);
    Put16(label.shape, 4, 440);  // wide enough for PERFORMANCE OVERLAY
    label.shape[0x17] = 2;
    label.shape.resize(32);
    Put32(label.shape, 28, 0x40);
    rows.push_back(std::move(label));

    // The value: between the row frame's arrows, set by the script (text kind
    // 2, as the game's own "@SysTxLinks" is: a text filled in at run time, of
    // at most the given number of characters).
    Object value = value_t;
    value.name = layout.AddString(u"@VidVal" + index);
    move_to(value, dy);
    Put16(value.shape, 0, 500);
    Put16(value.shape, 4, 1030);
    value.shape[0x17] = 2;
    value.shape.resize(32);
    Put32(value.shape, 28, 0x40);
    rows.push_back(std::move(value));
  }
  // Buttons after the texts, as in the game's dialog.
  for (int i = 0; i < kAcfaMenuRowCount; ++i) {
    const std::u16string n(1, char16_t(u'0' + i / 10));
    const std::u16string index = (i >= 10 ? n : std::u16string()) + char16_t(u'0' + i % 10);
    Object button = button_t;
    button.name = layout.AddString(u"@VidBtn" + index);
    move_to(button, kFirstTop + i * kPitch - row_top);
    Put16(button.shape, 8, frame_index);  // a "Dialog" shape: which dialog it draws
    Put32(button.ctrl, 0, kAcfaMenuRowButtonBase + uint32_t(i));
    // A slider row's button does not report A to the screen's script (byte
    // 24 of its control block is 0; OK's and the System menu's buttons have
    // 1). Ours must: A opens KEY CONFIGURATION and starts choosing a key.
    if (button.ctrl.size() > 24) button.ctrl[24] = 1;
    Put32(button.ctrl, 8, i == 0 ? kAcfaMenuOkButtonId : kAuto);  // up (the first row wraps to OK)
    Put32(button.ctrl, 12, kAuto);                                // down
    rows.push_back(std::move(button));
  }
  dialog.objects.insert(dialog.objects.begin(), std::make_move_iterator(rows.begin()),
                        std::make_move_iterator(rows.end()));
  divider = find(u"仕切り");
  move_to(*divider, kFirstTop + kAcfaMenuRowCount * kPitch + 6 - int(Be16(divider->shape, 2)));

  layout.Dialogs().push_back(std::move(dialog));
  return true;
}

bool Fail(const std::string& why) {
  REXLOG_WARN("[acfa] menu: System menu not patched ({}); the added rows will be missing.", why);
  return false;
}

std::string Upper(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// Bump when the patch changes, so an older patched copy in the cache is rebuilt.
constexpr char kStamp[] = "acfa-system-menu-patch 12";

std::filesystem::path g_game_root;

// The scene scripts (bind\scene.bnd) with VIDEO OPTIONS added to the System
// menu's. Returns false if nothing was written.
bool InstallScripts(const std::filesystem::path& game_root, const std::filesystem::path& title_cache,
                    std::vector<AcfaFileRedirect>& redirects) {
  std::error_code ec;
  const auto archive = game_root / "bind" / "scene.bnd";
  const auto dest = title_cache / "patched" / "scene.bnd";
  const auto raw = ReadFile(archive);
  FaBnd bnd;
  if (!raw || !bnd.Parse(&*raw)) return Fail(fmt::format("{} is not an archive this port knows", archive.string()));
  const int index = bnd.Find("SystemSetting\\MenuSysSelectScene.lua");
  const auto source = index < 0 ? std::nullopt : bnd.Data(uint32_t(index));
  if (!source) return Fail("no System menu script in scene.bnd");
  std::string script(source->begin(), source->end());
  const int test = REXCVAR_GET(acfa_menu_test);
  if (!(test & 1) && !AcfaPatchSystemMenuScript(script, !(test & 4), !(test & 8))) {
    return Fail("the System menu script is not the one this port knows");
  }
  // (The archive is small, so it is simply built again at each launch and
  // written only if it differs.)
  // The script goes in uncompressed. (In a zlib wrapper of stored blocks, which
  // is all this file can write and which the menu archive's layout is read
  // from without trouble, the game crashed when the System menu loaded: an
  // access violation on a loader thread, at an address that changed with the
  // script's text.)
  Bytes patched = bnd.WithFile(uint32_t(index), Bytes(script.begin(), script.end()), true);
  // ASSEMBLE and SHOP: the pointer's picks (acfa_scripts.cpp). (128: left as they are)
  for (const char* name : {"Assemble\\AssembleScene.lua", "Assemble\\ShopScene.lua"}) {
    if (test & 128) break;
    FaBnd again;
    const Bytes so_far = patched;
    if (!again.Parse(&so_far)) break;
    const int at = again.Find(name);
    const auto text = at < 0 ? std::nullopt : again.Data(uint32_t(at));
    if (!text) {
      REXLOG_WARN("[acfa] menu: no {} in scene.bnd; the mouse will not select parts there", name);
      continue;
    }
    std::string lua(text->begin(), text->end());
    if (!AcfaPatchAssembleScript(lua)) {
      REXLOG_WARN("[acfa] menu: {} is not the script this port knows; the mouse will not select parts there", name);
      continue;
    }
    patched = again.WithFile(uint32_t(at), Bytes(lua.begin(), lua.end()), true);
  }
  // PAINT's COLORING: the pointer's picks in the strip of parts. EDIT COLOR: its picks among a colour set's colours.
  for (int which = 0; which < 2 && !(test & 128); ++which) {
    FaBnd again;
    const Bytes so_far = patched;
    const char* name = which == 0 ? "Paint\\ColoringScene.lua" : "Paint\\EditColor\\EditColorScene.lua";
    const int at = again.Parse(&so_far) ? again.Find(name) : -1;
    const auto text = at < 0 ? std::nullopt : again.Data(uint32_t(at));
    std::string lua = text ? std::string(text->begin(), text->end()) : std::string();
    if (!text || !(which == 0 ? AcfaPatchColoringScript(lua) : AcfaPatchEditColorScript(lua))) {
      REXLOG_WARN("[acfa] menu: {} is not the script this port knows; the mouse will do less in PAINT", name);
    } else {
      patched = again.WithFile(uint32_t(at), Bytes(lua.begin(), lua.end()), true);
    }
  }
  if (auto old = ReadFile(dest); !old || *old != patched) {
    std::filesystem::create_directories(dest.parent_path(), ec);
    if (!WriteFile(dest, patched)) return Fail(fmt::format("could not write {}", dest.string()));
    REXLOG_INFO("[acfa] menu: wrote {} (the System menu's script with VIDEO OPTIONS)", dest.string());
  }
  if (!(test & 32)) redirects.push_back({"game:\\bind\\scene.bnd", dest});  // (32: the game reads its own)
  return true;
}

}  // namespace

void AcfaSetGameRoot(const std::filesystem::path& game_root) { g_game_root = game_root; }

std::vector<AcfaFileRedirect> AcfaInstallSystemMenuPatch(const std::filesystem::path& game_root,
                                                         const std::filesystem::path& title_cache,
                                                         bool* video_options_out) {
  g_game_root = game_root;
  std::error_code ec;
  std::vector<AcfaFileRedirect> redirects;
  // VIDEO OPTIONS needs its script; without it the menu does not get the row.
  const bool video_options = InstallScripts(game_root, title_cache, redirects);
  bool video_in_some_menu = false;
  for (const char* language : {"us", "fr", "es"}) {
    const auto archive = game_root / "bind" / "lang" / language / "menu.bnd";
    if (!std::filesystem::is_regular_file(archive, ec)) continue;
    if (REXCVAR_GET(acfa_menu_test) & 64) continue;  // (64: the game reads its own menu archives)
    const auto dest_dir = title_cache / "patched" / "lang" / language;
    const auto dest = dest_dir / "menu.bnd";
    const auto stamp_file = dest_dir / "menu.bnd.acfapatch";
    const std::string guest = std::string("game:\\bind\\lang\\") + language + "\\menu.bnd";

    // Already done by an earlier launch? The stamp names the patch, whether
    // VIDEO OPTIONS is in it, and the sizes of the game's file and of ours.
    const uintmax_t source_size = std::filesystem::file_size(archive, ec);
    const std::string want = fmt::format("{} video={} test={} source={} ", kStamp, video_options ? 1 : 0,
                                         REXCVAR_GET(acfa_menu_test), source_size);
    if (auto stamp = ReadFile(stamp_file)) {
      const std::string text(stamp->begin(), stamp->end());
      if (text.rfind(want, 0) == 0 && std::filesystem::is_regular_file(dest, ec) &&
          text == want + fmt::format("patched={}", std::filesystem::file_size(dest, ec))) {
        redirects.push_back({guest, dest});
        video_in_some_menu = video_in_some_menu || video_options;
        continue;
      }
    }

    const auto raw = ReadFile(archive);
    FaBnd bnd;
    if (!raw || !bnd.Parse(&*raw)) {
      Fail(fmt::format("{} is not an archive this port knows", archive.string()));
      continue;
    }
    const int drb = bnd.Find("SystemSetting.drb");
    if (drb < 0) {
      Fail(fmt::format("no SystemSetting layout in {}", archive.string()));
      continue;
    }
    const auto layout_raw = bnd.Data(uint32_t(drb));
    Layout layout;
    if (!layout_raw || !layout.Parse(*layout_raw)) {
      Fail(fmt::format("the SystemSetting layout in {} could not be read", archive.string()));
      continue;
    }
    if (!PatchSystemMenu(layout, video_options) || (video_options && !(REXCVAR_GET(acfa_menu_test) & 2) && !AddVideoDialog(layout))) {
      Fail(fmt::format("the System menu in {} is not laid out as expected", archive.string()));
      continue;
    }
    if (!RemoveStorageButtons(layout)) {
      REXLOG_WARN("[acfa] menu: GAME SETTINGS in {} is not laid out as expected; its storage buttons stay", archive.string());
    }
    Bytes patched = bnd.WithFile(uint32_t(drb), layout.Build());
    for (const PingPlace& place : kPingPlaces) {
      FaBnd again;
      const Bytes so_far = patched;
      const int at = again.Parse(&so_far) ? again.Find(place.file) : -1;
      const auto rows_raw = at < 0 ? std::nullopt : again.Data(uint32_t(at));
      Layout rows;
      if (!rows_raw || !rows.Parse(*rows_raw) || !AddPingText(rows, place)) {
        REXLOG_WARN("[acfa] menu: {} in {} is not the layout this port knows; its list of rooms will not show the hosts' pings", place.file, archive.string());
        continue;
      }
      patched = again.WithFile(uint32_t(at), rows.Build());
    }
    std::filesystem::create_directories(dest_dir, ec);
    const std::string stamp = want + fmt::format("patched={}", patched.size());
    if (!WriteFile(dest, patched) || !WriteFile(stamp_file, Bytes(stamp.begin(), stamp.end()))) {
      Fail(fmt::format("could not write {}", dest.string()));
      continue;
    }
    REXLOG_INFO("[acfa] menu: wrote {} (the System menu with the added rows)", dest.string());
    redirects.push_back({guest, dest});
    video_in_some_menu = video_in_some_menu || video_options;
  }
  // The save list's dialog (and the other dialogs that are always loaded) come from bind\boot.bnd, which holds
  // lang\<language>\menu\menusystem.drb for each language: its CHANGE STORAGE hint is emptied there. The
  // archive is small (3 MB), so it is built again at each launch and written only if it differs.
  if (!(REXCVAR_GET(acfa_menu_test) & 256)) {  // (256: the game reads its own boot.bnd)
    const auto boot_file = game_root / "bind" / "boot.bnd";
    const auto boot_dest = title_cache / "patched" / "boot.bnd";
    if (const auto boot_raw = ReadFile(boot_file)) {
      Bytes boot = *boot_raw;
      int changed = 0;
      for (const char* language : {"us", "fr", "es"}) {
        FaBnd archive;
        const Bytes so_far = boot;
        const std::string name = std::string("lang\\") + language + "\\menu\\menusystem.drb";
        const int at = archive.Parse(&so_far) ? archive.Find(name) : -1;
        const auto drb_raw = at < 0 ? std::nullopt : archive.Data(uint32_t(at));
        Layout save_layout;
        if (!drb_raw || !save_layout.Parse(*drb_raw) || !HideStorageHint(save_layout) || !RemoveStorageChoice(save_layout)) {
          REXLOG_WARN("[acfa] menu: {} in boot.bnd is not the layout this port knows; its CHANGE STORAGE hint stays", name);
          continue;
        }
        // (Stored uncompressed, as the scripts are: with the layout in a zlib wrapper of stored blocks, which
        // is all this file can write, the game crashed at start-up, an access violation while loading.)
        boot = archive.WithFile(uint32_t(at), save_layout.Build(), true);
        ++changed;
        // The key hints (see BlankStorageKeyHint).
        FaBnd with_layout;
        const Bytes layout_done = boot;
        const std::string hints_name = std::string("lang\\") + language + "\\system\\skeyguide.bin";
        const int hints_at = with_layout.Parse(&layout_done) ? with_layout.Find(hints_name) : -1;
        auto hints = hints_at < 0 ? std::nullopt : with_layout.Data(uint32_t(hints_at));
        if (!hints || BlankStorageKeyHint(*hints) != 4) {
          REXLOG_WARN("[acfa] menu: {} in boot.bnd is not the table this port knows; its CHANGE STORAGE DEVICE hints stay", hints_name);
        } else {
          boot = with_layout.WithFile(uint32_t(hints_at), *hints, true);
        }
      }
      if (changed) {
        if (auto old = ReadFile(boot_dest); !old || *old != boot) {
          std::filesystem::create_directories(boot_dest.parent_path(), ec);
          if (WriteFile(boot_dest, boot)) {
            REXLOG_INFO("[acfa] menu: wrote {} (the save list without the CHANGE STORAGE hint)", boot_dest.string());
          } else {
            changed = 0;
          }
        }
        if (changed) redirects.push_back({"game:\\bind\\boot.bnd", boot_dest});
      }
    }
  }
  if (video_options_out) *video_options_out = video_in_some_menu;
  return redirects;
}

// ---------------------------------------------------------------------------
// The game's text font
// ---------------------------------------------------------------------------
//
// bind\boot.bnd holds Font\<name>\<name>.ccm (the glyph table) and
// Font\<name>\<name>_t.bnd (an archive of the font's texture pages, 256 pixels
// wide, DXT5). The pages are stacked into one picture, top to bottom, and the
// glyphs' coordinates are moved to match.
bool AcfaLoadGameFont(const std::string& name, AcfaFontData& out) {
  if (g_game_root.empty()) return false;
  const auto boot_raw = ReadFile(g_game_root / "bind" / "boot.bnd");
  FaBnd boot;
  if (!boot_raw || !boot.Parse(&*boot_raw)) return false;
  const int ccm_i = boot.Find("\\" + name + ".ccm"), tex_i = boot.Find("\\" + name + "_t.bnd");
  if (ccm_i < 0 || tex_i < 0) return false;
  const auto ccm_opt = boot.Data(uint32_t(ccm_i));
  const auto tex_raw = boot.Data(uint32_t(tex_i));
  FaBnd tex;
  if (!ccm_opt || !tex_raw || !tex.Parse(&*tex_raw)) return false;
  const Bytes& ccm = *ccm_opt;
  if (ccm.size() < 0x80) return false;
  // the glyph table: header {version, size, cell height (u16), ..., count (u16 at 0x12)}, then (first, last, index) triples from 0x20, then
  // the records (4 floats u0 v0 u1 v1, bearing, width, advance, texture page) from 0x80
  const int cell = (ccm[8] << 8) | ccm[9];
  const uint32_t count = (uint32_t(ccm[0x12]) << 8) | ccm[0x13];
  std::vector<uint32_t> codes;
  for (size_t pos = 0x20; codes.size() < count && pos + 12 <= 0x80; pos += 12)
    for (uint32_t cp = Be32(ccm, pos); cp <= Be32(ccm, pos + 4) && codes.size() < count; ++cp) codes.push_back(cp);
  if (codes.size() != count || 0x80 + size_t(24) * count > ccm.size()) return false;

  // the texture pages, in the archive's order; the glyphs are white, so only the alpha blocks are needed
  std::vector<Bytes> pages;
  for (uint32_t i = 0; i < tex.count(); ++i) {
    const std::string file = tex.Name(i);
    if (file.size() < 4 || Upper(file.substr(file.size() - 4)) != ".XPR") continue;
    auto page = tex.Data(i);
    if (!page) return false;
    pages.push_back(std::move(*page));
  }
  if (pages.empty()) return false;
  int w = 0, h = 0;
  for (size_t n = 0; n < pages.size(); ++n) {
    const Bytes& xpr = pages[n];
    if (xpr.size() < 0x60 || Be32(xpr, 12) < 1) return false;
    const uint32_t desc = Be32(xpr, 16 + 4), hdr = Be32(xpr, 4) + 12;
    if (size_t(desc) + 52 > xpr.size()) return false;
    const uint32_t d1 = Be32(xpr, desc + 44), d2 = Be32(xpr, desc + 48);
    if ((d1 & 0x3F) != 0x14) return false;
    const int pw = int(d2 & 0x1FFF) + 1, ph = int((d2 >> 13) & 0x1FFF) + 1;
    if (n == 0) {
      w = pw;
      h = ph;
      out.alpha.assign(size_t(w) * h * pages.size(), 0);
    } else if (pw != w || ph != h) {
      return false;
    }
    const size_t base = size_t(hdr) + ((d1 >> 12) << 12);
    const int wb = w / 4, hb = h / 4;
    if (w % 4 || h % 4 || base + size_t(wb) * hb * 16 > xpr.size()) return false;
    uint8_t* dest = out.alpha.data() + size_t(w) * h * n;
    for (int by = 0; by < hb; ++by) {
      for (int bx = 0; bx < wb; ++bx) {
        const size_t o = base + TiledOffset(uint32_t(bx), uint32_t(by), uint32_t(wb), 4);
        if (o + 16 > xpr.size()) return false;
        uint8_t blk[8];
        for (int i = 0; i < 8; i += 2) { blk[i] = xpr[o + i + 1]; blk[i + 1] = xpr[o + i]; }  // 16-bit byte swap
        uint64_t bits = 0;
        for (int i = 0; i < 6; ++i) bits |= uint64_t(blk[2 + i]) << (8 * i);
        int pal[8];
        pal[0] = blk[0];
        pal[1] = blk[1];
        if (blk[0] > blk[1]) { for (int i = 1; i < 7; ++i) pal[i + 1] = ((7 - i) * blk[0] + i * blk[1]) / 7; }
        else { for (int i = 1; i < 5; ++i) pal[i + 1] = ((5 - i) * blk[0] + i * blk[1]) / 5; pal[6] = 0; pal[7] = 255; }
        for (int i = 0; i < 16; ++i)
          dest[size_t(by * 4 + (i >> 2)) * w + bx * 4 + (i & 3)] = uint8_t(pal[(bits >> (3 * i)) & 7]);
      }
    }
  }
  const float page_count = float(pages.size());
  out.w = w;
  out.h = h * int(pages.size());
  out.cell = cell;
  out.glyphs.clear();
  for (uint32_t i = 0; i < count; ++i) {
    const size_t r = 0x80 + size_t(24) * i;
    auto f = [&](size_t off) { uint32_t v = Be32(ccm, r + off); float x; std::memcpy(&x, &v, 4); return x; };
    const uint32_t page = Be16(ccm, r + 22);
    if (page >= pages.size()) continue;
    AcfaFontGlyph g;
    g.cp = codes[i];
    g.u0 = f(0); g.u1 = f(8);
    g.v0 = (f(4) + float(page)) / page_count;
    g.v1 = (f(12) + float(page)) / page_count;
    g.bearing = int16_t(Be16(ccm, r + 16));
    g.width = Be16(ccm, r + 18);
    g.advance = Be16(ccm, r + 20);
    out.glyphs.push_back(g);
  }
  return !out.glyphs.empty();
}
