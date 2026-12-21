// Armored Core For Answer - regulation file bootstrap.
//
// The disc ships game:\param\regulation.bin holding only regulation 1.00. The
// later balance updates (1.10 - 1.60) were delivered over Xbox Live, which no
// longer serves them. The final regulation archive (same BND3 container, all
// seven versions inside) is preserved on the Internet Archive, so on startup
// we check which archive is installed and fetch the complete one if needed.
//
// The archive is kept in the player's data folder (regulations\regulation.bin)
// and the game is pointed at it there; the game folder is never written to.
// The download is verified against a known size and MD5 before it is used.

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

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <bcrypt.h>
#include <wininet.h>
#endif

REXCVAR_DEFINE_BOOL(acfa_auto_regulations, true, "ACFA",
                    "Download and install the complete regulation archive (1.00 - 1.60) at "
                    "startup when only the disc's 1.00 file is present");

REXCVAR_DEFINE_STRING(acfa_regulations_url,
                      "https://archive.org/download/ACFAREG1.60/regulation.bin", "ACFA",
                      "Where to download the complete regulation archive from");

REXCVAR_DEFINE_INT32(acfa_regulations_timeout, 5, "ACFA",
                     "Longest the regulation download may take, in seconds, before the game "
                     "gives up and starts with what it has");

REXCVAR_DEFINE_INT32(acfa_regulations_test_delay, 0, "ACFA",
                     "Testing aid: wait this many seconds before starting the regulation "
                     "download, to imitate a slow connection");

namespace {

constexpr char kWantedTag[] = "ver160x";
constexpr uintmax_t kExpectedSize = 179324;
constexpr std::array<uint8_t, 16> kExpectedMd5 = {0xD1, 0xAB, 0x37, 0x2E, 0x1D, 0xEB, 0xFD, 0x53,
                                                  0x95, 0x20, 0x58, 0xD1, 0xFB, 0xAA, 0xD2, 0x34};

// Returns the BND3 version tag ("ver100x", "ver160x", ...) or empty if the
// file is missing or is not a BND3 archive.
std::string ReadVersionTag(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  char header[12] = {};
  if (!in.read(header, sizeof(header)) || std::memcmp(header, "BND3", 4) != 0) {
    return {};
  }
  return std::string(header + 4, strnlen(header + 4, 8));
}

// "ver100x" -> "1.00"
std::string PrettyVersion(const std::string& tag) {
  if (tag.size() >= 6 && tag.compare(0, 3, "ver") == 0) {
    return fmt::format("{}.{}", tag.substr(3, 1), tag.substr(4, 2));
  }
  return tag;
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
bool Md5OfFile(const std::filesystem::path& path, std::array<uint8_t, 16>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return false;
  }
  std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  BCRYPT_ALG_HANDLE alg = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_MD5_ALGORITHM, nullptr, 0) < 0) {
    return false;
  }
  bool ok = BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(data.data()),
                       static_cast<ULONG>(data.size()), out.data(),
                       static_cast<ULONG>(out.size())) >= 0;
  BCryptCloseAlgorithmProvider(alg, 0);
  return ok;
}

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
  return !regulation_dir.empty() &&
         ReadVersionTag(regulation_dir / "regulation.bin") == kWantedTag;
}

AcfaRegulationResult AcfaEnsureRegulations(const std::filesystem::path& game_root,
                                         const std::filesystem::path& regulation_dir) {
  std::error_code ec;
  if (regulation_dir.empty()) {
    return Result(AcfaRegulationStatus::kSkipped,
                  "No player data folder; regulations not checked.");
  }
  std::filesystem::create_directories(regulation_dir, ec);
  const auto target = regulation_dir / "regulation.bin";
  const std::string installed = ReadVersionTag(target);
  if (installed == kWantedTag) {
    return Result(AcfaRegulationStatus::kAlreadyInstalled,
                  "Regulations 1.00 - 1.60 are already installed.");
  }
  // A leftover file here that is not a regulation archive would be loaded in
  // place of the disc's; remove it so the game can fall back to the disc.
  if (installed.empty()) {
    std::filesystem::remove(target, ec);
  }

  // What the game will use if nothing can be downloaded: an older archive in
  // the player's folder, else the copy on the disc.
  std::string fallback = installed;
  if (fallback.empty() && !game_root.empty()) {
    fallback = ReadVersionTag(game_root / "param" / "regulation.bin");
  }
  const std::string have = fallback.empty()
                               ? std::string("No regulation file is installed.")
                               : fmt::format("Only regulation {} is installed.",
                                             PrettyVersion(fallback));

  if (!REXCVAR_GET(acfa_auto_regulations)) {
    return Result(AcfaRegulationStatus::kDisabled,
                  have + "\nAutomatic download is turned off (acfa_auto_regulations).");
  }

#ifdef _WIN32
  REXLOG_INFO("[acfa] regulations: {} Downloading the complete archive.", have);
  // Testing aid: pretend the network is slow.
  if (int delay = std::clamp(REXCVAR_GET(acfa_regulations_test_delay), 0, 600)) {
    std::this_thread::sleep_for(std::chrono::seconds(delay));
  }
  auto temp = target;
  temp += ".download";
  std::filesystem::remove(temp, ec);

  const int timeout = std::clamp(REXCVAR_GET(acfa_regulations_timeout), 3, 120);
  if (std::string why = AcfaDownload(REXCVAR_GET(acfa_regulations_url), temp, timeout,
                                    kExpectedSize * 4);
      !why.empty()) {
    std::filesystem::remove(temp, ec);
    return Result(AcfaRegulationStatus::kFailed,
                  fmt::format("{}\nCould not download regulations 1.10 - 1.60 ({}). "
                              "Check your internet connection.",
                              have, why));
  }

  std::array<uint8_t, 16> md5{};
  const uintmax_t size = std::filesystem::file_size(temp, ec);
  if (ec || size != kExpectedSize || !Md5OfFile(temp, md5) || md5 != kExpectedMd5 ||
      ReadVersionTag(temp) != kWantedTag) {
    std::filesystem::remove(temp, ec);
    return Result(AcfaRegulationStatus::kFailed,
                  have + "\nThe downloaded regulation file failed verification and was discarded.");
  }

  std::filesystem::rename(temp, target, ec);
  if (ec) {
    // rename cannot replace an existing file on some filesystems.
    std::filesystem::copy_file(temp, target, std::filesystem::copy_options::overwrite_existing,
                               ec);
    std::error_code ignore;
    std::filesystem::remove(temp, ignore);
  }
  if (ec) {
    return Result(AcfaRegulationStatus::kFailed,
                  have + "\nCould not install the downloaded regulation file: " + ec.message());
  }
  return Result(AcfaRegulationStatus::kInstalled,
                "Downloaded and installed regulations 1.00 - 1.60.");
#else
  return Result(AcfaRegulationStatus::kDisabled,
                have + "\nAutomatic download is only available on Windows.");
#endif
}