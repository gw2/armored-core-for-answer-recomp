# Roadmap: Armored Core: For Answer

Where the For Answer Windows port is and what is left, measured against what
the Armored Core 4 port has (see the [AC4 roadmap](https://github.com/gw2/armored-core-4-recomp/blob/main/ROADMAP.md)). Updated
whenever a piece of work lands; history is in [CHANGELOG.md](CHANGELOG.md).

**Current version: 0.5.30.** Last updated: 2026-12-28.

Version numbers follow the same scheme as AC4's: `RELEASE.MAJOR.MINOR`.

"Watched" below means seen on screenshots of a real run driven by the test
tools (a virtual pad and the mouse). Nothing here has been played by a person
yet.

**Ticks.** A ticked item has a test in the suite (`tools\run_tests.ps1`) that covers it and passed in its latest run; the test is named
beside it. `menus: X` is group X of the menu suite. An unticked item that says "built" is in the game but has no such test.
Results used here: each test's latest run up to 2026-12-28, all passed. The whole menu suite, mouse and keyboard included, last ran on 2026-12-28
(1,160 checks), most match tests on 2026-12-27.
Online tests go through acmp.duckdns.org over HTTPS, two to four copies on one PC.
**Mouse and keyboard tests** (`-Mouse`, `-Keyboard`) run only when a feature that depends on the mouse or the keyboard is tested.

## Status at a glance

| AC4 milestone | Feature | For Answer |
|---|---|---|
| 0.1 | Playable base port | Done: title, new game, tutorial, the first mission won, garage, save and load |
| 0.2 | Saves in the Saved Games folder, regulations | Done; regulations 1.30 / 1.40 are downloaded when they are not there |
| 0.3 | In-game video settings | Done: VIDEO OPTIONS, QUIT TO DESKTOP |
| 0.4 | Graphical enhancements | Field of view and the performance overlay carried over and watched. FRAME RATE above 60 works in missions (measured: 90 gives 90.0; 120 gives about 104, this PC's limit in the first mission); menus and videos stay 60 |
| 0.4.9x | Keyboard, mouse look, mouse menus | Keyboard and mouse settings and key configuration done; mouse look watched in a mission, the keyboard's keys in a mission tested. Mouse in the menus: done for most screens (list below), PAINT, DESIGN, AC TEST and MATCH RESULTS included |
| 0.5 | Multiplayer | SYSTEM LINK between two copies works (lobby, match, results, back to the lobby); its search can be sent to an address from the NETWORK page; SPLIT-SCREEN works, each player with saves of their own. ONLINE (the game's Xbox Live menus through one UDP port, a matchmaking server over HTTPS, encrypted, no port forwarding; leaderboards, co-op, trading) works between copies on one PC, with two, three and four players; two PCs, the internet and more than four players not tried |

## To do (2026-12-14)

What is not here any more has one entry each in "Planned and owed" below: anti-cheat, admin tools, two PCs and more players, the server
directory, cheat detection.

1. **HTTPS: done.** Hosts choose either DuckDNS (set up once with a name and token, automatic after that) or their public IP; both games use HTTPS either way. The server on the NAS runs over HTTPS since 2026-12-14, and every online test goes through it (`online`).
2. **Retest online features over HTTPS:** every online and server feature in both games, against the NAS. The tests of before 2026-12-15 do not count (see below); what has been tested since is ticked below, with its test.
3. **Tests for everything:** list every feature in both games, write the missing tests including every menu option, and run them all on the current versions. (The damaged-data tests were run again on both games' builds on 2026-12-20: `fuzz`, 15 of 15 in each.)
4. **Release rule:** work is pushed to the project's own Git server (Forgejo), which mirrors it to GitHub; a version is a release only once it passes all tests. Main has AC4 0.5.42 and For Answer 0.5.30; neither is a release yet.

## Development order (decided 2026-12-16)

This is the order the work is done in, for both ports: ![The development order](../docs/roadmap_order.png). Every item below is also in "Planned
and owed", of this roadmap or the other game's; this section says when it is done. Parity work (Armored Core 4 and For Answer catching up with each other) is marked
"parity".

1. **Decisions:** the two PCs, who and when. (The go for the security re-runs is no longer open: they ran, see "Testing owed".)
2. **Prove what is already built**, as a player through acmp.duckdns.org: two PCs: ONLINE over the internet, SYSTEM LINK on one LAN (the real broadcast), more than four players (three and four are tested, on one PC). The **merge to main** (the
   encryption, ONLINE through the server only, the SYSTEM LINK fixes) is done.
   Beside it, waiting on nothing: parity: For Answer catches up with AC4; parity: AC4 catches up with For Answer, then
   parity, both games: menus and settings.
3. **Done: anti-cheat on the server**, before anything ranked counts (host vouching, unique pilot names, same-IP matches unrated, fewer
   points for the same opponent, length and AP cross-checks, admin tools), then the security tests again on the new server, and the
   private matches. Beside it: parity (AC4): TRADE over ONLINE, check SYSTEM LINK pilot names.
4. **Done: what counts, and what is shown:** RANKED MATCH and PLAYER MATCH, then the leaderboard for more than two pilots and the
   statistics. The server for everybody is acmp.duckdns.org (decided 2026-12-24); the server directory.
5. **Done: harder, using what came before:** cheat detection inside the match.
6. **Release at parity:** parity tested in both games, as a player (all parity work from steps 2 and 3); the "in parallel" work done
   (BUGS.md list, campaign testing, controllers and GPUs, documents); then the
   whole test list on the release versions, as a player, and **both games 0.6.0 together** (then every release bumps both alike).
7. **Last:** the flow chart of every menu in both games; after it, 0.7 modding framework; far future: the leaderboard
   name from Steam.
8. **The very last thing before 1.0:** hide the F-key developer overlays by default, in both games.

## Planned and owed (checked 2026-12-28)

Everything planned so far: what concerns both games is in both ports' roadmaps, what concerns one game only in that game's. **All multiplayer testing before 2026-12-15 is invalid** (two copies
on one PC, by address or a local server: not as players play). A test counts only through the menus, as a player, against the real
server (acmp.duckdns.org over HTTPS).

### Testing owed

- [x] Security through the NAS, as a player: strangers at a host's port, damaged and replayed match datagrams on the way to the server,
      a match through the server only. Test: `security-strangers`, `security-damage`, `security-replay`, `security-relay`
- [x] A hostile client against the server, through the NAS: old TLS and plain HTTP, other pilots' matches, malformed requests, floods, mass
      sign-ups. Test: `server-hostile` (2026-12-21, 36 of 36; in the Armored Core 4 repository, the server is the same)
- [x] Damaged data inside a match (the "fuzz" test), two copies through the server. Test: `fuzz` (2026-12-21, 15 of 15 in each game)
- [x] The server refuses damaged and impossible data: a report may say no more than its game allows (AC4: 1 destroyed, 53,660 AP;
      For Answer: 99, 59,178 AP), and a pilot's name must be text. Test: `server-baddata` (2026-12-20, 15 of 15, on the NAS)
- [ ] ONLINE between two PCs on two internet connections, through the server; nobody forwards a port or uses a VPN
- [ ] SYSTEM LINK between two real PCs on one LAN (the real broadcast), a full match
- [x] Three and four players ONLINE, through the server. Test: `online-3`, `online-4`
- [ ] The whole test list again on the versions to be released (every feature, every menu option)
- [ ] Automated test runs on the PC the ports are made on
- [ ] Testing with controllers other than Xbox pads, and with AMD or Intel graphics

### Merged to main (2026-12-17 and 2026-12-18)

- [x] Encrypted matches and ONLINE through the server only (was branch `online-server-only`): directly and passed on by the server.
      Test: `online`, `security-relay`, `security-damage`, `security-replay`, `tunnel`
- [x] SYSTEM LINK as two PCs on one LAN, same-save tests (was branch `system-link-broadcast`). Test: `lan`, `samesave-lan`,
      `samesave-online`
- [x] Pilots' names in SYSTEM LINK lobbies (same branch; built in For Answer). Test: `by-address`

### Ranked and player matches

- [x] With a server set, a host whose port is taken goes on a free one by itself (without a server the form says the port is in use). Test: `trade` (Armored
      Core 4), `private-room` (For Answer): the port is taken first, and the other copy still comes in through the NAS
- [x] RANKED MATCH: automatic matchmaking only, and only ranked results count on the leaderboard: 1 VS 1, or a match of 4 or 8 pilots.
      Test: `ranked`, `ranked-4`, `menus: pad: title menu and the ONLINE forms` (8 PILOTS chosen in the menu only: this PC has room for four copies)
- [x] PLAYER MATCH: matchmaking or the room list, unranked. Test: `quick` (matchmaking), `online` (the list)

### Leaderboards and statistics

- [x] A leaderboard of its own for matches with more than two pilots. Test: `ranked-4`
- [x] Player statistics: shots fired, parts and schematics used (and how often), wins and losses, kills and deaths, average AP
      left on a win, and more. Test: `ranked`, `menus: pad: LEADERBOARDS`
- [ ] Far future: the leaderboard name taken from the player's Steam account

### Anti-cheat (server)

- [x] The host vouches for who played: today any registered pilot can join a listed room without playing and report a win in the
      real winner's place. Test: `ranked`, `ranked-4`, `online-3`, `online-4` (every match in both games), `server` (a pilot who did
      not play is refused)
- [x] Matches between players on the same IP address are not rated. Test: `ranked-address`
- [x] Fewer points for playing the same opponent again and again. Test: `ranked-points` (four matches: the points of each)
- [x] Unique pilot names (this also fixed a pilot's page showing only one of two pilots with the same name).
      Test: `samesave-online`
- [x] Reports cross-checked: match length and AP. Test: `ranked`, `online-4` (reports that agree count), `server` (others do not)
- [x] Admin tools: ban a pilot, remove a result, reset a lost key. Test: `server`; each used on the running server 2026-12-23
- [x] Cheat detection in the match itself: the others' games notice a cheat, the match does not count, and the server writes it down.
      Test: `cheats` (seven cheats, a match for each), `watch` (the judging alone); the honest matches of `online`, `online-3`,
      `online-4`, `ranked` and `ranked-4` accuse nobody

### Servers

- [x] Server directory (decided 2026-12-15): every matchmaking server registers with the project's master server, so players get an
      in-game list of servers without looking any address up. The list shows each server's ping from the player, so they can pick a
      server with a good connection for them and find matches there. The list is kept at acmp.duckdns.org (the settings file can
      name another). Test: `menus: pad: title menu and the ONLINE forms`, with the one server there is; several servers only in `server`
- [x] The server for everybody is acmp.duckdns.org (decided 2026-12-24): every ONLINE form and LEADERBOARDS start with it, and a
      player who types another, or picks one from SERVER LIST, keeps that one. Test: `default-server`
- [x] The list of matches shows, for each match, its host's ping to the server (decided 2026-12-25). Tests: `match-list` in
      Armored Core 4; `online`, `private-room` and `messages-partner` in For Answer

### Private matches (For Answer's PRIVATE setting; decided 2026-12-15)

- [x] A PRIVATE match is listed on the server like any other, marked with an icon (or similar) so players can tell it apart. Test: `private-room`
- [x] Creating one makes a one-time password, shown to the creator, who gives it to the player or players they want; a joiner has
      to type it to get in. Test: `private-room`
- [x] The same for a PARTNERSHIP room. Test: `coop-private`

### Documents

- [ ] A flow chart of every menu in both games, once the multiplayer, security and anti-cheat work is done
- [ ] Finish the Facebook post
- [ ] Known bugs are in [BUGS.md](../BUGS.md)
- [x] CREDITS.md says what the game downloads: the controller list and, since 2026-12-28, regulations 1.30 and 1.40. Test: `regulation-download`
### Parity between Armored Core 4 and For Answer (2026-12-15)

Both ports should offer the same things, wherever both games have them. Compared from the code on 2026-12-15 (branch
`system-link-broadcast`, on main since), not from older notes; nothing here was tested anew.

For Answer behind Armored Core 4:
- [x] Mouse in the menus, the rest: the part's roll on APPLY DECAL (Shift and the wheel), scroll bars and their arrows, the tabs of TRADE's list, opening a mission's or AC TEST's pause menu (the forward side button), and dragging sliders and scroll bars. Test: `menus` with `-Mouse` (the groups `scroll bar: ...`, `slot row arrows`, `GAME SETTINGS: the sliders`, `PAINT: DECAL, the view on APPLY DECAL`, `the forward side button: ...`), `mouse-match`. Two kinds of grid exist (class 0x82068938): one with an id, which tells its script when its selection moves (KEY ASSIGN: move the grid with sub_8242B488), and one without, whose selection the script keeps (ASSEMBLE, SHOP, STABILIZER, TUNE: the script is given lines that ask the port, `kAssembleScript` in `acfa_scripts.cpp`).
- [x] SPLIT-SCREEN, the rest: a schematic of player 2's loaded and taken into a match; saving as player 2 (progress, a schematic, paint data), by pressing START with the second controller at PRESS START, as on the console; a mouse click on a row of P2's LOAD GAME list. Test: `split`. (SPLIT-SCREEN's own menus have no SAVE GAME and no PAINT for either player, and no place for players 3 and 4: the original game's)
- [ ] The menu test suite as wide as AC4's (AC4: 934 cases on 2026-12-20): every control of every screen with a check of what it did. The end of `tests\fa_menu_cases.ps1` lists what is not covered
- [x] The release build past the mission menu: a save loaded, SYSTEM, a mission started. Test: `cleanbuild` (2026-12-26). More tests of the
      release build come once the daily build is finished (decided 2026-12-28)

Both, so that the two stay alike from then on:
- [ ] The very last thing before 1.0: hide the F-key developer overlays by default (left over from 0.3)
- [x] The logos and the opening movie play by default (decided 2026-12-28). A click skips the logos (`ac4_skip_logos` / `acfa_skip_logos`,
      on); only a player who sets `ac4_skip_intro` / `acfa_skip_intro` starts at the title screen without them (off). Test: `skipintro-off`
      (the movie plays and nothing is skipped by itself; not the click)

How to get there: the gaps in both ports' roadmaps, For Answer's mouse and SPLIT-SCREEN first (the most player-visible), each closed with a test
in both games, as a player.

**Version numbers once parity is reached (decided 2026-12-15):** today main has AC4 0.5.42 and For Answer 0.5.30. At parity, both
ports take the same version, 0.6.0, on the same day, and from then on every release bumps both to the same number and ships them
together. The modding framework is 0.7.

## Done

- [x] Recompiles and boots (`acfa_functions.toml`: 682 entry points). Test: `skipintro-off`
- [x] The release build boots too. Test: `cleanbuild` (only when asked for by name)
- [x] Opening movie, title, NEW GAME (game settings, control options, tutorial, pilot name, client select, chapter movie), mission menu. Test: `skipintro-off`, `menus: pad: MISSION`, `new-game` (a new pilot to the first mission won, its money, the save, and that save loaded after a restart)
- [x] SAVE GAME, LOAD GAME (slot 1 used by the test tools). Test: `menus: pad: player paths: save, delete, load`
- [x] First mission starts and plays (briefing video, sortie, HUD, weapons fire, pause menu, abandon / retry / give up). Test: `menus: pad: player paths: a mission started`; weapons fire: `online`, `lan`
- [x] Garage: ACSIS, ASSEMBLE, TUNE, STABILIZER, SHOP, OPTION, REGULATIONS screens open and draw. Test: `menus: pad: ACSIS` and the group of each screen
- [x] Movies in 16:9 with side bars; menus 16:9; missions fill an ultrawide display. Test: `video`
- [x] The two notices after START (storage device, Xbox Live regulation check) are skipped. Test: `menus: Boot`
- [x] Player data in `Saved Games\Armored Core For Answer`; the game folder is only read. Test: `save-place` (a folder of the test stands in for Windows' Saved Games, so that the player's own saves are not touched), `new-game` (the game folder)
- [x] QUIT TO DESKTOP and QUIT TO TITLE in the System menu, with their own help-line texts. Test: `menus: pad: player paths: QUIT TO DESKTOP`, `menus: pad: title menu and the ONLINE forms` (QUIT TO TITLE)
- [x] VIDEO OPTIONS (saved to `acfa.toml`, restart offered when needed). Test: `menus: pad: VIDEO OPTIONS`, `menus: pad: player paths: VIDEO OPTIONS, a change that needs a restart`, `menus: pad: player paths: an option kept after a restart`
- [x] On-screen keyboard for name entry, in the game's font; it takes clicks. Test: `menus: KEYBOARD: typing a pilot name`, `menus: pad: typing a pilot name`, `menus: OPTION: typing a pilot name with clicks`
- [ ] The mission AC's textures (`readback_resolve`) and the ACSIS menu (`execute_unclipped_draw_vs_on_cpu`) (built; `startup` checks that the game has both settings, no test sees the picture)
- [x] Regulations 1.30 / 1.40 are downloaded from the Internet Archive when they are not there, for every player. Test: `regulation-download`, `split` (both players)
- [x] Regulations 1.30 / 1.40 from a console's regulation save (`tools\fa_regulation.py`); 1.40 can be chosen in OPTION and was used in the SYSTEM LINK matches. Test: `regulation` (the tool, the choice, kept by a save, a mission started), `menus: pad: REGULATIONS`
- [x] KEYBOARD / MOUSE (INPUT DEVICE, MOUSE LOOK and its speeds) and KEY CONFIGURATION in the System menu; mouse look in a mission. Test: `menus: pad: KEYBOARD / MOUSE`, `menus: KEYBOARD / MOUSE: every value with the keys`, `menus: KEY CONFIGURATION: every key changed, and DEFAULT`, `menus: KEYBOARD: the mouse turns the view in a mission`
- [x] The keyboard's keys in a mission. Test: `menus: KEYBOARD: every standard key in a mission`
- [x] SYSTEM LINK's search sent to a typed address (NETWORK in the System menu). Test: `by-address`, `menus: pad: NETWORK` (the page)
- [x] SYSTEM LINK between two copies: CREATE MATCH, ENTER MATCH, lobby, READY, the match on both, a fight, MATCH RESULTS, back to the lobby. Test: `lan`
- [x] SPLIT-SCREEN with two controllers: works as the game is; each controller is its own player. Test: `split`
- [x] The console's storage device choices are gone: the save lists' and REGULATIONS' CHANGE STORAGE hints, GAME SETTINGS' two buttons, the third button of PAINT's and DESIGN's question, the wording of PAINT's and DESIGN's "no data" messages (English; the hints' and the messages' wording is not in the test). X on the save lists does nothing any more. Test: `player-data`
- [x] SPLIT-SCREEN: each player's own saves (player 2's folder is `B13EBABEBABEBABF`); "Load P2 data?" and DESIGN for PLAYER 02 read them; `tools\fa_console_save.py` puts a console's saves in. Test: `split`, `console-saves` (a console's own packages: progress, money, AC, schematics, paint)
- [x] PAINT makes its paint data without asking. Test: `player-data`
- [x] DESIGN makes its schematic data without asking. Test: `player-data`
- [x] FRAME RATE above 60 in missions (`acfa_frame_rate`). Test: `video` (90 against 60 in one mission: the rate, the game's time against a clock, the AC's speed), `fast-fight` (a match with one copy at 90 and one at 60), `menus: pad: FRAME RATE 144 or more, one press is one step in a mission`
- [x] A menu test suite, `tools\fa_menu_suite.ps1`, run through `tools\run_tests.ps1 -Menus`. Test: `menus` (last run whole, mouse and keyboard included, on 2026-12-28)
- [ ] A lobby test, `tools\fa_lobby.ps1` (10 checks) (built; not in the suite)
- [x] Player instructions ([PLAYING.md](PLAYING.md)). Test: `playing` (every setting, key and menu name in them is in the game)
- [x] Builds from a clean clone by the README's steps (code generation 89 s, build 137 s on this PC), and that build runs. Test: `cleanbuild`

Mouse in the menus (tested only when a feature that depends on the mouse is tested):

- [x] Buttons, questions, the save lists, the mission menu, ACSIS, the System menu and the port's pages, GAME SETTINGS, ASSEMBLE, SHOP, STABILIZER, TUNE, OPTION (COCKPIT, CONTROL OPTIONS, KEY ASSIGN, REGULATIONS), the sort list. Test: `menus` with `-Mouse`, the group of each screen
- [x] The title menu, NEW GAME's first screens (GAME SETTINGS), the pause questions in a mission, the ONLINE pages and forms, CREATE MATCH, the lobby's buttons, its RULES and its MEMBERS list, FREE PLAY, IMPORT DATA. Test: `menus` with `-Mouse`, the group of each
- [x] A whole ONLINE match with the mouse: the list of rooms, RULES, a TRADE, MEMBER STATS, READY, MATCH RESULTS. Test: `mouse-match`
- [x] PAINT's COLORING: its buttons, the strip of parts, the colour editor's bars (click, drag, arrows) and palette, the save grids, the stabilizer question. Test: `menus: PAINT: COLORING`
- [x] PAINT's EDIT COLOR: both grids, the six colours of a set, the bars, palette and preset colours. Test: `menus: PAINT: EDIT COLOR`
- [x] PAINT's EMBLEM, DECAL and EDIT IMAGE, the screens they open with (the port finds these scenes' own dialogs). Test: `menus: PAINT: EMBLEM`, `menus: PAINT: DECAL`, `menus: PAINT: EDIT IMAGE`
- [x] PAINT to the end: the layers, the pieces and the piece editor of EDIT IMAGE, EMBLEM with an image, DECAL's layers, images and APPLY DECAL; the three suite groups make an image, set it as the emblem and apply it as a decal. Test: the same three groups
- [x] DESIGN: the list of schematics, the folders' tabs, a schematic's sheet, its menu, FILE SETTINGS. Test: `menus: DESIGN`
- [x] AC TEST: needed nothing new (the click on it starts the test field; its pause menu, TARGET SETTING and their questions are buttons the port knew). Over a mission the menus are drawn about 1.32 times wider than in the garage, about the middle of the screen: a test's positions there are the screen's, not the garage's. Test: `menus: AC TEST`
- [x] SHOP's SELL and the buy / sell questions: needed nothing new (a spare part of the test save is sold and bought back). Test: `menus: SHOP: SELL and BUY`
- [x] MATCH RESULTS (its OK). Test: `mouse-match` (after an ONLINE match), `split-results` (after a split-screen one)
- [x] The Mission Report. Test: `new-game-mouse`, `coop-mouse` (the report after a co-op mission). For a screen whose dialog is on none of the lists the port reads: with `--acfa_log_state=true` the game's log names the dialog and its scene when the dialog is given its highlight ("not a scene the port takes dialogs from"); the scene's class goes into `SceneWithOwnDialog` (`acfa_hooks.cpp`), and the port then finds where the scene keeps the dialog.

## Matchmaking

Finding and joining matches over the internet without typing a player's
address. The server is shared with the Armored Core 4 port (`server/` in its
repository).

- [x] The server keeps a list of rooms, a ranking and pilot pages for each game, and counts results over several matches in one room. Test: `server` (on this PC), `online-3`, `online-4`, `samesave-online` (on the NAS)
- [x] Hosting lists the room, CUSTOM MATCH searches the rooms listed, results are reported. Test: `online`, `samesave-online`
- [x] Two copies on one PC through a server: QUICK MATCH, CUSTOM MATCH with its conditions and room list, a full room off the list, a counted result, a rematch counted. Test: `quick`, `rooms` (CUSTOM MATCH with PLAYERS as its condition, its list, a full room), `samesave-online` (a counted result), `rematch`
- [x] The game's own LEADERBOARD fed by the server, as in the Armored Core 4 port. Test: `menus: pad: LEADERBOARDS`
- [x] A pilot's page, as in the Armored Core 4 port. Test: `pilot-page`
- [x] Three players in one room, the two who joined reaching each other through the host. Test: `online-3`
- [x] Four players in one room. Test: `online-4`
- [ ] More than four players, a team match
- Note: the server was updated on the NAS on 2026-12-12, its database backed up first.
- [x] The server over HTTPS (0.5.29): a whole match between two copies on one PC through a server on the NAS, the result counted. Test: `online`, `samesave-online`, `https`
- [x] Hosting without forwarding a port: the server introduces the two players to each other, and passes the match on where that does not work (0.5.29). Test: `online`, `security-relay`, `tunnel`
- [x] ONLINE no longer connects directly by a host's IP address or DNS name, through the server only (0.5.30). Test: `tunnel`, `security-strangers`

## Co-op

The missions for two players: PARTNERSHIP in the mission menu and COOPERATION
in MULTIPLAYER's ONLINE.

- [x] PARTNERSHIP's two buttons (create, search) over ONLINE's connection, through the server. Test: `coop-win`
- [x] Two copies on one PC: a mission chosen, a partner found, the lobby, the sortie, the mission played to its end, its result screen, back to the lobby. Tests: `coop-win`, `coop-failure`
- [x] A partner whose game closes, or whose connection breaks, in the middle of a mission: the other is told and goes on. Tests: `coop-failure`, `coop-lost`
- [x] PARTNERSHIP beside the story's mission list (dark without an Xbox Live sign-in), and a story mission played with a partner, with the money and the progress it gives. Test: `coop-story`
- [x] A co-op mission fought to a win (the one watched had its end forced). Tests: `coop-win`, `coop-story`
- [x] What the game asks of both players (the mission finished before, the same regulation) and what it says when that is missing. Test: `coop-asks` (no mission finished), `coop-unfinished` (that mission not finished), `coop-regulation` (another version of the regulations file, which the game compares even for a room whose regulation both have; needs the regulation save)
- [x] Co-op rooms and versus rooms do not get mixed up: a search says what it looks for, and only rooms of that kind answer. Test: `rooms`
- [x] The mouse on the co-op screens: the conditions, MISSION SELECT, the list, the lobby, the report, leaving. Test: `coop-mouse`
- [ ] Co-op between two PCs on two networks, through the server; nobody forwards a port

## Not done yet

- [x] Voice chat over ONLINE, the game's own: the microphone OFF (as it starts), OPEN MIC or PUSH TO TALK, MUTE on a pilot's record, in the lobbies, a match and a co-op mission; none over SYSTEM LINK, whose traffic is not encrypted. Tests: `voice-lobby`, `voice-off`, `voice-fight`, `voice-coop`, `voice-link`, `voice-speech`, `menus: VOICE CHAT on NETWORK`
- [ ] Voice chat with a real microphone and headset, and between two PCs
- [x] SYSTEM LINK, the other match types, with four players: TEAM MATCH with ALL ENEMIES and with LEADER, TEAM CHANGE, BATTLE ROYALE with LIMITED BULLETS, each with SURVIVAL and RESPAWNING. Tests: `link-teams`, `link-leaders`, `link-battle`
- [ ] SYSTEM LINK with five to eight players (needs more than one PC: this one has room for four copies)
- [ ] ONLINE (0.5.22, `acfa_online.cpp`, `tunnel.cpp`, `acfa_match_server.cpp`), the rest: suite cases for its pages (the title menu and the forms have some). One thing to know from 0.5.0: the library takes the address 127.0.0.1 for "no address" and its session start then waits for ever.
- [ ] FRAME RATE, the rest (a rate cannot be changed in the middle of a mission: PAUSE has no VIDEO OPTIONS). Why 120 gives about 104 here: the frame's start waits about 6 ms for the graphics thread (the swap callback, sub_823FA1C0, which Direct3D calls from sub_82753688 when the graphics processor reaches the swap); whether that is drawing cost or a wait inside the SDK is not known.

### Testing (added 2026-12-14)

- [ ] Play the whole campaign and check all videos
- [ ] Test the controller in the background with pads other than Xbox ones
- [ ] Check whether distant enemies vanish, as in Armored Core 4
- [x] Armored Core 4 import: build and sortie with an imported schematic, and imported paint data (a colour set, a colour and an image are the same in For Answer's file). Test: `player-data`

### Graphics (added 2026-12-21)

- [ ] Anti-aliasing options beyond FXAA (what it takes: the prebuilt SDK only has FXAA and the game's MSAA; FidelityFX CAS/FSR is compiled out, and a custom pass would mean patching the presenter)
- [ ] Better upscaling of the 720p movies (what it takes: small gain, and the scaler is inside the prebuilt SDK)

### Tools

- ~~Decide whether the nightly job fixes clashes that are only in the changelog~~ (no longer needed: the nightly job was removed on 2026-12-15)

## Open questions and things seen

- `Resolve region is empty` and one failed draw are logged once when a mission starts. No effect seen.
- The exact render-target path (`rov`) is no longer used, except on Intel's graphics, where it is the SDK's own choice: ACSIS keeps its menu without it (2026-12-22). It cost the card about a fifth more in a fight.
- French and Spanish start, load the save and have the port's rows and texts (test: `language`); their other screens are unwatched.
- FULLSCREEN and WINDOWED, and a resolution change from VIDEO OPTIONS, are not watched in For Answer (two windowed copies at 1280x720 are, from the command line).
- A single-player mission starts with regulation 1.30 chosen (test: `regulation`); 1.40 has not been tried in one, and none has been played to its end with either.
- INPUT DEVICE on KEYBOARD (pads ignored) is tested in the menus and from PRESS START to the mission menu; the mission tests with the keys use KEY + CON.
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
