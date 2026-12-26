// acfa - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/devices/host_path_entry.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/input/input_system.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window_listener.h>
#include <rex/system.h>

#include <rex/input/flags.h>

#include "acfa_controllers.h"
#include "acfa_hooks.h"
#include "acfa_input_menu.h"
#include "acfa_mouse_look.h"
#include "acfa_mouse_menu.h"
#include "acfa_test_input.h"
#include "acfa_test_pad.h"
#include "acfa_menu_patch.h"
#include "acfa_regulations.h"
#include "acfa_relaunch.h"
#include "acfa_toast.h"
#include "acfa_userdata.h"
#include "acfa_keyboard.h"
#include "acfa_online.h"
#include "acfa_perf_overlay.h"
#include "acfa_video_menu.h"

void AcfaEarlyProfileId();  // acfa_netlog.cpp (acfa_xuid_offset)

REXCVAR_DECLARE(std::string, user_data_root);
REXCVAR_DECLARE(std::string, cache_root);
REXCVAR_DECLARE(bool, acfa_list_settings);
REXCVAR_DECLARE(bool, acfa_background_input);
REXCVAR_DECLARE(bool, acfa_keyboard_only);

// Asks the window for the next key the player presses, for the KEYBOARD
// CONFIGURATION screen. While a request is waiting, key presses are consumed
// (so they do nothing else); modifier keys alone are skipped so that a
// combination like Shift+Up can be captured, and Esc cancels.
class AcfaKeyCapture : public rex::ui::WindowInputListener {
 public:
  void Request(std::function<void(std::string)> done) {
    std::lock_guard<std::mutex> lock(mutex_);
    done_ = std::move(done);
  }
  void Cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    done_ = nullptr;
  }
  void OnKeyDown(rex::ui::KeyEvent& e) override {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!done_) return;
    }
    e.set_handled(true);
    if (e.prev_state()) return;  // auto-repeat
    using VK = rex::ui::VirtualKey;
    const VK vk = e.virtual_key();
    if (vk == VK::kShift || vk == VK::kControl || vk == VK::kMenu) return;
    std::string name;
    if (vk != VK::kEscape) {
      name = rex::ui::VirtualKeyToString(vk);
      if (name.empty()) return;  // not a key the SDK can name
      if (e.is_alt_pressed()) name = "Alt+" + name;
      if (e.is_ctrl_pressed()) name = "Ctrl+" + name;
      if (e.is_shift_pressed()) name = "Shift+" + name;
    }
    std::function<void(std::string)> done;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      done = std::move(done_);
      done_ = nullptr;
    }
    if (done) done(name);
  }

 private:
  std::mutex mutex_;
  std::function<void(std::string)> done_;
};

class AcfaApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<AcfaApp>(new AcfaApp(ctx, "acfa",
        PPCImageConfig));
  }

  // The game expects the console's hard-drive cache partition at cache:\ and
  // probes it before every disc read. The SDK leaves it unmounted, which works
  // (the game falls back to game:\) but logs three lines per probe. Back it
  // with a real, writable host folder so the probes get a clean answer.
  // The SDK tells the input system to ignore the controller whenever the
  // window has lost focus. Replace that test with one that does not look at
  // focus, so the game keeps its controller when another window is clicked.
  // This only helps the XInput driver (input_backend = xinput): the SDL
  // driver also clears its pads in its own focus handler, which cannot be
  // reached from here. (The keyboard emulation tracks focus itself, so typing
  // elsewhere never reaches the game.) The mouse-over-overlay part of the
  // SDK's test stays.
  void OnPostSetup() override {
    AcfaKeysApplyDefaultBindings();
    AcfaOnlineSetNotice([this](const std::string& news) {
      app_context().CallInUIThread(
          [this, news] { AcfaToast::Show(imgui_drawer(), AcfaToast::Kind::kInfo, "ONLINE", news); });
    });
    // Our device assignment (the default, plus the keyboard-only switch).
    if (runtime()) {
      if (auto* input = static_cast<rex::input::InputSystem*>(runtime()->input_system())) {
        AcfaInstallTestPad(input, window());
        input->SetDeviceAssignment(AcfaMakeDeviceAssignment());
        AcfaInstallMouseLook(input, window());
        AcfaSetKeyboardOnly(REXCVAR_GET(acfa_keyboard_only));
      }
    }
    if (!REXCVAR_GET(acfa_background_input) || !runtime()) {
      return;
    }
    if (auto* input = static_cast<rex::input::InputSystem*>(runtime()->input_system())) {
      input->SetActiveCallback([this]() {
        if (window() && !window()->HasFocus()) {
          static std::atomic<bool> logged{false};
          if (!logged.exchange(true)) {
            REXLOG_INFO("[acfa] input: the window lost focus; the controller stays active");
          }
        }
        const bool active = !imgui_drawer() || !imgui_drawer()->GetIO().WantCaptureMouse;
        static std::atomic<bool> was{true};
        if (was.exchange(active) != active) REXLOG_INFO("[acfa] input: the controller is {}", active ? "active again" : "off, the overlay has the mouse");
        return active;
      });
    }
  }

  void OnPostLoadXexImage() override {
    AcfaEarlyProfileId();  // (before the game looks for saves, which are kept by profile ID)
    auto* fs = runtime()->file_system();
    std::error_code ec;

    auto cache_dir = cache_root() / "title_cache";
    std::filesystem::create_directories(cache_dir, ec);
    if (!ec) {
      // The menu additions: patched copies of the scene scripts and of each
      // language's menu archive are kept in the cache folder and read in
      // place of the game's own.
      bool video = false;
      const auto redirects = AcfaInstallSystemMenuPatch(game_data_root(), cache_dir, &video);
      int swapped = 0;
      for (const auto& r : redirects) {
        if (RedirectGameFile(fs, r.guest_path, r.host_file)) {
          ++swapped;
        } else {
          REXLOG_WARN("[acfa] menu: could not redirect {} to {}", r.guest_path, r.host_file.string());
        }
      }
      REXLOG_INFO("[acfa] menu: {} archive(s) read from the cache folder", swapped);
      AcfaVideoMenuSetAvailable(swapped > 0 && video);

      constexpr const char* kCacheMount = "\\Device\\AcfaCache";
      auto device =
          std::make_unique<rex::filesystem::HostPathDevice>(kCacheMount, cache_dir, false);
      if (device->Initialize() && fs->RegisterDevice(std::move(device))) {
        fs->RegisterSymbolicLink("cache:", kCacheMount);
      }
    }

    // Regulations live in the player's folder, not the game folder. The game
    // always asks for game:\param\regulation.bin: its own file layer rejects
    // device names it doesn't know, so the path can't be changed, and the VFS
    // resolves the folder before the file, so a per-file link is never
    // consulted. Instead, swap that one file entry in the mounted game folder
    // for one backed by the player's copy. If the player's folder has no file
    // (nothing could be downloaded), nothing is swapped and the game reads its
    // disc copy.
    const auto user_regulation = AcfaRegulationDir(user_data_root()) / "regulation.bin";
    if (std::filesystem::is_regular_file(user_regulation, ec)) {
      if (RedirectGameFile(fs, "game:\\param\\regulation.bin", user_regulation)) {
        REXLOG_INFO("[acfa] regulations: loading from {}", user_regulation.string());
      } else {
        REXLOG_WARN("[acfa] regulations: could not redirect to {}; using the disc file",
                    user_regulation.string());
      }
    }
  }

  // Makes an existing file in a mounted host folder read from a different
  // host file. The guest path, name and position in the folder stay the same;
  // only the backing file (and so its size and contents) changes.
  static bool RedirectGameFile(rex::filesystem::VirtualFileSystem* fs, std::string_view guest_path,
                               const std::filesystem::path& host_file) {
    rex::filesystem::Entry* original = fs->ResolvePath(guest_path);
    if (!original || !original->parent()) {
      return false;
    }
    rex::filesystem::FileInfo info;
    if (!rex::filesystem::GetInfo(host_file, &info)) {
      return false;
    }
    rex::filesystem::Entry* parent = original->parent();
    std::unique_ptr<rex::filesystem::Entry> replacement(
        rex::filesystem::HostPathEntry::Create(original->device(), parent, host_file, info));
    if (!replacement) {
      return false;
    }
    // Entry exposes its children read-only; this is the one place we need to
    // replace one. The game may already be running, so hold the VFS's global
    // lock for the swap, and deliberately leak the old entry instead of
    // destroying it: an open file handle could still point at it, and it is
    // one small object.
    auto& children =
        const_cast<std::vector<std::unique_ptr<rex::filesystem::Entry>>&>(parent->children());
    rex::thread::global_critical_region region;
    auto lock = region.Acquire();
    for (auto& child : children) {
      if (child.get() == original) {
        (void)child.release();
        child = std::move(replacement);
        return true;
      }
    }
    return false;
  }

  // Player data (saves, profile, shader cache, regulations, settings, logs)
  // goes under "<Saved Games>\Armored Core For Answer". The game folder is only read.
  //
  // If no game folder was configured, look for a "game_fa" folder holding
  // default.xex next to the executable or in any parent directory, so the
  // build runs without command-line arguments.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    std::error_code ec;
    const auto exe_dir = paths.config_path.parent_path();

    AcfaIgnoreVirtualControllers();

    // Without a settings file no graphics plugin was named and the window stayed black. There is only the one;
    // a settings file or the command line still has the last word.
    if (rex::cvar::GetFlagByName("gpu_plugin").empty()) {
      rex::cvar::SetFlagByName("gpu_plugin", "xenos");
    }

    if (!REXCVAR_GET(user_data_root).empty() && !rex::cvar::GetFlagByName("acfa_test_input").empty()) {
      // (a test copy, tools\fa_nav.ps1 Fa-LaunchTest: its settings file is in its own data folder, as in Armored Core 4. Without this the
      // copies' OK in a settings screen wrote the file beside the executable, which every copy and every later run then read)
      paths.config_path = std::filesystem::path(REXCVAR_GET(user_data_root)) / paths.config_path.filename();
    }
    if (REXCVAR_GET(user_data_root).empty()) {
      if (auto user_root = AcfaUserDataRoot(); !user_root.empty()) {
        std::filesystem::create_directories(user_root, ec);
        if (!ec) {
          paths.user_data_root = user_root;
          if (REXCVAR_GET(cache_root).empty()) {
            paths.cache_root = user_root / "cache";
          }
          // Settings move with the player's data. Carry over an existing
          // settings file from beside the executable the first time.
          const auto new_config = user_root / paths.config_path.filename();
          if (!std::filesystem::exists(new_config, ec) &&
              std::filesystem::exists(paths.config_path, ec)) {
            std::filesystem::copy_file(paths.config_path, new_config, ec);
          }
          paths.config_path = new_config;
        }
      }
    }

    // The settings overlay can save paths that make the file unreadable; put
    // them right before the SDK loads it. (Logging isn't up yet, so the
    // outcome is reported in OnPostInitLogging.)
    config_repaired_ = AcfaRepairConfigPaths(paths.config_path);

    // Four graphics settings For Answer needs. They belong to the graphics
    // plugin and are read when the graphics start, which is before any of
    // this application's later hooks run (setting them from code was tried
    // and came too late), so they are written to the settings file, once, if
    // it does not name them. The player can change them there.
    //
    // execute_unclipped_draw_vs_on_cpu = true: without it the ACSIS (garage)
    // top screen shows only the AC: its menu, title and frames are missing,
    // though the buttons work. That screen draws the AC into a render target
    // of its own that shares the console's drawing memory with the main one,
    // and the SDK takes a draw without clipping to cover all of that memory,
    // so the main one's picture is thrown away. With it the SDK works out how
    // far such a draw really reaches. (The SDK has it on from 0.12.0.) Seen
    // 2026-12-22.
    //
    // Until then the port chose the SDK's exact drawing path for this
    // (render_target_path_d3d12 = "rov"), which costs the card about a fifth
    // more in a fight. A settings file from that time still names it; it is
    // taken back once, when the new setting is added. Empty is the SDK's own
    // choice: the exact path on Intel's graphics, the fast one on others.
    //
    // readback_resolve = "fast": the game paints the mission's AC by drawing
    // its textures on the graphics card and reading the result back. Without
    // read-back the AC in a mission is black with red stripes, while the one
    // in the garage, which is drawn directly, is fine. "fast" is enough and
    // held 60 frames a second; "full" also works (58). Seen 2026-12-06 in
    // "Attack on Line Ark".
    //
    // clear_memory_page_state = false and d3d12_submit_on_primary_buffer_end
    // = false: with the SDK's defaults everything the game sent to the card
    // counts as old at the end of every frame and is sent again, and the work
    // goes to the card in many small pieces. Measured 2026-12-22, four copies
    // on one card in a fight, card time per frame and copy: 6.5 ms with the
    // defaults, 5.3 with both off.
    {
      bool exact = false, named = false;
      std::ifstream in(paths.config_path);
      for (std::string line; std::getline(in, line);) {
        const size_t at = line.find_first_not_of(" \t");
        if (at == std::string::npos) continue;
        if (line.compare(at, 32, "execute_unclipped_draw_vs_on_cpu") == 0 && line.find_first_of(" \t=", at) == at + 32) named = true;
        if (line.compare(at, 24, "render_target_path_d3d12") == 0 && line.find("\"rov\"", at) != std::string::npos) exact = true;
      }
      in.close();
      if (exact && !named) AcfaUpdateConfigValues(paths.config_path, {{"render_target_path_d3d12", "\"\""}});
    }
    AcfaAddConfigDefaults(paths.config_path,
                          {{"execute_unclipped_draw_vs_on_cpu", "true"},
                           {"readback_resolve", "\"fast\""},
                           {"clear_memory_page_state", "false"},
                           {"d3d12_submit_on_primary_buffer_end", "false"}});
    // The SDK's refresh rate stays 60: a higher one does not make For Answer
    // faster and slows its menus. FRAME RATE is the port's own setting,
    // acfa_frame_rate (see acfa_hooks.cpp). A file that asks the SDK for more
    // (the row set it up to 0.5.3) is put right before the SDK reads it.
    {
      std::ifstream in(paths.config_path);
      std::string line;
      bool high = false;
      while (std::getline(in, line)) {
        const size_t at = line.find("video_mode_refresh_rate");
        const size_t eq = line.find('=');
        if (at == std::string::npos || eq == std::string::npos || line.find_first_not_of(" \t") != at) continue;
        high = std::atof(line.c_str() + eq + 1) > 61.0;
      }
      in.close();
      if (high) AcfaUpdateConfigValues(paths.config_path, {{"video_mode_refresh_rate", "60.000000"}});
    }
    settings_file_ = paths.config_path;

    if (paths.game_data_root.empty()) {
      auto dir = exe_dir;
      for (int i = 0; i < 8 && !dir.empty(); ++i) {
        auto candidate = dir / "game_fa";
        if (std::filesystem::is_regular_file(candidate / "default.xex", ec)) {
          paths.game_data_root = candidate;
          break;
        }
        auto parent = dir.parent_path();
        if (parent == dir) {
          break;
        }
        dir = parent;
      }
    }
  }

  // Logs go with the rest of the player's data unless log_file says otherwise.
  void OnConfigureLogging(rex::LogConfig& config) override {
    if (auto user_root = AcfaUserDataRoot(); !user_root.empty()) {
      config.log_dir = user_root / "logs";
    }
  }

  // First line of every log: which version of the port this is.
  void OnPostInitLogging() override {
    REXLOG_INFO("[acfa] Armored Core For Answer recomp v{}", ACFA_RECOMP_VERSION);
    REXLOG_INFO("[acfa] player data folder: {}", user_data_root().string());
    if (const std::string test = rex::cvar::GetFlagByName("acfa_test_saved_games"); !test.empty()) {
      REXLOG_INFO("[acfa] test: {} stands in for Windows' Saved Games, {}", test, AcfaWindowsSavedGames().string());
    }
    if (config_repaired_) {
      REXLOG_INFO("[acfa] settings: rewrote backslash paths in the settings file so it loads");
    }
  }

  // Runs once logging and the window are up but before anything is mounted,
  // which is the point where the regulation file can still be put in place.
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
                                                 std::function<void(rex::PathConfig)> resume) override {
    const auto regulation_dir = AcfaRegulationDir(defaults.user_data_root);

    // Controller mapping list: kept with the player's data. Point the SDK at
    // it unless the player has named a file of their own.
    const auto controller_db = AcfaControllerDbPath(defaults.user_data_root);
    if (REXCVAR_GET(hid_mappings_file) == "gamecontrollerdb.txt") {
      REXCVAR_SET(hid_mappings_file, controller_db.generic_string());
    }
    const bool want_controller_db = AcfaControllerDbWanted(controller_db);

    // Normal launch: the files are in place. Local checks only, no network,
    // nothing on screen.
    // For Answer's regulation updates are not handled yet (see ROADMAP).
    const bool want_regulations = false;
    if (!want_regulations && !want_controller_db) {
      return defaults;
    }

    // Otherwise the check touches the network. Run it on a worker thread, in
    // parallel with the game starting up, so the launch never waits on it (a
    // stalled download on the UI thread gets the process flagged as hung and
    // closed by Windows). The game starts on its disc regulation file; when
    // the download lands, the file is swapped in underneath it and the game
    // picks it up the next time it reloads regulations.
    //
    // The controller mapping list is fetched the same way, quietly: it only
    // matters for pads SDL doesn't know, and it is read when input starts, so
    // a fresh copy is used from the next launch.
    if (want_regulations) {
      AcfaToast::Show(imgui_drawer(), AcfaToast::Kind::kInfo, "Regulation files",
                     "Downloading regulation files 1.10 - 1.60...", 120.0);
    }
    if (regulation_worker_.joinable()) {
      regulation_worker_.join();
    }
    regulation_worker_ = std::thread([this, game_root = defaults.game_data_root, regulation_dir,
                                      controller_db, want_regulations] {
      if (!want_regulations) {
        AcfaEnsureControllerDb(controller_db);
        return;
      }
      AcfaRegulationResult result = AcfaEnsureRegulations(game_root, regulation_dir);
      app_context().CallInUIThread([this, regulation_dir, result = std::move(result)] {
        ShowRegulationResult(result);
        // If the game folder is already mounted, redirect now. If not, the
        // file is on disk and OnPostLoadXexImage will redirect when it runs.
        if (result.status == AcfaRegulationStatus::kInstalled && runtime() &&
            runtime()->file_system()) {
          const auto user_regulation = regulation_dir / "regulation.bin";
          if (RedirectGameFile(runtime()->file_system(), "game:\\param\\regulation.bin",
                               user_regulation)) {
            REXLOG_INFO("[acfa] regulations: now loading from {} (swapped in while running)",
                        user_regulation.string());
          }
        }
      });
      AcfaEnsureControllerDb(controller_db);
    });
    return defaults;
  }

  // Replaces the "checking" notice with the outcome.
  void ShowRegulationResult(const AcfaRegulationResult& result) {
    switch (result.status) {
      case AcfaRegulationStatus::kInstalled:
        AcfaToast::Show(imgui_drawer(), AcfaToast::Kind::kInfo, "Regulation files", result.message);
        break;
      case AcfaRegulationStatus::kFailed:
      case AcfaRegulationStatus::kDisabled:
        AcfaToast::Show(imgui_drawer(), AcfaToast::Kind::kWarning, "Regulation files",
                       result.message, 15.0);
        break;
      case AcfaRegulationStatus::kAlreadyInstalled:
      case AcfaRegulationStatus::kSkipped:
        // Nothing worth reporting; take the "checking" notice down quickly.
        AcfaToast::Show(imgui_drawer(), AcfaToast::Kind::kInfo, "Regulation files", result.message,
                       2.0);
        break;
    }
  }

  void OnShutdown() override {
    if (regulation_worker_.joinable()) {
      regulation_worker_.join();
    }
  }

  // The game has no "exit to desktop" of its own (a console title never
  // needed one), so give the host window a quit key and a fullscreen toggle.
  // Both are rebindable from the F4 settings overlay.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    AcfaCreatePerfOverlay(drawer);
    AcfaSetGameRoot(game_data_root());
    AcfaCreateKeyboardOverlay(drawer, immediate_drawer());
    rex::ui::RegisterBind("bind_quit", "F10", "Quit the game", [this] {
      if (window()) {
        window()->RequestClose();
      }
    });
    // The VIDEO OPTIONS screen changes settings on a game thread; window
    // changes and the settings file are handled on the UI thread.
    // Developer aid: --acfa_list_settings=true writes every setting the SDK and
    // its plugins know about (type, when it applies, allowed values,
    // description) to settings_list.txt in the player data folder.
    if (REXCVAR_GET(acfa_list_settings)) {
      std::ofstream out(user_data_root() / "settings_list.txt");
      for (const auto& f : rex::cvar::GetRegistry()) {
        const char* when = f.lifecycle == rex::cvar::Lifecycle::kHotReload   ? "live"
                           : f.lifecycle == rex::cvar::Lifecycle::kInitOnly ? "init-only"
                                                                            : "restart";
        out << f.category << " | " << f.name << " | " << when << " | default " << f.default_value
            << " | now " << (f.getter ? f.getter() : std::string()) << " | allowed";
        for (const auto& v : f.constraints.allowed_values) out << ' ' << v;
        if (f.constraints.min) out << " min " << *f.constraints.min;
        if (f.constraints.max) out << " max " << *f.constraints.max;
        out << " | " << f.description << '\n';
      }
    }
    // The game starts in its menus: show them 16:9 from the first frame.
    AcfaApplyPictureShape();
    AcfaVideoMenuSetHost({
        [this](bool fullscreen, bool reapply) {
          app_context().CallInUIThread([this, fullscreen, reapply] {
            if (!window()) return;
            if (window()->IsFullscreen() && fullscreen && reapply) {
              window()->SetFullscreen(false);
            }
            if (window()->IsFullscreen() != fullscreen) {
              window()->SetFullscreen(fullscreen);
            }
          });
        },
        [this](int width, int height) {
          app_context().CallInUIThread([this, width, height] {
            if (!window()) return;
            uint32_t w = uint32_t(width), h = uint32_t(height);
            if (w == 0 || h == 0) {
              rex::ui::Window::ResolveConfiguredLogicalSize(w, h);
            }
            const bool fullscreen = window()->IsFullscreen();
            if (fullscreen) window()->SetFullscreen(false);
            window()->SetDesiredLogicalSize(w, h);
            if (fullscreen) window()->SetFullscreen(true);
          });
        },
        [this] {
          // Press the F3 key as far as the SDK's key binds can tell.
          app_context().CallInUIThread([this] {
            if (!window()) return;
            const rex::ui::VirtualKey key =
                rex::ui::ParseVirtualKey(rex::cvar::GetFlagByName("bind_debug_overlay"));
            if (key == rex::ui::VirtualKey::kNone) return;
            rex::ui::KeyEvent event(window(), key, 1, false, false, false, false, false);
            rex::ui::ProcessKeyEvent(event);
          });
        },
        [this](std::vector<std::pair<std::string, std::string>> values) {
          if (!AcfaUpdateConfigValues(settings_file_, values)) {
            REXLOG_WARN("[acfa] settings: could not write {}", settings_file_.string());
          }
        },
    });
    // The System menu's QUIT TO DESKTOP button does the same. It is pressed
    // on a game thread, so hand the close over to the UI thread.
    AcfaSetQuitToDesktopHandler([this] {
      app_context().CallInUIThread([this] {
        if (window()) {
          window()->RequestClose();
        }
      });
    });
    // Changing a setting the game only reads at start-up offers a restart:
    // start the game again, then close this copy.
    window()->AddInputListener(&key_capture_, 1000);
    window()->AddInputListener(AcfaMouseMenuListener(), 1100);
    AcfaTestInputStart(window(), [this](std::function<void()> f) { app_context().CallInUIThread(std::move(f)); });  // (testing, acfa_test_input: this copy's own mouse and keyboard; nothing without the setting)
    AcfaMouseMenuSetHost({[this]() -> std::pair<uint32_t, uint32_t> {
      return window() ? std::make_pair(window()->GetActualPhysicalWidth(), window()->GetActualPhysicalHeight())
                      : std::make_pair(0u, 0u);
    }, [this](bool on) {
      app_context().CallInUIThread([this, on] { if (window()) window()->SetRelativeMouseMode(on); });
    }});
    AcfaKeysSetHost({
        [this](std::function<void(std::string)> done) { key_capture_.Request(std::move(done)); },
        [this] { key_capture_.Cancel(); },
        [this](std::vector<std::pair<std::string, std::string>> values) {
          if (!AcfaUpdateConfigValues(settings_file_, values)) {
            REXLOG_WARN("[acfa] settings: could not write {}", settings_file_.string());
          }
        },
    });
    AcfaSetRestartHandler([this] {
      app_context().CallInUIThread([this] {
        if (AcfaRelaunchSelf() && window()) {
          window()->RequestClose();
        }
      });
    });
    rex::ui::RegisterBind("bind_fullscreen", "F11", "Toggle fullscreen", [this] {
      if (window()) {
        window()->SetFullscreen(!window()->IsFullscreen());
      }
    });
  }

 private:
  std::thread regulation_worker_;
  AcfaKeyCapture key_capture_;
  bool config_repaired_ = false;
  std::filesystem::path settings_file_;  // where the VIDEO OPTIONS screen saves
};
