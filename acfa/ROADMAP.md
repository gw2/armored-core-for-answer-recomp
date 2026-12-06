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
| 0.4 | Graphical enhancements | Field of view and the performance overlay carried over and watched; a frame rate above 60 does not work in For Answer (the row offers 60 only) |
| 0.4.9x | Keyboard, mouse look, mouse menus | Keyboard and mouse look settings and key configuration done (menus watched, missions not); mouse in the menus: buttons, prompts, lists, ASSEMBLE, SHOP, STABILIZER, TUNE done (0.5.5), PAINT / DESIGN and a few others not |
| 0.5 | Multiplayer over IP | SYSTEM LINK between two copies works: lobby, match, results, back to the lobby (0.5.0); a host can be joined by address from the NETWORK page (0.5.3); ONLINE by address and the matchmaking server not carried over |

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

- [x] Keyboard play: KEYBOARD / MOUSE (INPUT DEVICE, MOUSE LOOK and its speeds) and KEY CONFIGURATION in the System menu (0.3.0). Mouse look watched in a mission (0.5.1). Open: the keyboard's keys in a mission have not been watched.
- [x] Mouse in the menus, first part (0.4.0): buttons, prompts, title menu, save slots, mission menu, ACSIS, System menu, ASSEMBLE's parts and slots.
- [x] Mouse in TUNE, STABILIZER and SHOP (0.5.5).
- [ ] Mouse in the menus, the rest: the sort list (X) and the view switch (Y) in ASSEMBLE and SHOP, SHOP's SELL list and the buy / sell questions, a click on TUNE's bar itself, PAINT and DESIGN's own controls, AC TEST, OPTION's pages, the lobby's RULES and MEMBERS, and dragging a slider or a scroll bar. Where a screen's selection is kept by its script the script gets a few lines that ask the port what the pointer picked: `kAssembleScript` in `acfa_scripts.cpp` is the pattern.
- [ ] Mouse on screens whose dialog the port does not find: MATCH RESULTS (its OK needs the pad's A) and probably a mission's result screens. The port reads the top dialog from the lists dialogs are opened on (`AcfaTopDialog`); these screens' dialogs are on none. Tried in 0.5.2 and taken out again: every dialog that exists hands its idle commands on to the router from return address 0x826430BC, which names them all, but the save list's dialog and the message boxes do that while hidden too, and nothing in a dialog's first 0x30 bytes tells shown from hidden (a dialog is not a control: its byte at +0x14 is part of a pointer). What is needed is the place a scene keeps its shown dialogs (the title scene's is at scene + 0x40). Ending a split-screen match from the pause question does not show MATCH RESULTS, so each try costs a whole match.
- [x] SYSTEM LINK between two copies (0.5.0): CREATE MATCH, ENTER MATCH, lobby, READY, the mission starts on both.
- [ ] SYSTEM LINK, the rest: a fight between the two copies, more players, the other match types, two real PCs on a LAN; the mouse on MATCH RESULTS.
- [x] Joining a host by address (0.5.3): the System menu's NETWORK page sends SYSTEM LINK's search to a typed address. Watched between two copies on one PC.
- [ ] ONLINE as in the AC4 port (the Xbox Live button, a port setting, hosts behind routers, the matchmaking server). For Answer's ONLINE button is greyed out without Xbox Live, and its matching code is a different library from Armored Core 4's (NexusRevolution2: none of its functions pair with AC4's), so the AC4 port's ONLINE code (`acfa_online.cpp`, still AC4's) gives the plan but not the addresses.
- [x] SPLIT-SCREEN with two controllers (0.5.2): works as the game is; each controller is its own player. Open: each player's own save (YES on "Load P2 data?"), which in the AC4 port needed player 2 to have a profile of their own.
- [ ] Storage device options: CHANGE DESIGN / PAINT DATA STORAGE in GAME SETTINGS and the CHANGE STORAGE hints are still shown. Tried in 0.5.1: they do nothing (the list reloads). Removing them is the layout work AC4 got (the hint is `Icon_1` / `Text_1` of the `SaveLoad` dialog in MenuSystem.drb; the buttons are `@BtnDesignStore` / `@BtnPaintStore` of `@GameSettingDlg_xbox`, which the pad's up and down pass through). X on OPTION > REGULATIONS must stay: it reloads the regulation file.
- [x] The help line under the System menu shows the added rows' own texts (0.5.4)
- [ ] FRAME RATE above 60. For Answer paces itself to 60 (0.5.4: the row offers 60 only). Its main loop is sub_823F66D0 > sub_823FC2C0 > sub_823FC250: a wait for the event its vertical-blank callback sub_823FA1C0 sets (replacing that wait alone gave 58, not 90), then a loop on sub_82754390 until fewer than two frames are queued. Whether the game keeps its speed at a higher rate is not known either.
- [x] A menu test suite (0.5.0): `tools\fa_menu_suite.ps1`, 74 checks.
- [ ] The suite, the rest: every control of every screen with a check of what it did. The end of `tests\fa_menu_cases.ps1` lists what is not covered.
- [ ] Release build (boots to the mission menu, 0.5.2), clean-clone build, player instructions

## Open questions and things seen

- `Resolve region is empty` and one failed draw are logged once when a mission starts. No effect seen.
- The exact render-target path (`rov`) is slower than the default one. On this PC (RTX 4090) a mission held 60 frames a second at 1x scale; not measured at higher render scales or on a weaker card.
- Only the US language was looked at (the French and Spanish menu archives are patched the same way, unwatched).
- FULLSCREEN and WINDOWED, and a resolution change from VIDEO OPTIONS, are not watched in For Answer (two windowed copies at 1280x720 are, from the command line).
- Choosing regulation 1.40 and playing a mission with it has not been tried.

## Notes for whoever continues

- Function addresses differ from AC4's. `python tools\func_match.py q <AC4 address>` gives the For Answer one where the two games' code could be paired (about half of AC4's functions); `python tools\imports.py <name>` pairs the small wrappers around system calls.
- Menus are Lua (`bind\scene.bnd`, source text) plus layouts (`bind\lang\<language>\menu.bnd`, `.drb`). `tools\fa_bnd.py tree` extracts them, `tools\fa_lua.py` prints a script, `tools\drb_dump.py` a layout, `tools\fa_fmg.py` the texts.
- A button press reaches the menu code as code `0x102` (AC4: `0x8036`); scripts see it as message 33769 with the button's id.
- A script talks to the port through `Sys_GetString( 4500, request )` (see `acfa_scripts.cpp`).
- Source files in `acfa/src` that are not listed in `acfa/CMakeLists.txt` are straight copies of the AC4 port, still with AC4's addresses, kept as the starting point for carrying each feature over.
