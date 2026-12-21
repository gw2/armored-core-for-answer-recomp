# Roadmap: Armored Core: For Answer

Where the For Answer Windows port is and what is left, measured against what
the Armored Core 4 port has (see the [AC4 roadmap](https://github.com/gw2/armored-core-4-recomp/blob/main/ROADMAP.md)). Updated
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
| 0.4 | Graphical enhancements | Field of view and the performance overlay carried over and watched. FRAME RATE above 60 works in missions (measured: 90 gives 90.0; 120 gives about 104, this PC's limit in the first mission); menus and videos stay 60 |
| 0.4.9x | Keyboard, mouse look, mouse menus | Keyboard and mouse settings and key configuration done; mouse look watched in a mission, the keyboard's keys in a mission not. Mouse in the menus: done for most screens (list below), PAINT, DESIGN, AC TEST and MATCH RESULTS included |
| 0.5 | Multiplayer over IP | SYSTEM LINK between two copies works (lobby, match, results, back to the lobby); a host can be joined by address from the NETWORK page; SPLIT-SCREEN works, each player with saves of their own. ONLINE (the game's Xbox Live menus through one UDP port, a matchmaking server, leaderboards, co-op, trading) works between copies on one PC, the server over plain HTTP only; two PCs, the internet and a server over HTTPS not tried |

## To do (2026-12-14)

1. **HTTPS:** hosts choose either DuckDNS (set up once with a name and token, automatic after that) or their public IP. Both games use HTTPS either way, followed by a real HTTPS test against the NAS.
2. **Retest online features over HTTPS:** every online and server feature in both games, against the NAS.
3. **Tests for everything:** list every feature in both games, write the missing tests including every menu option, run them all on the current versions, and re-fuzz For Answer's final build.
4. **Open bug:** AC4 PAINT layer rows can ignore the mouse.
5. **Anti-cheat:** stop players stealing wins, make same-IP matches unrated, give fewer points for replaying the same opponent, require unique names, and cross-check match length and AP.
6. **Server admin tools:** ban a pilot, remove a result, reset a lost key.
7. **Wider testing:** two separate PCs, and more than two players online.
8. **Release rule:** each day's work is uploaded every night; a version is a release only once it passes all tests. AC4 0.5.40 and For Answer 0.5.28 have not passed all of them yet.
9. **Known gaps:** traffic between players isn't encrypted, and there's no in-match cheat detection.

Status of the list above on 2026-12-15: 1 is done (the server on the NAS over HTTPS since 2026-12-14). 2 was done, but those tests
do not count (see below) and are owed again. 9: the match traffic is encrypted on branch `online-server-only`, which is not on main.

## Development order (decided 2026-12-16)

This is the order the work is done in, for both ports: ![The development order](../docs/roadmap_order.png). Every item below is also in "Planned
and owed"; this section says when it is done. Parity work (Armored Core 4 and For Answer catching up with each other) is marked
"parity".

1. **Decisions:** the go for the security re-runs (held since 2026-12-15); the two PCs, who and when.
2. **Prove what is already built**, as a player through acmp.duckdns.org: the security re-runs through the NAS (strangers, a
   hostile client, damage and replay on the way to the server); two PCs: ONLINE over the internet, SYSTEM LINK on one LAN (the real
   broadcast), three or more players. Then **merge to main**: the encryption, ONLINE through the server only, the SYSTEM LINK fixes,
   only once ALL of it passes.
   Beside it, waiting on nothing, from today: parity: For Answer catches up with AC4; parity: AC4 catches up with For Answer, then
   parity, both games: menus and settings.
3. **Anti-cheat on the server**, before anything ranked counts (host vouching, unique pilot names, same-IP matches unrated, fewer
   points for the same opponent, length and AP cross-checks, admin tools), then the security tests again on the new server, and the
   private matches. Beside it, once the merge is done: parity (AC4): TRADE over ONLINE, check SYSTEM LINK pilot names.
4. **What counts, and what is shown:** RANKED MATCH and PLAYER MATCH, then the leaderboard for more than two pilots and the
   statistics. A decision on where the server for everybody runs, then the server directory.
5. **Harder, using what came before:** cheat detection inside the match.
6. **Release at parity:** parity tested in both games, as a player (all parity work from steps 2 and 3); the "in parallel" work done
   (BUGS.md list, campaign testing, controllers and GPUs, documents; shared code stays an idea, not a required step); then the
   whole test list on the release versions, as a player, and **both games 0.6.0 together** (then every release bumps both alike).
7. **Last:** the flow chart of every menu in both games; after it, 0.7 modding framework (was 0.6); far future: the leaderboard
   name from Steam.

## Planned and owed (checked 2026-12-15)

Everything planned so far, in one place, in both ports' roadmaps. **All multiplayer testing before 2026-12-15 is invalid** (two copies
on one PC, by address or a local server: not as players play). A test counts only through the menus, as a player, against the real
server (acmp.duckdns.org over HTTPS).

### Testing owed

- [ ] Security re-runs through the NAS, as a player: strangers at a host's port (`tests/tunnel/strangers.py`), a hostile client
      against the server (`tests/https/hostile.py`), damaged and replayed match datagrams on the way to the server
      (`tests/tunnel/path_proxy.py`). Held for now (2026-12-15)
- [ ] ONLINE between two PCs on two internet connections, through the server
- [ ] SYSTEM LINK between two real PCs on one LAN (the real broadcast)
- [ ] Three or more players
- [ ] The whole test list again on the versions to be released (every feature, every menu option)

### Work not on main yet

- [ ] Encrypted matches and ONLINE through the server only (branch `online-server-only`): taken off main on 2026-12-15 until all its
      tests pass. Tested so far, as a player through acmp.duckdns.org: a match each way (direct and relayed) in both games, results counted
- [ ] SYSTEM LINK as two PCs on one LAN, pilots' names in SYSTEM LINK lobbies, same-save tests (branch `system-link-broadcast`)

### Ranked and player matches

- [ ] RANKED MATCH: automatic matchmaking only, and only ranked results count on the leaderboard
- [ ] PLAYER MATCH: matchmaking or the room list, unranked

### Leaderboards and statistics

- [ ] A leaderboard of its own for matches with more than two pilots
- [ ] Player statistics: shots fired, parts and schematics used (and how often), wins and losses, kills and deaths, average AP
      left on a win, and more
- [ ] Far future: the leaderboard name taken from the player's Steam account

### Anti-cheat (server)

- [ ] The host vouches for who played: today any registered pilot can join a listed room without playing and report a win in the
      real winner's place
- [ ] Matches between players on the same IP address are not rated
- [ ] Fewer points for playing the same opponent again and again
- [ ] Unique pilot names (also fixes the bug in BUGS.md: a pilot's page shows only one of two pilots with the same name)
- [ ] Reports cross-checked: match length and AP
- [ ] Admin tools: ban a pilot, remove a result, reset a lost key
- [ ] Cheat detection in the match itself

### Servers

- [ ] Server directory (decided 2026-12-15): every matchmaking server registers with the project's master server; the game lists the
      servers with each one's ping, so players find matches on a server with a good connection, without looking anything up
- [ ] Decide where a server for everybody runs, and make its address the game's default (today there is none: a player has to
      type one)

### Private matches (For Answer's PRIVATE setting; decided 2026-12-15)

- [ ] A PRIVATE match is listed on the server like any other, marked with an icon (or similar) so players can tell it apart
- [ ] Creating one makes a one-time password, shown to the creator, who gives it to the player or players they want; a joiner has
      to type it to get in. (Until this is built, a PRIVATE room is not listed, and nobody can join it.)

### Documents

- [ ] A flow chart of every menu in both games, once the multiplayer, security and anti-cheat work is done
- [ ] Known bugs are in [BUGS.md](../BUGS.md) (on branch `system-link-broadcast` until it is merged)

### Parity between Armored Core 4 and For Answer (2026-12-15)

Both ports should offer the same things, wherever both games have them. Compared from the code on 2026-12-15 (branch
`system-link-broadcast`, which holds all the latest work), not from older notes; nothing here was tested anew.

For Answer behind Armored Core 4:
- [ ] Mouse in the menus, the rest: the part's roll on APPLY DECAL, DESIGN's scroll bar and the tabs of the second DESIGN screen,
      a mission's and AC TEST's pause menu, dragging sliders and scroll bars
- [ ] SPLIT-SCREEN, the rest: player 2's schematic taken into a match, saving as player 2, PAINT for PLAYER 02, players 3 and 4
- [ ] The menu test suite as wide as AC4's (AC4: 669 cases; For Answer's list ends with what it does not cover)
- [ ] Checks still owed: the keyboard's keys in a mission, the release build past the mission menu

Armored Core 4 behind For Answer:
- [ ] A setting to start straight at the title screen, with no logos and no opening movie (For Answer: `acfa_skip_intro`). AC4
      already skips the logos with a click (`ac4_skip_logos`) and has FRAME RATE above 60 (VIDEO OPTIONS, up to the display's
      rate): those two are not gaps (checked in the code, 2026-12-16).
- [ ] TRADE over ONLINE (For Answer trades through the matchmaking server; AC4 still says it needs Xbox Live)
- [ ] To check: pilots' names in SYSTEM LINK lobbies, as For Answer shows them since branch `system-link-broadcast`

Both, so that the two stay alike from then on:
- [ ] An idea, not a required step: one shared core for both ports (input, performance overlay, relaunch, user data, crash log
      and notices), like the network code, which is already the same files in both; it can work, with a module of its own in each
      game for that game's differences
- [ ] Hide the F-key overlays; decide the default of the logo/intro skip for the release

How to get there: the gaps above, For Answer's mouse and SPLIT-SCREEN first (the most player-visible), each closed with a test
in both games, as a player.

**Version numbers once parity is reached (decided 2026-12-15):** today main has AC4 0.5.41 and For Answer 0.5.29 (the branches have
0.5.42 and 0.5.30). At parity, both ports take the same version, 0.6.0, on the same day, and from then on every release bumps both
to the same number and ships them together. AC4's milestone 0.6 (modding framework) would move to 0.7.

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
- [x] Mouse in the menus: buttons, questions, the title menu, the save lists, the mission menu, ACSIS, the System menu and the port's pages, GAME SETTINGS, ASSEMBLE, SHOP, STABILIZER, TUNE, OPTION (COCKPIT, CONTROL OPTIONS, KEY ASSIGN, REGULATIONS), NEW GAME's screens, the sort list, the pause questions in a mission, the CREATE MATCH form, the lobby's buttons, its RULES form and its MEMBERS list
- [x] SYSTEM LINK between two copies: CREATE MATCH, ENTER MATCH, lobby, READY, the match on both, MATCH RESULTS, back to the lobby
- [x] NETWORK in the System menu: SYSTEM LINK's search sent to a typed address
- [x] SPLIT-SCREEN with two controllers: works as the game is; each controller is its own player
- [x] The console's storage device choices are gone: the save lists' and REGULATIONS' CHANGE STORAGE hints, GAME SETTINGS' two buttons, the third button of PAINT's and DESIGN's question, the wording of PAINT's and DESIGN's "no data" messages (English)
- [x] SPLIT-SCREEN: each player's own saves (player 2's folder is `B13EBABEBABEBABF`); "Load P2 data?" and DESIGN for PLAYER 02 read them; `tools\fa_console_save.py` puts a console's saves in; test `tools\fa_split_saves.ps1`
- [x] PAINT makes its paint data without asking; test `tools\fa_paint.ps1`
- [x] Mouse in PAINT's COLORING: its buttons, the strip of parts, the colour editor's bars (click, drag, arrows) and palette, the save grids, the stabilizer question; suite group `PAINT: COLORING` (55 checks)
- [x] Mouse in PAINT's EDIT COLOR: both grids, the six colours of a set, the bars, palette and preset colours; suite group `PAINT: EDIT COLOR` (40 checks)
- [x] Mouse in PAINT's EMBLEM, DECAL and EDIT IMAGE, the screens they open with (the port finds these scenes' own dialogs); suite groups `PAINT: EMBLEM`, `PAINT: DECAL`, `PAINT: EDIT IMAGE` (30 checks)
- [x] Mouse in PAINT to the end: the layers, the pieces and the piece editor of EDIT IMAGE, EMBLEM with an image, DECAL's layers, images and APPLY DECAL; the three suite groups make an image, set it as the emblem and apply it as a decal
- [x] DESIGN makes its schematic data without asking; test `tools\fa_design.ps1`
- [x] Mouse in DESIGN: the list of schematics, the folders' tabs, a schematic's sheet, its menu, FILE SETTINGS; suite group `DESIGN` (66 checks)
- [x] Mouse in AC TEST: needed nothing new (the click on it starts the test field; its pause menu, TARGET SETTING and their questions are buttons the port knew); suite group `AC TEST` (27 checks). Over a mission the menus are drawn about 1.32 times wider than in the garage, about the middle of the screen: a test's positions there are the screen's, not the garage's
- [x] Mouse in SHOP's SELL and the buy / sell questions: needed nothing new; suite group `SHOP: SELL and BUY` (20 checks: a spare part of the test save is sold and bought back)
- [x] Mouse on MATCH RESULTS (its OK); test of its own, `tools\fa_match_results.ps1` (6 checks, a whole split-screen match)
- [x] FRAME RATE above 60 in missions (`acfa_frame_rate`), and a frame rate test of its own, `tools\fa_fps.ps1`
- [x] A menu test suite, `tools\fa_menu_suite.ps1` (last run whole on 0.5.19, 415 checks), a lobby test, `tools\fa_lobby.ps1` (10 checks), and player instructions ([PLAYING.md](PLAYING.md))
- [x] Builds from a clean clone by the README's steps (code generation 89 s, build 137 s on this PC), and that build runs

## Planned: matchmaking

Finding and joining matches over the internet without typing a player's
address. The server is shared with the Armored Core 4 port (`server/` in its
repository).

- [x] The server keeps a list of rooms, a ranking and pilot pages for each game, and counts results over several matches in one room (14 unit tests)
- [x] Hosting lists the room, QUICK MATCH and CUSTOM MATCH search the rooms listed, results are reported
- [x] Two copies on one PC through a server: QUICK MATCH, CUSTOM MATCH with its conditions and room list, a full room off the list, a counted result, a rematch counted
- [x] The game's own LEADERBOARD fed by the server, and a pilot's page, as in the Armored Core 4 port
- [x] Three players in one room, the two who joined reaching each other through the host
- [ ] Four players and more, a team match
- [x] The server updated on the NAS (2026-12-12; its database backed up first)
- [ ] Two PCs on two networks, the host with its port forwarded
- [x] The server over HTTPS (0.5.29): a whole match between two copies on one PC through a server on the NAS, the result counted
- [x] Hosting without forwarding a port: the server introduces the two players to each other, and passes the match on where that does not work (0.5.29): whole matches through the NAS both ways, two copies on one PC
- [ ] The same between two internet connections
- [ ] Decide where a server for everybody runs, and make its address the default
- [ ] Server directory (decided 2026-12-15): every matchmaking server registers with the project's master server, so players get an in-game list of servers without looking any address up, with each server's ping shown, to find matches on a server with a good connection for them

## Planned: co-op

The missions for two players: PARTNERSHIP in the mission menu and COOPERATION
in MULTIPLAYER's ONLINE.

- [x] PARTNERSHIP's two buttons (create, search) over ONLINE's connection, by address or server
- [x] Two copies on one PC: a mission chosen, a partner found, the lobby, the sortie, the mission played to its end, its result screen, back to the lobby
- [x] PARTNERSHIP beside the story's mission list (dark without an Xbox Live sign-in), and a story mission played with a partner
- [ ] A co-op mission fought to a win (the one watched had its end forced)
- [ ] What the game asks of both players (the mission finished before, the same regulation) and what it says when that is missing
- [x] Co-op rooms and versus rooms do not get mixed up: a search says what it looks for, and only rooms of that kind answer
- [x] The mouse on the co-op screens
- [ ] Two PCs on two networks

## Not done yet

- [ ] The keyboard's keys in a mission have not been watched (the test tools do not press the PC's keys).
- [ ] Mouse in the menus, the rest: the part's roll on APPLY DECAL (the triggers), DESIGN's scroll bar, opening a mission's or AC TEST's pause menu with the mouse (not tried), and dragging a slider or a scroll bar. Two kinds of grid exist (class 0x82068938): one with an id, which tells its script when its selection moves (KEY ASSIGN: move the grid with sub_8242B488), and one without, whose selection the script keeps (ASSEMBLE, SHOP, STABILIZER, TUNE: the script is given lines that ask the port, `kAssembleScript` in `acfa_scripts.cpp`).
- [x] Mouse on the Mission Report. For a screen whose dialog is on none of the lists the port reads: with `--acfa_log_state=true` the game's log names the dialog and its scene when the dialog is given its highlight ("not a scene the port takes dialogs from"); the scene's class goes into `SceneWithOwnDialog` (`acfa_hooks.cpp`), and the port then finds where the scene keeps the dialog.
- [ ] SYSTEM LINK, the rest: a fight between the two copies, more players, the other match types, two real PCs on a LAN (the broadcast path).
- [ ] ONLINE (0.5.22, `acfa_online.cpp`, `tunnel.cpp`, `acfa_match_server.cpp`), the rest: two PCs with a router between them; a room whose host left (the game makes another player the host, whom newcomers cannot reach, and with three or more the others lose each other too, as their traffic went through the old host); voice; suite cases for its pages. Not planned: RANKED MATCH (its classes, seasons and replays are kept on Xbox Live's leaderboards). One thing to know from 0.5.0: the library takes the address 127.0.0.1 for "no address" and its session start then waits for ever.
- [ ] SPLIT-SCREEN saves, the rest: a schematic of player 2's loaded and taken into a match; saving as player 2 (a schematic, paint data); PAINT for PLAYER 02; a mouse click on a row of P2's LOAD GAME list (the list belongs to the second pad); players 3 and 4.
- [ ] FRAME RATE, the rest: the game's speed at a high rate compared against a clock (its time step follows the frame time, which says it should be right); a fight and a multiplayer match at a high rate; a rate changed in the middle of a mission; OK on VIDEO OPTIONS saving it. Why 120 gives about 104 here: the frame's start waits about 6 ms for the graphics thread (the swap callback, sub_823FA1C0, which Direct3D calls from sub_82753688 when the graphics processor reaches the swap); whether that is drawing cost or a wait inside the SDK is not known.
- [ ] The suite, the rest: every control of every screen with a check of what it did. The end of `tests\fa_menu_cases.ps1` lists what is not covered.

### Testing (added 2026-12-14)

- [ ] Play the whole campaign and check all videos
- [ ] Check the release build past the mission menu
- [ ] Test the controller in the background with pads other than Xbox ones
- [ ] Check whether distant enemies vanish, as in Armored Core 4
- [ ] Armored Core 4 import: build and sortie with an imported schematic, and test an imported emblem
- [ ] Both ports: automated test runs on the PC the ports are made on
- [ ] Both ports: testing with controllers other than Xbox pads, and with AMD or Intel graphics
- [ ] Both ports: run the strangers connection test (`tests/tunnel/strangers.py`) again; there is no result for the current code

### Menus and settings (added 2026-12-14)

- [ ] Mouse clicks on the tabs of the second DESIGN screen
- [ ] Hide the F-key overlays
- [ ] Decide the default of the logo skip (`acfa_skip_intro`) for the release

### Graphics (added 2026-12-21)

- [ ] Anti-aliasing options beyond FXAA (what it takes: the prebuilt SDK only has FXAA and the game's MSAA; FidelityFX CAS/FSR is compiled out, and a custom pass would mean patching the presenter)
- [ ] Better upscaling of the 720p movies (what it takes: small gain, and the scaler is inside the prebuilt SDK)

### Shared code (added 2026-12-14)

- [ ] Both ports: one shared core (input, performance overlay, relaunch, user data, crash log and notices), with a module of its own
      in each game for that game's differences

### Release and documents (added 2026-12-14)

- [ ] CREDITS.md wrongly says that the game downloads a regulation file
- [ ] Both ports: finish the Facebook post
- [ ] Both ports: decide whether the nightly job fixes clashes that are only in the changelog

## Open questions and things seen

- `Resolve region is empty` and one failed draw are logged once when a mission starts. No effect seen.
- The exact render-target path (`rov`) is slower than the default one. On this PC (RTX 4090) a mission held 60 frames a second at 1x scale; not measured at higher render scales or on a weaker card. Two copies side by side (the SYSTEM LINK test) ran slowly in the menus but kept the match timer at real time.
- Only the US language was looked at (the French and Spanish archives are patched the same way, unwatched).
- FULLSCREEN and WINDOWED, and a resolution change from VIDEO OPTIONS, are not watched in For Answer (two windowed copies at 1280x720 are, from the command line).
- A single-player mission with regulation 1.40 chosen has not been tried.
- With INPUT DEVICE on KEYBOARD (pads ignored) the test pad stops working, so that mode is unwatched beyond the menu.
- Windows Security: creating or searching a SYSTEM LINK match on the PC's own address makes Windows Firewall ask about `acfa.exe`, once, until the user answers (answered on this PC on 2026-12-06). While such a question is open the test tools send no input (`Fa-Guard` in `tools\fa_nav.ps1`). Tests that stay on 127.0.0.2 / 127.0.0.3 (`tools\fa_mp2.ps1`, `tools\fa_lobby.ps1`) do not raise it.
- A dialog keeps its own rectangle at +0x70 (left, top, right, bottom): 0, 0, 1280, 720 for one over the whole screen, the box for a message, the corner beside its button for the lobby's MEMBERS list. Its controls' rectangles are relative to that corner.

## Notes for whoever continues

- Storage devices, what is left: the reworded messages are English only; errors that can hardly happen on a PC ("The selected storage device has been removed") keep their wording; X on OPTION > REGULATIONS still reads the regulation files again.
- The key hints in a screen's top right corner are in `lang\<language>\system\skeyguide.bin` (`boot.bnd`): per screen a name, then pairs of strings (a letter the button font draws as a button, the hint's text). `work\skg2.py` lists them.

- Function addresses differ from AC4's. `python tools\func_match.py q <AC4 address>` gives the For Answer one where the two games' code could be paired (about half of AC4's functions); `python tools\imports.py <name>` pairs the small wrappers around system calls.
- Menus are Lua (`bind\scene.bnd`, source text) plus layouts (`bind\lang\<language>\menu.bnd`, `.drb`; the dialogs that are always loaded, the save list among them, are in `bind\boot.bnd`). `tools\fa_bnd.py tree` extracts them, `tools\fa_lua.py` prints a script, `tools\drb_dump.py` a layout, `tools\fa_fmg.py` the texts.
- A file put back into one of the game's archives by the port goes in uncompressed. The zlib wrapper the port can write (stored blocks) crashed the game for a script in `scene.bnd` and for a layout in `boot.bnd`; it works for the layout in `menu.bnd`.
- A button press reaches the menu code as code `0x102` (AC4: `0x8036`); scripts see it as message 33769 with the button's id.
- A script talks to the port through `Sys_GetString( 4500, request )` (see `acfa_scripts.cpp`).
- Not every screen with a script in `scene.bnd` runs it: DESIGN is compiled code (scene class 0x8204E210, its commands in a message table at 0x82BA38C8 that is filled in at start), and so are PAINT's EMBLEM, DECAL and EDIT IMAGE. Lines added to such a script are never reached.
- Test tools: `tools\fa_build.ps1` (build, with the compiler's errors), `fa_goto.ps1` (pad) and `fa_mouse_menu.ps1` (mouse) to a menu, `fa_mission.ps1` into the first mission, `fa_mp2.ps1` for two copies, `fa_split.ps1` and `fa_pad2.ps1` for split-screen, `fa_lobby.ps1` for the lobby with one copy, `fa_menu_suite.ps1` for the suite, `fa_fps.ps1` for the frame rate (pad only; the game's window must stay in front), `fa_split_saves.ps1` for the two players' saves, `fa_paint.ps1` for PAINT, `fa_design.ps1` for DESIGN; `fa_paint_goto.ps1` and `fa_design_goto.ps1` go there with the mouse, and `fa_probe.ps1` tries steps on the running game. `--acfa_log_state=true`, `--acfa_log_mouse_menu=true` and `--acfa_log_net=true` make the game report what the tools read.
- Three source files of the AC4 port have no counterpart here because they are not needed: the KEYBOARD / MOUSE and KEY CONFIGURATION pages (`acfa_input_menu.cpp`) do what AC4's CONTROL OPTIONS rows (`ac4_control_menu.cpp`) and KEYBOARD CONFIGURATION dialog (`ac4_keys_menu.cpp`) do, and `acfa_players.cpp` (each player's saves) does what For Answer needs of `ac4_profiles.cpp`.
