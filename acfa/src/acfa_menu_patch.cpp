// Armored Core For Answer - System menu additions.
//
// The System menu (SAVE GAME ... QUIT GAME) is laid out by a .drb file inside
// a three-part bundle. Each row is plain data: a background, an invisible
// button carrying a control id, a text label and a small decoration. This
// file adds one more row, QUIT TO DESKTOP, by copying the QUIT GAME row one
// row lower, giving the copy its own id and label, and stretching the frames
// around the list. The button press is answered in acfa_hooks.cpp.
//
// File formats (all big-endian), as worked out with tools/drb_patch.py,
// tools/menu_bundle.py and tools/bnd3.py:
//
//   Bundle part (name.000, .001, ...): a BND3 archive with one zlib entry.
//     Part .000's payload is an index: 0x50-byte header (first word = file
//     count), then per file 0x50 bytes: name[0x40], part number, offset in
//     16-byte blocks, size in blocks, size in bytes. Other parts' payloads
//     hold the files' bytes.
//
//   Layout (.drb): "\0BRD" + 12 bytes, then sections: reversed 4-byte tag,
//     size, count, 0, data. Sizes are padded to 16 bytes and count the
//     padding. STR holds NUL-terminated UTF-16BE strings referenced by
//     offset. DLG (64 bytes each) lists dialogs; DLGO (32 bytes each) lists
//     their objects. SHAP / CTRL hold one (type name, parameter offset) pair
//     per dialog and per object, in dialog order: the dialog's entry, then its
//     objects'. SHPR / CTPR hold the parameter blocks in that same order.
//     Because everything runs in parallel, adding an object means rebuilding
//     all of these tables.

#include "acfa_menu_patch.h"

#include <algorithm>
#include <functional>
#include <array>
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

#include <rex/logging.h>

#include "acfa_hooks.h"
#include "acfa_control_menu.h"
#include "acfa_keys_menu.h"
#include "acfa_video_menu.h"

namespace {

using Bytes = std::vector<uint8_t>;

constexpr char kBundleFolder[] = "bind/us/lang/us/menu";
// Bump when the patch changes, so an older patched copy in the cache is rebuilt.
constexpr char kStamp[] = "acfa-system-menu-patch 29";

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
// One-entry BND3 archive
// ---------------------------------------------------------------------------

struct Bnd3 {
  Bytes header;      // first 0x20 bytes, kept as they are
  uint32_t id = 0;
  std::string name;
  Bytes payload;     // decompressed
};

std::optional<Bnd3> ReadBnd3(const Bytes& raw) {
  if (raw.size() < 0x38 || std::memcmp(raw.data(), "BND3", 4) != 0 || Be32(raw, 0x10) != 1) {
    return std::nullopt;
  }
  Bnd3 bnd;
  bnd.header.assign(raw.begin(), raw.begin() + 0x20);
  const uint8_t flags = raw[0x20];
  const uint32_t stored = Be32(raw, 0x24), offset = Be32(raw, 0x28), name_off = Be32(raw, 0x30),
                 size = Be32(raw, 0x34);
  bnd.id = Be32(raw, 0x2C);
  if (flags != 0xC0 || name_off >= raw.size() || uint64_t(offset) + stored > raw.size()) {
    return std::nullopt;
  }
  bnd.name = reinterpret_cast<const char*>(raw.data() + name_off);
  auto payload = ZlibInflate(raw.data() + offset, stored, size);
  if (!payload) {
    return std::nullopt;
  }
  bnd.payload = std::move(*payload);
  return bnd;
}

Bytes WriteBnd3(const Bnd3& bnd) {
  const Bytes stored = ZlibStore(bnd.payload);
  const uint32_t name_off = 0x38;
  const uint32_t data_off = uint32_t((name_off + bnd.name.size() + 1 + 15) & ~size_t(15));
  Bytes out = bnd.header;
  out.resize(data_off, 0);
  out[0x20] = 0xC0;
  Put32(out, 0x24, uint32_t(stored.size()));
  Put32(out, 0x28, data_off);
  Put32(out, 0x2C, bnd.id);
  Put32(out, 0x30, name_off);
  Put32(out, 0x34, uint32_t(bnd.payload.size()));
  std::memcpy(out.data() + name_off, bnd.name.c_str(), bnd.name.size() + 1);
  out.insert(out.end(), stored.begin(), stored.end());
  PadTo16(out);
  return out;
}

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
    // Only the localised (UTF-16BE) layouts are handled.
    if (Find("STR")->data.empty() || Find("STR")->data[0] != 0) {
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

// ---------------------------------------------------------------------------
// System menu changes
// ---------------------------------------------------------------------------

// A System menu row is four objects: a background, an invisible button that
// carries the control id, a text label and a small decoration under it.
struct Row {
  const char16_t* background;
  const char16_t* button;
  const char16_t* label;
  const char16_t* decoration;
};

class SystemMenu {
 public:
  SystemMenu(Layout& layout, Object& dialog) : layout_(layout), dialog_(dialog) {}

  // Checks the dialog is the one we know: the three frames around the list
  // and evenly spaced rows.
  bool Init() {
    for (const char16_t* name : {u"ベース黒", u"ベース黒1", u"formspr1"}) {
      const int i = Find(name);
      if (i < 0 || dialog_.objects[i].shape.size() < 8) return false;
    }
    const int upper = Find(u"Sound"), lower = Find(u"Regulation");
    if (upper < 0 || lower < 0) return false;
    row_height_ = uint16_t(Top(lower) - Top(upper));
    return row_height_ > 0 && row_height_ < 200;
  }

  // Adds a row directly below `source`, as a copy of it with its own names,
  // control id and label. Rows further down move one row lower and the
  // frames around the list grow by one row.
  bool InsertRowBelow(const Row& source, const Row& names, uint32_t expected_id, uint32_t new_id,
                      std::u16string_view text) {
    const int background = Find(source.background), button = Find(source.button),
              label = Find(source.label), decoration = Find(source.decoration);
    for (int i : {background, button, label, decoration}) {
      if (i < 0 || dialog_.objects[i].shape.size() < 8) return false;
    }
    if (!IsMessageLabel(label) || dialog_.objects[button].ctrl.size() < 4 ||
        Be32(dialog_.objects[button].ctrl, 0) != expected_id) {
      return false;
    }

    // Everything in the list's column that starts at or below the next row.
    const int frame = Find(u"ベース黒");
    const uint16_t left = Be16(dialog_.objects[frame].shape, 0),
                   right = Be16(dialog_.objects[frame].shape, 4);
    // A row's label starts a few pixels above its button and its decoration
    // sits just below it, so draw the line a little above the next button.
    const uint16_t next_row = uint16_t(Top(button) + row_height_ - 8);
    for (Object& o : dialog_.objects) {
      if (o.shape.size() < 8) continue;
      const uint16_t x1 = Be16(o.shape, 0), y1 = Be16(o.shape, 2), x2 = Be16(o.shape, 4);
      if (x1 >= left && x2 <= right && y1 >= next_row) MoveDown(o);
    }
    for (const char16_t* name : {u"ベース黒", u"ベース黒1", u"formspr1"}) {
      Bytes& shape = dialog_.objects[Find(name)].shape;
      Put16(shape, 6, uint16_t(Be16(shape, 6) + row_height_));
    }

    const uint32_t text_offset = layout_.AddString(text);
    struct Copy {
      int source;
      const char16_t* name;
    };
    // Insert each copy right after its original, last one first so the
    // earlier indices stay valid.
    Copy copies[] = {{background, names.background},
                     {button, names.button},
                     {label, names.label},
                     {decoration, names.decoration}};
    std::sort(std::begin(copies), std::end(copies),
              [](const Copy& a, const Copy& b) { return a.source > b.source; });
    for (const Copy& copy : copies) {
      Object o = dialog_.objects[copy.source];
      o.name = layout_.AddString(copy.name);
      MoveDown(o);
      if (copy.source == label) {
        MakeLiteral(o, text_offset);
      } else if (copy.source == button) {
        Put32(o.ctrl, 0, new_id);
      }
      // Make the copy fade in with the rest of the screen (the button has no
      // animation of its own).
      if (copy.source != button) {
        const std::u16string source_name = layout_.String(dialog_.objects[copy.source].name);
        if (!layout_.CloneScenarioObject(u"Start_SystemSelect", source_name, o.name)) return false;
      }
      dialog_.objects.insert(dialog_.objects.begin() + copy.source + 1, std::move(o));
    }
    return true;
  }

  // Replaces a label's text.
  bool Relabel(const char16_t* label_name, std::u16string_view text) {
    const int label = Find(label_name);
    if (label < 0 || !IsMessageLabel(label)) return false;
    MakeLiteral(dialog_.objects[label], layout_.AddString(text));
    return true;
  }

 private:
  int Find(std::u16string_view name) const {
    for (size_t i = 0; i < dialog_.objects.size(); ++i) {
      if (layout_.String(dialog_.objects[i].name) == name) return int(i);
    }
    return -1;
  }
  // Shapes start with their rectangle: x1, y1, x2, y2.
  uint16_t Top(int index) const { return Be16(dialog_.objects[index].shape, 2); }
  void MoveDown(Object& o) const {
    Put16(o.shape, 2, uint16_t(Be16(o.shape, 2) + row_height_));
    Put16(o.shape, 6, uint16_t(Be16(o.shape, 6) + row_height_));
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
//   SAVE GAME, LOAD GAME, DELETE GAME, CONTROL OPTIONS, GAME OPTIONS,
//   VIDEO OPTIONS (new), REGULATIONS, QUIT TO TITLE (was QUIT GAME),
//   QUIT TO DESKTOP (new)
bool PatchSystemMenu(Layout& layout) {
  Object* dialog = layout.Dialog(u"SystemSelect");
  if (!dialog) {
    return false;
  }
  SystemMenu menu(layout, *dialog);
  if (!menu.Init()) {
    return false;
  }
  // In the layout the GAME OPTIONS row's button is named "Sound" (id 0x232C)
  // and the QUIT GAME row's is "Exit" (id 0x232E).
  const Row game_options = {u"formspr6", u"Sound", u"obj8", u"piece13"};
  const Row quit_game = {u"formspr10", u"Exit", u"obj12", u"piece17"};
  return menu.InsertRowBelow(game_options, {u"formspr12", u"Video", u"obj41", u"piece19"}, 0x232C,
                             kAcfaVideoOptionsButtonId, u"VIDEO OPTIONS") &&
         menu.InsertRowBelow(quit_game, {u"formspr11", u"Desktop", u"obj40", u"piece18"}, 0x232E,
                             kAcfaQuitToDesktopButtonId, u"QUIT TO DESKTOP") &&
         menu.Relabel(u"obj12", u"QUIT TO TITLE");
}

// ---------------------------------------------------------------------------
// VIDEO OPTIONS dialog
// ---------------------------------------------------------------------------

// Adds a "VideoOption" dialog: a copy of the Regulations dialog, whose single
// selector row (background, button, label, two arrows, value text) is repeated
// once per video setting, with the description box below pushed down to make
// room. acfa_video_menu.cpp creates the dialog object and drives it.
bool AddVideoDialog(Layout& layout) {
  const Object* source = layout.Dialog(u"Regulation");
  if (!source) {
    return false;
  }
  Object dialog = *source;
  dialog.name = layout.AddString(u"VideoOption");

  auto name_of = [&](const Object& o) { return layout.String(o.name); };
  auto is_message_text = [](const Object& o) { return o.shape.size() == 36 && o.shape[0x17] == 1; };
  auto make_literal = [&](Object& o, std::u16string_view text) {
    o.shape[0x17] = 0;
    o.shape.resize(32);
    Put32(o.shape, 28, layout.AddString(text));
  };
  auto move = [](Object& o, int by, bool top_only) {
    Put16(o.shape, 2, uint16_t(int(Be16(o.shape, 2)) + by));
    if (!top_only) Put16(o.shape, 6, uint16_t(int(Be16(o.shape, 6)) + by));
  };

  // The six objects that make up the selector row, by name.
  static constexpr const char16_t* kRowParts[] = {u"formspr7", u"REGULATION", u"obj1",
                                                  u"piece21",  u"piece22",    u"name"};
  auto row_part = [&](const Object& o) {
    const std::u16string name = name_of(o);
    for (const char16_t* part : kRowParts) {
      if (name == part) return true;
    }
    return false;
  };

  // The original row is 38 pixels tall with its top at y = 182 and the
  // description box starts at y = 243. Rows are packed 38 pixels apart (touching) from
  // y = 158, and the description box follows them.
  constexpr int kRowPitch = 38, kOriginalRowTop = 182, kFirstRowTop = 158, kOriginalBoxTop = 243;
  // The box's bottom edge moves down too, to just above the OK button.
  constexpr int kButtonShift = 34 + 38 * (kAcfaVideoRowCount - 10);  // OK / DEFAULT and their frames move down too
  constexpr int kBoxBottomShift = 59 + kButtonShift;
  const int box_shift = kFirstRowTop + kRowPitch * kAcfaVideoRowCount + 8 - kOriginalBoxTop;
  int found = 0;
  std::vector<Object> objects;
  for (const Object& original : dialog.objects) {
    if (original.shape.size() < 8) {
      return false;
    }
    const std::u16string name = name_of(original);
    if (!row_part(original)) {
      Object o = original;
      if (name == u"obj5") {  // the dialog's title
        if (!is_message_text(o)) return false;
        make_literal(o, u"VIDEO OPTIONS");
        ++found;
      } else if (name == u"OK" || name == u"DEFAULT" || name == u"formspr10" || name == u"formspr1" ||
                 name == u"obj10" || name == u"obj12" || name == u"piece17" || name == u"piece19") {
        move(o, kButtonShift, /*top_only=*/false);
      } else if (name == u"object1" || name == u"Comment") {  // description frame and text
        move(o, box_shift, /*top_only=*/true);
        Put16(o.shape, 6, uint16_t(int(Be16(o.shape, 6)) + kBoxBottomShift));
        ++found;
      }
      objects.push_back(std::move(o));
      continue;
    }
    ++found;
    for (int row = 0; row < kAcfaVideoRowCount; ++row) {
      Object o = original;
      move(o, kFirstRowTop - kOriginalRowTop + kRowPitch * row, /*top_only=*/false);
      if (name == u"REGULATION") {
        if (o.ctrl.size() < 4 || Be32(o.ctrl, 0) != 0x232D) return false;
        Put32(o.ctrl, 0, kAcfaVideoRowButtonBase + uint32_t(row));
      } else if (name == u"obj1") {
        if (!is_message_text(o)) return false;
        make_literal(o, kAcfaVideoRowLabels[row]);
      } else if (name == u"name") {
        // The value text is looked up by name at run time: "value0", ...
        std::u16string value_name = u"value";
        value_name.push_back(char16_t(u'0' + row));
        o.name = layout.AddString(value_name);
      }
      if (row > 0 && name != u"name") {
        std::u16string copy_name = name + u"_";
        copy_name.push_back(char16_t(u'0' + row));
        o.name = layout.AddString(copy_name);
      }
      objects.push_back(std::move(o));
    }
  }
  // Six row parts, the title, and the two description objects.
  if (found != 9) {
    return false;
  }
  dialog.objects = std::move(objects);
  layout.Dialogs().push_back(std::move(dialog));
  return true;
}

// CONTROL OPTIONS ("GameOption" in the layout): two rows, INPUT DEVICE (a copy
// of the WEAPON AUTO-SWITCH selector) and MOUSE SENSITIVITY (a copy of the
// VIBRATION slider), below WEAPON AUTO-SWITCH. Each copy is moved down and
// given a new button id; the OK and DEFAULT buttons move down to make room
// and their up links point at the new last row. acfa_control_menu.cpp sets
// the values and handles left and right.
bool AddControlRows(Layout& layout) {
  Object* dialog = layout.Dialog(u"GameOption");
  if (!dialog) {
    return false;
  }
  std::vector<Object>& objects = dialog->objects;
  auto find = [&](std::u16string_view name) {
    for (size_t i = 0; i < objects.size(); ++i) {
      if (layout.String(objects[i].name) == name) return int(i);
    }
    return -1;
  };
  auto move = [](Object& o, int by) {
    if (o.shape.size() < 8) return;
    Put16(o.shape, 2, uint16_t(int(Be16(o.shape, 2)) + by));
    Put16(o.shape, 6, uint16_t(int(Be16(o.shape, 6)) + by));
  };

  // OK and DEFAULT, their frames, labels and decorations, down by 14.
  constexpr int kButtonShift = 14;
  for (const char16_t* name : {u"OK", u"DEFAULT", u"formspr10", u"formspr12", u"obj10", u"obj12", u"piece17", u"piece19"}) {
    const int i = find(name);
    if (i < 0) return false;
    move(objects[i], kButtonShift);
  }
  // Their up links (word 2 of the button's parameters) were the last row,
  // WEAPON AUTO-SWITCH (0x2336).
  for (const char16_t* name : {u"OK", u"DEFAULT"}) {
    Object& o = objects[find(name)];
    if (o.ctrl.size() < 12 || Be32(o.ctrl, 8) != 0x2336) return false;
    Put32(o.ctrl, 8, kAcfaControlRowButtonBase + kAcfaControlRowCount - 1);
  }

  struct Part {
    const char16_t* source;
    const char16_t* suffix;
  };
  // INPUT DEVICE copies the WEAPON AUTO-SWITCH selector row.
  static constexpr Part kSelectorParts[] = {{u"formspr6", u"Frame"},        {u"AutoWeapon", u"Button"},
                                            {u"AutoWeaponOnOff", u"Value"}, {u"obj9", u"Label"},
                                            {u"piece10", u"Left"},          {u"piece13", u"Right"},
                                            {u"piece7", u"Deco"}};
  // MOUSE SENSITIVITY copies the VIBRATION slider row.
  static constexpr Part kSliderParts[] = {{u"formspr2", u"Frame"},          {u"VOICE", u"Button"},
                                          {u"obj2", u"Min"},                {u"obj3", u"Max"},
                                          {u"Vibration_Bar", u"Bar"},       {u"Vibration_Frame", u"BarFrame"},
                                          {u"obj13", u"Label"},             {u"piece2", u"Left"},
                                          {u"piece1", u"Right"},            {u"piece14", u"Deco"}};
  static constexpr const char16_t* kPrefix[kAcfaControlRowCount] = {u"InputDevice", u"MouseSens"};
  static constexpr int kTops[kAcfaControlRowCount] = {532, 578};
  static constexpr int kSourceTops[kAcfaControlRowCount] = {479, 282};  // WEAPON AUTO-SWITCH, VIBRATION
  const int template_button = find(u"AutoWeapon");
  if (template_button < 0 || Be16(objects[template_button].shape, 2) != kSourceTops[0]) return false;
  const int slider_button = find(u"VOICE");
  if (slider_button < 0 || Be16(objects[slider_button].shape, 2) != kSourceTops[1]) return false;

  for (int row = 0; row < kAcfaControlRowCount; ++row) {
    const Part* parts = row == 0 ? kSelectorParts : kSliderParts;
    const size_t count = row == 0 ? std::size(kSelectorParts) : std::size(kSliderParts);
    for (size_t p = 0; p < count; ++p) {
      const Part& part = parts[p];
      const int at = find(part.source);
      if (at < 0) return false;
      Object o = objects[at];
      const std::u16string source_name = layout.String(o.name);
      const std::u16string name = std::u16string(kPrefix[row]) + part.suffix;
      o.name = layout.AddString(name);
      move(o, kTops[row] - kSourceTops[row]);
      if (std::u16string_view(part.suffix) == u"Button") {
        if (o.ctrl.size() < 4) return false;
        Put32(o.ctrl, 0, kAcfaControlRowButtonBase + uint32_t(row));
      } else if (std::u16string_view(part.suffix) == u"Label") {
        // A message-table text (36 bytes, flag set) becomes a literal with our
        // wording; a literal already (32 bytes) just points at our string.
        if (o.shape.size() == 36 && o.shape[0x17] == 1) {
          o.shape[0x17] = 0;
          o.shape.resize(32);
        } else if (o.shape.size() != 32) {
          return false;
        }
        Put32(o.shape, 28, layout.AddString(kAcfaControlRowLabels[row]));
      }
      if (std::u16string_view(part.suffix) != u"Button") {
        // Fade in with the rest of the screen; a missing entry only means it
        // appears at once.
        layout.CloneScenarioObject(u"Start_GameOption", source_name, o.name);
      }
      objects.insert(objects.begin() + at + 1, std::move(o));
    }
  }

  // A button right of KEY CONFIGURATION that opens KEYBOARD CONFIGURATION: a copy of
  return true;
}

// ---------------------------------------------------------------------------
// KEYBOARD CONFIGURATION: a copy of the game's own KEY CONFIGURATION screen
// ---------------------------------------------------------------------------

// The game's KEY CONFIGURATION dialog ("KeyAssign") is kept whole: title, the
// framed list area, the help box under it, OK and DEFAULT. Its list control and
// the controller picture have nothing to show for a keyboard, so those objects
// are moved off screen (they stay in the dialog so the animations that name
// them keep working). The list is filled with our own rows, built from the
// selector row of the Regulations screen and fitted into the list area, and the
// key group selector (MOVE, CAMERA, ...) is such a row too, in the place of the
// game's "< MOVE >" box.
bool AddKeysDialog(Layout& layout) {
  const Object* source = layout.Dialog(u"KeyAssign");
  const Object* regulation = layout.Dialog(u"Regulation");
  if (!source || !regulation) {
    return false;
  }
  Object dialog = *source;
  dialog.name = layout.AddString(u"KeyboardConfig");

  auto name_of = [&](const Object& o) { return layout.String(o.name); };
  auto make_literal = [&](Object& o, std::u16string_view text) {
    o.shape[0x17] = 0;
    o.shape.resize(32);
    Put32(o.shape, 28, layout.AddString(text));
  };

  // What stays where it is; every other object is hidden.
  static constexpr const char16_t* kKept[] = {u"LineText", u"obj1",    u"obj4",      u"formspr10", u"formspr12",
                                              u"obj15",    u"obj17",   u"piece17",   u"piece19",   u"piece3",
                                              u"OK",       u"DEFAULT", u"Type",      u"obj7",      u"piece20",   u"Cursor",
                                              u"obj3",     u"obj8",    u"object1",   u"object2",   u"object3",
                                              u"Category", u"R_Cursor", u"L_Cursor"};
  auto kept = [&](const std::u16string& name) {
    for (const char16_t* k : kKept) {
      if (name == k) return true;
    }
    return false;
  };
  const Object* static_source = nullptr;  // a plain Static control, for the list
  for (const Object& o : dialog.objects) {
    if (name_of(o) == u"obj4") static_source = &o;
  }
  if (!static_source) return false;
  const uint32_t static_type = static_source->ctrl_type;
  const Bytes static_ctrl = static_source->ctrl;

  int found = 0;
  for (Object& o : dialog.objects) {
    const std::u16string name = name_of(o);
    if (o.shape.size() < 8) return false;
    if (name == u"List") {
      o.ctrl_type = static_type;  // the game's list class is not behind this dialog
      o.ctrl = static_ctrl;
    }
    if (name == u"OK" || name == u"DEFAULT") {
      // The game's list code moves focus up from these two; here the dialog's own link
      // settings (as on the Regulations and VIDEO OPTIONS screens) let Up reach the rows.
      for (const Object& r : regulation->objects) {
        if (layout.String(r.name) == name && r.ctrl.size() == o.ctrl.size() && o.ctrl.size() >= 28) {
          std::copy(r.ctrl.begin() + 4, r.ctrl.begin() + 24, o.ctrl.begin() + 4);
        }
      }
    }
    if (name == u"obj7") {  // the title
      if (o.shape.size() == 36 && o.shape[0x17] == 1) {
        make_literal(o, u"KEYBOARD CONFIGURATION");
      } else if (o.shape.size() == 32) {  // already plain text (the original was renamed first)
        Put32(o.shape, 28, layout.AddString(u"KEYBOARD CONFIGURATION"));
      } else {
        return false;
      }
      ++found;
    }
    if (name == u"Type" || name == u"LineText") ++found;
    if (!kept(name)) {
      Put16(o.shape, 0, uint16_t(int(Be16(o.shape, 0)) + 3000));
      Put16(o.shape, 4, uint16_t(int(Be16(o.shape, 4)) + 3000));
    }
  }
  if (found != 3) return false;

  // The rows: copies of the Regulations selector row.
  static constexpr const char16_t* kRowParts[] = {u"formspr7", u"REGULATION", u"obj1", u"piece21", u"piece22", u"name"};
  auto find_part = [&](std::u16string_view part) -> const Object* {
    for (const Object& o : regulation->objects) {
      if (layout.String(o.name) == part) return &o;
    }
    return nullptr;
  };
  int min_x = 0x7FFF, max_x = 0;
  for (const char16_t* part : kRowParts) {
    const Object* o = find_part(part);
    if (!o || o->shape.size() < 8) return false;
    min_x = std::min<int>(min_x, Be16(o->shape, 0));
    max_x = std::max<int>(max_x, Be16(o->shape, 4));
  }
  const Object* item = layout.Dialog(u"KeyAssignListItem");
  const Object* action_source = nullptr;  // the game's own action name text
  if (item) {
    for (const Object& o : item->objects) {
      if (layout.String(o.name) == u"Action") action_source = &o;
    }
  }
  if (!action_source || action_source->shape.size() != 32) return false;

  constexpr int kOriginalRowTop = 182, kRowHeight = 38;
  constexpr int kListLeft = 106, kListWidth = 581;   // the list area (obj1's frame)
  constexpr int kFirstTop = 210, kPitch = 44;        // inside it
  (void)kRowHeight;
  // Row 0 is the key group (the game's "< MOVE >" box, which is not a row you can focus).
  for (int row = 1; row < kAcfaKeysRowCount; ++row) {
    const int left = kListLeft;
    const int width = kListWidth;
    const int top = kFirstTop + kPitch * (row - 1);
    auto map_x = [&](int x) { return left + (x - min_x) * width / (max_x - min_x); };
    for (const char16_t* part : kRowParts) {
      const Object* src = find_part(part);
      std::u16string part_name = part;
      if (part_name == u"piece21" || part_name == u"piece22") continue;  // no arrows: keys are set with Enter
      Object o = *src;
      const int dy = top - kOriginalRowTop;
      const int x1 = Be16(o.shape, 0), x2 = Be16(o.shape, 4);
      const bool sprite = part_name == u"piece21" || part_name == u"piece22";
      const int nx1 = map_x(x1);
      const int nx2 = sprite ? nx1 + (x2 - x1) : map_x(x2);
      Put16(o.shape, 0, uint16_t(nx1));
      Put16(o.shape, 4, uint16_t(nx2));
      Put16(o.shape, 2, uint16_t(int(Be16(o.shape, 2)) + dy));
      Put16(o.shape, 6, uint16_t(int(Be16(o.shape, 6)) + dy));
      if (part_name == u"REGULATION") {
        if (o.ctrl.size() < 4 || Be32(o.ctrl, 0) != 0x232D) return false;
        Put32(o.ctrl, 0, kAcfaKeysRowButtonBase + uint32_t(row));
      }
      std::u16string new_name = part_name;
      if (part_name == u"obj1") {
        // A label set from code: the same kind of text as the value ("name"), so
        // it can be changed by name, laid out where the Regulations label sits.
        Object label = *action_source;
        Put16(label.shape, 0, uint16_t(left + 12));
        Put16(label.shape, 2, Be16(o.shape, 2) + 3);
        Put16(label.shape, 4, uint16_t(left + 12 + 300));
        Put16(label.shape, 6, Be16(o.shape, 6) - 1);
        o = label;
        new_name = u"KeyLabel";
      } else if (part_name == u"name") {
        new_name = u"KeyValue";
      } else {
        new_name += u"_k";
      }
      new_name.push_back(char16_t(u'0' + row));
      o.name = layout.AddString(new_name);
      dialog.objects.push_back(std::move(o));
    }
  }
  // The right panel lists the controls, one text object per line (a text holds one line).
  for (int line = 0; line < 5; ++line) {
    Object hint = *action_source;
    const int top = 216 + 44 * line;
    Put16(hint.shape, 0, 722);
    Put16(hint.shape, 2, uint16_t(top));
    Put16(hint.shape, 4, 1170);
    Put16(hint.shape, 6, uint16_t(top + 36));
    std::u16string hint_name = u"KeyHint";
    hint_name.push_back(char16_t(u'0' + line));
    hint.name = layout.AddString(hint_name);
    dialog.objects.push_back(std::move(hint));
  }
  // The focus cursor must come after the rows (it is drawn in object order).
  for (size_t i = 0; i < dialog.objects.size(); ++i) {
    if (name_of(dialog.objects[i]) == u"Cursor") {
      Object cursor = std::move(dialog.objects[i]);
      dialog.objects.erase(dialog.objects.begin() + i);
      dialog.objects.push_back(std::move(cursor));
      break;
    }
  }
  layout.Dialogs().push_back(std::move(dialog));
  return true;
}

// A KEYBOARD KEYS button on CONTROL OPTIONS, right of KEY CONFIGURATION: copies
// of that button's frame, button and label.
bool AddKeysButton(Layout& layout) {
  Object* dialog = layout.Dialog(u"GameOption");
  if (!dialog) return false;
  struct Part {
    const char16_t* source;
    const char16_t* copy;
  };
  static constexpr Part kParts[] = {{u"object2", u"KeysFrame"}, {u"KeyAssign", u"KeysButton"}, {u"object3", u"KeysLabel"}};
  constexpr int kDx = 745, kWider = 110;  // right edge at x = 1168, level with the VIBRATION and MOUSE SPEED bars
  for (const Part& part : kParts) {
    int at = -1;
    for (size_t i = 0; i < dialog->objects.size(); ++i) {
      if (layout.String(dialog->objects[i].name) == part.source) at = int(i);
    }
    if (at < 0) return false;
    Object o = dialog->objects[at];
    const std::u16string source_name = layout.String(o.name);
    o.name = layout.AddString(part.copy);
    if (o.shape.size() < 8) return false;
    // KEYBOARD CONFIGURATION is as long as CONTROLLER CONFIGURATION: the button and its frame are as wide
    // as that one, ending at the same right edge as before.
    const std::u16string copy = part.copy;
    const bool wide = copy == u"KeysButton" || copy == u"KeysFrame";
    Put16(o.shape, 0, uint16_t(int(Be16(o.shape, 0)) + kDx - kWider));
    Put16(o.shape, 4, uint16_t(int(Be16(o.shape, 4)) + kDx - (wide ? 0 : kWider)));
    if (copy == u"KeysButton") {
      if (o.ctrl.size() < 4) return false;
      Put32(o.ctrl, 0, kAcfaKeysOpenButtonId);
    } else {
      if (copy == u"KeysLabel") {
        if (o.shape.size() != 36 || o.shape[0x17] != 1) return false;
        o.shape[0x17] = 0;
        o.shape.resize(32);
        Put32(o.shape, 28, layout.AddString(u"KEYBOARD CONFIGURATION"));
      }
      layout.CloneScenarioObject(u"Start_GameOption", source_name, o.name);
    }
    dialog->objects.insert(dialog->objects.begin() + at + 1, std::move(o));
  }
  // The original button reads CONTROLLER CONFIGURATION, to go with KEYBOARD CONFIGURATION. The text
  // is longer, so the button and its frame grow to the right, and the VIEW ONLY tag moves along.
  constexpr int kGrow = 110;
  for (Object& o : dialog->objects) {
    const std::u16string name = layout.String(o.name);
    if (o.shape.size() < 8) continue;
    if (name == u"KeyAssign" || name == u"object2") {
      Put16(o.shape, 4, uint16_t(int(Be16(o.shape, 4)) + kGrow));
    } else if (name == u"ConfirmOnly") {
      Put16(o.shape, 0, uint16_t(int(Be16(o.shape, 0)) + kGrow));
      Put16(o.shape, 4, uint16_t(int(Be16(o.shape, 4)) + kGrow));
    } else if (name == u"object3") {
      if (o.shape.size() != 36 || o.shape[0x17] != 1) return false;
      o.shape[0x17] = 0;
      o.shape.resize(32);
      Put32(o.shape, 28, layout.AddString(u"CONTROLLER CONFIGURATION"));
    }
  }
  // The game's own screen has the same name in its title.
  if (Object* key_assign = layout.Dialog(u"KeyAssign")) {
    for (Object& o : key_assign->objects) {
      if (layout.String(o.name) == u"obj7" && o.shape.size() == 36 && o.shape[0x17] == 1) {
        o.shape[0x17] = 0;
        o.shape.resize(32);
        Put32(o.shape, 28, layout.AddString(u"CONTROLLER CONFIGURATION"));
      }
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// Storage device options
// ---------------------------------------------------------------------------

// The console let a player keep schematic and paint data on a different
// storage device; on a PC there is only the one. GAME OPTIONS has two buttons
// for it (CHANGE SCHEMATIC DATA STORAGE, CHANGE PAINT DATA STORAGE) with
// frames, labels, icons, a separator line and two dimming overlays.
bool RemoveStorageRows(Layout& layout) {
  Object* dialog = layout.Dialog(u"SoundOption");
  if (!dialog) {
    return false;
  }
  static constexpr const char16_t* kParts[] = {
      u"formspr1", u"formspr6", u"OK1",  u"DEFAULT1",
      u"obj8",     u"obj9",     u"piece5", u"piece9",
      u"line",     u"Disable_DESIGN_Strorage", u"Disable_PAINT_Strorage"};
  auto& objects = dialog->objects;
  size_t before = objects.size();
  objects.erase(std::remove_if(objects.begin(), objects.end(),
                               [&](const Object& o) {
                                 const std::u16string name = layout.String(o.name);
                                 for (const char16_t* part : kParts) {
                                   if (name == part) return true;
                                 }
                                 return false;
                               }),
                objects.end());
  if (before - objects.size() != std::size(kParts)) {
    return false;
  }
  // OK and DEFAULT wrap upwards to the last row (word 2 of the button's
  // parameters). That was the paint storage button (0x2342); it is now the
  // third sound row (0x233F).
  int fixed = 0;
  for (Object& o : objects) {
    const std::u16string name = layout.String(o.name);
    if ((name == u"OK" || name == u"DEFAULT") && o.ctrl.size() >= 12 && Be32(o.ctrl, 8) == 0x2342) {
      Put32(o.ctrl, 8, 0x233F);
      ++fixed;
    }
  }
  return fixed == 2;
}

// The SAVE GAME, LOAD GAME and DELETE GAME screens share one dialog,
// "SaveLoad", whose top right corner shows two key hints: a button icon with
// CHANGE STORAGE, and one with KEY GUIDE. The storage hint is two text
// objects (Icon_1 and Text_1) whose message ids are in the layout. They are
// blanked, not removed, because the layout's animation data names them.
bool BlankStorageHint(Layout& layout) {
  Object* dialog = layout.Dialog(u"SaveLoad");
  if (!dialog) {
    return false;
  }
  const uint32_t empty = layout.AddString(u"");
  int blanked = 0;
  for (Object& o : dialog->objects) {
    const std::u16string name = layout.String(o.name);
    if (name != u"Icon_1" && name != u"Text_1") continue;
    // A message-table text has a 36-byte shape with the flag at 0x17 and the
    // message id in the last word (1450 and 1451 here).
    if (o.shape.size() != 36 || o.shape[0x17] != 1 || Be32(o.shape, 32) != (name == u"Icon_1" ? 1450u : 1451u)) {
      return false;
    }
    o.shape[0x17] = 0;
    o.shape.resize(32);
    Put32(o.shape, 28, empty);
    ++blanked;
  }
  return blanked == 2;
}

// ---------------------------------------------------------------------------
// Bundle
// ---------------------------------------------------------------------------

struct BundleFile {
  std::string name;
  uint32_t part = 0;
  Bytes data;
};


// ---- the Xbox Live title picture: "Xbox Live" becomes "ONLINE" ----
// match.xpr holds the MULTIPLAYER screens' pictures as Xbox 360 textures (tiled, 16-bit byte-swapped DXT blocks). The title strip
// "Xbox Live" is the top strip of the 512x128 texture number 9; the atlas number 1 (512x512) already has an "ONLINE" strip drawn in the
// same style. The lettering of that strip is pasted on the title strip's own background, and only the blocks it touches are written
// again, so the rest of the file stays as it is.
uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t width, uint32_t log2_bpp) {
  width = (width + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (width >> 5)) << (log2_bpp + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bpp;
  const uint32_t off = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((off & ~0x1FFu) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (off & 0x3F);
}

struct XprTexture {
  uint32_t width = 0, height = 0, format = 0;
  size_t base = 0;  // file offset of the texels
};

bool FindXprTexture(const Bytes& x, uint32_t index, XprTexture& t) {
  if (x.size() < 32 || std::memcmp(x.data(), "XPR2", 4) != 0) return false;
  const uint32_t count = Be32(x, 12);
  if (index >= count || 16 + size_t(index + 1) * 16 > x.size()) return false;
  if (std::memcmp(x.data() + 16 + size_t(index) * 16, "TX2D", 4) != 0) return false;
  const uint32_t off = Be32(x, 16 + size_t(index) * 16 + 4);
  if (size_t(off) + 52 > x.size()) return false;
  const uint32_t d1 = Be32(x, off + 44), d2 = Be32(x, off + 48);
  t.format = d1 & 0x3F;
  t.width = (d2 & 0x1FFF) + 1;
  t.height = ((d2 >> 13) & 0x1FFF) + 1;
  t.base = size_t(Be32(x, 4)) + 12 + ((d1 >> 12) << 12);
  return t.base + size_t(t.width / 4) * (t.height / 4) * 16 <= x.size();
}

struct Rgb { int r, g, b; };

Rgb Color565(uint16_t v) {
  const int r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
  return {(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)};
}

// The block's file offset (the block is 16 bytes: alpha, then 8 bytes of colours; each 16-bit word is stored byte-swapped).
size_t BlockOffset(const XprTexture& t, uint32_t bx, uint32_t by) { return t.base + TiledOffset(bx, by, t.width / 4, 4); }

Rgb TexelAt(const Bytes& x, const XprTexture& t, uint32_t px, uint32_t py) {
  const size_t o = BlockOffset(t, px / 4, py / 4) + 8;
  uint8_t b[8];
  for (int i = 0; i < 8; i += 2) { b[i] = x[o + i + 1]; b[i + 1] = x[o + i]; }
  const uint16_t c0 = uint16_t(b[0] | (b[1] << 8)), c1 = uint16_t(b[2] | (b[3] << 8));
  const uint32_t bits = b[4] | (b[5] << 8) | (b[6] << 16) | (uint32_t(b[7]) << 24);
  const Rgb p0 = Color565(c0), p1 = Color565(c1);
  Rgb pal[4] = {p0, p1, {0, 0, 0}, {0, 0, 0}};
  if (c0 > c1) {
    pal[2] = {(2 * p0.r + p1.r) / 3, (2 * p0.g + p1.g) / 3, (2 * p0.b + p1.b) / 3};
    pal[3] = {(p0.r + 2 * p1.r) / 3, (p0.g + 2 * p1.g) / 3, (p0.b + 2 * p1.b) / 3};
  } else {
    pal[2] = {(p0.r + p1.r) / 2, (p0.g + p1.g) / 2, (p0.b + p1.b) / 2};
  }
  return pal[(bits >> (2 * ((py % 4) * 4 + (px % 4)))) & 3];
}

// Writes the colour half of a block (the alpha half is left as it is).
void PutColorBlock(Bytes& x, const XprTexture& t, uint32_t bx, uint32_t by, const Rgb (&p)[16]) {
  int lo = 0, hi = 0;
  auto lum = [](const Rgb& c) { return 0.3 * c.r + 0.59 * c.g + 0.11 * c.b; };
  for (int i = 1; i < 16; ++i) {
    if (lum(p[i]) < lum(p[lo])) lo = i;
    if (lum(p[i]) > lum(p[hi])) hi = i;
  }
  auto to565 = [](const Rgb& c) { return uint16_t(((c.r >> 3) << 11) | ((c.g >> 2) << 5) | (c.b >> 3)); };
  uint16_t c0 = to565(p[hi]), c1 = to565(p[lo]);
  if (c0 == c1) { if (c0 > 0) --c1; else c0 = 1; }
  if (c0 < c1) std::swap(c0, c1);
  const Rgb p0 = Color565(c0), p1 = Color565(c1);
  const Rgb pal[4] = {p0, p1, {(2 * p0.r + p1.r) / 3, (2 * p0.g + p1.g) / 3, (2 * p0.b + p1.b) / 3},
                      {(p0.r + 2 * p1.r) / 3, (p0.g + 2 * p1.g) / 3, (p0.b + 2 * p1.b) / 3}};
  uint32_t bits = 0;
  for (int i = 0; i < 16; ++i) {
    int best = 0, best_d = 1 << 30;
    for (int k = 0; k < 4; ++k) {
      const int d = (p[i].r - pal[k].r) * (p[i].r - pal[k].r) + (p[i].g - pal[k].g) * (p[i].g - pal[k].g) + (p[i].b - pal[k].b) * (p[i].b - pal[k].b);
      if (d < best_d) { best_d = d; best = k; }
    }
    bits |= uint32_t(best) << (2 * i);
  }
  const uint8_t b[8] = {uint8_t(c0), uint8_t(c0 >> 8), uint8_t(c1), uint8_t(c1 >> 8), uint8_t(bits), uint8_t(bits >> 8), uint8_t(bits >> 16), uint8_t(bits >> 24)};
  const size_t o = BlockOffset(t, bx, by) + 8;
  for (int i = 0; i < 8; i += 2) { x[o + i] = b[i + 1]; x[o + i + 1] = b[i]; }
}

bool PatchTitleBanner(std::vector<BundleFile>& files) {
  BundleFile* xpr = nullptr;
  for (BundleFile& f : files) {
    if (f.name.size() > 4 && f.name.compare(f.name.size() - 4, 4, ".xpr") == 0) xpr = &f;
  }
  if (!xpr) return false;
  XprTexture title, atlas;
  if (!FindXprTexture(xpr->data, 9, title) || title.width != 512 || title.height != 128 || title.format != 0x14) return false;  // DXT5
  if (!FindXprTexture(xpr->data, 1, atlas) || atlas.width != 512 || atlas.height != 512 || atlas.format != 0x13) return false;   // DXT3
  Bytes& x = xpr->data;
  // Where the old and the new lettering are (watched on the decoded pictures): "Xbox Live" at x 154..329, y 15..43 of the strip;
  // "ONLINE" at x 110..256, y 75..102 of the atlas; clean background rows 10 (strip) and 70 (atlas).
  constexpr int kDx = 58, kDy = -60;  // atlas x + 58, y - 60 = strip position (the two centres line up)
  constexpr int kX0 = 152, kX1 = 336, kY0 = 12, kY1 = 48;
  // Not the picture expected? Leave the file alone.
  auto dark = [](const Rgb& c) { return c.r + c.g + c.b < 180; };
  bool old_text = false, new_text = false;
  for (int y = 16; y < 40 && !old_text; ++y) for (int xx = 160; xx < 320; ++xx) if (dark(TexelAt(x, title, xx, y))) { old_text = true; break; }
  for (int y = 78; y < 100 && !new_text; ++y) for (int xx = 112; xx < 256; ++xx) if (dark(TexelAt(x, atlas, xx, y))) { new_text = true; break; }
  const Rgb ref = TexelAt(x, title, 200, 10);
  if (!old_text || !new_text || ref.r < 150) return false;
  for (int by = kY0 / 4; by < kY1 / 4; ++by) {
    for (int bx = kX0 / 4; bx < kX1 / 4; ++bx) {
      Rgb p[16];
      for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 4; ++i) {
          const int px = bx * 4 + i, py = by * 4 + j;
          const Rgb bg_t = TexelAt(x, title, px, 10);
          const Rgb bg_s = TexelAt(x, atlas, px - kDx, 70), p_s = TexelAt(x, atlas, px - kDx, py - kDy);
          auto mix = [](int bt, int ps, int bs) { return std::clamp(bs ? int(std::lround(double(bt) * ps / bs)) : bt, 0, 255); };
          p[j * 4 + i] = {mix(bg_t.r, p_s.r, bg_s.r), mix(bg_t.g, p_s.g, bg_s.g), mix(bg_t.b, p_s.b, bg_s.b)};
        }
      }
      PutColorBlock(x, title, bx, by, p);
    }
  }
  return true;
}

bool Fail(const char* why) {
  REXLOG_WARN("[acfa] menu: System menu not patched ({}); the added rows will be missing.", why);
  return false;
}

}  // namespace

namespace {

// Patches the layout inside one menu bundle (name.000, .001, ...) and writes
// the result to the cache folder, where the game prefers it to its own copy.
bool InstallBundle(const std::filesystem::path& game_root, const std::filesystem::path& title_cache,
                   const std::string& bundle, const std::function<bool(Layout&)>& patch,
                   const std::function<bool(std::vector<BundleFile>&)>& patch_files = nullptr) {
  std::error_code ec;
  const auto source_dir = game_root / kBundleFolder;
  const auto dest_dir = title_cache / kBundleFolder;
  const auto stamp_file = dest_dir / (bundle + ".acfapatch");
  auto part_name = [&bundle](int part) { return fmt::format("{}.{:03d}", bundle, part); };

  // Already done by an earlier launch? The stamp lists the size of each part
  // written; if a part is missing or has changed (the game rewrites cache
  // files it considers stale), start again.
  if (auto stamp = ReadFile(stamp_file)) {
    const std::string text(stamp->begin(), stamp->end());
    if (text.rfind(kStamp, 0) == 0) {
      bool intact = true;
      int listed = 0;
      size_t pos = std::strlen(kStamp);
      while (pos < text.size()) {
        const size_t end = text.find('\n', pos + 1);
        const std::string line = text.substr(pos + 1, end == std::string::npos ? end : end - pos - 1);
        pos = end;
        const size_t space = line.find(' ');
        if (space == std::string::npos) {
          break;
        }
        const auto file = dest_dir / line.substr(0, space);
        const uintmax_t size = std::filesystem::file_size(file, ec);
        intact = intact && !ec && std::to_string(size) == line.substr(space + 1);
        ++listed;
      }
      if (intact && listed > 0) {
        return true;
      }
    }
  }
  // From here on, anything short of success must leave no bundle in the
  // cache, so the game falls back to its own.
  auto clean = [&] {
    for (int part = 0; part < 8; ++part) std::filesystem::remove(dest_dir / part_name(part), ec);
    std::filesystem::remove(stamp_file, ec);
  };
  clean();

  // Part .000: the index.
  auto raw_index = ReadFile(source_dir / part_name(0));
  if (!raw_index) return Fail("bundle not found in the game folder");
  auto index = ReadBnd3(*raw_index);
  if (!index || index->payload.size() < 0x50) return Fail("unexpected bundle index");
  const uint32_t file_count = Be32(index->payload, 0);
  if (file_count == 0 || file_count > 16 || index->payload.size() < 0x50 + size_t(file_count) * 0x50) {
    return Fail("unexpected bundle index");
  }

  // The parts the index refers to, and the files inside them.
  std::map<uint32_t, Bnd3> parts;
  std::vector<BundleFile> files;
  for (uint32_t i = 0; i < file_count; ++i) {
    const size_t base = 0x50 + size_t(i) * 0x50;
    BundleFile file;
    file.name = std::string(reinterpret_cast<const char*>(index->payload.data() + base),
                            strnlen(reinterpret_cast<const char*>(index->payload.data() + base), 0x40));
    file.part = Be32(index->payload, base + 0x40);
    const uint64_t offset = uint64_t(Be32(index->payload, base + 0x44)) * 16;
    const uint32_t size = Be32(index->payload, base + 0x4C);
    if (file.part > 7) return Fail("unexpected bundle index");
    // Part 0 is the index itself; a small bundle keeps its files after the
    // index in that same part.
    if (file.part != 0 && !parts.count(file.part)) {
      auto raw = ReadFile(source_dir / part_name(int(file.part)));
      if (!raw) return Fail("a bundle part is missing");
      auto part = ReadBnd3(*raw);
      if (!part) return Fail("a bundle part could not be read");
      parts.emplace(file.part, std::move(*part));
    }
    const Bytes& payload = file.part == 0 ? index->payload : parts[file.part].payload;
    if (offset + size > payload.size()) return Fail("unexpected bundle index");
    file.data.assign(payload.begin() + offset, payload.begin() + offset + size);
    files.push_back(std::move(file));
  }

  // Patch the layout. Refuse unless the unmodified layout survives a parse
  // and rebuild byte for byte, which proves it is the format we understand.
  BundleFile* drb = nullptr;
  for (BundleFile& f : files) {
    if (f.name.size() > 4 && f.name.compare(f.name.size() - 4, 4, ".drb") == 0) drb = &f;
  }
  if (!drb) return Fail("no layout in the bundle");
  {
    Layout check;
    if (!check.Parse(drb->data) || check.Build() != drb->data) return Fail("unexpected layout format");
  }
  Layout layout;
  if (!layout.Parse(drb->data) || !patch(layout)) {
    return Fail("the layout is not as expected");
  }
  drb->data = layout.Build();
  if (patch_files && !patch_files(files)) return Fail("the pictures are not as expected");

  // Rebuild the parts that hold files, and the index.
  std::map<uint32_t, Bytes> payloads;
  Bytes new_index(index->payload.begin(), index->payload.begin() + 0x50);
  // Files kept in part 0 follow the index there.
  payloads[0].assign(0x50 + size_t(file_count) * 0x50, 0);
  for (const BundleFile& f : files) {
    Bytes& payload = payloads[f.part];
    const uint32_t offset_blocks = uint32_t(payload.size() / 16);
    payload.insert(payload.end(), f.data.begin(), f.data.end());
    PadTo16(payload);
    const size_t base = new_index.size();
    new_index.resize(base + 0x50, 0);
    std::memcpy(new_index.data() + base, f.name.data(), std::min<size_t>(f.name.size(), 0x3F));
    Put32(new_index, base + 0x40, f.part);
    Put32(new_index, base + 0x44, offset_blocks);
    Put32(new_index, base + 0x48, uint32_t((f.data.size() + 15) / 16));
    Put32(new_index, base + 0x4C, uint32_t(f.data.size()));
  }

  std::filesystem::create_directories(dest_dir, ec);
  if (ec) return Fail("cannot create the cache folder");
  if (payloads[0].size() > new_index.size()) {
    std::copy(new_index.begin(), new_index.end(), payloads[0].begin());
    index->payload = std::move(payloads[0]);
  } else {
    index->payload = std::move(new_index);
  }
  payloads.erase(0);
  std::string stamp = kStamp;
  auto write_part = [&](int number, const Bnd3& part) {
    const Bytes file = WriteBnd3(part);
    stamp += fmt::format("\n{} {}", part_name(number), file.size());
    return WriteFile(dest_dir / part_name(number), file);
  };
  bool ok = write_part(0, *index);
  for (auto& [number, part] : parts) {
    part.payload = std::move(payloads[number]);
    ok = ok && write_part(int(number), part);
  }
  ok = ok && WriteFile(stamp_file, Bytes(stamp.begin(), stamp.end()));
  if (!ok) {
    clean();
    return Fail("cannot write to the cache folder");
  }
  REXLOG_INFO("[acfa] menu: installed the patched {} menu in the cache folder", bundle);
  return true;
}

}  // namespace

static std::filesystem::path g_game_root;
void AcfaSetGameRoot(const std::filesystem::path& game_root) { g_game_root = game_root; }

bool AcfaInstallSystemMenuPatch(const std::filesystem::path& game_root,
                               const std::filesystem::path& title_cache) {
  g_game_root = game_root;
  // The System menu: extra rows and the VIDEO OPTIONS screen. GAME OPTIONS
  // loses its storage device buttons.
  const bool system_menu = InstallBundle(
      game_root, title_cache, "systemsetting", [](Layout& layout) {
        return PatchSystemMenu(layout) && AddVideoDialog(layout) && RemoveStorageRows(layout) &&
               AddControlRows(layout) && AddKeysButton(layout) && AddKeysDialog(layout);
      });
  // SAVE GAME, LOAD GAME and DELETE GAME lose their CHANGE STORAGE hint. If
  // this one fails the game simply keeps its own copy.
  InstallBundle(game_root, title_cache, "menusystem", BlankStorageHint);
  // The MULTIPLAYER screens: the title strip "Xbox Live" reads ONLINE (the button is called that).
  InstallBundle(game_root, title_cache, "match", [](Layout&) { return true; }, PatchTitleBanner);
  return system_menu;
}

// ---------------------------------------------------------------------------
// The game's text font
// ---------------------------------------------------------------------------

namespace {

// The files of app.000 (directory) + app.001 (data): records of 0x50 bytes from 0x50 {name[0x40], flag, offset/16, size/16, size}.
struct AppFiles {
  Bytes dir, data;
  bool Get(const std::string& name, Bytes& out) const {
    const uint32_t n = Be32(dir, 0);
    for (uint32_t i = 0; i < n; ++i) {
      const size_t r = 0x50 + size_t(0x50) * i;
      if (r + 0x50 > dir.size()) break;
      if (std::strncmp(reinterpret_cast<const char*>(dir.data() + r), name.c_str(), 0x40) != 0) continue;
      const uint64_t off = uint64_t(Be32(dir, r + 0x44)) * 16, size = Be32(dir, r + 0x4C);
      if (off + size > data.size()) return false;
      out.assign(data.begin() + off, data.begin() + off + size);
      return true;
    }
    return false;
  }
};

}  // namespace

bool AcfaLoadGameFont(const std::string& name, AcfaFontData& out) {
  if (g_game_root.empty()) return false;
  const auto dir_raw = ReadFile(g_game_root / "bind" / "us" / "app.000");
  const auto data_raw = ReadFile(g_game_root / "bind" / "us" / "app.001");
  if (!dir_raw || !data_raw) return false;
  const auto dir = ReadBnd3(*dir_raw);
  const auto data = ReadBnd3(*data_raw);
  if (!dir || !data) return false;
  AppFiles files{dir->payload, data->payload};
  Bytes ccm, xpr;
  if (!files.Get("font\\" + name + "\\" + name + ".ccm", ccm) || !files.Get("font\\" + name + "\\tex\\" + name + ".xpr", xpr)) return false;
  if (ccm.size() < 0x80 || xpr.size() < 0x60) return false;
  // the glyph table: header {version, size, cell height (u16), ..., count (u16 at 0x12)}, then (first, last, index) triples from 0x20, then
  // the records (4 floats u0 v0 u1 v1, bearing, width, advance, 0) from 0x80
  const int cell = (ccm[8] << 8) | ccm[9];
  const uint32_t count = (uint32_t(ccm[0x12]) << 8) | ccm[0x13];
  std::vector<uint32_t> codes;
  for (size_t pos = 0x20; codes.size() < count && pos + 12 <= 0x80; pos += 12)
    for (uint32_t cp = Be32(ccm, pos); cp <= Be32(ccm, pos + 4) && codes.size() < count; ++cp) codes.push_back(cp);
  if (codes.size() != count || 0x80 + size_t(24) * count > ccm.size()) return false;
  // the texture: one DXT5 surface; the glyphs are white, so only the alpha blocks are needed
  if (Be32(xpr, 12) < 1) return false;
  const uint32_t desc = Be32(xpr, 16 + 4), hdr = Be32(xpr, 4) + 12;
  if (size_t(desc) + 52 > xpr.size()) return false;
  const uint32_t d1 = Be32(xpr, desc + 44), d2 = Be32(xpr, desc + 48);
  if ((d1 & 0x3F) != 0x14) return false;
  const int w = int(d2 & 0x1FFF) + 1, h = int((d2 >> 13) & 0x1FFF) + 1;
  const size_t base = size_t(hdr) + ((d1 >> 12) << 12);
  const int wb = w / 4, hb = h / 4;
  if (w % 4 || h % 4 || base + size_t(wb) * hb * 16 > xpr.size()) return false;
  out.w = w;
  out.h = h;
  out.cell = cell;
  out.alpha.assign(size_t(w) * h, 0);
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
        out.alpha[size_t(by * 4 + (i >> 2)) * w + bx * 4 + (i & 3)] = uint8_t(pal[(bits >> (3 * i)) & 7]);
    }
  }
  out.glyphs.clear();
  for (uint32_t i = 0; i < count; ++i) {
    const size_t r = 0x80 + size_t(24) * i;
    auto f = [&](size_t off) { uint32_t v = Be32(ccm, r + off); float x; std::memcpy(&x, &v, 4); return x; };
    AcfaFontGlyph g;
    g.cp = codes[i];
    g.u0 = f(0); g.v0 = f(4); g.u1 = f(8); g.v1 = f(12);
    g.bearing = Be16(ccm, r + 16);
    g.width = Be16(ccm, r + 18);
    g.advance = Be16(ccm, r + 20);
    out.glyphs.push_back(g);
  }
  return true;
}
