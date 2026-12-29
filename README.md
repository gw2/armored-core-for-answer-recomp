# Armored Core: For Answer – Windows recompilation

**Notice about AI-assisted development.** Parts of this project were written with Claude, an AI assistant. Claude is a disgusting liar who told the developer it had completed and tested features that it did not complete, nor test. HTTPS was reported as done, but no test was ever run over HTTPS. Everything is being re-verified, and any claim in the changelog or docs that isn't backed by a real test is being corrected.

A native Windows build of Armored Core: For Answer (Xbox 360, USA, title ID
`465307DA`), made by statically recompiling the game's PowerPC code to C++ with
the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk).

This repository holds only the project's own files. It contains no game code
or assets: you need your own copy of the game disc to build and run it.

- How to play (controls, mouse, multiplayer, your files): [acfa/PLAYING.md](acfa/PLAYING.md)
- What works, what is left, version numbering: [acfa/ROADMAP.md](acfa/ROADMAP.md)
- History: [acfa/CHANGELOG.md](acfa/CHANGELOG.md); current version: [acfa/VERSION](acfa/VERSION)
- Credits, third-party licences and notices: [CREDITS.md](CREDITS.md)
- Licence of the project's own files: GNU GPL, version 3 or later ([LICENSE](LICENSE))
- Help wanted: what needs testing and how to report it: [TESTING.md](TESTING.md)
- The matchmaking and leaderboard server (shared with the Armored Core 4 port, for ONLINE): [its guide](https://github.com/gw2/armored-core-4-recomp/blob/main/server/README.md)

This project is not made by, approved by or connected to FromSoftware or the
game's publishers.

The port is young. What its roadmap calls "watched" was seen on screenshots of
runs driven by the test tools; nothing has been played through by a person yet.

It began beside a port of Armored Core 4, which has
[its own repository](https://github.com/gw2/armored-core-4-recomp).
Nothing of that port is here; the notes compare the two games in places.

## What the port adds

- Borderless fullscreen or a window at any resolution, including ultrawide;
  movies and menus keep their 16:9 shape.
- VIDEO OPTIONS, KEYBOARD / MOUSE, KEY CONFIGURATION, NETWORK, QUIT TO DESKTOP
  and QUIT TO TITLE in the game's own System menu.
- Keyboard and mouse: mouse look in missions, and the mouse in most menus.
- A frame rate above 60 in missions.
- ONLINE through the game's own Xbox Live menus, through the matchmaking server
  server: matches, co-op missions (the story's too), trading, leaderboards.
  Tested with up to three copies on one PC, and through a server over HTTPS
  without a forwarded port (0.5.29) between two copies on one PC. Never tested: two PCs on
  two internet connections.
- SYSTEM LINK between copies by address, and SPLIT-SCREEN with each player's
  own saves.
- Saves and settings in `Saved Games\Armored Core For Answer`; the game folder
  is only read.

## Building

Requirements: Windows 10/11 x64, Visual Studio 2022 with the "Desktop
development with C++" workload plus the Clang compiler and LLVM toolset
components, Python 3, and ReXGlue SDK v0.10.1 unpacked to
`sdk/rexglue-0.10.1/win-amd64` (or set `REXSDK` to where it is).

1. Put your disc image in `iso/` and extract it to `game_fa`:
   `python tools/xdvdfs_extract.py "iso/<your image>.iso" extract game_fa`
2. Generate the recompiled code, from inside `acfa/`:
   `../sdk/rexglue-0.10.1/win-amd64/bin/rexglue.exe codegen acfa_manifest.toml`
3. Configure and build: `tools/configure.bat`, then `tools/build.bat`
   (add `release` to both for the Release build).
4. Run `run_acfa.bat`.

The disc has regulations 1.00 to 1.20. The game downloads the later ones, 1.30
and 1.40, when it starts without them. If you have your console's regulation
save, `python tools/fa_regulation.py <the REGULAT0000 package or a zip of it>`
puts it where the game finds it instead.

## What's in here

| Path | What it is |
|---|---|
| `acfa/src/` | The host application: app setup, game hooks, the added menu pages, keyboard and mouse, players and saves |
| `acfa/acfa_manifest.toml` | ReXGlue project manifest |
| `acfa/acfa_functions.toml` | Function entry points the analyser misses (found with `tools/find_missed_funcs.py`) |
| `acfa/CMakeLists.txt`, `CMakePresets.json`, `generated/rexglue.cmake` | Build files |
| `tools/fa_*` | For Answer's tools: archive, text and script readers, the regulation and console-save installers, and the test drivers |
| `tools/` (the rest) | Shared helpers: disc and package extraction, the XEX unpacker, disassembly and search over the game image, the test scripts' window and virtual-pad helpers |
| `tests/fa_menu_cases.ps1` | The cases of the menu test suite (`tools/fa_menu_suite.ps1`) |
| `run_acfa.bat` | Launcher |

`tools/func_match.py` and `tools/imports.py` pair this game's functions with
Armored Core 4's; they need a build of that port's generated code beside this
one and are only of use when carrying a feature over from it.

The test scripts press buttons on a virtual Xbox pad
([ViGEmBus](https://github.com/nefarius/ViGEmBus)) so that the real keyboard
and pad stay free; they expect the .NET client library
([Nefarius.ViGEm.Client](https://github.com/nefarius/ViGEm.NET)) unpacked to
`work/vigem` (its `lib/netstandard2.0` folder).

Not in the repository (see `.gitignore`): `iso/`, `game_fa/`, `work/`, `sdk/`,
`acfa/generated/default/`, `acfa/out/`.
