# Roadmap: Armored Core: For Answer

Where the For Answer Windows port is and what is left, measured against what
the Armored Core 4 port has (see the [AC4 roadmap](../ROADMAP.md)). Updated
whenever a piece of work lands; history is in [CHANGELOG.md](CHANGELOG.md).

Version numbers follow the same scheme as AC4's: `RELEASE.MAJOR.MINOR`.

"Watched" below means seen on screenshots of a real run driven with the
virtual pad. Nothing here has been played by a person yet.

## Status at a glance

| AC4 milestone | Feature | For Answer |
|---|---|---|
| 0.1 | Playable base port | Done as far as watched: title, new game, tutorial, first mission start, garage, save and load |
| 0.2 | Saves in the Saved Games folder, regulations | Done; regulations 1.30 / 1.40 need the player's own copy of the regulation save |
| 0.3 | In-game video settings | Done: VIDEO OPTIONS, QUIT TO DESKTOP |
| 0.4 | Graphical enhancements | Field of view, frame rate, performance overlay carried over; only field of view and the FPS readout watched |
| 0.4.9x | Keyboard, mouse look, mouse menus | Keyboard and mouse look settings and key configuration done (menus watched, missions not); mouse in the menus: buttons, prompts, lists, ASSEMBLE done (0.4.0), the special screens not |
| 0.5 | Multiplayer over IP | Not carried over |

## Done

- [x] Recompiles and boots (`acfa_functions.toml`: 682 entry points)
- [x] Opening movie, title, NEW GAME (game settings, control options, tutorial, pilot name, client select, chapter movie), mission menu
- [x] SAVE GAME, LOAD GAME (slot 1 used by the test tools)
- [x] First mission starts and plays (briefing video, sortie, HUD, weapons fire, pause menu, abandon / retry / give up)
- [x] Garage: ACSIS, ASSEMBLE, TUNE, OPTION, REGULATIONS screens open and draw
- [x] Movies in 16:9 with side bars; menus 16:9; missions fill an ultrawide display
- [x] The two notices after START (storage device, Xbox Live regulation check) are skipped
- [x] Player data in `Saved Games\Armored Core For Answer`; the game folder is only read
- [x] QUIT TO DESKTOP and QUIT TO TITLE in the System menu
- [x] VIDEO OPTIONS (eleven settings, saved to `acfa.toml`, restart offered when needed)
- [x] On-screen keyboard for name entry, in the game's font
- [x] The mission AC's textures (`readback_resolve`) and the ACSIS menu (`render_target_path_d3d12`)
- [x] Regulations 1.30 / 1.40 from a console's regulation save (`tools\fa_regulation.py`)

## Not done yet, in the order planned

- [x] Keyboard play: KEYBOARD / MOUSE (INPUT DEVICE, MOUSE LOOK and its speeds) and KEY CONFIGURATION in the System menu (0.3.0). Open: a mission played with keys and mouse look has not been watched.
- [x] Mouse in the menus, first part (0.4.0): buttons, prompts, title menu, save slots, mission menu, ACSIS, System menu, ASSEMBLE's parts and slots.
- [ ] Mouse in the menus, the rest: TUNE (rows and bars), the sort list, STABILIZER, PAINT, DESIGN, SHOP (same code as ASSEMBLE, untried), the selector rows of the game's own settings screens, the pause menu, MULTI, and dragging a scroll bar. Where a screen's selection is kept by its script (as in ASSEMBLE) the script gets a few lines that ask the port what the pointer picked: `kAssembleScript` in `acfa_scripts.cpp` is the pattern.
- [ ] SYSTEM LINK between two copies, then ONLINE by address and the matchmaking server. The MULTI menu (ONLINE, SYSTEM LINK, SPLIT-SCREEN) opens; nothing past it has been tried except the SPLIT-SCREEN setup page.
- [ ] Players 2 to 4 (sign-in and own data for split-screen)
- [ ] Storage device options: CHANGE DESIGN / PAINT DATA STORAGE in GAME SETTINGS and the CHANGE STORAGE hints are still shown (they do nothing useful on a PC). X on OPTION > REGULATIONS must stay: it reloads the regulation file.
- [ ] The help line under the System menu keeps the previous row's text on VIDEO OPTIONS and QUIT TO DESKTOP
- [ ] A menu test suite like AC4's (`tools\menu_suite.ps1`), which needs the game to report its screen and highlight (AC4's `state:` log lines)
- [ ] Release build, clean-clone build, player instructions

## Open questions and things seen

- `Resolve region is empty` and one failed draw are logged once when a mission starts. No effect seen.
- The exact render-target path (`rov`) is slower than the default one. On this PC (RTX 4090) a mission held 60 frames a second at 1x scale; not measured at higher render scales or on a weaker card.
- Only the US language was looked at (the French and Spanish menu archives are patched the same way, unwatched).
- Frame rates above 60, FULLSCREEN and WINDOWED, and a resolution change from VIDEO OPTIONS are not watched in For Answer.
- Choosing regulation 1.40 and playing a mission with it has not been tried.

## Notes for whoever continues

- Function addresses differ from AC4's. `python tools\func_match.py q <AC4 address>` gives the For Answer one where the two games' code could be paired (about half of AC4's functions); `python tools\imports.py <name>` pairs the small wrappers around system calls.
- Menus are Lua (`bind\scene.bnd`, source text) plus layouts (`bind\lang\<language>\menu.bnd`, `.drb`). `tools\fa_bnd.py tree` extracts them, `tools\fa_lua.py` prints a script, `tools\drb_dump.py` a layout, `tools\fa_fmg.py` the texts.
- A button press reaches the menu code as code `0x102` (AC4: `0x8036`); scripts see it as message 33769 with the button's id.
- A script talks to the port through `Sys_GetString( 4500, request )` (see `acfa_scripts.cpp`).
- Source files in `acfa/src` that are not listed in `acfa/CMakeLists.txt` are straight copies of the AC4 port, still with AC4's addresses, kept as the starting point for carrying each feature over.
