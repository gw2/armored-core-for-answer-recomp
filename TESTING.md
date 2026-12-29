# Help wanted: testing

The port is young. It has been built and tested on one PC, by test tools that
drive the game with a virtual pad and the mouse; nothing has been played
through by a person yet. The things below are open. If you can try any of
them, please tell us how it went, whether it worked or not.

How to play and set things up: [acfa/PLAYING.md](acfa/PLAYING.md). What is
done and what is left: [acfa/ROADMAP.md](acfa/ROADMAP.md).

## How to report

Open an issue: <https://github.com/gw2/armored-core-for-answer-recomp/issues/new>.
Please include:

- what you tried and what happened (a screenshot helps)
- the version (`acfa/VERSION`) or the commit you built from
- your Windows version, graphics card and controller
- the log of that run, from the `logs` folder in
  `%USERPROFILE%\Saved Games\Armored Core For Answer`

A report that something works is just as useful as a bug report.

For ONLINE, say who hosted, which server, and whether a router, a VPN or only a switch was in between.
`acfa_log_net = true` in `acfa.toml` makes the log say the most.

The log of an ONLINE match has the other player's IP address in it: look for `[tunnel]` and `online:` and
blank the addresses before you post it. Never post `online_key.txt`: it is your identity on the matchmaking
server. Do not attach files of the game.

## Most wanted

- **The campaign.** Every mission past the first, through to the endings, and
  the mission result screens. Anything that stops you finishing a mission.
- **SYSTEM LINK between two PCs.** On the same local network, and by address
  (SYSTEM, NETWORK, FIND MATCHES: BY ADDRESS) across the internet or a virtual
  LAN such as ZeroTier, Tailscale or Radmin VPN. A real fight between the two,
  more than two players, and the other match types. So far it has only run
  between copies on one PC.
- **ONLINE between two PCs**, through a matchmaking server (the only way ONLINE connects): matches, co-op (PARTNERSHIP)
  including story missions, TRADE and the LEADERBOARD. Nobody forwards a port: please say what kind of internet connection
  each player has, and what the log's `[tunnel]` lines say ("reached directly" or only "through the server"). So far it has
  only run between copies on one PC. The matchmaking server is the Armored Core 4 port's:
  [how to run it](https://github.com/gw2/armored-core-4-recomp/blob/main/server/README.md).
- **More than four players, and team matches.** Three and four players have been
  tested, as copies on one PC. The players of a room are
  connected to each other, so they stay together when the host leaves.
- Everybody in an ONLINE match needs the same version, 0.5.30 or later: earlier
  ones do not find it.

## Also wanted

- **Importing from Armored Core 4.** SYSTEM, IMPORT DATA brings the AC4 port's
  schematics and paint data in. A mission has been started with an imported
  schematic; an emblem made in AC4 has not been put on an AC.
- **Keyboard and mouse in missions.** The test tools have tried every standard
  key and MOUSE LOOK in a mission; nobody has played one through with them.
- **Controllers other than Xbox pads.** PS4 (DualShock 4), PS5 (DualSense),
  Switch Pro and others. They should work through SDL but have not been tried.
- **Displays and graphics cards.** FULLSCREEN, WINDOWED and resolution changes
  from VIDEO OPTIONS, ultrawide and high refresh displays, and AMD or Intel
  graphics (only an NVIDIA card has been used).
- **FRAME RATE above 90**, and above 60 in a SYSTEM LINK match. At 90 a mission
  and an ONLINE fight ran at the right speed.
- **Regulations 1.30 / 1.40** (downloaded when the game starts without them) in
  whole single-player missions; so far one was only started, with 1.30.
- **French and Spanish.** They start, load a save and show the port's own rows;
  their other screens have not been looked at.

## Known, and not worth reporting

- SYSTEM LINK has no voice chat (its traffic is not encrypted). ONLINE has: SYSTEM, NETWORK, VOICE CHAT.

## The tests there are

**All of them, or a few: `tools\run_tests.ps1`.** Switches pick the tests (`-SelfTest -Documents -OwnPad -Menus -SkipIntro -Startup -DefaultServer -Split -NewGame -MousePlay -ConsoleSaves -Video -PlayerData -Language -PilotPage -Rooms -ByAddress -FastFight -Rematch -SavePlace -Online -Coop -MouseMatch -Voice -Lan -LinkTypes -SameSave -Fuzz -Cheats -Tunnel -Https -Server`, `-All`, `-Only <name>`); with none, all run. The menu suite's mouse and keyboard groups run only with `-Mouse` / `-Keyboard`; both use each copy's own mouse and keyboard, never the real ones. The keyboard groups walk every screen of the menu map with the keys and test INPUT DEVICE, KEY CONFIGURATION (every key changed, kept and put back), the game played from PRESS START with the keys alone, typing (HOST ADDRESS, the pilot name, the ONLINE forms) and every standard key in a mission. A small status window (on the main screen, never made the active window) shows the test running, the results so far and the time; at the end there is one table with each test's result and time (also in `work\run_tests\results.txt`). `-List` shows what would run. A multiplayer test passes only when the match was fought to its end on both copies: one winner, with the kill, and the hits in both copies' logs (`tools\fa_match_check.ps1`; a draw, or a pilot who only left the battlefield, fails). The two test pilots are flown by `tools\pad_duel.ps1`, each with its own test controller, by what the game logs with `acfa_log_state`: the armour points (`state: match AP`) and where the other pilot is (`sight:`). What a test gets past without failing is counted and shown with its result: `RETRY` (a press the game did not answer, sent again) and `SLOW` (a late answer, or the game standing still for a second or more), each one in `work\run_tests\notes.txt`. A failed test's logs are kept: `work\run_tests\failed\<date>_<time>_<test>` has the log of every game copy it started, its output and why it failed. No later run deletes such a folder (a Full menu suite's can be large: delete old ones by hand); a passed test's logs are not kept (`tools\keep_logs.ps1`). Every game copy the tests start listens to a virtual pad of its own and to no other controller; the online tests go through the matchmaking server (`-ServerName`, default acmp.duckdns.org) only.

Every test runs the game from a fixed folder, `work\test_games\acfa\1` to `4` beside the repositories, to which it copies its own branch's build first (`tools\test_build.ps1`). Windows' firewall asks about a program once for each place it lies in, so it asks once for each of these folders and not again for a new build. A folder in use by another branch's test is never written over; that build goes to the next one. In a full run each copy has a folder of its own: 1 and 2 for a match, 3 and 4 for a second match beside it.

**Two matches at the same time.** With all four window places free, two tests of two copies run at once. The second has its own everything (`tools\fa_pair.ps1`): players' folders `%USERPROFILE%\acfa_prof_a2` and `acfa_prof_b2` with the logs `a.log` and `b.log` in them, addresses 127.0.0.6 and .7, port 5014, pilots PilotA2 and PilotB2. A copy finds its opponent's room in the list by the room's number on the server, which the game's log has for every row. Tests that need the same thing for themselves (the test LAN, the ranked queue, the test's own build, a list with no other room) still run one after the other; `tools\run_tests.ps1` has the list.

**The time left** in the status window comes from how long each test took when it last passed: `work\test_queue\times\acfa.txt` beside the repositories, one list for every branch (the menu suite's groups in `acfa_menus-Short.txt`, `-Full`, `-Picked`). The queue plays its waiting tests forward with these times, both games' tests together. "At least" means that some tests have no time yet.

**The menu suite: Short or Full.** `-Menus` plays the short suite: the cases marked `Short` in the cases file, the ends of every screen and one of each kind of control (every screen of the menu map opens by goto and closes with B; its first row, up round to its last row and down round to the first; its first value row right and back; RB and LB). `-Full` plays every case. `run_tests` picks Full by itself, and says why in its output, the status window and `results.txt`, when this branch changes menu files compared with main (committed, not committed or new: `acfa/src/*menu*`, `tests/fa_menu_*.ps1`, `tools/fa_menu_suite.ps1`, `tools/fa_suite_rules.ps1`, `tools/fa_nav.ps1`, `tools/fa_goto.ps1`, `tools/fa_mouse_menu.ps1`, `tools/menu_scope.ps1`), when no Full run has passed in the last 7 days (each Full run's date, result and commit go to `work\run_tests\full_runs.txt`), when the mouse or keyboard groups are asked for (they have no short set), or when it cannot compare with main. To run only some menu cases: `-MenuOnly <regex>` (the groups or cases whose name matches; neither Short nor Full, never recorded as a Full run). `-MenuRead` plays the reading pass instead of the cases (`tests\fa_menu_read.ps1`): it checks nothing; on each screen it presses each direction only until the game's log stops changing or comes back round, and prints what it read (rows, pages, values). The edge cases are written from it: every screen's first row and the D-pad round both ways, and each value row whose value the game logs at its lowest and highest and one step past each (the map's `Ranges`). The grids' LB / RB go round with no first or last page; CONTROL OPTIONS' rows log their value as `[acfa] state: value <row> <text>` (the label beside them) and VIBRATION as its bar's slider (233C), so they are tested too. The player's paths by pad: a real save into slot 2, its delete and a load of slot 1, checked in the copy's own save folder (`GAMEDAT0001` made, then gone; the save mounted on load), never the player's. Also an option kept after a planned restart (PERFORMANCE OVERLAY), a part changed (ASSEMBLE opens again on the new part), and a mission started (briefing, the mission on, START asking to leave it). Every game run goes through `run_tests.ps1` with its status window; a suite is never called on its own. The rules are in `tools\menu_scope.ps1` (the same in both games); their own checks, without a game: `tests\menu_scope_selftest.ps1`. Short: 95 pad cases in 28 groups; Full: 285 pad cases in 28 groups, and the mouse / keyboard groups. Not tried with the mouse: DISPLAY MODE's arrows (they go full screen, which no test does) and RESOLUTION's (they change the size of the window the clicks are measured in).

| What | How | Needs |
|---|---|---|
| ONLINE's protocol | `tools\test_tunnel.bat` | Visual Studio with Clang |
| The menus, with the pad (the mouse and keyboard groups only with `-Mouse` / `-Keyboard`) | `tools\fa_menu_suite.ps1` | the game, and the ViGEmBus driver (a virtual pad for each copy) |
| The menu map and the suite's own rules (no game) | `tests\fa_suite_selftest.ps1` | nothing |
| A copy hears only its own pad | `tools\fa_own_pad_test.ps1` | the game, and the ViGEmBus driver |
| The menus walked by pad against the menu map | `tools\fa_goto.ps1 -Crawl` | the same |
| Two copies on one PC | `tools\fa_mp2.ps1 -Online -Join -Ready` | the game, and the [ViGEmBus](https://github.com/nefarius/ViGEmBus) driver for its virtual controllers (the mouse stays yours) |
| SPLIT-SCREEN with two controllers: player 2 alone saves, paints and makes a schematic, then both players load their own saves and a match begins | `tools\run_tests.ps1 -Split` | the game, and a save of your own (it is copied, for player 2) |
| Damaged data in the game itself | `tools\run_tests.ps1 -Fuzz`: 3 matches through the server, one copy damages what it receives | the same, Visual Studio and the SDK (it makes its own build) |
| Cheating is seen: each cheat in a match through the server, one copy cheating; and the judging alone, without the game | `tools\run_tests.ps1 -Cheats` (`-Only watch`: without the game, `-Only cheats -Cheat speed`: one cheat) | the same, Visual Studio and the SDK (it makes its own build) |
| Damaged data between them | `tests/tunnel/fuzz_proxy.py`, with `-JoinPort` above | the same, and Python |
| SYSTEM LINK as two PCs on one LAN (the game's own broadcast, no list of addresses) | `tools\test_lan.ps1` of the Armored Core 4 repository once (adds Windows' test network adapter; asks for administrator rights), then `tools\fa_mp2.ps1 -Lan -Join -Ready -Fight` | the same |
| SYSTEM LINK's match types and rules, four copies on the test LAN: TEAM MATCH (ALL ENEMIES, LEADER) with TEAM CHANGE, BATTLE ROYALE with LIMITED BULLETS, each with SURVIVAL and RESPAWNING; and that the game does not begin with one team or without leaders | `tools\run_tests.ps1 -LinkTypes` (`-Only link-teams`: one of `link-teams`, `link-leaders`, `link-battle`). More than four players need more PCs | the game, the test network adapter with 10.250.0.1 to .4 |
| Co-op (PARTNERSHIP): a mission won together, one lost and the partner's game closed in the next, the connection broken off, a story mission won with a partner, a PRIVATE room with its password | `tools\run_tests.ps1 -Coop` (`-Only coop-win`: one of `coop-win`, `coop-failure`, `coop-lost`, `coop-story`, `coop-private`) | the game, the matchmaking server |
| NEW GAME: the settings, the training left, the name, the first mission won, its money, the save, and that save loaded after a restart | `tools\run_tests.ps1 -NewGame` | the game |
| With the mouse alone: a NEW GAME to its first mission's report, saved, loaded and deleted; PARTNERSHIP, its conditions, MISSION SELECT, the list, the lobby and a mission won in it; a SPLIT-SCREEN match to MATCH RESULTS and the next one | `tools\run_tests.ps1 -MousePlay` (`-Only new-game-mouse`: one of `new-game-mouse`, `coop-mouse`, `split-results`) | the game; for `coop-mouse` the matchmaking server; for `split-results` a save of your own (it is copied, for player 2) |
| An Xbox 360's own saves put in with `tools\fa_console_save.py`: the progress, its money and AC, the schematics, the paint data | `tools\run_tests.ps1 -ConsoleSaves` | the game, and the packages `GAMEDAT0000`, `ASSMBLY0000`, `PAINT0000` of a console in `X360 decomp\downloads\fa_console_saves` (without them it is skipped) |
| FRAME RATE 90 against 60 (the rate, the game's time, the AC's speed) and the picture's shape in menus, a movie and a mission | `tools\run_tests.ps1 -Video` | the game |
| PAINT's and DESIGN's data made without a question, no storage device on the save lists, IMPORT DATA with Armored Core 4's schematics and paint, a mission with an imported schematic | `tools\run_tests.ps1 -PlayerData` | the game, and a save of the Armored Core 4 port |
| French and Spanish | `tools\run_tests.ps1 -Language` | the game |
| A pilot's page in the ONLINE ranking | `tools\run_tests.ps1 -PilotPage` | the game, the matchmaking server |
| Rooms and CUSTOM MATCH's conditions; the lobby's RULES, TRADE and KICK OUT; what co-op says to a pilot who has finished no mission, or not that mission, or who has another regulation | `tools\run_tests.ps1 -Rooms` (`-Only '^lobby$'`: one of `rooms`, `lobby`, `coop-asks`, `coop-unfinished`, `coop-regulation`) | the game, the matchmaking server |
| A SYSTEM LINK match found by a typed address, and the pilots' names in its lobby | `tools\run_tests.ps1 -ByAddress` | the game |
| [PLAYING.md](acfa/PLAYING.md) against the game: every setting, key, menu name and file in it | `tools\run_tests.ps1 -Documents` | Python, the game's files (it is not started) |
| Two ONLINE matches one after the other in the same room, each counted by the server | `tools\run_tests.ps1 -Rematch` | the game, the matchmaking server |
| Where the player's files go when no folder is given; a folder of the test stands in for Windows' Saved Games, so the player's own saves are not touched | `tools\run_tests.ps1 -SavePlace` | the game |
| A match with one copy at 90 pictures a second and one at 60 | `tools\run_tests.ps1 -FastFight` | the game, the matchmaking server |
| A clone of the repository builds by the README's steps, and that build runs | `tools\run_tests.ps1 -CleanBuild` (only when asked for by name) | the game, Visual Studio and the SDK |
| The server for everybody on every ONLINE form and in LEADERBOARDS; another one typed or chosen is kept | `tools\run_tests.ps1 -DefaultServer` | the game, the matchmaking server |
| Two identical pilots (both copies on the same save): lobby, match, results, and ONLINE's leaderboard | `tools\fa_same_save_test.ps1 -Lan` and `tools\fa_same_save_test.ps1 -Server acmp.duckdns.org` | the same |
