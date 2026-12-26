// Armored Core For Answer - voice chat: the headset the game's own voice chat asks the console for.
//
// The game has all of it: the voice library in its own code (0x82A13000 to 0x82A1F000) takes the microphone's sound, finds out whether
// somebody speaks, packs it, and mixes what the others send; the match's network code sends it to everybody in the room. What it needs from
// the console is three calls, which the SDK leaves empty: one that opens the headset, one that takes packets, one that closes it.
//
//   - A packet for the microphone (type 1) is filled with 16-bit sound at 16 kHz and given back. Its format word may say plain 16-bit sound
//     (0), so nothing is packed here. A refused packet counts as silence in the game.
//   - A packet for the earpiece (type 0) is what the headset would play. No headset is reported to the game (XamVoiceHeadsetPresent stays the
//     SDK's "no"), and then the game plays the others' voices itself, with its other sounds: these packets are only given back.
//
// ONLINE only: there everything the game sends goes through the encrypted connection (tunnel.cpp). SYSTEM LINK's traffic is not encrypted, so
// there the headset cannot be opened, as before.
//
// The microphone is opened only while a room is there and acfa_voice_mic says so.

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "tunnel.h"

REXCVAR_DEFINE_STRING(acfa_voice_mic, "off", "ACFA", "Voice chat over ONLINE: the microphone (off: it is never opened; open: it is on in every room)");
REXCVAR_DEFINE_INT32(acfa_voice_test_tone, 0, "ACFA", "Testing: voice chat sends a tone of this many Hz, one second on and one off, and never opens the microphone (0: off)");
REXCVAR_DEFINE_BOOL(acfa_log_voice, false, "ACFA", "Testing: log what voice chat takes in and plays");

REX_EXTERN(__imp__sub_82A186E0);  // the voice library: the mix of the others' voices, 16-bit (local talker, sound, bytes)
REX_EXTERN(__imp__sub_8266BD18);  // the network manager
REX_EXTERN(__imp__sub_824459A0);  // a player's row of the versus lobby: the speaking icon (row, shown)
REX_EXTERN(__imp__sub_82445A10);  // ... the muted icon
REX_EXTERN(__imp__sub_82445FE8);  // a player's row of the co-op lobby: the speaking icon
REX_EXTERN(__imp__sub_82446058);  // ... the muted icon
REX_EXTERN(__imp__sub_82A16B68);  // the voice library: how loud a local talker's mix is on the speakers (library, local talker)

namespace {

using Clock = std::chrono::steady_clock;
using Microsoft::WRL::ComPtr;

constexpr uint32_t kHandle = 0x564F4943;
constexpr uint32_t kStatus = 0, kDone = 4, kBuffer = 8, kSize = 0xC, kFormat = 0x14;  // of a packet
constexpr uint32_t kPending = 0x103, kFailed = 0xC0000001;
constexpr int kRate = 16000;
constexpr size_t kMostWaiting = kRate / 10;  // of the microphone's sound: older than this is dropped

// The lobbies ask who speaks and who is muted only when the network manager says "Xbox Live" (its byte +0x58, which ONLINE keeps at SYSTEM LINK:
// see acfa_online.cpp). These two readers, of the versus lobby and the co-op lobby, look at that byte and at nothing else of what they are given.
constexpr uint32_t kSpeakingReaders[] = {0x8269BC88, 0x8268995C};
constexpr uint32_t kOnXboxLive = 0x58;
constexpr uint32_t kSomeText = 0x82006870;  // "User.Xbox360.SigninStatus", in the game's constants: a byte that is not zero

bool Log() { return REXCVAR_GET(acfa_log_voice); }

uint32_t Get32(const uint8_t* base, uint32_t a) {
  return (uint32_t(base[a]) << 24) | (uint32_t(base[a + 1]) << 16) | (uint32_t(base[a + 2]) << 8) | base[a + 3];
}
void Put32(uint8_t* base, uint32_t a, uint32_t v) {
  base[a] = uint8_t(v >> 24); base[a + 1] = uint8_t(v >> 16); base[a + 2] = uint8_t(v >> 8); base[a + 3] = uint8_t(v);
}
// A packet is the game's again as soon as its status is no longer "pending": that is written last, and at once.
void GiveBack(uint8_t* base, uint32_t packet, uint32_t status) {
  std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(base + packet + kStatus)).store(_byteswap_ulong(status), std::memory_order_release);
}

// Loudness (average) and the strongest tone of a second of sound, for the log.
class Meter {
 public:
  Meter(const char* what, int rate) : what_(what), rate_(rate) {}
  void Add(int16_t sample) {
    sound_.push_back(sample);
    if (int(sound_.size()) < rate_ / 2) return;
    double sum = 0;
    for (int16_t s : sound_) sum += std::abs(int(s));
    const int level = int(sum / double(sound_.size()));
    if (level >= 50) {
      double best = 0;
      int tone = 0;
      for (int hz = 200; hz <= 2000; hz += 20) {
        const double k = 2 * std::cos(2 * 3.14159265358979 * hz / rate_);
        double a = 0, b = 0;
        for (int16_t s : sound_) { const double c = s + k * a - b; b = a; a = c; }
        const double power = a * a + b * b - k * a * b;
        if (power > best) { best = power; tone = hz; }
      }
      REXLOG_INFO("[acfa] voice: {} level {}, tone {} Hz", what_, level, tone);
      loud_ = true;
    } else if (loud_) {
      REXLOG_INFO("[acfa] voice: {} silent", what_);
      loud_ = false;
    }
    sound_.clear();
  }

 private:
  const char* what_;
  int rate_;
  bool loud_ = false;
  std::vector<int16_t> sound_;
};

// The PC's microphone (Windows' default one), as 16 kHz mono.
class Microphone {
 public:
  bool Open() {
    if (client_) return true;
    ComPtr<IMMDeviceEnumerator> devices;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, kRate, kRate * 2, 2, 16, 0};
    HRESULT r = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices));
    if (SUCCEEDED(r)) r = devices->GetDefaultAudioEndpoint(eCapture, eConsole, &device);
    if (SUCCEEDED(r)) r = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.GetAddressOf()));
    if (SUCCEEDED(r))
      r = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 1000000, 0,
                             &format, nullptr);
    if (SUCCEEDED(r)) r = client->GetService(IID_PPV_ARGS(&capture_));
    if (SUCCEEDED(r)) r = client->Start();
    if (FAILED(r)) {
      capture_.Reset();
      if (r != last_error_) REXLOG_WARN("[acfa] voice: the microphone cannot be opened ({:08X})", uint32_t(r));
      last_error_ = r;
      return false;
    }
    last_error_ = S_OK;
    client_ = client;
    REXLOG_INFO("[acfa] voice: the microphone is open");
    return true;
  }
  void Close() {
    if (!client_) return;
    client_->Stop();
    capture_.Reset();
    client_.Reset();
    REXLOG_INFO("[acfa] voice: the microphone is closed");
  }
  // False: it is gone (unplugged).
  bool Read(std::deque<int16_t>* to) {
    for (;;) {
      BYTE* data = nullptr;
      UINT32 frames = 0;
      DWORD flags = 0;
      const HRESULT r = capture_->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
      if (r == AUDCLNT_S_BUFFER_EMPTY) return true;
      if (FAILED(r)) return false;
      const auto* s = reinterpret_cast<const int16_t*>(data);
      for (UINT32 i = 0; i < frames; ++i) to->push_back((flags & AUDCLNT_BUFFERFLAGS_SILENT) ? int16_t(0) : s[i]);
      capture_->ReleaseBuffer(frames);
    }
  }

 private:
  ComPtr<IAudioClient> client_;
  ComPtr<IAudioCaptureClient> capture_;
  HRESULT last_error_ = S_OK;
};

struct Voice {
  std::mutex mutex;
  std::condition_variable changed;
  bool open = false;             // the game has opened the headset
  bool ready = false;            // there is sound to fill packets with
  bool started = false;          // the thread
  uint8_t* base = nullptr;
  std::deque<uint32_t> packets;  // the microphone's, waiting for sound
};
// (never destroyed: its thread may still run while the game ends)
Voice& TheVoice() {
  static Voice& voice = *new Voice;
  return voice;
}

void FailAll(Voice& v) {
  for (uint32_t packet : v.packets) {
    Put32(v.base, packet + kDone, 0);
    GiveBack(v.base, packet, kFailed);
  }
  v.packets.clear();
}

void Run() {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  Voice& v = TheVoice();
  Microphone microphone;
  std::deque<int16_t> sound;
  Meter meter("microphone", kRate);
  Clock::time_point tone_from{}, retry{};
  int64_t tone_at = 0;
  for (;;) {
    {
      std::unique_lock lock(v.mutex);
      if (!v.open) {
        v.ready = false;
        lock.unlock();
        microphone.Close();
        sound.clear();
        tone_from = {};
        lock.lock();
        v.changed.wait(lock, [&] { return v.open; });
      }
    }
    const int tone = REXCVAR_GET(acfa_voice_test_tone);
    bool ready = false;
    if (tone > 0) {
      microphone.Close();
      const auto now = Clock::now();
      if (tone_from == Clock::time_point{}) { tone_from = now; tone_at = 0; }
      const int64_t until = std::chrono::duration_cast<std::chrono::microseconds>(now - tone_from).count() * kRate / 1000000;
      for (; tone_at < until; ++tone_at)
        sound.push_back((tone_at / kRate) % 2 ? int16_t(0) : int16_t(8000 * std::sin(2 * 3.14159265358979 * tone * double(tone_at % kRate) / kRate)));
      ready = true;
    } else if (REXCVAR_GET(acfa_voice_mic) == "open") {
      if (Clock::now() >= retry) {
        ready = microphone.Open() && microphone.Read(&sound);
        if (!ready) {
          microphone.Close();
          retry = Clock::now() + std::chrono::seconds(3);
        }
      }
    } else {
      microphone.Close();
    }
    if (!ready) sound.clear();
    {
      std::lock_guard lock(v.mutex);
      v.ready = ready && v.open;
      if (!v.ready) FailAll(v);
      while (!v.packets.empty()) {
        const uint32_t packet = v.packets.front(), to = Get32(v.base, packet + kBuffer), samples = Get32(v.base, packet + kSize) / 2;
        if (sound.size() < samples) break;
        for (uint32_t i = 0; i < samples; ++i) {
          const int16_t s = sound.front();
          sound.pop_front();
          v.base[to + i * 2] = uint8_t(uint16_t(s) >> 8);
          v.base[to + i * 2 + 1] = uint8_t(s);
          if (Log()) meter.Add(s);
        }
        Put32(v.base, packet + kDone, samples * 2);
        GiveBack(v.base, packet, 0);
        v.packets.pop_front();
      }
    }
    if (sound.size() > kMostWaiting) sound.erase(sound.begin(), sound.end() - kMostWaiting);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

// The lobbies set each row's icons all the time: a line when one changes.
void LogIcon(const char* lobby, const char* icon, uint32_t row, bool shown) {
  if (!Log()) return;
  static std::mutex mutex;
  static std::map<std::pair<uint32_t, std::string>, bool> was;
  std::lock_guard lock(mutex);
  bool& now = was[{row, icon}];
  if (now == shown) return;
  now = shown;
  REXLOG_INFO("[acfa] voice: {} lobby, row {:08X}: {} icon {}", lobby, row, icon, shown ? "on" : "off");
}

}  // namespace

// XamVoiceCreate(user, flags, out: the headset)
REX_HOOK_RAW(__imp__XamVoiceCreate) {
  const uint32_t user = ctx.r3.u32, out = ctx.r5.u32;
  const bool online = tunnel::IsOpen();
  REXLOG_INFO("[acfa] voice: headset of user {} {}", user, online ? "opened" : "not opened (not ONLINE)");
  if (!online) {
    if (out) Put32(base, out, 0);
    ctx.r3.s64 = int32_t(0x80070005);  // access denied
    return;
  }
  Voice& v = TheVoice();
  {
    std::lock_guard lock(v.mutex);
    v.base = base;
    v.open = true;
    if (!v.started) {
      v.started = true;
      std::thread(Run).detach();
    }
  }
  v.changed.notify_all();
  Put32(base, out, kHandle);
  ctx.r3.u64 = 0;
}

// XamVoiceClose(headset): the game frees its packets after it, so none may be touched once this returns.
REX_HOOK_RAW(__imp__XamVoiceClose) {
  Voice& v = TheVoice();
  {
    std::lock_guard lock(v.mutex);
    v.open = v.ready = false;
    if (v.base) FailAll(v);
  }
  REXLOG_INFO("[acfa] voice: headset closed");
  ctx.r3.u64 = 0;
}

// XamVoiceSubmitPacket(headset, 1: microphone, 0: earpiece, packet)
REX_HOOK_RAW(__imp__XamVoiceSubmitPacket) {
  const uint32_t type = ctx.r4.u32, packet = ctx.r5.u32;
  if (type == 0) {
    Put32(base, packet + kDone, Get32(base, packet + kSize));
    GiveBack(base, packet, 0);
    ctx.r3.u64 = 0;
    return;
  }
  Voice& v = TheVoice();
  std::lock_guard lock(v.mutex);
  if (!v.ready) {
    ctx.r3.s64 = int32_t(kFailed);
    return;
  }
  // The game asks for packed sound and has divided the size by four; plain sound takes the whole buffer.
  if (Get32(base, packet + kFormat) != 0) {
    Put32(base, packet + kFormat, 0);
    Put32(base, packet + kSize, Get32(base, packet + kSize) * 4);
  }
  Put32(base, packet + kDone, 0);
  GiveBack(base, packet, kPending);
  v.packets.push_back(packet);
  ctx.r3.u64 = 0;
}

REX_HOOK_RAW(sub_82A186E0) {
  if (Log()) {
    static Meter meter("heard", 8000);
    for (uint32_t i = 0; i + 1 < ctx.r5.u32; i += 2) meter.Add(int16_t((base[ctx.r4.u32 + i] << 8) | base[ctx.r4.u32 + i + 1]));
  }
  __imp__sub_82A186E0(ctx, base);
}

REX_HOOK_RAW(sub_82A16B68) {
  if (Log()) {
    const uint32_t talker = ctx.r4.u32;
    REXLOG_INFO("[acfa] voice: speakers: settings {:X}, headset {}, volume bits {:08X}", Get32(base, talker + 0xC4), Get32(base, talker + 0xC0),
                Get32(base, talker + 0xB8));
  }
  __imp__sub_82A16B68(ctx, base);
}

REX_HOOK_RAW(sub_8266BD18) {
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_8266BD18(ctx, base);
  if (!tunnel::IsOpen()) return;
  for (uint32_t reader : kSpeakingReaders)
    if (caller == reader) ctx.r3.u64 = kSomeText - kOnXboxLive;
}

REX_HOOK_RAW(sub_824459A0) {
  LogIcon("versus", "speaking", ctx.r3.u32, ctx.r4.u32 != 0);
  __imp__sub_824459A0(ctx, base);
}

REX_HOOK_RAW(sub_82445A10) {
  LogIcon("versus", "muted", ctx.r3.u32, ctx.r4.u32 != 0);
  __imp__sub_82445A10(ctx, base);
}

REX_HOOK_RAW(sub_82445FE8) {
  LogIcon("co-op", "speaking", ctx.r3.u32, ctx.r4.u32 != 0);
  __imp__sub_82445FE8(ctx, base);
}

REX_HOOK_RAW(sub_82446058) {
  LogIcon("co-op", "muted", ctx.r3.u32, ctx.r4.u32 != 0);
  __imp__sub_82446058(ctx, base);
}
