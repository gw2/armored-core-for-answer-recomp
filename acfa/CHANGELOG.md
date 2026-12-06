# Changelog: Armored Core: For Answer

Version numbers follow the same scheme as the Armored Core 4 port
(`RELEASE.MAJOR.MINOR`, see [ROADMAP.md](ROADMAP.md)).

## 0.1.0 – 2026-12-06

First working build.

- Recompiled `default.xex` (title `465307DA`) with ReXGlue SDK v0.10.1; 682
  missed function entry points declared in `acfa_functions.toml`.
- Boots, plays the opening movie, reaches the title screen and the title menu
  (NEW GAME, LOAD GAME, MULTIPLAYER). Watched on screenshots.
- Carried over from the Armored Core 4 port, at For Answer's addresses
  (found with `tools/func_match.py`, which pairs the two games' functions):
  - full-screen movies in 16:9 with side bars (watched: the opening movie);
  - menus in 16:9, the wide picture only in gameplay (title watched; gameplay not reached yet);
  - the "select a storage device" notice and the Xbox Live regulation notice
    after START are skipped (watched);
  - the two `MmAllocatePhysicalMemoryEx: bad protection bits` requests succeed;
  - player data in `Saved Games\Armored Core For Answer`, `cache:\` device,
    F10 quit, F11 fullscreen, frame-rate overlay hook, field of view hook
    (the last two compiled in, not yet watched).
- Not carried over yet (stand-ins in `acfa_stubs.cpp`): the system menu
  additions (VIDEO OPTIONS, QUIT TO DESKTOP), keyboard and mouse menus,
  on-screen keyboard, profiles for players 2 to 4, online play, regulation
  updates.
