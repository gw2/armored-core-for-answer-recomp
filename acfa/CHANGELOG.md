# Changelog: Armored Core: For Answer

Version numbers follow the same scheme as the Armored Core 4 port
(`RELEASE.MAJOR.MINOR`, see [ROADMAP.md](ROADMAP.md)).

## 0.1.1 – 2026-12-06

QUIT TO DESKTOP in the System menu.

- The System menu has a QUIT TO DESKTOP row below QUIT GAME, and QUIT GAME is
  labelled QUIT TO TITLE. It is a real row (drawn, highlighted and reached
  with up / down by the game). Choosing it asks "Returning to the desktop. Any
  unsaved game data will be lost. Continue?" with the game's own OK / CANCEL
  prompt. Watched: CANCEL returns to the menu, OK closes the game.
- How: a copy of each language's `bind\lang\<language>\menu.bnd` with the
  changed layout is written to the cache folder once (about 96 MB each: us, fr,
  es) and read in place of the game's file. The game folder is not touched.
- For Answer's menu commands differ from Armored Core 4's: a button press is
  code `0x102` (not `0x8036`); a prompt's answer is still `0x800E` with the tag,
  but NO is sent too (id 2).
- New game, client select, the first chapter movie, the mission menu, SAVE GAME
  and LOAD GAME were walked through with the virtual pad and watched.
- Tools: `tools/fa_goto.ps1` (walks to the title menu, mission menu or SYSTEM),
  `tools/fa_bnd.py`, `tools/imports.py`, `tools/strs.py`, `tools/sheet.ps1`.
- Known: the help line under the menu keeps the previous row's text on QUIT TO
  DESKTOP; pilot name entry still uses the SDK's small stand-in window.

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
