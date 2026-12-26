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
// The microphone (SYSTEM, NETWORK, VOICE CHAT): OFF, and it is never opened; OPEN MIC, and it is on while there is a room; PUSH TO TALK, and it
// is on while the button is held. Windows shows its microphone sign just as long: between two presses the microphone is ready, not running.
//
// A muted pilot (MUTE on the pilot's record): the game itself asks for each player whether they are muted, and then plays nothing of theirs and
// sends them nothing, as on the console. Only who is muted comes from here instead of from Xbox Live.

#include <windows.h>

#include <audioclient.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc.h>

#include "acfa_online.h"
#include "acfa_userdata.h"
#include "acfa_voice.h"
#include "tunnel.h"

REXCVAR_DEFINE_STRING(acfa_voice_mic, "off", "ACFA", "Voice chat over ONLINE: the microphone (off: it is never opened; open: it is on in every room; push: it is on while acfa_voice_button is held)");
REXCVAR_DEFINE_STRING(acfa_voice_button, "back", "ACFA", "Voice chat: PUSH TO TALK's button (back, up, down, left, right, lstick, rstick, lb, rb)");
REXCVAR_DEFINE_INT32(acfa_voice_test_tone, 0, "ACFA", "Testing: a tone of this many Hz, one second on and one off, stands in for the microphone, which is never opened (0: off)");
REXCVAR_DEFINE_STRING(acfa_voice_test_sound, "", "ACFA", "Testing: a file of plain sound (16-bit, one channel, 16 kHz) that stands in for the microphone, over and over, instead of the tone (empty: the tone)");
REXCVAR_DEFINE_STRING(acfa_voice_test_save, "", "ACFA", "Testing: the start of two file names: what is heard of the others is saved in ..._heard.raw (8 kHz), what the centre speaker plays in ..._speaker.raw (48 kHz)");
REXCVAR_DEFINE_INT32(acfa_voice_test_listen, 0, "ACFA", "Testing: log how loud a tone of about this many Hz is in the sound the game gives to the speakers (0: off)");
REXCVAR_DEFINE_BOOL(acfa_log_voice, false, "ACFA", "Testing: log what voice chat takes in and plays");

REX_EXTERN(__imp__sub_82A186E0);  // the voice library: the mix of the others' voices, 16-bit (local talker, sound, bytes)
REX_EXTERN(__imp__sub_829BBC80);  // is this player muted? (player)
REX_EXTERN(__imp__sub_8266BD18);  // the network manager
REX_EXTERN(__imp__sub_824459A0);  // a player's row of the versus lobby: the speaking icon (row, shown)
REX_EXTERN(__imp__sub_82445A10);  // ... the muted icon
REX_EXTERN(__imp__sub_82445FE8);  // a player's row of the co-op lobby: the speaking icon
REX_EXTERN(__imp__sub_82446058);  // ... the muted icon
REX_EXTERN(__imp__sub_82446B60);  // draws a row of the versus lobby (list, row, ...): one row object, used for every player in turn
REX_EXTERN(__imp__sub_824474F8);  // ... of the co-op lobby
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
// see acfa_online.cpp), and so do the three places that make a room, search for one and join one, before they give it voice chat. These
// readers look at that byte and at nothing else of what they are given.
constexpr uint32_t kVoiceReaders[] = {0x8269BC88, 0x8268995C, 0x826A6500, 0x826A6638, 0x826A6A84};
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

// The sound standing in for the microphone, if a test gave one.
const std::vector<int16_t>& TestSound() {
  static const std::vector<int16_t> sound = [] {
    std::vector<int16_t> all;
    if (const std::string name = REXCVAR_GET(acfa_voice_test_sound); !name.empty()) {
      std::ifstream in(std::filesystem::path(name), std::ios::binary);
      for (int16_t s; in.read(reinterpret_cast<char*>(&s), 2);) all.push_back(s);
      REXLOG_INFO("[acfa] voice: {} samples of test sound stand in for the microphone", all.size());
    }
    return all;
  }();
  return sound;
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
    if (FAILED(r)) {
      capture_.Reset();
      if (r != last_error_) REXLOG_WARN("[acfa] voice: the microphone cannot be opened ({:08X})", uint32_t(r));
      last_error_ = r;
      return false;
    }
    last_error_ = S_OK;
    client_ = client;
    return true;
  }
  bool Start() {
    if (running_) return true;
    if (!Open() || FAILED(client_->Start())) return false;
    running_ = true;
    REXLOG_INFO("[acfa] voice: the PC's microphone is on");
    return true;
  }
  void Stop() {
    if (!running_) return;
    client_->Stop();
    client_->Reset();  // (nothing said before the next press is sent)
    running_ = false;
    REXLOG_INFO("[acfa] voice: the PC's microphone is off");
  }
  void Close() {
    Stop();
    capture_.Reset();
    client_.Reset();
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
  bool running_ = false;
  HRESULT last_error_ = S_OK;
};

enum class Mic { kOff, kOpen, kPush };
std::atomic<Mic> g_mic{Mic::kOff};
std::atomic<uint16_t> g_button{0x0020};
std::atomic<int64_t> g_held_at{0};  // when the talk button was last seen held (0: it is up)

int64_t Milliseconds() { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count(); }
// (the game reads the controller every frame; when it stops, in a load, a button that was held then counts as let go)
bool Talking() {
  const Mic mic = g_mic.load();
  if (mic != Mic::kPush) return mic == Mic::kOpen;
  const int64_t held = g_held_at.load();
  return held && Milliseconds() - held < 500;
}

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
  bool talked = false;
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
    const bool talking = Talking();
    if (Log() && talking != talked) REXLOG_INFO("[acfa] voice: this player is {}", talking ? "on" : "off");
    talked = talking;
    bool ready = false;
    if (tone > 0 || !TestSound().empty()) {
      const auto now = Clock::now();
      if (!talking) tone_from = {};
      else if (tone_from == Clock::time_point{}) { tone_from = now; tone_at = 0; }
      if (talking) {
        const int64_t until = std::chrono::duration_cast<std::chrono::microseconds>(now - tone_from).count() * kRate / 1000000;
        for (; tone_at < until; ++tone_at)
          sound.push_back(!TestSound().empty() ? TestSound()[size_t(tone_at) % TestSound().size()] : (tone_at / kRate) % 2 ? int16_t(0) : int16_t(8000 * std::sin(2 * 3.14159265358979 * tone * double(tone_at % kRate) / kRate)));
      }
      ready = talking;
    } else if (g_mic.load() == Mic::kOff) {
      microphone.Close();
    } else if (Clock::now() >= retry) {
      bool works = microphone.Open();
      if (works && talking) works = ready = microphone.Start() && microphone.Read(&sound);
      else microphone.Stop();
      if (!works) {
        microphone.Close();
        retry = Clock::now() + std::chrono::seconds(3);
      }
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
thread_local int g_row = -1;  // the row being drawn
void LogIcon(const char* lobby, const char* icon, bool shown) {
  if (!Log()) return;
  const int row = g_row;
  static std::mutex mutex;
  static std::map<std::pair<int, std::string>, bool> was;
  std::lock_guard lock(mutex);
  bool& now = was[{row, icon}];
  if (now == shown) return;
  now = shown;
  REXLOG_INFO("[acfa] voice: {} lobby, row {}: {} icon {}", lobby, row, icon, shown ? "on" : "off");
}

// The muted pilots, one name on a line.
std::filesystem::path MutedFile() {
  const std::filesystem::path root = AcfaPlayerFolder();
  return root.empty() ? root : root / "muted_pilots.txt";
}
struct Muted {
  bool read = false;
  std::set<std::string> names;
};
Muted& TheMuted() {
  static Muted& muted = *new Muted;
  if (!muted.read) {
    muted.read = true;
    std::ifstream in(MutedFile());
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty()) muted.names.insert(line);
    }
  }
  return muted;
}
std::mutex g_muted_mutex;

// The SDK's own version of a console call that is defined anew here.
PPCFunc* SdkFunction(const char* name) {
  for (const wchar_t* dll : {L"rexruntime.dll", L"rexruntimerd.dll", L"rexruntimed.dll"})
    if (HMODULE module = GetModuleHandleW(dll))
      if (FARPROC f = GetProcAddress(module, name)) return reinterpret_cast<PPCFunc*>(f);
  REXLOG_ERROR("[acfa] voice: the SDK's {} was not found", name);
  return nullptr;
}

// For the tests: one sound saved to a file as it is played.
void Save(const char* which, const std::vector<int16_t>& sound) {
  static const std::string start = REXCVAR_GET(acfa_voice_test_save);
  if (start.empty()) return;
  static std::mutex mutex;
  static std::map<std::string, std::ofstream> files;
  std::lock_guard lock(mutex);
  std::ofstream& out = files[which];
  if (!out.is_open()) out.open(std::filesystem::path(start + "_" + which + ".raw"), std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(sound.data()), std::streamsize(sound.size() * 2));
  out.flush();
}

// Every half second: the strongest tone within 40 Hz of the one listened for, in the finished sound (48 kHz, frames of 256 samples for each of six
// speakers, one speaker after the other), as loud as 16-bit sound counts it: in the centre speaker, the only one the game plays voices in, and in
// the two front ones, where the music is.
void Listen(const uint8_t* base, uint32_t frame, int wanted) {
  constexpr int kFrame = 256, kOutputRate = 48000;
  static std::vector<float> centre, front;
  const auto sample = [&](int speaker, int i) { return std::bit_cast<float>(Get32(base, frame + uint32_t(speaker * kFrame + i) * 4)); };
  for (int i = 0; i < kFrame; ++i) {
    centre.push_back(sample(2, i));
    front.push_back(sample(0, i) + sample(1, i));
  }
  if (int(centre.size()) < kOutputRate / 2) return;
  const auto strongest = [&](const std::vector<float>& sound) {
    double best = 0;
    int tone = 0;
    for (int hz = wanted - 40; hz <= wanted + 40; hz += 4) {
      const double k = 2 * std::cos(2 * 3.14159265358979 * hz / kOutputRate);
      double a = 0, b = 0;
      for (float s : sound) { const double c = s + k * a - b; b = a; a = c; }
      const double power = a * a + b * b - k * a * b;
      if (power > best) { best = power; tone = hz; }
    }
    return std::pair(tone, int(2 * std::sqrt(best) / double(sound.size()) * 32767));
  };
  const auto [tone, level] = strongest(centre);
  const auto [other, music] = strongest(front);
  REXLOG_INFO("[acfa] voice: speakers play {} Hz at {} in the centre ({} Hz at {} in front)", tone, level, other, music);
  centre.clear();
  front.clear();
}

}  // namespace

void AcfaVoiceApplySettings() {
  const std::string mic = REXCVAR_GET(acfa_voice_mic), button = REXCVAR_GET(acfa_voice_button);
  g_mic = mic == "open" ? Mic::kOpen : mic == "push" ? Mic::kPush : Mic::kOff;
  static const std::map<std::string, uint16_t> buttons = {{"back", 0x0020}, {"up", 0x0001}, {"down", 0x0002}, {"left", 0x0004}, {"right", 0x0008},
                                                          {"lstick", 0x0040}, {"rstick", 0x0080}, {"lb", 0x0100}, {"rb", 0x0200}};
  const auto it = buttons.find(button);
  g_button = it == buttons.end() ? uint16_t(0x0020) : it->second;
  g_held_at = 0;
}

// BACK opens the game's MESSAGE window in the lobbies, so with PUSH TO TALK on it, held to talk, it would open that each time. ONLINE, the game is
// not told of BACK while it is down: a tap reaches it when the button is let go, and one held for longer was for talking. Other talk buttons, and
// BACK with any other setting, stay as they are.
uint16_t AcfaVoicePad(uint16_t buttons) {
  constexpr uint16_t kBack = 0x0020;
  constexpr int64_t kTapMs = 300, kPressMs = 100;  // a tap is shorter than this; the game then gets a press this long
  static std::atomic<int64_t> down_since{0}, press_until{0};
  const int64_t now = Milliseconds();
  g_held_at = (buttons & g_button.load()) ? now : 0;
  if (g_mic.load() != Mic::kPush || g_button.load() != kBack || !tunnel::IsOpen()) {
    down_since = press_until = 0;
    return buttons;
  }
  if (buttons & kBack) {
    if (!down_since.load()) down_since = now;
    return buttons & ~kBack;
  }
  if (const int64_t since = down_since.exchange(0); since && now - since < kTapMs) press_until = now + kPressMs;
  return now < press_until.load() ? buttons | kBack : buttons;
}

bool AcfaVoiceMuted(const std::string& pilot) {
  std::lock_guard lock(g_muted_mutex);
  return !pilot.empty() && TheMuted().names.count(pilot) != 0;
}

void AcfaVoiceMute(const std::string& pilot, bool muted) {
  if (pilot.empty()) return;
  std::lock_guard lock(g_muted_mutex);
  Muted& m = TheMuted();
  if (muted) m.names.insert(pilot); else m.names.erase(pilot);
  if (const auto file = MutedFile(); !file.empty()) {
    std::ofstream out(file, std::ios::trunc);
    for (const std::string& name : m.names) out << name << "\n";
  }
  REXLOG_INFO("[acfa] voice: '{}' is {}", pilot, muted ? "muted" : "no longer muted");
}

// XamUserCheckPrivilege(user, privilege, out: allowed). The voice library asks whether this account may talk to everybody (Communications), or to
// friends only: with neither it takes nothing from the microphone and plays nobody. There is no Xbox Live account to ask, and the SDK says no
// to everything. ONLINE, the player's own VOICE CHAT setting decides instead; every other question gets the SDK's answer.
REX_HOOK_RAW(__imp__XamUserCheckPrivilege) {
  constexpr uint32_t kCommunications = 0xFC;
  const uint32_t privilege = ctx.r4.u32, out = ctx.r5.u32;
  static PPCFunc* const sdk = SdkFunction("__imp__XamUserCheckPrivilege");
  if (sdk) sdk(ctx, base);
  else { if (out) Put32(base, out, 0); ctx.r3.u64 = 0; }
  if (privilege != kCommunications || ctx.r3.u32 != 0 || !out || !tunnel::IsOpen()) return;
  Put32(base, out, 1);
  static bool logged = false;
  if (Log() && !logged) REXLOG_INFO("[acfa] voice: the game asked whether this player may talk: yes");
  logged = true;
}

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
  AcfaVoiceApplySettings();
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

// XAudioSubmitRenderDriverFrame(driver, the finished sound): what the speakers play, for the tests.
REX_HOOK_RAW(__imp__XAudioSubmitRenderDriverFrame) {
  static PPCFunc* const sdk = SdkFunction("__imp__XAudioSubmitRenderDriverFrame");
  static const int listen = REXCVAR_GET(acfa_voice_test_listen);
  if (listen > 0 && ctx.r4.u32) Listen(base, ctx.r4.u32, listen);
  static const bool save = !REXCVAR_GET(acfa_voice_test_save).empty();
  if (save && ctx.r4.u32) {
    std::vector<int16_t> centre;
    for (uint32_t i = 512; i < 768; ++i) centre.push_back(int16_t(std::clamp(std::bit_cast<float>(Get32(base, ctx.r4.u32 + i * 4)) * 32767.0f, -32767.0f, 32767.0f)));
    Save("speaker", centre);
  }
  if (sdk) sdk(ctx, base);
}

REX_HOOK_RAW(sub_82A186E0) {
  static const bool save = !REXCVAR_GET(acfa_voice_test_save).empty();
  if (save) {
    std::vector<int16_t> heard;
    for (uint32_t i = 0; i + 1 < ctx.r5.u32; i += 2) heard.push_back(int16_t((base[ctx.r4.u32 + i] << 8) | base[ctx.r4.u32 + i + 1]));
    Save("heard", heard);
  }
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

// A player's console ID (player): only voice asks for it, to tell the talkers of a room apart and to find out which one is this player. The SDK
// gives every PC the same ID, so with it everybody would be taken for this player, and at most one of the others be heard. Over ONLINE the
// others get one each, made of their address in the match's connection; this player keeps the PC's.
REX_EXTERN(__imp__sub_829C56F0);
REX_HOOK_RAW(sub_829C56F0) {
  const uint32_t address = tunnel::IsOpen() ? AcfaOnlineAddressOf(base, ctx.r3.u32) : 0;
  __imp__sub_829C56F0(ctx, base);
  if (address && ctx.r3.u64) ctx.r3.u64 = 0xB13E000000000000ull | address;
}

REX_HOOK_RAW(sub_829BBC80) {
  if (tunnel::IsOpen()) ctx.r3.u64 = AcfaVoiceMuted(AcfaOnlinePilotOf(base, ctx.r3.u32));
  else __imp__sub_829BBC80(ctx, base);
}

REX_HOOK_RAW(sub_8266BD18) {
  const uint32_t caller = uint32_t(ctx.lr);
  __imp__sub_8266BD18(ctx, base);
  if (!tunnel::IsOpen()) return;
  for (uint32_t reader : kVoiceReaders)
    if (caller == reader) ctx.r3.u64 = kSomeText - kOnXboxLive;
}

REX_HOOK_RAW(sub_82446B60) {
  g_row = ctx.r4.s32;
  __imp__sub_82446B60(ctx, base);
}

REX_HOOK_RAW(sub_824474F8) {
  g_row = ctx.r4.s32;
  __imp__sub_824474F8(ctx, base);
}

REX_HOOK_RAW(sub_824459A0) {
  LogIcon("versus", "speaking", ctx.r4.u32 != 0);
  __imp__sub_824459A0(ctx, base);
}

REX_HOOK_RAW(sub_82445A10) {
  LogIcon("versus", "muted", ctx.r4.u32 != 0);
  __imp__sub_82445A10(ctx, base);
}

REX_HOOK_RAW(sub_82445FE8) {
  LogIcon("co-op", "speaking", ctx.r4.u32 != 0);
  __imp__sub_82445FE8(ctx, base);
}

REX_HOOK_RAW(sub_82446058) {
  LogIcon("co-op", "muted", ctx.r4.u32 != 0);
  __imp__sub_82446058(ctx, base);
}
