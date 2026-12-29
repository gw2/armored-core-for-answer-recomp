// Armored Core: For Answer - the regulations the disc does not have.
//
// The disc has regulations 1.00, 1.10, 1.15 and 1.20. The later ones (1.30,
// 1.40) were delivered over Xbox Live, which no longer serves them, and were
// kept on the console as a save: "Regulations Data v1.40", content REGULAT0000
// holding REGU.DAT, in which all six versions are. That save is preserved on
// the Internet Archive as the console's package, so on startup we check
// whether the file is there and fetch it if not, as the Armored Core 4 port
// does with its own.
//
// REGU.DAT is kept in the player's data folder (regulations\REGU.DAT), once for
// all players. The game reads it from the save of the player who asks, so it
// is put into that player's saves when the game opens or lists them
// (AcfaPublishRegulations, called by acfa_players.cpp). The download is
// verified against a known size and MD5 before it is used.

#include "acfa_regulations.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_manager.h>

#include "acfa_userdata.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <bcrypt.h>
#include <wininet.h>
#endif

REXCVAR_DEFINE_BOOL(acfa_auto_regulations, true, "ACFA",
                    "Download and install regulations 1.30 and 1.40 at startup when only the disc's "
                    "(1.00 - 1.20) are present");

REXCVAR_DEFINE_STRING(acfa_regulations_url,
                      "https://archive.org/download/armored-core-for-answer-dlc/"
                      "Armored%20Core%20For%20Answer%20%5BDLC%5D/Regulations%20Data%20v1.40/"
                      "465307DA/00000001/REGULAT0000", "ACFA",
                      "Where to download the regulations' save (a console's REGULAT0000 package) from");

REXCVAR_DEFINE_INT32(acfa_regulations_timeout, 5, "ACFA",
                     "Longest the regulation download may take, in seconds, before the game "
                     "gives up and starts with what it has");

REXCVAR_DEFINE_INT32(acfa_regulations_test_delay, 0, "ACFA",
                     "Testing aid: wait this many seconds before starting the regulation "
                     "download, to imitate a slow connection");

namespace {

using Md5 = std::array<uint8_t, 16>;
using Bytes = std::vector<char>;

// The package, as it comes, and REGU.DAT in it: one run of bytes. (The package is known byte for byte, so its layout is too.)
constexpr uintmax_t kPackageSize = 307200;
constexpr Md5 kPackageMd5 = {0x54, 0xAC, 0x53, 0xFC, 0x97, 0xDB, 0x02, 0xA8, 0x1E, 0x22, 0x80, 0x43, 0x38, 0x13, 0x73, 0x74};
constexpr size_t kFileAt = 0xE000;
constexpr size_t kFileSize = 245672;
constexpr Md5 kFileMd5 = {0x3A, 0x5D, 0x39, 0xB1, 0x41, 0x31, 0xF2, 0x17, 0xBD, 0x0D, 0xF1, 0x07, 0xC9, 0x42, 0xD7, 0xDD};
static_assert(kFileAt + kFileSize <= kPackageSize);

constexpr const char* kSave = "REGULAT0000";
constexpr const char* kSaveFile = "REGU.DAT";
constexpr const char* kInfoFile = "REGULAT0000_CONTENTINFO";  // the save's other file, as the console wrote it
constexpr char kInfo[16] = {0, 0, 0, 0, 0, 3, char(0xBF), char(0xA8), 0, 0, 0x16, 0x16, 0, 5, char(0xA0), 0};
constexpr const char* kMount = "acfa_regu";  // what the save is opened as while the port fills it

constexpr const char* kOnlyDisc = "Only the disc's regulations (1.00 - 1.20) are installed.";

Bytes ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Writes the file beside the old one and swaps it in, so a full disk or a crash leaves what was there.
bool WriteWhole(const std::filesystem::path& path, const char* data, size_t size) {
  auto part = path;
  part += ".part";
  std::error_code ec;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out.write(data, std::streamsize(size));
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

AcfaRegulationResult Result(AcfaRegulationStatus status, std::string message) {
  if (status == AcfaRegulationStatus::kFailed) {
    REXLOG_WARN("[acfa] regulations: {}", message);
  } else {
    REXLOG_INFO("[acfa] regulations: {}", message);
  }
  return {status, std::move(message)};
}

#ifdef _WIN32
bool Md5Of(const Bytes& data, Md5& out) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) < 0) {
    return false;
  }
  const bool ok = BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                             static_cast<ULONG>(data.size()), out.data(), static_cast<ULONG>(out.size())) >= 0;
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}
#else
bool Md5Of(const Bytes&, Md5&) { return false; }
#endif

// REGU.DAT 1.40, whole and unchanged.
bool IsRegulations(const std::filesystem::path& file) {
  std::error_code ec;
  if (std::filesystem::file_size(file, ec) != kFileSize || ec) return false;
  Md5 md5{};
  return Md5Of(ReadAll(file), md5) && md5 == kFileMd5;
}

#ifdef _WIN32
struct InternetHandle {
  HINTERNET h = nullptr;
  ~InternetHandle() {
    if (h) {
      InternetCloseHandle(h);
    }
  }
};

}  // namespace

// Each network step has its own timeout and the whole transfer has a deadline,
// so a server that stalls or trickles data cannot run past the limit.
std::string AcfaDownload(const std::string& url, const std::filesystem::path& dest,
                        int timeout_seconds, uintmax_t max_bytes) {
  using clock = std::chrono::steady_clock;
  const auto deadline = clock::now() + std::chrono::seconds(timeout_seconds);
  const std::wstring wide_url(url.begin(), url.end());

  InternetHandle session;
  session.h = InternetOpenW(L"acfa-recomp", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
  if (!session.h) {
    return fmt::format("error {}", GetLastError());
  }
  DWORD step_ms = static_cast<DWORD>(timeout_seconds) * 1000;
  for (DWORD option : {INTERNET_OPTION_CONNECT_TIMEOUT, INTERNET_OPTION_SEND_TIMEOUT,
                       INTERNET_OPTION_RECEIVE_TIMEOUT}) {
    InternetSetOptionW(session.h, option, &step_ms, sizeof(step_ms));
  }

  // The per-step timeouts above restart every time a byte arrives, and WinINet may try a step again, so neither a server that never answers
  // nor one that trickles data would be held to the limit by them. This watchdog enforces the deadline for all of it, from before the first
  // connection on: closing the session from another thread also closes the request, and any blocked WinINet call on them fails at once.
  struct Watchdog {
    std::mutex mutex;
    std::condition_variable wake;
    bool finished = false;
    bool fired = false;
    std::thread thread;
    ~Watchdog() {
      {
        std::lock_guard lock(mutex);
        finished = true;
      }
      wake.notify_all();
      if (thread.joinable()) {
        thread.join();
      }
    }
  } watchdog;
  InternetHandle request;
  watchdog.thread = std::thread([&watchdog, &session, deadline] {
    std::unique_lock lock(watchdog.mutex);
    if (!watchdog.wake.wait_until(lock, deadline, [&watchdog] { return watchdog.finished; })) {
      watchdog.fired = true;
      InternetCloseHandle(session.h);
    }
  });
  auto timed_out = [&watchdog] {
    std::lock_guard lock(watchdog.mutex);
    return watchdog.fired;
  };
  // Once the watchdog has closed the handles they must not be closed again.
  struct ReleaseIfFired {
    Watchdog& watchdog;
    InternetHandle& request;
    InternetHandle& session;
    ~ReleaseIfFired() {
      std::lock_guard lock(watchdog.mutex);
      watchdog.finished = true;
      if (watchdog.fired) {
        request.h = nullptr;
        session.h = nullptr;
      }
    }
  } release{watchdog, request, session};

  // RELOAD / NO_CACHE_WRITE: never satisfy this from the system cache, where
  // a stale or partial copy would fail verification on every launch.
  request.h = InternetOpenUrlW(session.h, wide_url.c_str(), nullptr, 0,
                               INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                                   INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_COOKIES,
                               0);
  if (!request.h) {
    const DWORD err = GetLastError();
    return timed_out() || err == ERROR_INTERNET_TIMEOUT ? std::string("timed out") : fmt::format("error {}", err);
  }

  DWORD status = 0, status_size = sizeof(status);
  if (HttpQueryInfoW(request.h, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status,
                     &status_size, nullptr) &&
      status != 200) {
    return fmt::format("server answered {}", status);
  }

  std::ofstream out(dest, std::ios::binary | std::ios::trunc);
  if (!out) {
    return "cannot write the file";
  }
  std::array<char, 16384> buffer;
  uintmax_t total = 0;
  for (;;) {
    if (timed_out() || clock::now() >= deadline) {
      return "timed out";
    }
    DWORD read = 0;
    if (!InternetReadFile(request.h, buffer.data(), static_cast<DWORD>(buffer.size()), &read)) {
      const DWORD err = GetLastError();
      return (timed_out() || err == ERROR_INTERNET_TIMEOUT) ? std::string("timed out")
                                                            : fmt::format("error {}", err);
    }
    if (timed_out()) {
      return "timed out";
    }
    if (read == 0) {
      break;
    }
    total += read;
    if (total > max_bytes) {
      return "unexpected file size";
    }
    out.write(buffer.data(), read);
  }
  out.close();
  return out ? std::string{} : std::string("cannot write the file");
}
#else
}  // namespace

std::string AcfaDownload(const std::string&, const std::filesystem::path&, int, uintmax_t) {
  return "not supported on this platform";
}
#endif

bool AcfaRegulationsInstalled(const std::filesystem::path& regulation_dir) {
  if (regulation_dir.empty()) return false;
  const auto target = regulation_dir / kSaveFile;
  if (IsRegulations(target)) return true;
  // A player who put their console's save in place (tools/fa_regulation.py) has the same file: nothing to download.
  std::error_code ec;
  for (const auto& profile : std::filesystem::directory_iterator(regulation_dir.parent_path(), ec)) {
    const auto own = profile.path() / "465307DA" / "00000001" / kSave / kSaveFile;
    if (!IsRegulations(own)) continue;
    std::filesystem::create_directories(regulation_dir, ec);
    const Bytes data = ReadAll(own);
    if (WriteWhole(target, data.data(), data.size())) {
      REXLOG_INFO("[acfa] regulations: taken from {}", own.string());
      return true;
    }
  }
  return false;
}

AcfaRegulationResult AcfaEnsureRegulations(const std::filesystem::path& regulation_dir) {
  if (regulation_dir.empty()) {
    return Result(AcfaRegulationStatus::kSkipped,
                  "No player data folder; regulations not checked.");
  }
  if (AcfaRegulationsInstalled(regulation_dir)) {
    return Result(AcfaRegulationStatus::kAlreadyInstalled,
                  "Regulations 1.00 - 1.40 are already installed.");
  }
  const std::string have = kOnlyDisc;
  if (!REXCVAR_GET(acfa_auto_regulations)) {
    return Result(AcfaRegulationStatus::kDisabled,
                  have + "\nAutomatic download is turned off (acfa_auto_regulations).");
  }

#ifdef _WIN32
  std::error_code ec;
  std::filesystem::create_directories(regulation_dir, ec);
  REXLOG_INFO("[acfa] regulations: {} Downloading 1.30 and 1.40.", have);
  // Testing aid: pretend the network is slow.
  if (int delay = std::clamp(REXCVAR_GET(acfa_regulations_test_delay), 0, 600)) {
    std::this_thread::sleep_for(std::chrono::seconds(delay));
  }
  const auto temp = regulation_dir / "REGULAT0000.download";
  std::filesystem::remove(temp, ec);

  const int timeout = std::clamp(REXCVAR_GET(acfa_regulations_timeout), 3, 120);
  if (std::string why = AcfaDownload(REXCVAR_GET(acfa_regulations_url), temp, timeout, kPackageSize);
      !why.empty()) {
    std::filesystem::remove(temp, ec);
    return Result(AcfaRegulationStatus::kFailed,
                  fmt::format("{}\nCould not download regulations 1.30 and 1.40 ({}). "
                              "Check your internet connection.",
                              have, why));
  }

  const Bytes package = ReadAll(temp);
  std::filesystem::remove(temp, ec);
  Md5 md5{};
  if (package.size() != kPackageSize || !Md5Of(package, md5) || md5 != kPackageMd5) {
    return Result(AcfaRegulationStatus::kFailed,
                  have + "\nThe downloaded regulation file failed verification and was discarded.");
  }
  if (!WriteWhole(regulation_dir / kSaveFile, package.data() + kFileAt, kFileSize) ||
      !IsRegulations(regulation_dir / kSaveFile)) {
    return Result(AcfaRegulationStatus::kFailed,
                  have + "\nCould not install the downloaded regulation file.");
  }
  return Result(AcfaRegulationStatus::kInstalled,
                "Downloaded and installed regulations 1.30 and 1.40.");
#else
  return Result(AcfaRegulationStatus::kDisabled,
                have + "\nAutomatic download is only available on Windows.");
#endif
}

void AcfaPublishRegulations(uint64_t xuid) {
  using namespace rex::system::xam;
  static std::mutex mutex;  // (two players' saves can be asked for at once)
  std::lock_guard<std::mutex> lock(mutex);
  const std::filesystem::path root = AcfaPlayerFolder();
  if (root.empty()) return;
  const auto source = AcfaRegulationDir(root) / kSaveFile;
  std::error_code ec;
  if (std::filesystem::file_size(source, ec) != kFileSize || ec) return;
  auto* state = REX_KERNEL_STATE();
  ContentManager* content = state ? state->content_manager() : nullptr;
  if (!content) return;

  XCONTENT_DATA name{};
  name.device_id = 1;  // the SDK's hard disk, as in the saves' headers
  name.content_type = rex::system::XContentType::kSavedGame;
  name.set_display_name(u"Regulations Data v1.40");
  name.set_file_name(kSave);
  XCONTENT_AGGREGATE_DATA package(name);
  package.title_id = state->title_id();
  if (content->IsContentOpen(package)) return;  // the game is reading it right now

  const bool exists = content->ContentExists(xuid, package);
  uint32_t license = 0;
  const auto opened = exists ? content->OpenContent(kMount, xuid, package, license)
                             : content->CreateContent(kMount, xuid, package);
  if (opened != 0) {
    REXLOG_WARN("[acfa] regulations: could not {} the save ({:X})", exists ? "open" : "make", uint32_t(opened));
    return;
  }
  const std::filesystem::path folder = content->GetOpenPackagePath(kMount);
  content->CloseContent(kMount);

  // An older or damaged one is replaced; this one is left alone. (Its version is behind a 16-byte checksum: "BND31.40".)
  const auto file = folder / kSaveFile;
  if (std::filesystem::file_size(file, ec) == kFileSize && !ec) {
    char tag[24] = {};
    std::ifstream in(file, std::ios::binary);
    if (in.read(tag, sizeof(tag)) && std::memcmp(tag + 16, "BND31.40", 8) == 0) return;
  }
  const Bytes data = ReadAll(source);
  if (!WriteWhole(folder / kInfoFile, kInfo, sizeof(kInfo)) || !WriteWhole(file, data.data(), data.size())) {
    REXLOG_WARN("[acfa] regulations: could not write {}", file.string());
    return;
  }
  content->WriteContentHeaderFile(xuid, package);
  REXLOG_INFO("[acfa] regulations: put into {}", file.string());
}
