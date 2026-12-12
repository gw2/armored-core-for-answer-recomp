// Armored Core: For Answer - reads the Armored Core 4 port's saves.
//
// On the console the two games share data through the publisher content type
// (XCONTENTTYPE_PUBLISHER, 3), which every title of one publisher can see:
// Armored Core 4 writes a package of "conversion data" and For Answer imports
// the AC schematics and the paint data in it. For Answer's disc has all of its
// side: the save library opens "AC4EXP0000" as content type 3 (sub_82A0ADD0,
// sub_82A0B3D0: the flag at + 0x42 of the request picks type 3 instead of 1),
// reads AC4EXP.DAT (request 0x00010010, sub_826BB8C0), and a converter turns
// Armored Core 4's schematics into For Answer's (sub_826BC2B8). Armored
// Core 4's disc has nothing that writes the package ("AC4EXP" is nowhere in
// its executable), so the port makes it from Armored Core 4's own saves.
//
// AC4EXP.DAT is 0xF7B24 bytes (big-endian, no checksum):
//
//   0x00000  4 bytes, not read by the import
//   0x00004  1 if there are schematics
//   0x00005  1 if there is paint data
//   0x00008  Armored Core 4's schematics, 0xF5808 bytes: its DESDOC.DAT as it is
//   0xF5810  Armored Core 4's paint data, 0x2314 bytes: its PAINT.DAT as it is
//
// Both ports keep saves the way the SDK does, under their own data folder:
//
//   <Saved Games>\Armored Core 4\<profile>\465307D6\00000001\ASSMBLY0000\DESDOC.DAT
//   <Saved Games>\Armored Core 4\<profile>\465307D6\00000001\PAINT0000\PAINT.DAT
//
// and number the profiles alike, so a player gets the Armored Core 4 data of
// the same player. The package is made through the SDK's content manager, in
// For Answer's folder; Armored Core 4's saves are only read.

#include "acfa_ac4_saves.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_manager.h>

#include "acfa_userdata.h"

REXCVAR_DEFINE_BOOL(acfa_ac4_import, true, "ACFA",
                    "Offer the Armored Core 4 port's AC schematics and paint data to SYSTEM > IMPORT DATA");
REXCVAR_DEFINE_STRING(acfa_ac4_data_root, "", "ACFA",
                      "The Armored Core 4 port's player data folder (empty: \"Armored Core 4\" in Saved Games)");

namespace {

using Bytes = std::vector<uint8_t>;

constexpr size_t kDesignSize = 0xF5808;
constexpr size_t kPaintSize = 0x2314;
constexpr size_t kHasDesign = 4;
constexpr size_t kHasPaint = 5;
constexpr size_t kDesignAt = 8;
constexpr size_t kPaintAt = kDesignAt + kDesignSize;
constexpr size_t kPackageSize = kPaintAt + kPaintSize;
static_assert(kPackageSize == 0xF7B24);

constexpr uint32_t kHardDisk = 1;                       // the SDK's device number, as in the saves' headers
constexpr const char* kPackage = "AC4EXP0000";
constexpr const char* kPackageFile = "AC4EXP.DAT";
constexpr const char* kPortMark = "made_by_the_port";  // in the package: the port may write it again
constexpr const char* kMount = "acfa_ac4exp";           // what it is opened as while the port looks at it

std::optional<Bytes> ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// One of Armored Core 4's saves, if it is there and has the size the game gives it.
std::optional<Bytes> ReadAc4Save(const std::filesystem::path& file, size_t size) {
  std::optional<Bytes> data = ReadFile(file);
  if (data && data->size() != size) {
    REXLOG_WARN("[acfa] Armored Core 4 data: {} has {} bytes, not {}; left out", file.string(), data->size(), size);
    return std::nullopt;
  }
  return data;
}

std::filesystem::path Ac4DataRoot() {
  const std::string set = REXCVAR_GET(acfa_ac4_data_root);
  if (!set.empty()) return std::filesystem::path(std::u8string(set.begin(), set.end()));
  const std::filesystem::path own = AcfaUserDataRoot();
  return own.empty() ? own : own.parent_path() / "Armored Core 4";
}

// The conversion data for one profile, or nothing if it has no Armored Core 4 data.
std::optional<Bytes> BuildConversionData(uint64_t xuid) {
  const std::filesystem::path root = Ac4DataRoot();
  if (root.empty()) return std::nullopt;
  const std::filesystem::path saves = root / fmt::format("{:016X}", xuid) / "465307D6" / "00000001";
  const std::optional<Bytes> design = ReadAc4Save(saves / "ASSMBLY0000" / "DESDOC.DAT", kDesignSize);
  const std::optional<Bytes> paint = ReadAc4Save(saves / "PAINT0000" / "PAINT.DAT", kPaintSize);
  if (!design && !paint) {
    REXLOG_INFO("[acfa] Armored Core 4 data: none in {}", saves.string());
    return std::nullopt;
  }
  Bytes out(kPackageSize, 0);
  if (design) {
    out[kHasDesign] = 1;
    std::copy(design->begin(), design->end(), out.begin() + kDesignAt);
  }
  if (paint) {
    out[kHasPaint] = 1;
    std::copy(paint->begin(), paint->end(), out.begin() + kPaintAt);
  }
  return out;
}

// Writes the file beside the old one and swaps it in, so a full disk or a
// crash leaves what was there.
bool WriteWhole(const std::filesystem::path& path, const Bytes& data) {
  std::filesystem::path part = path;
  part += ".part";
  std::error_code ec;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    out.close();
    if (!out) {
      std::filesystem::remove(part, ec);
      return false;
    }
  }
  std::filesystem::rename(part, path, ec);
  if (!ec) return true;
  std::filesystem::remove(part, ec);
  return false;
}

}  // namespace

void AcfaPublishAc4Saves(uint64_t xuid) {
  using namespace rex::system::xam;
  if (!REXCVAR_GET(acfa_ac4_import)) return;
  auto* state = REX_KERNEL_STATE();
  ContentManager* content = state ? state->content_manager() : nullptr;
  if (!content) return;

  const std::optional<Bytes> data = BuildConversionData(xuid);
  if (!data) return;

  XCONTENT_DATA name{};
  name.device_id = kHardDisk;
  name.content_type = rex::system::XContentType::kPublisher;
  name.set_display_name(u"ARMORED CORE 4");
  name.set_file_name(kPackage);
  XCONTENT_AGGREGATE_DATA package(name);
  package.title_id = state->title_id();

  // The game has it open: it is being imported right now.
  if (content->IsContentOpen(package)) return;

  const bool exists = content->ContentExists(xuid, package);
  uint32_t license = 0;
  const auto opened = exists ? content->OpenContent(kMount, xuid, package, license)
                             : content->CreateContent(kMount, xuid, package);
  if (opened != 0) {
    REXLOG_WARN("[acfa] Armored Core 4 data: could not {} the package ({:X})", exists ? "open" : "make", uint32_t(opened));
    return;
  }
  const std::filesystem::path folder = content->GetOpenPackagePath(kMount);
  content->CloseContent(kMount);

  std::error_code ec;
  const std::filesystem::path file = folder / kPackageFile, mark = folder / kPortMark;
  if (std::filesystem::exists(file, ec)) {
    // A package that came from a console is the player's own: it stays.
    if (!std::filesystem::exists(mark, ec)) {
      REXLOG_INFO("[acfa] Armored Core 4 data: {} is not the port's; used as it is", file.string());
      return;
    }
    if (ReadFile(file) == data) return;
  }
  if (!WriteWhole(mark, {}) || !WriteWhole(file, *data)) {
    REXLOG_WARN("[acfa] Armored Core 4 data: could not write {}", file.string());
    return;
  }
  content->WriteContentHeaderFile(xuid, package);
  REXLOG_INFO("[acfa] Armored Core 4 data: wrote {} (schematics: {}, paint data: {})", file.string(),
              (*data)[kHasDesign] ? "yes" : "no", (*data)[kHasPaint] ? "yes" : "no");
}
