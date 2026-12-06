# Roadmap: Armored Core: For Answer

Where the For Answer Windows port is and what is left, measured against what
the Armored Core 4 port has (see the [AC4 roadmap](../ROADMAP.md)). Updated
whenever a piece of work lands; history is in [CHANGELOG.md](CHANGELOG.md).

Version numbers follow the same scheme as AC4's: `RELEASE.MAJOR.MINOR`.

"Watched" below means seen on screenshots of a real run driven by the test
tools (a virtual pad and the mouse). Nothing here has been played by a person
yet.

## Status at a glance

| AC4 milestone | Feature | For Answer |
|---|---|---|
| 0.1 | Playable base port | Done as far as watched: title, new game, tutorial, first mission start, garage, save and load |
| 0.2 | Saves in the Saved Games folder, regulations | Done; regulations 1.30 / 1.40 need the player's own copy of the regulation save |
| 0.3 | In-game video settings | Done: VIDEO OPTIONS, QUIT TO DESKTOP |
| 0.4 | Graphical enhancements | Field of view and the performance overlay carried over and watched. A frame rate above 60 does not work in For Answer: the row offers 60 only |
| 0.4.9x | Keyboard, mouse look, mouse menus | Keyboard and mouse settings and key configuration done; mouse look watched in a mission, the keyboard's keys in a mission not. Mouse in the menus: done for most screens (list below), not for PAINT / DESIGN, the sort list, MATCH RESULTS |
| 0.5 | Multiplayer over IP | SYSTEM LINK between two copies works (lobby, match, results, back to the lobby); a host can be joined by address from the NETWORK page; SPLIT-SCREEN works. AC4's ONLINE (the Xbox Live button, hosts behind routers, the matchmaking server) is not carried over |

## Done

- [x] Recompiles and boots (`acfa_functions.toml`: 682 entry points); the release build boots too
- [x] Opening movie, title, NEW GAME (game settings, control options, tutorial, pilot name, client select, chapter movie), mission menu
- [x] SAVE GAME, LOAD GAME (slot 1 used by the test tools)
- [x] First mission starts and plays (briefing video, sortie, HUD, weapons fire, pause menu, abandon / retry / give up)
- [x] Garage: ACSIS, ASSEMBLE, TUNE, STABILIZER, SHOP, OPTION, REGULATIONS screens open and draw
- [x] Movies in 16:9 with side bars; menus 16:9; missions fill an ultrawide display
- [x] The two notices after START (storage device, Xbox Live regulation check) are skipped
- [x] Player data in `Saved Games\Armored Core For Answer`; the game folder is only read
- [x] QUIT TO DESKTOP and QUIT TO TITLE in the System menu, with their own help-line texts
- [x] VIDEO OPTIONS (saved to `acfa.toml`, restart offered when needed)
- [x] On-screen keyboard for name entry, in the game's font; it takes clicks
- [x] The mission AC's textures (`readback_resolve`) and the ACSIS menu (`render_target_path_d3d12`)
- [x] Regulations 1.30 / 1.40 from a console's regulation save (`tools\fa_regulation.py`); 1.40 can be chosen in OPTION and was used in the SYSTEM LINK matches
- [x] KEYBOARD / MOUSE (INPUT DEVICE, MOUSE LOOK and its speeds) and KEY CONFIGURATION in the System menu; mouse look watched in a mission
- [x] Mouse in the menus: buttons, questions, the title menu, the save lists, the mission menu, ACSIS, the System menu and the port's pages, GAME SETTINGS, ASSEMBLE, SHOP, STABILIZER, TUNE, OPTION (COCKPIT, CONTROL OPTIONS, KEY ASSIGN, REGULATIONS), NEW GAME's screens, the sort list, the pause questions in a mission, the CREATE MATCH form and the lobby's buttons
- [x] SYSTEM LINK between two copies: CREATE MATCH, ENTER MATCH, lobby, READY, the match on both, MATCH RESULTS, back to the lobby
- [x] NETWORK in the System menu: SYSTEM LINK's search sent to a typed address
- [x] SPLIT-SCREEN with two controllers: works as the game is; each controller is its own player
- [x] The CHANGE STORAGE hint is gone from the save lists
- [x] A menu test suite, `tools\fa_menu_suite.ps1` (136 checks; last run whole at 130), and player instructions ([PLAYING.md](PLAYING.md))
- [x] Builds from a clean clone by the README's steps (code generation 89 s, build 137 s on this PC), and that build runs

## Not done yet

- [ ] The keyboard's keys in a mission have not been watched (the test tools do not press the PC's keys).
- [ ] Mouse in the menus, the rest: SHOP's SELL list and the buy / sell questions, a click on TUNE's bar itself, PAINT and DESIGN past their "no paint data" question, AC TEST, the lobby's RULES and MEMBERS, and dragging a slider or a scroll bar. Two kinds of grid exist (class 0x82068938): one with an id, which tells its script when its selection moves (KEY ASSIGN: move the grid with sub_8242B488), and one without, whose selection the script keeps (ASSEMBLE, SHOP, STABILIZER, TUNE: the script is given lines that ask the port, `kAssembleScript` in `acfa_scripts.cpp`).
- [ ] Mouse on screens whose dialog the port does not find: MATCH RESULTS (its OK needs the pad's A) and probably a mission's result screens. The port reads the top dialog from the lists dialogs are opened on (`AcfaTopDialog`); these screens' dialogs are on none. Tried in 0.5.2 and taken out again: every dialog that exists hands its idle commands on to the router from return address 0x826430BC, which names them all, but the save list's dialog and the message boxes do that while hidden too, and nothing in a dialog's first 0x30 bytes tells shown from hidden (a dialog is not a control: its byte at +0x14 is part of a pointer). What is needed is the place a scene keeps its shown dialogs (the title scene's is at scene + 0x40). Ending a split-screen match from the pause question does not show MATCH RESULTS, so each try costs a whole match.
- [ ] SYSTEM LINK, the rest: a fight between the two copies, more players, the other match types, two real PCs on a LAN (the broadcast path).
- [ ] ONLINE as in the AC4 port (the Xbox Live button, a port setting, hosts behind routers, the matchmaking server). For Answer's ONLINE button is greyed out without Xbox Live, and its matching code is a different library from Armored Core 4's (NexusRevolution2: none of its functions pair with AC4's), so the AC4 port's ONLINE code (`acfa_online.cpp`, still AC4's) gives the plan but not the addresses. One thing to know from 0.5.0: the library takes the address 127.0.0.1 for "no address" and its session start then waits for ever.
- [ ] SPLIT-SCREEN: each player's own save (YES on "Load P2 data?"), which in the AC4 port needed player 2 to have a profile of their own.
- [ ] Storage device options, the rest: CHANGE DESIGN / PAINT DATA STORAGE in GAME SETTINGS are still shown and do nothing (`@BtnDesignStore` / `@BtnPaintStore` of `@GameSettingDlg_xbox`; the pad's up and down pass through them, so taking them out means rewiring that). X on OPTION > REGULATIONS must stay: it reloads the regulation file.
- [ ] FRAME RATE above 60. For Answer paces itself to 60. Its main loop is sub_823F66D0 > sub_823FC2C0 > sub_823FC250: a wait for the event its vertical-blank callback sub_823FA1C0 sets (replacing that wait alone gave 58, not 90), then a loop on sub_82754390 until fewer than two frames are queued. Whether the game keeps its speed at a higher rate is not known either.
- [ ] Two things found reading `acfa_mouse_menu.cpp` afterwards, not changed because nothing could be run to check a change (see the Windows Security note below): (1) the hit test takes any shown control with an id, including plain pictures: the sort list's frame carries the list's id (04B0), so the pointer on the frame outside the rows asks the game to highlight a picture; hits should be kept to buttons (0x82068E30), selectors (0x82068F30), lists (0x820663E8) and grids. (2) In `HitTest`, a list row past the list's last entry leaves `out` holding that list while the loop goes on; it should be built in a local and copied only when it counts.
- [ ] The lobby's RULES and MEMBERS pages with the mouse: the test for them was the one that raised the Windows Security question, and no test ran after it.
- [ ] The suite, the rest: every control of every screen with a check of what it did. The end of `tests\fa_menu_cases.ps1` lists what is not covered.

## Open questions and things seen

- `Resolve region is empty` and one failed draw are logged once when a mission starts. No effect seen.
- The exact render-target path (`rov`) is slower than the default one. On this PC (RTX 4090) a mission held 60 frames a second at 1x scale; not measured at higher render scales or on a weaker card. Two copies side by side (the SYSTEM LINK test) ran slowly in the menus but kept the match timer at real time.
- Only the US language was looked at (the French and Spanish archives are patched the same way, unwatched).
- FULLSCREEN and WINDOWED, and a resolution change from VIDEO OPTIONS, are not watched in For Answer (two windowed copies at 1280x720 are, from the command line).
- A single-player mission with regulation 1.40 chosen has not been tried.
- With INPUT DEVICE on KEYBOARD (pads ignored) the test pad stops working, so that mode is unwatched beyond the menu.
- Windows Security: creating or searching a SYSTEM LINK match on the PC's own address makes Windows Firewall ask about `acfa.exe`. Until the user answers, the question lies over the game at every start and the test tools refuse to send any input (`Fa-Guard` in `tools\fa_nav.ps1`). Tests that stay on 127.0.0.2 / 127.0.0.3 (`tools\fa_mp2.ps1`) do not raise it. The menu suite's last full run (130 checks, all passing) and the ASSEMBLE group with the sort list (12 checks) were before it appeared.

## Notes for whoever continues

- Function addresses differ from AC4's. `python tools\func_match.py q <AC4 address>` gives the For Answer one where the two games' code could be paired (about half of AC4's functions); `python tools\imports.py <name>` pairs the small wrappers around system calls.
- Menus are Lua (`bind\scene.bnd`, source text) plus layouts (`bind\lang\<language>\menu.bnd`, `.drb`; the dialogs that are always loaded, the save list among them, are in `bind\boot.bnd`). `tools\fa_bnd.py tree` extracts them, `tools\fa_lua.py` prints a script, `tools\drb_dump.py` a layout, `tools\fa_fmg.py` the texts.
- A file put back into one of the game's archives by the port goes in uncompressed. The zlib wrapper the port can write (stored blocks) crashed the game for a script in `scene.bnd` and for a layout in `boot.bnd`; it works for the layout in `menu.bnd`.
- A button press reaches the menu code as code `0x102` (AC4: `0x8036`); scripts see it as message 33769 with the button's id.
- A script talks to the port through `Sys_GetString( 4500, request )` (see `acfa_scripts.cpp`).
- Test tools: `tools\fa_build.ps1` (build, with the compiler's errors), `fa_goto.ps1` (pad) and `fa_mouse_menu.ps1` (mouse) to a menu, `fa_mission.ps1` into the first mission, `fa_mp2.ps1` for two copies, `fa_split.ps1` and `fa_pad2.ps1` for split-screen, `fa_menu_suite.ps1` for the suite. `--acfa_log_state=true`, `--acfa_log_mouse_menu=true` and `--acfa_log_net=true` make the game report what the tools read.
- Source files in `acfa/src` that are not listed in `acfa/CMakeLists.txt` are straight copies of the AC4 port, still with AC4's addresses, kept as the starting point for carrying each feature over.
