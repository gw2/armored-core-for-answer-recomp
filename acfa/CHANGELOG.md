# Changelog: Armored Core: For Answer

Version numbers follow the same scheme as the Armored Core 4 port
(`RELEASE.MAJOR.MINOR`, see [ROADMAP.md](ROADMAP.md)).

## About the test claims in this file (checked 2026-12-14)

**Invalid (2026-12-15): every multiplayer test claim in this file before 2026-12-15 counts for nothing.** ONLINE, SYSTEM LINK and
the damaged-data ("fuzz") and security runs were tested with two copies on one PC, by address, through a relay script or a copy of the
server on the same PC: not as a player uses the game. From 2026-12-15 a multiplayer test counts only when it runs as a player would
(the menus, a virtual controller) through the real server (acmp.duckdns.org over HTTPS), and each line says what it ran against.

The claims below were compared with what is kept on the PC the port is made on: test logs, the test servers' databases, screenshots and
scripts. Wrong or unproven ones were corrected in place; those lines say "Correction".

- Never tested, in any version: two separate PCs, play over the internet, and this project's server over HTTPS.
- "Local server" means a copy of the server on the same PC (127.0.0.1), over plain HTTP.
- The most players ever tried is three, as three copies on one PC, with 0.5.22 only.
- The menu suite: the latest whole run passed 415 of 415, on 0.5.19; the AC TEST and SHOP: SELL and BUY groups, added after it, passed on
  0.5.20. It has not been run whole on any later version.
- Not confirmed: the frame rates measured for 0.5.12 (no log is kept), and the "Watched" lines about menus and missions in older versions.
  Screenshots from most of those days are kept, but they were not compared with each line. Read these lines as what was written at the
  time, not as proof.

## Not released yet (branch test-gaps)

- The keyboard of an ONLINE form's SERVER has a ":" key, so that an address with a port (192.168.1.20:8444) can be typed with the controller
  alone. The keyboards for names and passwords have none.
- Fixed: in MISSION SELECT and other lists of that kind, pointing at a lower row moved the list on with every movement of the mouse, down to
  its end. A row that would move the list is now chosen with a click, as the last one shown was before.
- New tests (for them a test copy's log says where TUNE's bar is when it is clicked): whole
  paths with the mouse alone (`run_tests -MousePlay`: a NEW GAME to its first mission's report, PARTNERSHIP, a SPLIT-SCREEN match to MATCH
  RESULTS), an Xbox 360's own saves (`-ConsoleSaves`), and nine groups in the menu suite's mouse part (every value of the settings, KEY
  CONFIGURATION, a part changed, a tuning kept, a schematic loaded, AC NAME ENTRY, a game saved, deleted and loaded).

## Not released yet (branch link-match-types)

- Tests for SYSTEM LINK's other match types and rules, four copies on one LAN through the real menus: TEAM MATCH with ALL ENEMIES
  (`link-teams`) and with LEADER (`link-leaders`), and BATTLE ROYALE with LIMITED BULLETS (`link-battle`), each fought once with SURVIVAL
  and once with RESPAWNING. All of them pass; the game itself needed no change.
- With `acfa_log_state` the log says what a match is played by: the type, the rules, each pilot's side and the leaders. The test pilots
  fly at the nearest enemy, no longer at a partner, and do not fire through one. A blade hit measured from more than 100 m is logged with
  where both pilots were.

## Not released yet (branch roadmap-current)

- Tests: PLAYING.md is checked against the game (`-Documents`, `playing`): every setting, key, mouse button, menu name and file in it has to be
  in the port's source or in the game's own menu texts. It found one: PRESS START is PRESS START BUTTON in the game.
- Roadmap: the server's update of 2026-12-12 is a plain note without a box.

## Not released yet (branch auto-regulations)

- Regulations 1.30 and 1.40 are downloaded when they are not there, as Armored Core 4 does with its own. The file is the console's
  regulation save as the Internet Archive has it, checked by its size and MD5. It is fetched while the game starts, for 5 seconds at most;
  a notice says how it went, and the game uses it from the next LOAD GAME on. Every player gets it in their own saves. A console's save put
  in place by hand is taken instead of a download. `acfa_auto_regulations = false` switches it off. (The code copied from Armored Core 4
  looked for a file at an address that does not exist, and was switched off.)
- Tests: `regulation-download` (a server that never answers, a wrong file, archive.org itself, the next start), `split` (both players have
  it). Every test copy has the file from the start, so REGULATIONS has six versions in the menu tests.

## Not released yet (branch lost-menu)

- PAINT's EMBLEM took no mouse now and then. The port remembers the game's lists of menus; one of them was gone, its memory in use for
  something else, and what stood in it counted as the menu on top, before EMBLEM, which is on no list itself. A list whose top is no menu
  any more is now passed over, for every menu; the on-screen keyboard, which is no menu either but was opened by the game, still counts.
- Test: `menus` (`pad: EMBLEM`), which failed on it on 2026-12-27 in the short suite and in 2 of 4 runs of the same screens.

## Not released yet (branch last-tests)

- New tests: `rematch` (two matches in the same room, each counted), `coop-unfinished` and `coop-regulation` (what co-op says when the
  mission is not finished or the regulations differ) through the real server, and `save-place` (where the player's files go) on one PC.
- Fixed: the game could crash when ONLINE's search was left with B, and after QUIT TO TITLE. The port looked every frame into menu pages the game
  had already thrown away (since the mouse-gaps branch).
- For tests only: `acfa_test_saved_games` names a folder that stands in for Windows' Saved Games.

## Not released yet (branch mouse-gaps)

The last things in the menus that needed the pad, with the mouse:

- Scroll bars: a click on one, or dragging it, moves the list, and so do the small arrows above and below it. In every list that has one: the
  save lists, KEY ASSIGN, the sort list, DESIGN, PAINT's grids.
- Sliders (GAME SETTINGS, OPTION, SOUND) can be dragged, and go on following the mouse beside the row until the button is let go.
- PAINT's APPLY DECAL: moving the mouse turns the part without MOUSE LOOK being on, dragging moves the decal, and Shift with the wheel rolls the
  part.
- The forward side button of the mouse opens the pause menu in a mission and in AC TEST (START).
- The right button is B on the port's own ONLINE forms, their keyboard, the list of servers, the rankings and the pilot's page too.
- Fixed: after QUIT TO TITLE a click at PRESS START went to MULTI instead of the title menu.
- Fixed: a message or question that stands over a screen opened after it takes the click ("Trade completed successfully." over ONLINE's lobby).
- Fixed: on PAINT's EDIT COLOR the mouse sometimes could not pick a colour set, or anything else in a panel, depending on where the game had
  put the panel's contents in memory. They are found through the game's own pointers now.
- Mouse tests for the title menu, NEW GAME's screens, the pause questions in a mission, the ONLINE forms, CREATE MATCH, the lobby with its RULES
  and MEMBERS, FREE PLAY, IMPORT DATA, and a whole ONLINE match with a TRADE in it (`tools\run_tests.ps1 -MouseMatch`).

## Not released yet (branch untested-features)

- ONLINE's CUSTOM MATCH lists only the rooms that meet the conditions you set (PLAYERS, the match type, the map and the rest). It listed
  every room: the comparing was Xbox Live's work, and nothing did it in its place.
- X on SAVE GAME, LOAD GAME and DELETE GAME does nothing any more. It opened the console's choice of a storage device, whose key hint was
  gone already.
- New tests, for things that had none: `new-game`, `video`, `fast-fight`, `language`, `player-data`, `by-address`, `cleanbuild` on one PC, and
  `pilot-page`, `rooms`, `lobby`, `coop-asks` through the real server. [TESTING.md](../TESTING.md) says what each one does.

## Not released yet (branch split-screen-p2)

- SPLIT-SCREEN: player 2 counts as signed in, so the game itself asks for player 2's saves everywhere: "Load P2 data?", DESIGN and SYSTEM for
  PLAYER 02. Before, the port guessed whose turn it was from the highlighted button.
- Player 2 can play alone and save: START on the second controller at PRESS START makes them the player, as on the console. Their progress,
  schematics and paint data go into their own folder.
- Fixed: the small pictures of player 2's saves were written into player 1's folder.
- Player 2's saves come up without "Please select a storage device": there is only one on a PC.
- A mouse click on a row of player 2's LOAD GAME list loads it.
- Test: `split` (`tools\run_tests.ps1 -Split`), one copy with two controllers through the real menus, up to a match with a schematic player 2
  made; it compares both players' save folders before and after.
- With `acfa_log_state` the log has the AC's name when SYSTEM opens.

## Not released yet (branch voice-chat)

- ONLINE has voice chat, the game's own: in the lobbies, in a match and in a co-op mission, encrypted like the rest of the match and with no
  port to forward. The game's speaking and muted icons in the lobbies work.
- SYSTEM, NETWORK has two new rows. VOICE CHAT: OFF (as it starts; the microphone is never opened, the others are still heard), OPEN MIC, or
  PUSH TO TALK. TALK BUTTON: the controller's button to hold for PUSH TO TALK (BACK at first).
- BACK opens the game's MESSAGE window in the lobbies. While it is PUSH TO TALK's button, a tap opens the window and holding it only talks.
- A pilot's record in the lobby (SHOW GAMER CARD) has MUTE. A muted pilot is not heard and, as in the original, does not hear you either. It is
  kept until UNMUTE.
- SYSTEM LINK has no voice chat: its traffic is not encrypted.
- Tests: `voice-lobby`, `voice-off`, `voice-fight`, `voice-coop`, `voice-speech` through the real menus and the real server, `voice-link`, and
  the NETWORK page's menu groups. They use made-up sounds and never open the PC's microphone, so a real microphone is not tested yet.

## Not released yet (branch new-host)

- When the host leaves an ONLINE room, the player with the best ping to the server is the new host. They are told so and have the host's
  menus, the server keeps the same room under their name, and new players can join it. A fight goes on under the new host.
- The players of a room are now connected to each other and not only to the host, so they no longer lose each other when the host leaves.
- Everybody in a room needs this version: older ones do not find its rooms.
- Test: `new-host` (`tools\run_tests.ps1 -NewHost`), four copies through the real menus and the real server.
  It also checks that voice chat goes on under the new host, in the lobby and in a fight.

## Not released yet (branch coop-tests)

- Tests for co-op (PARTNERSHIP) through the real menus and the real server, each mission played to its end by two copies: `coop-win`,
  `coop-failure`, `coop-lost`, `coop-story` and `coop-private` (`tools\run_tests.ps1 -Coop`).
- Fixed: when the only PARTNERSHIP rooms were PRIVATE ones, the partner was told there is no room instead of getting the list, and could
  never enter them. Test: `coop-private`.
- With `acfa_log_state` the log tells what happens in a mission: its start and end, both pilots' AP, the targets left, the results page, and the
  pilot's money (`acfa_mission_log.cpp`).

## Not released yet (branch match-ping)

- The list of matches shows each host's ping to the server, in ms. The host's game measures it when the match is listed and every 20 seconds
  while others can join. A host with an older version of the port is shown with "-", and PARTNERSHIP's list shows it too.
- Long names of hosts are drawn smaller where they would run into the ping, with every letter.
- Tests: `online`, `private-room` (12 results now) and `messages-partner`, through the real menus and the real server. Passed 2026-12-25.

## Not released yet (branch match-cheat-check)

- ONLINE, cheat detection inside the match: each game watches what the others' games say of their ACs. It sees AP above what the AC has or
  going up, hits that take no AP (matches of two), a speed no AC reaches, a game that runs too fast, a false result from the host, tuning
  above the limit, and blade hits from far away. The match then does not count for anybody in it, its players are told why, and the
  server writes it down (`server/ac4_admin.py caught` of the Armored Core 4 repository). Nobody is banned by it.
- It does not see aiming aids, endless energy, small changes, shields in matches of more than two pilots, or forbidden parts.
- Test: `cheats` (new), two copies through the real menus and the real server: a match for each of seven cheats in one room, each noticed, told to
  both players and written down, and not counted. Passed 2026-12-25 with every ONLINE, SYSTEM LINK and damaged-data test; honest matches
  accuse nobody. (The first full run accused honest pilots of a far blade hit in matches of three or more: the distance was measured to the wrong
  pilot. Fixed.)

## Not released yet (branch default-server)

- ONLINE starts with a server: acmp.duckdns.org, the server for everybody, is on every form that asks for one, and LEADERBOARDS shows its ranking,
  so a new player types nothing. Before, SERVER was empty and somebody had to give the player an address. A server typed, or chosen in
  SERVER LIST, stays the player's from then on, as before, and `acfa_online_server` in `acfa.toml` still comes before both.
- Test: `default-server`, one copy through the real menus and the real server, started three times (new). Passed 2026-12-25, with the ONLINE tests this touches.

## Not released yet (branch menu-ready-wait)

- Tests only, nothing changes for players: the game takes no press while a menu page plays its opening or closing animation, so a test that
  pressed too early lost the press and waited 6 seconds before the next one. The test log now says when the page on top takes input
  ("menu input: dialog <address> ready" or "busy"), and every pad press and row of keys in the tests waits for it. Tested 2026-12-24 in the game: the
  ONLINE menu lost its presses for 0.7 seconds after it came up. The whole menu suite passes with it, controller (431 cases) and mouse and
  keyboard (997 cases), with no press repeated.

## Not released yet (branch system-help-log)

- Test log only, nothing changes for players: the help line under the System menu is a text control of another class than the other labels, and
  the log for the menu tests left it out, so the help lines of QUIT TO TITLE and QUIT TO DESKTOP could never be checked. Both classes are read
  now, by the game's own pointer to the text instead of a fixed place behind the control.
- Tested 2026-12-24: the two failed checks, the whole controller menu suite and a SYSTEM LINK match pass with it. On the anti-cheat version before
  it (main, d236549): SYSTEM LINK and two identical pilots on the test LAN adapter, the damaged-data test through acmp.duckdns.org over HTTPS
  (15 of 15; two of its three matches were still going at the test's time limit), and the mouse and keyboard menu groups (997 cases) pass.

## Not released yet (branch keep-failed-logs)

- Tests only: every failed test keeps the logs of all its game copies, its output and why it failed, in a dated folder that no later
  run deletes (`work\run_tests\failed`). Until now the next test deleted them, as it did the log of the 0:00 draw of 2026-12-15.

## Not released yet (branch anti-cheat)

- The host's game tells the server who is in the match being played, and only they can report it. Each report also says what the copy saw of the
  others (result and AP left), and the server compares.
- The rules themselves are in the server (Armored Core 4 repository). One of them ends an entry of BUGS.md: a name is given once, a second "Heero"
  becomes "Heero 2", so a pilot's page no longer shows only one of two pilots with the same name. Test: `samesave-online`.
- Tested 2026-12-23 in the game, through the matchmaking server over HTTPS: matches of two, three and four, ranked matches, two copies on one
  save, and the new `ranked-address` (1 VS 1 between two players on one address: counted, not rated)
  and `ranked-points` (four ranked matches against the same opponent: the fourth gives half the points). The security tests passed too.
  Not tried: two players at
  two addresses.

## Not released yet (branch online-messages)

- ONLINE's messages no longer say that others can join by address (since 0.5.30 every match goes through the matchmaking server): the
  notice when a room could not be listed, and what INVITE says to a host and to a player who joined. PLAYING.md and the help of
  `acfa_online_ask` say the same. After a host left, INVITE tells the player who has the room now that nobody else can join it
  (it said friends could find it). Test: `tools\run_tests.ps1 -Messages`. SYSTEM LINK's BY ADDRESS (the NETWORK page) is unchanged: that still works.

## Not released yet (branch clean-full-run)

- PAINT > EDIT IMAGE: the end of a mouse drag is never lost any more; now and then the piece stopped a little short of the pointer.

## Not released yet (branch graphics-speed)

- Less work for the graphics card: two settings of the graphics toolkit are off now, `clear_memory_page_state` (it sent everything to the card again on
  every frame) and `d3d12_submit_on_primary_buffer_end` (it sent the work in many small pieces). The game adds them to `acfa.toml` once, if the file
  does not name them; a player can turn them on again there.
- ACSIS (the garage) no longer needs the exact, slower drawing path: `execute_unclipped_draw_vs_on_cpu = true` keeps its menu, title and frames. A settings
  file with the old `render_target_path_d3d12 = "rov"` is put right once; a player who wants the exact path can set it again.
- Tests: `-Startup` checks the four graphics settings the game adds, and that a player's own value stays. The test copies take them from the game now, as
  a player's game does. `-Garage` takes four copies to ACSIS, each with its own settings (`-GameArgs`).

## Not released yet (branch ranked-player-match)

- RANKED MATCH: the server puts pilots of about the same rating together, for 1 VS 1 or a match of 4 or 8; one of them hosts, and all are taken into
  the lobby. Only these results count for the leaderboards. PLAYER MATCH is as before, and counts for none.
- LEADERBOARDS asks which: 1 VS 1, or matches with more than two pilots.
- A pilot's page has statistics: shots fired, parts and schematics used and how often, average AP left on a win.
- SERVER LIST on the forms that ask for a server: every server players run, with its ping, the nearest first. The list comes from the server in
  `acfa_online_directory`; anybody can run a server, and any server can keep a list.
- PRIVATE rooms are on the server's list, marked PRIVATE, and entered with a password the server makes for each room and shows to its host.
- CREATE MATCH takes a free UDP port by itself when the one on the form is taken, as RANKED MATCH does. The others come through the server, so they
  need no port number.
- Fixed: a host whose UDP port was taken went on another one, but then answered nobody.
- Tests: `tools\run_tests.ps1 -Ranked` (`tests\fa_ranked_test.ps1`): RANKED MATCH with two and four copies, and a PRIVATE room; ONLINE by QUICK MATCH
  (`quick`). 2026-12-21 and 22, through acmp.duckdns.org over HTTPS: these, ONLINE, SYSTEM LINK, same save and security passed, and the ONLINE and
  LEADERBOARDS menu groups.

## Not released yet (branch roadmap-real-path)

- Fixed: on a busy PC, Enter on the on-screen keyboard's name could open the keyboard again at once: the game heard the same press a moment later as
  its own A button. The game now gets no button until a few reads in a row, over 60 ms, had none.
- Tests: every game test goes the way a player does: the logos and the opening movie, START, the connect form with the server's address, and back
  to the lobby after a match. New: QUIT TO DESKTOP and the two QUIT rows' help lines, the restart VIDEO OPTIONS asks for, abandon / retry / give
  up in a mission, a pilot's name typed with the pad and with clicks, the mouse turning the view in a mission, and regulations 1.30 and 1.40 from a
  console's save (`tools\run_tests.ps1 -Regulation`). Every roadmap tick was taken back and given again only on such a test.

## Not released yet (branch download-limit)

- Fixed: with a network that never answers, the download of the controllers' mapping list was given up after 8 seconds, not the 5 it is limited to:
  the limit was watched only once the server had begun to answer. It holds from the first connection on now. (The game never waited for it.)
- Tests: `tools\run_tests.ps1 -Startup` (`tests\fa_startup_test.ps1`): two starts with a bad network, one server silent, one sending a byte now and
  then. The start is not held up, each download is given up after 5 seconds, and nothing half downloaded is kept.

## Not released yet (branch fa-fuzz-test)

- Tests: damaged online data is a real test now (`tools\run_tests.ps1 -Fuzz`, `tests\fa_fuzz_test.ps1`; it was only listed as skipped). Two copies
  play through ONLINE and the matchmaking server while one damages what it receives, after it was unsealed; neither may crash. It plays a build
  of its own (`tools\fuzz_build.ps1`, `acfa\out\build\fuzz`); the build for playing has none of it. 2026-12-20, through acmp.duckdns.org over HTTPS:
  15 of 15 checks (74, 59 and 296 messages damaged; two matches played to their end, the third still going after 4 minutes).
- Tests: with two copies the mute helper quit at once; they were silent only as long as Windows remembered the mute of the same program file.
- Tests: the buttons a test holds for a match are let go when its controllers are gone; after a match that never began they went on into the
  menus of the next copies.

## Not released yet (branch fa-press-repeat)

- Fixed: in a mission with FRAME RATE above 60 a held button repeated sooner and faster (at 144: after 0.12 s instead of a quarter of a
  second, then 60 times a second instead of 30), and a slow press could act twice. The game counts how long a button is held in frames,
  meant for 60 a second; it counts by the clock now, the same at any frame rate (as Armored Core 4's fix of 2026-12-20). The menus were
  not affected: the game keeps them at 60 frames a second whatever VSYNC is.
- Tests: a check of the menu suite that goes over the log without end fails after 10 s and says so (one kept a run open for 2.5 hours).
- Tests: two pad groups, VSYNC off in VIDEO OPTIONS and FRAME RATE 144 or more in a mission: one press is one step, a held one goes on at
  the console's pace.

## Not released yet (branch fa-keyboard-tests)

- **On the on-screen keyboard and the ONLINE forms a key acts once.** With INPUT DEVICE on KEYBOARD or KEY + CON each key was typed and
  was its pad button as well: Backspace closed the keyboard, Up moved two rows, and the Enter that opened a form could press CONNECT on
  it. W A S D, Backspace and R still move and go back where nothing is typed; a pad works there as before.
- **A crash when a menu had just closed** (seen once, backing out of MULTIPLAYER quickly): the highlighted button was read from a menu
  that was gone.
- Tested on 2026-12-18 and 19 on one PC, with each copy's own virtual keyboard: the keyboard groups of the menu suite (`-Keyboard`,
  new) and the short controller suite. No match was played.

## Not released yet (branch system-link-broadcast)

- **SYSTEM LINK finds a match by the LAN's broadcast** when a copy has its own LAN address (`acfa_net_ip`) and no list of addresses,
  and a datagram to one address goes straight from the PC's socket: the SDK's own send failed (10051), so a join never reached the host.
- **SYSTEM LINK shows the pilots' names.** Every member of a lobby was "Unknown" (the SDK has no gamertag); the gamertag the game
  tells the others is now the pilot's name (15 letters at most; ONLINE keeps the full name). A pilot without a name in their data stays "Unknown".
- The log says "match over" at the end of a SYSTEM LINK match too (what the tests wait for).
- Tested on 2026-12-15, as a player (real menus, a virtual controller each, two copies on one PC): SYSTEM LINK over Windows' test
  network adapter (10.250.0.1 / .2, no list of addresses): found, joined, names right on both, a fight to MATCH RESULTS; ONLINE through
  acmp.duckdns.org: names right on both, a fight, the result counted. Both also with the same save on both copies (two "Heero").
  Found and listed in BUGS.md, not fixed: a pilot's page by name reaches one of two same-named pilots; one ONLINE match ended at once as a draw.

## 0.5.30 – 2026-12-15

- **ONLINE goes through the matchmaking server only**, as in the Armored Core 4 port 0.5.42: the form asks for the SERVER (name or
  IP), CREATE MATCH for the SERVER and the PORT and always lists the room, and nobody connects by address. A PRIVATE room is not
  listed (open question).
- **Every match datagram is sealed** (AES-256-GCM), with keys from a key exchange and a key the server gives both over HTTPS.
- Tested on 2026-12-15 through acmp.duckdns.org over HTTPS, as a player: two copies on one PC, the form accepted with a virtual
  controller, a fight, the result counted, directly and through the relay (`acfa_online_direct = false`).
- Not tested yet: two PCs; co-op through the new path; the security tests on the server path (held).

## 0.5.29 – 2026-12-14

- **HTTPS only.** Every server address is asked over HTTPS, IP addresses included; an address with `http://` in front is refused, and there is no
  way back to plain HTTP. The certificate is checked before anything is sent. One that Windows trusts is fine; of a server that made its own, the game
  shows the fingerprint and asks (NEW SERVER: TRUST / CANCEL), remembers it in `online_servers.txt`, and does not connect if it ever changes. The
  fingerprint can also be typed behind the address (`address:port#fingerprint`), which is not asked about.
- **No port forwarding through a server.** The server brings the two players together (`relay_core.h`, `server/ac4_relay.py of the Armored Core 4 port`): their games
  send to each other at the same moment, which home routers let through, and where they do not, the server passes the match on. The log's
  `[tunnel]` lines say which. By address, the host's port still has to be forwarded.
- It finds only matches of its own version, and needs a server of this version.
- Tested: with the connection of 0.5.28 and the new HTTPS, two copies on one PC through a server on the NAS with a self-signed
  certificate: the question, a whole match, the result counted.
- Watched, two copies on one PC, each a whole match with its draw counted: through a server on the NAS on the home network (connected
  directly), and through acmp.duckdns.org with `acfa_online_direct = false` (testing: everything through the server; about 2 MB each way
  for the five minutes).
- The connection keeps listening after a receive error: one ended it as a match started.
- Security retest, 2026-12-15: 8 damaged-data runs between two copies, none crashed (in two the damage kept the joining copy out of the
  room); `strangers.py` sent a host 786000 datagrams during a match through acmp.duckdns.org: it answered only HELLOs, and the match
  ended normally with its result counted.
- Tests: as in the Armored Core 4 port 0.5.41 (both copies together, the title menu's highlight logged, `-Fight`, `Nav-PadHold`, muted copies).
- Not tried yet: two separate internet connections.

## 0.5.28 – 2026-12-14

For whoever tests: the game plays as 0.5.27 does.

- The log (`acfa_log_net`) says where each of the game's sockets really listens. It named only the address the game asked for, 0.0.0.0, also
  while ONLINE is on, when they listen on 127.0.0.1 alone (since 0.5.24) and only the one port of ONLINE is open to the network.
- `tools/fa_mp2.ps1`: both copies play on copies of the player's folder in every mode, and the test stops if the first one does not. With
  `-Online` the first copy had started on the player's own folder since 0.5.27: an option given twice, and the game then takes none.
- Watched, two copies on one PC, with Windows' own list of open ports beside it: a co-op mission through ONLINE, a SYSTEM LINK match, and one
  copy going from a SYSTEM LINK lobby to an ONLINE one and back. While ONLINE is on, a datagram sent to the game's old ports is refused.

## 0.5.27 – 2026-12-14

What other players send is checked before the game uses it. The game's own network code was written for friends in one room and believed
every length, number and text it was sent, so a player with a changed copy could close another player's game, or write over its memory. It
plays with 0.5.26: nothing that a game sends has changed.

- Six ways to close another player's game are gone, each of them seen in the game first: an empty datagram, a message that says it is 0
  bytes long, asking for a match's results before there was a match, a match result for more than 8 players, a text in the co-op lobby
  without an end, and a movement state that does not exist for the other player's AC.
- Messages larger than the room there is for them are dropped, names and texts end where their room does, a player number that does not
  exist is not used, and what a short message leaves out is 0 instead of what the last one said.
- Any crash now writes where it happened to the log, not only one kind.
- `tests/tunnel/fuzz_proxy.py` corrects the game's checksum after damaging a message: before, the game threw nearly all of the damage away.
  A build configured with `ACFA_NET_FUZZ` (never one for playing) damages messages after they were unpacked and makes up new ones.
- Tests with two copies use virtual controllers, one for each copy (`acfa_test_pad`), instead of the mouse, and put the two windows side by
  side. `-Mouse` is the old way.
- Watched, two copies on one PC: a versus match to its results through a local server over plain HTTP (the same on both screens, counted),
  a co-op mission for over a minute, CUSTOM MATCH and a SYSTEM LINK lobby; with the version before the last fix also a schematic sent in
  TRADE, as far as the last question. With damaged messages: no crash in the latest run of each
  kind, 6 co-op missions with 54,000 damaged messages among them. Not tried: two PCs, more than two players with this version, and a server
  over HTTPS.

## 0.5.26 – 2026-12-13

- Rooms are listed and found by a new protocol number ("3"), so that versions which cannot play together (0.5.23 and earlier do not
  know 0.5.24's connection) do not see each other's rooms.
- Names of a home network (.local, .lan, .home, .home.arpa, .internal) are asked over HTTP too. A server that sends the game
  somewhere else is not followed, and the player is told where it wanted to send them.
- `tests/tunnel/strangers.py` sends a running host what a stranger could; `fuzz_proxy.py` damages the game's data between two
  players.
- Watched, two copies on one PC through a local server over plain HTTP: the room found, a schematic traded in the lobby, a match to its end (a draw on
  both screens and on the server), and a co-op mission running for over a minute. Not run for this version: the two
  tools of the line above. `fuzz_proxy.py` was run for 0.5.27; no result of `strangers.py` is kept.

## 0.5.25 – 2026-12-13

- Code for reaching the matchmaking server over HTTPS (not tested: see the correction below): a server's name (play.example.com) is asked over HTTPS, an IP address or a name without a dot
  over HTTP, as before; https:// or http:// in front decides it.
- What is wrong is said in words: a certificate that has run out, is for another name or is from nobody known, a name that is not
  found, a server that does not speak HTTPS. The game never goes on with a bad certificate, and never follows a server to another
  address (the player's key is for this one).
- Correction, 2026-12-14: this entry reads as if HTTPS were done. It is not. No test ever reached the project's server over HTTPS. All there
  is: on 2026-12-14 a small test program with this code, not the game, asked public websites. It refused five bad certificates and accepted
  two good ones. That proves nothing about the project's server.
- Watched with 0.5.24's connection, two copies on one PC, plain HTTP: a match that ended in a draw (a screenshot of one copy is kept). It
  also said that the server counted the draw for both; no record of that is kept.

## 0.5.24 – 2026-12-13

ONLINE's one port takes nothing that comes to it on trust. Both players need this version: 0.5.23 and earlier do not find it.

- Nobody reaches the game, or gets more out of the host than they put in, without showing first that they receive what is sent
  to the address they send from. Every player then has a session with a secret of its own: datagrams without it are dropped.
- A player speaks for their own address and name only. What goes to a port that is not the game's, is larger than the game's
  datagrams, or comes by the thousands a second is dropped.
- The game's own sockets listen on this PC only while ONLINE is on.
- 9 tests of the protocol without the game (`tools\test_tunnel.bat`): lost datagrams, a host started again, strangers, players who
  pretend to be others, floods, and 300000 damaged datagrams, with Clang's address and undefined behaviour checks.
- What it does not do: hide the traffic from somebody on the way between the players.
- Watched: two copies on one PC, found through a local server over plain HTTP, in a match. Not tried with it yet: co-op, trading, three copies, two PCs.

## 0.5.23 – 2026-12-13

- ONLINE sends the player's key when it asks the server for the list of rooms: the server shows hosts' addresses to registered
  players only.
- A server that no longer knows this player's key (its data was reset) is registered with again at once, and the request made
  once more. Until now the list, a join or a room's listing failed the first time.
- No test of the two changes above is on record for this version.
- The last stand-ins for parts of the Armored Core 4 port are gone: the pages of this port's own menu already do what they
  stood in for.

## 0.5.22 – 2026-12-12

ONLINE: the game's own Xbox Live menus without Xbox Live, meant for play over
the internet (never tried there): matches, co-op missions, trading and leaderboards. Tried in the game with two and three copies
on one PC, through one UDP port and a local matchmaking server; not between two
PCs yet.

- MULTIPLAYER's ONLINE is lit. PLAYER MATCH has QUICK MATCH, CUSTOM MATCH (the
  game's own page of conditions and its list of rooms) and CREATE MATCH, and
  PARTNERSHIP (co-op) its own two. Each asks first where to: the host's address or
  name, or a matchmaking server; a host is asked for the port and whether to be
  listed. RANKED MATCH needs Xbox Live and says so. LEADERBOARD is the game's
  own screen with the server's ranking in it; a click or A on a row shows that
  pilot's page (`acfa_ranking.cpp`).
- How: For Answer keeps "Xbox Live or SYSTEM LINK" once for the menus and once
  for the network library. ONLINE is the first on Xbox Live and the second on
  SYSTEM LINK (`acfa_online.cpp`), so the menus are the game's, and what they
  start is the SYSTEM LINK code that already works.
- SYSTEM LINK's search cannot cross a router: it carries the searcher's own
  address, and the host opens a connection of its own to that address to
  answer. So ONLINE puts all of the game's traffic (eight UDP ports) through
  one (`acfa_tunnel.cpp` then, `tunnel.cpp` now): only the host has one UDP port to forward, 5003
  unless another is chosen; a player who joins forwards nothing. Players who
  joined the same host reach each other through it. Tested by itself, outside
  the game: three copies of it on one PC, a search, its answer, 1200 bytes
  there and back, and two joiners talking through the host.
- The server is the Armored Core 4 port's, from the version that keeps a list
  and a ranking for each of the two games. A room is listed while it is open,
  hidden while it is full or in a match, and may play many matches; a result
  counts once every pilot of the match has reported the same.
- After a match each copy reports win, loss or draw with its AP, kills, deaths
  and the match's time, read from what MATCH RESULTS shows.
- New: a click during the logos skips them all (`acfa_skip_logos`, on), and
  `acfa_skip_intro = true` starts at the title screen, without logos and
  opening movie. The test tools start the game that way.
- Co-op in the story: the PARTNERSHIP button beside the mission list was dark
  because its script asks for an Xbox Live sign-in. It is lit, and the page
  where the room is made asks for the port like the others.
- Pilots' names. Xbox Live knew the players' gamertags and SYSTEM LINK has none,
  so lobbies, co-op rooms and TRADE showed blanks. The library's one function
  for a player's gamertag (`sub_829B9DD0`) now answers with the name of the
  pilot at that player's address; the copies tell each other their names, and a
  host passes them on.
- A search says whether it is for a match or for a partner, and only rooms of
  that kind answer. (SYSTEM LINK knows matches only: QUICK MATCH joined a co-op
  room and crashed.)
- A room made PRIVATE stays off the server's list. A room the server would not
  take (or forgot) is offered again every 20 seconds, and the player is told.
- INVITE and SHOW GAMER CARD opened pages of the console's. INVITE now says how
  a friend gets in, and the card is the pilot's record on the server.
- All copies have the same profile ID (the SDK's). The lobby tells players apart
  by address, so that does no harm; tried with three copies.
- Mouse: the lobby's list of members (TRADE, MEMBER STATS, KICK OUT), the list of
  pilots on MATCH RESULTS after a match of three or more, the folders in TRADE's
  list of schematics, the Mission Report after a mission, alone or with a
  partner, and the list on LEADERBOARD. In TUNE, a click on the bar sets it
  there, and it can be dragged.
- Fixed: a click did not skip a mission's briefing or a chapter's movie (they
  take A or B, not START).
- Fixed: two copies with `acfa_xuid_offset` looked for saves before the ID was
  moved (testing only).
- Settings: `acfa_online`, `acfa_online_name` (the name on the server);
  `online.txt` and `online_key.txt` next to the saves keep the last connection
  and this player's key on the server.
- Watched, on one PC: CREATE MATCH, QUICK MATCH by address and by server, CUSTOM
  MATCH with its conditions and room list, a full room leaving the list; a draw,
  a win and a loss, and a rematch, each counted on the server; a three-way
  match; KICK OUT; a schematic traded; a room handed on when its host left; a
  port already in use; a co-op mission lost, one won (its end was forced with a
  test build, not fought for), the shared report, back to the lobby; the story's
  first mission with a partner, and the next missions after it; LEADERBOARD; the
  logos, a briefing and a chapter movie skipped; TUNE's bar.
- Watched later the same day: two three-way matches through the test server on
  the home network (plain HTTP), all three copies on one PC.
- Not tested: two PCs, with or without a router between them; more than three
  players; a team match; voice; the menu suite (no cases for these pages yet).
- Test: `tools\fa_mp2.ps1 -Online -Join [-Quick] [-Server ...]`; `-Load` stops at
  "Load game progress?", `-SameId` gives both copies the same profile ID, `-Ask`
  shows the connect form. Both copies play on throwaway profiles, and only
  copies the script started are stopped.
- The test tools' mouse helpers press nothing unless the game's window is in
  front and under the pointer.
- ROADMAP: matchmaking and co-op have plans of their own.

## 0.5.21 – 2026-12-12

SYSTEM > IMPORT DATA: Armored Core 4's AC schematics and paint data.

- The disc has the whole import (its screen, the converter, the texts) but the
  Xbox 360 System menu has no button for it, only the PlayStation 3 one. The
  row is back, between DELETE GAME and GAME SETTINGS, with the game's own
  button id (0x2350) and picture; the System menu's script already answers it.
  Ten rows do not fit at the old spacing, so they stand as close as ACSIS's.
- The game imports a package that Armored Core 4 is meant to export
  ("AC4EXP0000", publisher content, which titles of one publisher share).
  Armored Core 4's disc cannot write it. The port makes it from the Armored
  Core 4 port's saves (ASSMBLY0000, PAINT0000) of the same profile whenever the
  game opens or lists such content. New file `acfa_ac4_saves.cpp` (the format is
  described there); settings `acfa_ac4_import` and `acfa_ac4_data_root`. A
  package that came from a console is used as it is and never written over.
- The import's messages no longer ask for a storage device (English only).
- Mouse: a click closes a message that has no button ("Import complete.").
- Watched: ten schematics of an Armored Core 4 save imported, all in DESIGN's
  list with their pictures; paint data with a colour set, a colour and an
  emblem, checked in the saved file; the import with the pad (schematics) and
  with the mouse (both); the message when there is no Armored Core 4 data.
- Test: `tools\fa_import.ps1` (on a copy of the player's data), then `-Check`.
  The suite's System menu cases follow the new rows; the suite was not run.
- Not tested: building or sortieing with an imported schematic, an emblem made
  in Armored Core 4 itself (the paint data used was made up), more schematics
  than fit, French and Spanish, the System menu of the MULTIPLAYER screens.

## 0.5.20 – 2026-12-09

MATCH RESULTS takes the mouse: OK can be clicked.

- The results' dialog is on none of the lists the port reads; its scene
  (class 0x8205C000) keeps it at + 0x4FC. That scene is now one of those the
  port takes a dialog from when the dialog is given its highlight (as PAINT's
  EMBLEM, DECAL and EDIT IMAGE are), and the search for where a scene keeps
  its dialog goes further into the scene (to + 0x600; it stopped at + 0x100).
- Test: `tools\fa_match_results.ps1` (6 checks, about nine minutes, none of
  the menu suite): a SPLIT-SCREEN match left alone until its five minutes are
  up, the pointer on OK, a click on it (back at the SPLIT SCREEN setup), and a
  second match in the same session. In both matches no dialog may count as
  open (that would free the pointer in a match).
- AC TEST needed nothing new; its suite group and the suite's `-New` option
  (only the groups not yet in a run of the whole suite) came between 0.5.19
  and this.
- Not tested: MATCH RESULTS after a SYSTEM LINK match (expected to be the same
  scene), with more than two players, and a mission's own result screens.

## 0.5.19 – 2026-12-08

DESIGN with the mouse: the list of schematics, the folders, a schematic's
sheet, its menu and FILE SETTINGS.

- The list of schematics and the row of folders over it are grids in classes
  of their own (0x8206AA58, 0x8206AAB0), which the port now knows. Pointing at
  a schematic selects it, a click opens its menu (on NEW DESIGN it makes a
  schematic of the AC, as A does).
- The wheel moves the list's selection itself and stops at the list's ends.
  (Up and Down, which the wheel is elsewhere, go on from the list's last row
  to the row of folders, where the next one changes nothing.)
- The folders (ALL, USER 01 to 05, TRADE, COMPANY, ENEMY): a click on a tab
  shows that folder. The row only shows the folder; the folder is the
  scene's, and the click steps it with the scene's own handlers for Left and
  Right (sub_82389818, sub_82389870), which fill the list again. Where the
  folder is kept: scene + 0x2BC, + 4, + 0x8380 (-1 for ALL to 7 for ENEMY).
  Pointing at a tab does nothing.
- A schematic's sheet (Y on a pad: SWITCH, then LIST): a click on the hint in
  the top right corner shows it, a click anywhere on the sheet goes back; the
  middle button does both, as before.
- A schematic's menu (OVERWRITE, LOAD, DELETE, PROPERTY), their questions and
  FILE SETTINGS (AC NAME with the on-screen keyboard, CATEGORY's two arrows,
  OK, CANCEL) were buttons and a selector the port knew already; they are now
  watched and tested.
- DESIGN is one of the game's own (compiled) screens: `Design\DesignScene.lua`
  in `scene.bnd` is not what runs (lines added to it are never reached). Its
  commands are in the message table at 0x82BA38C8, whose handlers the game
  fills in when it starts.
- Tests: suite group `DESIGN` (66 checks). It makes a schematic in USER 01,
  renames it, moves it to USER 02, overwrites and deletes it. DESIGN writes
  the schematic data (ASSMBLY0000) when it is left, so the suite keeps a copy
  and puts it back afterwards, as it does for the paint data
  (`Fa-DesignBackup` / `Fa-DesignRestore` in `tools\fa_nav.ps1`).
  `tools\fa_design_goto.ps1` goes to DESIGN with the mouse for trying things.
- For the tests: "state: design folder tab N" after a click on a tab, "state:
  selector 1399 value N" for FILE SETTINGS' CATEGORY, and the control dump
  shows more of each control.
- Not tested: LOAD answered with OK (it would change the AC for the rest of
  the suite). Not done: dragging the list's scroll bar (done since, branch mouse-gaps); the second screen of
  this kind (its commands are in the table at 0x82BA97E0: probably the
  schematic list of a match or of PLAYER 02), whose scene is another class,
  so its tabs do not take a click.

## 0.5.18 – 2026-12-08

PAINT's EDIT IMAGE, EMBLEM and DECAL with the mouse, to the end: an image can
be made, set as the emblem and put on a part as a decal with the mouse alone.

- EDIT IMAGE:
  - The list of layers (and DECAL's): a click on a layer selects it and
    opens its menu, the wheel goes up and down. They are lists like the save
    slots' in classes of their own (0x8206B7E8, 0x8204CDA0), which keep the
    selected layer in one place and move the others past it, so pointing
    does not select there.
  - A layer's menu (SELECT, EDIT, LEVEL UP, LEVEL DOWN, REMOVE) and the
    questions it and the editor ask were buttons already.
  - The pieces (a grid of a class of its own, 0x8206BB78): pointing selects,
    a click takes the piece, and "<<" / ">>" beside the page's name turn the
    page (LB / RB).
  - The piece editor has no highlight: on a pad the sticks, the d-pad and
    the triggers work on the piece itself. With the mouse: a drag on the
    picture moves the piece (it stays under the pointer), the wheel sizes it
    (with Ctrl its width only, with Alt its height only), Shift + wheel turns
    it, a click on one of the eight colours takes that colour, the middle
    and the back side button flip it, and a click on OK or Back in the
    screen's list of keys (or a right click, for Back) ends it. The piece's
    numbers are the scene's (the dialog's owner: where it is at + 0x36C /
    + 0x370, its size at + 0x374 / + 0x378, its turn at + 0x37C, its two
    "flipped" bits at + 0x388) and are set there, within the pad's own limits
    (255 either way, 127, a full turn of 4096); the game draws from them
    each frame. The colour is stepped with the triggers' key messages, so the
    screen's mark moves along the row as on a pad. (X and Y are read from the
    pad itself on this screen, not as key messages, hence the bits.)
  - The images' own menu on a real image: COPY, then a click on where the
    copy goes and its question; DELETE and its question.
- EMBLEM: a click on an image makes it the emblem; REMOVE IMAGE and its
  question.
- DECAL: the layers and their menu as above; SELECT's list of images (one
  more scene with a dialog of its own, class 0x8204DB20); and APPLY DECAL.
  That screen has no dialog and no pointer: moving the mouse turns the part
  as it looks around in a mission (the mouse look's right stick). Now the
  left button applies (A), the right one goes back or removes (B), the
  middle and side buttons are Y and X, the wheel sizes the decal (with Ctrl
  its width, with Alt its height: the object's + 0x240 / + 0x244, where the
  d-pad's "Adj. Size" is), and with Shift held the mouse moves the part (the
  mouse look gives its left stick then). The port knows the screen is up
  from an image being picked for a layer, or MOVE in a layer's menu,
  followed by no dialog, and finds its object (class 0x8204D1F0) by looking
  through the menus' memory once; a question over it does not end it.
- Tests: suite groups `PAINT: EDIT IMAGE` (60 checks), `PAINT: EMBLEM` (10)
  and `PAINT: DECAL` (45). The suite run whole: 349 checks, none failed. EDIT IMAGE runs first and makes the image the
  other two use; the suite puts the paint data back afterwards. New log
  lines for them: "state: layers <id> row n", "state: piece at x,y size w,h
  turned r colour c flip f", "state: decal size w,h", "state: APPLY DECAL is
  up / over". The test tools have sticks and triggers for the virtual pad
  (`Fa-PadStick`, `Fa-PadTrigger`), used to find the piece's numbers.
- Watched (screenshots): a piece moved, sized, coloured and put on layer 15;
  the image in the list, copied and the copy deleted; the image as the
  emblem on PAINT's screen and gone again after REMOVE IMAGE; the decal
  smaller after the wheel, applied to the CORE (red on the part and on the
  AC), and APPLY DECAL opened again by MOVE.
- Not tested: Shift, Ctrl and Alt with the wheel, and Shift with the mouse on
  APPLY DECAL (the tests do not touch the keyboard; none of these was tried
  by hand either, except the plain wheel and drag); turning the part with
  the mouse on APPLY DECAL (it is the mouse look, which needs MOUSE LOOK on).
  Not done: the part's roll there (the triggers) has nothing on the mouse (done since, branch mouse-gaps: Shift and the wheel).
- Found on the way: a helper that called itself made 0.5.17's last test
  builds stop at the title (never committed).

## 0.5.17 – 2026-12-08

PAINT's EMBLEM, DECAL and EDIT IMAGE: the mouse on the screens they open
with. Their editors are not done.

- New: the port finds the dialogs of EMBLEM, DECAL and EDIT IMAGE, where the
  mouse did nothing at all before (a click there was taken for START). These
  screens are scenes that keep one dialog of their own and never put it on a
  dialog list, which is where the port looked. Now a dialog that is given
  its highlight (sub_826454C0, hooked) is noted if its owner (dialog + 8) is
  one of these three scenes (classes 0x8204FBA8, 0x8204D648, 0x8204F300),
  and it counts as the dialog on top, when no list has one, for as long as
  the scene still points at it (the offset is found by looking: + 0x24,
  + 0x20, + 0x28) and both are still the classes they were. Only these three
  scenes: other owners point at dialogs that are not up (the system's own,
  the title menu before PRESS START), and a dialog taken for "up" in a
  mission would free the pointer and stop the mouse look.
- With that, and with the grid class of the two image lists (0x8204DB88)
  taken for a grid:
  - EMBLEM: a click on REMOVE IMAGE (the list's only entry while no image
    has been made) gives the game's notice, OK or a right click closes it.
  - DECAL: HEAD, CORE, R ARM, L ARM, LEGS and REMOVE ALL under the pointer
    and with a click; REMOVE ALL's question; a right click back from a
    part's layers.
  - EDIT IMAGE: a click on NEW IMAGE opens EDIT / COPY / DELETE, which take
    the pointer and a click; EDIT opens the layers; a right click goes back.
- Not done, and the mouse does not work there: the lists of layers (DECAL
  after a part, EDIT IMAGE after EDIT; controls of classes of their own,
  0x8204CDA0 and 0x8206B7E8) and everything past them: choosing an image for
  a layer, placing, turning and sizing it, the image editor's shapes and
  colours. EMBLEM's and DECAL's lists with images in them were not seen
  either: there is no image until one is made in EDIT IMAGE's editor.
- Tests: suite groups `PAINT: EMBLEM` (3 checks), `PAINT: DECAL` (17) and
  `PAINT: EDIT IMAGE` (10), all passed. The suite run whole on this build:
  263 checks, none failed.
- Watched (screenshots): EMBLEM's notice, DECAL's question and HEAD's
  layers, EDIT IMAGE's menu and its layers.

## 0.5.16 – 2026-12-07

PAINT's EDIT COLOR with the mouse.

- New: every control of ACSIS > PAINT > EDIT COLOR takes the mouse.
  - The two grids (16 colour sets, 36 colours) are panels of buttons:
    pointing selects, a click chooses the set or opens the colour's bars.
  - With a set chosen, pointing at one of its six colours selects it and a
    click opens the bars for it. Which colour is selected is the script's
    (left / right on a pad), so the script is asked, as COLORING's strip is
    (`Paint\EditColor\EditColorScene.lua` gets an update function; the
    colour's number goes to it as that many yes answers). The set's button
    does not take the highlight in that state, so the port finds the set by
    the panel's highlighted button and the colour by where the pointer is
    along it (the six share its width unevenly).
  - The bars, their title, the palette and SAVE COLOR PALETTE work as in
    COLORING; here they are panels inside a panel, so the highlight is now
    put on every panel on the way down to the control.
  - A single colour's bars have a PALETTE button under them, which opens the
    preset colours. A on it is a command of the screen's key table (the
    highlight arriving there switches the table), not a press, so a click
    there gives the game its A key message. The preset colours are a grid: a
    click loads the colour into the bars.
- Tests: suite group `PAINT: EDIT COLOR`, 40 checks, all passed. The log has
  two more kinds of line for them: "state: panel <id> focus <id>" (which
  control of a panel has its highlight) and "state: colour set place n"
  (which colour of the set the script has selected, told by the script after
  a pick).
- Watched (the suite's screenshots): the sixth colour of a set selected, a
  colour of a set set with the bars and taken (green), another taken from the
  palette (light blue), a preset colour (yellow) loaded into a colour's bars
  and taken into the second of the 36 colours. Not told from the picture: the
  colour saved with SAVE COLOR PALETTE (near black on black).
- Not done: EMBLEM, DECAL and EDIT IMAGE.

## 0.5.15 – 2026-12-07

PAINT's COLORING with the mouse.

- New: every control of ACSIS > PAINT > COLORING takes the mouse.
  - COLOR SET, PATTERN and the seven colours (MAIN to EYE) open with a click.
    Before, a click did nothing: these buttons do not report to the scene as
    the other menus' do, they tell their dialog's script "pressed" (message
    258). A click now does both things a button's own A handler
    (sub_82429118) does, in its order: the press (sub_82643278), and where
    nobody took it, the "pressed" to the dialog (sub_82646AE8), with the
    button's sound.
  - The strip of the AC's parts along the top: a click on a part goes to it,
    the arrow at each end steps one part, and a click on the group's name
    over the strip (ALL, HEAD, ...) goes to the next group (RB on a pad). The
    strip shows the script's own selection, so the script is asked, as
    ASSEMBLE's is (`Paint\ColoringScene.lua` gets an update function that
    steps it with the functions LB / RB / the d-pad end in).
  - The colour editor (what MAIN to EYE open): its RGB and HSV bars and its
    PALETTE are panels, controls that are dialogs of their own (class
    0x82068E88, the dialog at control + 0x50), which the pointer now goes
    into. A click or a drag on a bar sets the value under the pointer and a
    click on an arrow steps it, with the slider's own "set the value"
    (sub_8242AC28, which tells the script as a pad step does). A click on a
    bar's name or number takes the colour (A), a click on the title (RGB /
    HSV) switches the two (Y), pointing at a palette colour selects it, a
    click takes it, and the arrow at each end of the palette turns its page.
  - The grids COLOR SET and PATTERN open, SAVE COLOR SET and SAVE COLOR
    PALETTE (the X button: the mouse's back side button) and the question
    about the stabilizers (Y: the middle button) took the mouse already, once
    they could be opened.
- Fixed: pointing at PATTERN put the highlight on its caption (a control of
  its own, id 0x3F0), which the highlight could not leave by pad or wheel.
- PAINT writes the paint data (PAINT0000) when it is left, whatever is
  answered to "Apply new settings to craft?". The menu suite now keeps a copy
  of the paint data before it starts and puts it back after the game is
  closed (`Fa-PaintBackup` / `Fa-PaintRestore` in `tools/fa_nav.ps1`). While
  this was being found out a test colour set was saved into the user's paint
  data; the paint data was put back to a new one (it had been made that
  morning by 0.5.13 and held nothing), and the changed copy is in
  `work\paint_modified_1207`.
- Tests: a new group in the menu suite, `PAINT: COLORING`, 55 checks, all of
  them passed; the suite run whole on this build: 195 checks, none failed. For them the game
  logs, under `acfa_log_mouse_menu`, what its grids and sliders hold
  ("state: grid <id> selected x,y", "state: slider <id> value n") when that
  changes. The suite's steps have a `drag x,y x,y`. New tools:
  `tools/fa_probe.ps1` (tries steps on a running game and prints what it
  reported) and `tools/fa_paint_goto.ps1` (to PAINT or one of its screens).
- Watched (the suite's screenshots): the colour set and the pattern taken on
  the AC, the bars at 191 / 128 / 255 after the drag and the clicks, the HSV
  bars, MAIN's colour taken with a click on the bar's name, a colour set
  saved in the place clicked, the strip on HEAD after a click on the group's
  name. Not told from the picture: whether the colour saved to the palette
  is in its place (the colour was near black).
- Not done: the key hints at the top right (X SAVE, KEY GUIDE) are not
  clickable; those are the mouse's side buttons. EDIT COLOR, EMBLEM, DECAL
  and EDIT IMAGE come next.

## 0.5.14 – 2026-12-07

DESIGN makes its schematic data without asking.

- Changed: ACSIS > DESIGN no longer asks "No AC schematic data found" when
  there is none: the schematic data is made at once and DESIGN opens, as PAINT
  does since 0.5.13. It is the same save-object class asking from the same
  place (message 17608 instead of 15705), so the one hook answers both.
  `acfa_create_schematic_data = false` gives the question back.
- New test, on its own (none of the menu suite): `tools/fa_design.ps1` (pad
  only: DESIGN opens with its list up and no question; the data made, or read
  when it is there).
- Watched: with no schematic data, DESIGN's list came up with no question (ALL
  tab, the game's own schematics listed), and ASSMBLY0000 was in player 1's
  folder afterwards (it stays: that is the feature). Started again, DESIGN
  read it (log check only, the picture was not looked at a second time).
- Not done or not watched: the same in SPLIT-SCREEN's DESIGN for a player
  with no schematic data (PLAYER 02 has the console's); a schematic saved into
  the new data.
- Fixed: `tests/fa_menu_cases.ps1` did not parse since 0.5.13 (two lines of
  the old PAINT group were left behind). It parses again.
- The menu suite was then run whole on this build: 129 checks, 1 failed, and
  that one was the suite's own (its new PAINT group ended on the ACSIS menu
  and the next group starts from the mission menu). With the group's way out
  put right, PAINT and the System menu were run again: 26 checks, none
  failed. The suite was not run whole a second time.
- The suite's PAINT group is new: the pointer on each of PAINT's five entries,
  COLORING opening and closing with a right click, and the question a right
  click on PAINT's menu asks, "Apply new settings to craft?" (YES, NO, CANCEL
  under the pointer; CANCEL stays, NO goes back to ACSIS). Watched by hand
  with the mouse before it was written. YES is not pressed by the suite, and
  nothing inside COLORING, EDIT COLOR, EMBLEM, DECAL or EDIT IMAGE is tested.

## 0.5.13 – 2026-12-07

SPLIT-SCREEN: each player's own saves. PAINT makes its paint data without
asking.

- New: players 2 to 4 have save folders of their own beside player 1's, as in
  the Armored Core 4 port: `Saved Games\Armored Core For Answer\
  B13EBABEBABEBABF` is player 2's (`...BAC0`, `...BAC1` players 3 and 4).
  In SPLIT-SCREEN, YES on "Load P2 data?" now lists and loads player 2's game
  progress, and DESIGN for PLAYER 02 reads player 2's schematics (and paint
  data). Player 1's question and DESIGN use player 1's folder as before.
  `acfa_player_saves = false` gives the game's own behaviour back.
- What the game does by itself: it has one save player. The save manager
  (0x82D81670) keeps the signed-in player's number, and every save request
  takes it from there, both SPLIT-SCREEN questions too: on the console both
  players pick from the one profile's saves, and so P2's list showed player
  1's save. Naming player 2 in the request did not work (the save library has
  a storage device for the signed-in player only: "Unable to load game
  progress."). So the game keeps asking as player 1, and the port sends the
  save-data calls of P2's request, and of a DESIGN opened for PLAYER 02
  (schematics and paint data only, never game progress), to player 2's folder.
  Details in `acfa_players.cpp`.
- New: `tools/fa_console_save.py <profile> <package> ...` unpacks saves copied
  off an Xbox 360 (GAMEDAT0000, ASSMBLY0000, PAINT0000 packages) into a
  profile folder of the port. It leaves a save that is already there alone
  unless `--force` is given. (`tools/stfs_extract.py`, used for Armored Core 4,
  reads a package past its first 170 blocks wrongly: it took hash tables for
  data in the 4.8 MB schematics file. This tool uses the reader of
  `fa_regulation.py`, which gets it right.)
- Changed: ACSIS > PAINT no longer asks "No paint data found. Create new paint
  data?" when there is none: the paint data is made at once and PAINT opens
  (the question's CREATE NEW, taken without the question).
  `acfa_create_paint_data = false` gives the question back. DESIGN's own
  question about schematic data is unchanged.
- New tests, each on its own (none of the menu suite): `tools/fa_split_saves.ps1`
  (10 checks: YES on both questions, whose folder each list and load read,
  DESIGN for PLAYER 02) and `tools/fa_paint.ps1` (PAINT opens without a
  question, COLORING opens; pad only).
- Watched, with a console save from the user's Xbox 360 hard drive backup put
  in as player 2's (game progress No. 01, schematics, paint data): P1's list
  shows the PC's save (raven, 0:06, rank E) and P2's the console's (Heero,
  26:02, rank B); after both loads the panels read raven and Heero; a match
  started with P2's data shows another AC in the right view (AP 34592 against
  the preset's 36916 in the left); DESIGN for PLAYER 02 lists the console
  save's schematic under USER 01 (designer Heero, 08/10/11). PAINT with no
  paint data: its menu came up with no question, PAINT0000 was in player 1's
  folder afterwards (it stays: that is the feature), COLORING and PATTERN
  opened; started again, PAINT read it.
- Not done or not watched: a schematic of player 2's loaded and taken into a
  match; anything saved as player 2 (a schematic, paint data); PAINT for
  PLAYER 02; a click on a row of P2's list (the list is the second pad's; the
  mouse lights rows but its click did nothing there); players 3 and 4.
  The menu suite's PAINT group was rewritten for the new behaviour but not
  run (a message box of another program sat in the middle of the screen
  during these tests and took the mouse's clicks there; the tests went round
  it with the pads). The menu suite was not run on this build.
- `tools/fa_nav.ps1`: the click that skips the opening movie is lower on the
  picture.

## 0.5.12 – 2026-12-07

FRAME RATE above 60 in missions.

- New: FRAME RATE in VIDEO OPTIONS offers 60, 75, 90, 100, 120 and up, as far
  as the display goes, and a mission then runs at that rate. It takes effect
  at once (no restart). Menus and videos stay at the game's 60. Measured in the
  first mission with the AC standing still: 60 gives 60.0, 90 gives 90.0
  (lowest and highest second both 90.0), 120 gives about 104 on this PC (RTX
  4090), which is as fast as that scene is drawn here: with the limit taken
  away altogether it was 106, and the SDK's vsync off changed nothing. The
  mission menu measured 59.3 to 59.7 with each rate.
- The game's speed: the time step the main loop hands on follows the real
  frame time (16.4 to 17 ms at 60, 11.1 ms at 90, 9.7 ms at 104), so the game
  should run at its own speed at any rate. Not compared against a clock or
  played: the AC only stood there.
- How: For Answer does not follow the refresh rate the SDK is given (Armored
  Core 4 does). Its frame function sleeps until nine tenths of 1/60 s have
  passed since it started (the loop at 0x823F6FB0, sleep from 0x823F7038),
  and Direct3D counts a frame as shown only at a vertical blank, 60 a second.
  In a mission with a higher rate the port answers that loop's clock from a
  schedule of its own (one frame every 1 / rate seconds), does the loop's
  sleep itself, to the exact time, and runs Direct3D's vertical-blank handler
  right behind each swap. The setting is the port's own, `acfa_frame_rate`;
  the SDK's `video_mode_refresh_rate` stays 60 (higher slowed the menus).
- What did not work on the way, so it is not tried again: replacing the wait
  at the start of a frame (0.5.4), and a vertical blank of the port's own
  after the swap, both left 60; shifting the limiter's clock by a fixed amount
  gave 97 or 83 for 90.
- New: `tools/fa_fps.ps1`, the frame rate test on its own. It runs none of the
  menu suite: per rate it starts the game, measures the mission menu, goes
  into the first mission and measures there. It uses the pad only (no mouse),
  but the game's window has to stay in front: with another window in front
  the briefing stayed black and START was not taken.
  `--acfa_log_fps=true` makes the game log its frame rate once a second.
- Changed: `tools/fa_goto.ps1` and `tools/fa_mission.ps1` skip the opening
  movie and the briefing faster, and the walk into the mission no longer uses
  the mouse.
- Watched: the mission's picture at 90 (a screenshot), and the FRAME RATE row
  stepping from 60 to 75 and on to 120 with its help line. Not done: OK on
  VIDEO OPTIONS with a new rate and the value in `acfa.toml` afterwards; a
  rate changed in the middle of a mission; a fight at a high rate.
- The menu suite was not run on this build (the user's call when).

## 0.5.11 – 2026-12-06

The console's storage device choices are gone from the menus, as in the
Armored Core 4 port. (Until now only the save lists' CHANGE STORAGE hint was.)

- Removed: CHANGE DESIGN DATA STORAGE and CHANGE PAINT DATA STORAGE in GAME
  SETTINGS (the System menu's and NEW GAME's are the same screen). OK and
  DEFAULT moved up under the sliders. Watched.
- Removed: the "X CHANGE STORAGE DEVICE" hint in the top right corner of
  OPTION > REGULATIONS, the title menu and the save lists. It comes from the
  key hint table (`lang\<language>\system\skeyguide.bin` in `boot.bnd`),
  where its two strings are written over with spaces. Watched on REGULATIONS,
  LOAD GAME and the title menu. X on REGULATIONS still reads the regulation
  files again; it just is not advertised as a storage choice.
- Changed: the messages PAINT and DESIGN show when there is no data yet no
  longer say "select another storage device" or point at GAME SETTINGS:
  "No paint data found. Create new paint data? Paint data is saved
  automatically." (and the same for AC schematic data). Watched for both. Eleven
  more messages of the same family (corrupted, could not be loaded, already
  exists, no space) are reworded the same way and were not seen. English only:
  the French and Spanish messages keep the game's wording. New file
  `acfa_texts.cpp`: the text lookup (sub_826158C0) writes the shorter text over
  the game's own when it reads as the English original.
- Removed: the middle button, STORAGE DEVICE SELECTION, of the question PAINT
  and DESIGN ask when there is no data yet (`MessageBox_Storage`). CREATE NEW
  and CANCEL stand side by side in the middle of the box. Watched for both.
- French and Spanish get the same button and hint removals, unwatched.
- Suite: GAME SETTINGS' cases and PAINT's question's follow the new layouts (133 checks). Whole run on
  this build: 133 checks, 0 failed.

## 0.5.10 – 2026-12-06

The lobby's RULES and MEMBERS with the mouse; two fixes to the mouse code.

- Fixed: the lobby's MEMBERS list (TRADE, MEMBER STATS, KICK OUT, INVITE) did
  not take the mouse. It is a small dialog opened beside its button, and its
  controls' rectangles are relative to its own corner; the port now reads that
  corner from the dialog (+0x70 / +0x74; a dialog over the whole screen has
  0, 0 there). Watched: a click on MEMBERS opens it, a click on KICK OUT goes
  to the list of players, right clicks go back. Picking a player in that list
  with the mouse was not tried (one copy has nobody to pick).
- Watched, no change needed: a click on RULES opens SELECT RULES, the pointer
  selects its rows and passes over the greyed-out one, a right click goes back.
  Its arrows and OK were not clicked here (the same form is CREATE MATCH's,
  where they were).
- Fixed: the pointer no longer asks the game to highlight a plain picture or
  text that carries an id (the sort list's frame has its list's).
- Fixed: a list row below the list's last entry could leave the list as the
  thing under the pointer while the search went on.
- New: `tools/fa_lobby.ps1`, one copy into a SYSTEM LINK lobby by mouse on
  127.0.0.2 and the 10 checks above.
- The Windows Security question of 0.5.9 was answered by the user; tests run
  again. The menu suite ran whole on this build: 136 checks, 0 failed.

## 0.5.9 – 2026-12-06

The test tools stop for a Windows Security question. (No change to the game.)

- Seen: hosting a SYSTEM LINK match on the PC's own network address (a test
  of the lobby with one copy, without the 127.0.0.x addresses the two-copy
  tests use) made Windows Firewall ask whether to allow `acfa.exe` on the
  network. The question stays on top of the game, in the middle of the
  screen, comes back with every start of the game until it is answered, and
  would take whatever a test sent next. It is the user's to answer and was
  left unanswered. Two of the tools' clicks (the one that skips the opening
  movie, at the centre of the screen) landed on its text before this was
  noticed; neither was on a button and the question is still open.
- Changed: `tools/fa_nav.ps1` now refuses to send anything (mouse, keys, pad)
  while a window titled "Windows Security" exists; every For Answer test tool
  goes through it. So no interactive test ran after this point: the lobby's
  RULES and MEMBERS pages with the mouse, which this test was for, are still
  untried.
- [PLAYING.md](PLAYING.md) says what the question is and that it is the
  player's choice.
- Checked without running the game: the three archives the port serves in
  place of the game's (`boot.bnd`, `scene.bnd`, `menu.bnd`) read back whole
  with `tools/fa_bnd.py check`.

## 0.5.8 – 2026-12-06

The sort list with the mouse.

- New: the sort list of ASSEMBLE and SHOP (X, the mouse's back side button)
  takes the mouse: pointing at a condition selects it, a click sorts by it (A),
  right click closes. It is a list of the kind KEY ASSIGN has, so the list
  itself is moved.
- Watched: the side button opens SORT CONDITION, the pointer on the third row
  lights EN Cost, a click, right click closes it. The middle button (Y)
  switched ASSEMBLE's view in the suite (taken by the game three times; the
  three views were not looked at one by one).
- The menu suite: 136 checks; its steps can press the middle and the side
  button. The six new checks passed in a run of the ASSEMBLE group; the whole
  suite was last run, all passing, when it had 130.

## 0.5.7 – 2026-12-06

The mouse in OPTION, KEY ASSIGN and the save lists.

- New: a selector that is a control of its own (the value between two arrows:
  REGULATIONS in OPTION) takes clicks: its left half steps down, its right
  half up. COCKPIT's and CONTROL OPTIONS' rows as opened from OPTION (a
  different layout from the one NEW GAME shows: the arrows sit further right)
  take clicks on their arrows as well.
- New: KEY ASSIGN takes the mouse. Pointing at an action selects it, a click
  on a row's arrows is the previous or next button for it. This list is the
  other kind: its script is told by the list itself when the selection moves,
  so here the list is moved with its own function, and nothing is added to
  the script.
- Fixed: pointing at the last row shown of a scrolled list (the save slots)
  made the list run on to its end, a row for every movement of the mouse. The
  rows at the edge of the view, when there is more beyond them, now take only
  a click; the wheel scrolls.
- Watched: SAVE GAME (pointing at slot 2 selects it, a click asks "Save game
  progress.", CANCEL; the wheel down four times shows slots 4 to 7 with 6
  selected), DELETE GAME's list; OPTION: REGULATIONS (two clicks on the right
  arrow: 1.40 with its description, two on the left: back), COCKPIT (RADAR
  TYPE to CLASSIC, the preview changes), CONTROL OPTIONS, KEY ASSIGN ("Look
  Up" selected, its right arrow changes the button and the game marks the
  duplicate, the left arrow puts it back); PAINT: the three buttons of "No
  paint data found." light up, CANCEL, OK. No save file was written (the
  save's files still carry the time they were made).
  Not gone into: PAINT and DESIGN past that question (it would add paint data
  to the player's folder), AC TEST, the two NAME ENTRY keyboards in OPTION.
- Changed: the CHANGE STORAGE hint is gone from SAVE GAME, LOAD GAME and DELETE
  GAME (a PC has one place for saves; X there only read the list again). The
  save list's dialog is in `bind\boot.bnd` (`lang\<language>\menu\menusystem.drb`),
  not in the menu archive, so the port now serves a copy of that archive too,
  with the hint's two texts emptied. The layout has to go in uncompressed: in
  the zlib wrapper this port writes, the game crashed at start-up. X itself
  is left alone, and so are the two CHANGE ... DATA STORAGE buttons of GAME
  SETTINGS (the pad's up and down pass through them) and the hint on OPTION >
  REGULATIONS, where X reloads the regulation file. Watched on LOAD GAME: KEY
  GUIDE is the only hint left.
- The menu suite has SAVE GAME, DELETE GAME, OPTION (with COCKPIT, CONTROL
  OPTIONS, KEY ASSIGN, REGULATIONS) and the PAINT question: 130 checks.
- Checked: a clean clone of the repository builds by the README's steps (the
  extracted game and the SDK linked in beside it): code generation, configure
  and build all succeed, and the program it makes starts and reaches the title
  menu.

## 0.5.6 – 2026-12-06

NEW GAME with the mouse; the arrows of the other selector rows.

- New: a click on an arrow steps the value on two more kinds of row: CONTROL
  OPTIONS' four selectors (KEY TYPE, AUTO SIGHTING, AUTO BOOST, AUTO PURGE)
  and the rows of the match forms (CREATE MATCH, and by the same measure the
  RULES pages). Before, a click anywhere on those rows was A.
- Watched, NEW GAME with the mouse only (and START once, from the pad, to
  pause the tutorial): NEW GAME on the title menu, OK on "Select game
  settings.", GAME SETTINGS' OK, CONTROL OPTIONS (a click on KEY TYPE's right
  arrow: REGULAR-A and the controller picture changes; the left arrow: back),
  OK: the tutorial starts. Its pause menu: the pointer lights SELECT TUTORIAL,
  a click on QUIT TUTORIAL leaves; OK on "Enter pilot name."; the port's
  on-screen keyboard takes clicks (DELETE, then r and e: "Unknowre"). Not
  taken further (it would start a new career).
- Watched: CREATE MATCH's form: a click on TIME's right arrow (10 MIN) and
  MAP's (KITASAKI JUNCTION, the picture changes), and the left arrows back.

## 0.5.5 – 2026-12-06

The mouse in TUNE; SHOP and STABILIZER watched.

- New: TUNE takes the mouse. A click on a group in the row along the top goes
  to it; pointing at one of the four rows on the left goes into the group (as
  A does) and selects the row; a click on the arrow at either end of the bar
  is one step down or up; a click on the row being tuned keeps the tuning (A);
  right click cancels or leaves. Like ASSEMBLE, the selection there is the
  script's, so the script steps it with its own functions (it now also gets
  asked from an update of TUNE's own frame, because the dialogs that ask in
  ASSEMBLE are not up in TUNE).
- Changed: a row of slots or groups along the top never follows the pointer,
  only a click (it goes round under the pointer when its selection moves; in
  TUNE that made one click travel three times round).
- Watched: TUNE (a click on the third group: ACQUISITION; pointing at row 2:
  tuning mode with the bar's arrows shown and "Missile Lock Speed"; a click on
  each arrow was taken as Left / Right; a click on the row: back in group
  mode; right click: ACSIS). The save has no tuning memory to spend (FRS
  Memory 0 / 0), so no value could be seen changing.
  SHOP (BUY: pointing at the third part shows the handgun with its price and
  the comparison; a click on the third slot: R BACK UNIT) and STABILIZER (a
  click on the third place: HEAD L SIDE; pointing at a stabilizer shows it and
  the balance figures change). Nothing was bought or sold.
- The menu suite: 95 checks (TUNE, STABILIZER and SHOP added), all passing.

## 0.5.4 – 2026-12-06

FRAME RATE put right; the System menu's help line.

- Fixed: FRAME RATE above 60 did nothing good. Measured with the overlay and
  the setting at 90: a mission still made 60 frames a second, and the menus,
  which the port holds to 60, fell to about 34. For Answer paces itself: each
  frame waits for its vertical-blank callback and for the graphics queue, and
  both come 60 times a second whatever rate the SDK is given (Armored Core 4
  follows the SDK's rate, which is why the row worked there). The row now
  offers 60 only and says so, and a settings file that asks for more is put
  back to 60 at start-up. Replacing the first of the two waits with a faster
  one of the port's own gave 58, not 90, so that was taken out again; the
  second wait is where to look next.
- Fixed: the help line under the System menu kept the previous row's text on
  the rows the port added. VIDEO OPTIONS, KEYBOARD / MOUSE, NETWORK and QUIT
  TO DESKTOP now show their own (the script sets it as the highlight
  arrives). Watched on NETWORK and QUIT TO DESKTOP, and GAME SETTINGS after
  them shows the game's own text again.
- Watched: OK on VIDEO OPTIONS with a restart setting changed asks "Restart
  now?"; a click on OK closed the game and started it again (a new process).
  PERFORMANCE OVERLAY FPS shows the number in the corner.
- The menu suite: 81 checks, all passing.

## 0.5.3 – 2026-12-06

NETWORK: joining a host by address, in the game.

- New: NETWORK in the System menu (below KEYBOARD / MOUSE; the System menu is
  also on the SYSTEM LINK screen). FIND MATCHES: LOCAL NETWORK or BY ADDRESS;
  HOST ADDRESS: press A, type the address on the PC's keyboard (digits,
  letters, dot, hyphen; Enter keeps it, Esc cancels, Backspace deletes); THIS
  PC: this PC's own address, to tell the other player. OK saves it
  (`acfa_net_peers`, and `acfa_net_host` remembers the address while FIND
  MATCHES is LOCAL NETWORK) and it counts from the next ENTER MATCH, with no
  restart. DEFAULT is the local network. A name works as well as a number
  (it is looked up once).
- Watched (two copies on one PC, `tools/fa_mp2.ps1 -Join -TypeAddress`): B,
  started without any address to search, opens SYSTEM LINK, SYSTEM, NETWORK,
  sets BY ADDRESS, types 127.0.0.2 (the page shows it, and its own 127.0.0.3
  under THIS PC), OK, back, ENTER MATCH: the search goes to 127.0.0.2 only and
  B joins A's lobby (two members). On the player's own settings: typing
  10.0.0.5 with a Backspace in between, OK (the file had it), then DEFAULT and
  OK (the file had the empty list again).
  Not watched: a name instead of a number, two PCs, a host behind a router.
- The menu suite knows the new row and page: 81 checks, all passing.

## 0.5.2 – 2026-12-06

SPLIT-SCREEN and the release build, looked at; nothing needed changing.

- Watched: MULTIPLAYER, SPLIT-SCREEN with two controllers (two virtual pads).
  START on the second controller makes it P2; NO on "Load P1 data?" and on
  "Load P2 data?" (the preset AC for both); START, YES on "Begin match?": the
  match runs in two views side by side, each with its own AP, weapons, radar,
  the other player's AP, and one timer. Holding the second controller's right
  trigger moved the right view only, the first controller's the left view
  only: each controller is its own player. With the controllers unplugged the
  game pauses ("Terminate battle?"); a click on CANCEL resumes. Armored Core
  4 needed sign-in fixes for player 2; For Answer does not.
  Not watched: YES on the two "Load ... data?" questions (each player's own
  save), a match played to its end, DESIGN and RULES on that screen.
- Watched: the release build boots and reaches the mission menu, driven with
  the mouse (opening movie, PRESS START, LOAD GAME, slot 1, both questions).
- For testing: `tools/fa_pad2.ps1` (a second virtual pad: `Pad2-Keys`,
  `Pad2-Off`). Pads made by a script go away when the script ends, and the
  game takes that for a controller pulled out, so a test that needs them
  keeps them in one script run.

## 0.5.1 – 2026-12-06

Mouse look and the mouse's questions in a mission; a release build.

- Fixed: with mouse look on, the pointer stayed locked while the pause
  question ("Abandon the mission?") was up, so it could not be answered with
  the mouse. The pointer is now freed whenever a menu or a question is open
  and locked again when it closes.
- Fixed: a click on OK at "Accept this mission?" did nothing (the briefing's
  movie still counts as playing behind the question, and a click during a
  movie is "skip"). A question now comes first.
- Watched: INPUT DEVICE KEY + CON with MOUSE LOOK on, first mission: moving
  the mouse right turns the view right (the scene and the radar turn), moving
  it up looks up; START, the pause question: the pointer lights OK and
  CANCEL, a click on CANCEL resumes, and the mouse turns the view again.
  "Accept this mission?": the pointer lights CANCEL and OK, a click on OK
  starts the mission.
  Not watched: the keyboard's keys in a mission (the test tools do not press
  the PC's keys), the mouse buttons firing.
- SYSTEM LINK: a player who lists addresses in `acfa_net_peers` now sends the
  match search there even without `acfa_net_ip` (the search carries the
  searcher's address and the host answers it directly), which is the setting
  for joining a host that is not on the same LAN. Not tried between two PCs.
- The release build compiles (`tools\configure.bat acfa release`, then
  `tools\build.bat acfa release`); it has not been run.
- Looked at: X (CHANGE STORAGE) on LOAD GAME and the two CHANGE ... DATA
  STORAGE buttons of GAME SETTINGS. The system answers the device question
  at once: the list reloads, the buttons do nothing. They stay for now.
- For testing: `tools\fa_mission.ps1` gets from a cold start into the first
  mission.

## 0.5.0 – 2026-12-06

SYSTEM LINK.

- New: SYSTEM LINK works between two copies of the game. CREATE MATCH makes
  the room and reaches the LOBBY; ENTER MATCH on the other copy finds it and
  joins; READY on both starts the mission.
- What it took. The Armored Core 4 port's network fixes, carried over with
  For Answer's addresses (`acfa_netlog.cpp`): the Ethernet link is reported
  present, XNetCreateKey / XNetRegisterKey / the address conversions answer,
  the console's address and MAC are this PC's, sockets are non-blocking as on
  the console (WSAEventSelect), the sender's port is read the right way round,
  broadcasts go out. And one thing of For Answer's own: its matching code
  (a different library from Armored Core 4's) takes the address 127.0.0.1 for
  "no address" and then waits for ever in "..Create Session.." without opening
  a socket. A copy is therefore never given 127.0.0.1.
- Settings (in `acfa.toml` or on the command line), as in the Armored Core 4
  port: `acfa_net_ip` (this copy's address; empty: the PC's LAN address),
  `acfa_net_peers` (addresses the search is sent to instead of a broadcast),
  `acfa_net_announce`, `acfa_net_link`, `acfa_net_reuse`, `acfa_log_net`
  (every socket and XNet call, logged), `acfa_xuid_offset` (a different
  profile ID for a second copy on the same PC).
- Watched (two copies on one PC, `tools/fa_mp2.ps1`, driven with the mouse):
  A: MULTIPLAYER, NO on "Load game progress?", SYSTEM LINK, CREATE MATCH (2
  PLAYERS, BATTLE ROYALE, 5 MIN, regulation 1.40, OLD PEACE CITY), OK: LOBBY
  with one member. B: SYSTEM LINK, ENTER MATCH: LOBBY with two members. READY
  on B shows "Ready" on both; READY on A starts the mission on both copies
  (each shows its own AC, the timer running, and the other player's AP: "2P
  39016" on A, "1P 39016" on B). Left alone, the five minutes ran out in real
  time and both copies showed MATCH RESULTS (DRAW, AP 39016 / 39016, MATCH
  TIME 5:00); OK brought both back to the LOBBY, members still listed.
  Not watched: two real PCs on a LAN (the broadcast path), more than two
  players, the other match types, DESIGN / TEAM CHANGE in the lobby, a fight
  between the two (nobody moved).
- Known: the MATCH RESULTS screen is not one the mouse code sees, so its OK
  cannot be clicked (a click there opened the KEY GUIDE instead); A on the
  pad pressed it.
- Not done: ONLINE by address and the matchmaking server (the Armored Core 4
  port's 0.5.1 and later), players 2 to 4 on one PC (SPLIT-SCREEN).
- New: a menu test suite, `tools/fa_menu_suite.ps1` with its cases in
  `tests/fa_menu_cases.ps1` (74 checks, about six minutes). It boots to the
  mission menu with the mouse alone and checks, from what the game reports,
  that each button of the mission menu, ACSIS, the System menu, VIDEO OPTIONS,
  KEYBOARD / MOUSE and GAME SETTINGS takes the highlight under the pointer,
  that the screens open and close, the arrows of the settings rows, the save
  slots, ASSEMBLE's parts and slots, the wheel, and the two quit questions.
  It is not every control of every screen yet: the end of the cases file
  lists what is missing.
- Fixed (found by the suite): one notch of the wheel moved the highlight
  three rows.
- For testing: `tools/fa_mp2.ps1 [-Create]` launches the two copies (A on the
  player's own data at 127.0.0.2, B on a copy in `%USERPROFILE%/acfa_prof_b`
  at 127.0.0.3) and brings each to the MULTI menu.

## 0.4.0 – 2026-12-06

The mouse in the menus (first part).

- New: the mouse works the menus. Pointing puts the highlight on a button,
  a left click presses it, a right click is B (back), the wheel moves up and
  down, the middle button is Y, the side buttons X and START. A click skips
  the opening movie and takes PRESS START BUTTON. `acfa_mouse_menus = false`
  in `acfa.toml` turns it off.
- Buttons, prompts (OK / CANCEL, YES / NO), the title menu, the save and load
  slots, the mission menu, ACSIS and its sub-menus, the System menu, GAME
  SETTINGS and the port's own pages (a click on a row's arrow steps it, with
  the message Left or Right makes) all use the
  game's own calls for "highlight this" and "press this"; no pad press is
  made up. Greyed-out buttons (PARTNERSHIP before it opens) are passed over.
- ASSEMBLE and SHOP: pointing at a part in the column selects it, a click on
  the selected part is A (equip, buy), a click on a slot in the row along the
  top goes to that slot. The selection there belongs to the game's script
  (`Assemble\AssembleScene.lua`, `ShopScene.lua`), so the port adds a few
  lines to both that ask the port what the pointer picked and step the
  selection with the script's own functions.
- Fixed while doing this: a click on PRESS START went on to the MULTI screen
  by itself (the word the click sets is also how the game starts from an
  invitation; it is now cleared as soon as the title has taken the start).
- Watched, mouse only, no pad: opening movie skipped, PRESS START, title menu
  (highlight follows the pointer), LOAD GAME, slot 1, both prompts, mission
  menu (ACSIS and SYSTEM light up, PARTNERSHIP does not), ACSIS, ASSEMBLE
  (a part picked: name, numbers and the AC change; third slot clicked: R BACK
  UNIT; click on the selected part: the E mark and the AC's back unit
  change), right click back to ACSIS. TUNE, STABILIZER, PAINT, SHOP, DESIGN
  and OPTION open with a click and close with a right click. System menu:
  VIDEO OPTIONS opens, a row lights up, right click closes; GAME SETTINGS:
  two clicks on VOICE's left arrow moved its bar two steps.
  Not done: TUNE's rows and bars, the sort list, PAINT and DESIGN's own
  controls, dragging a slider or a scroll bar, the pause menu in a mission,
  the MULTI screens. On those
  the pointer highlights and presses plain buttons and nothing more. SHOP's
  parts were not tried.
- For testing: `tools\fa_mouse_menu.ps1 -To menu|acsis|assemble|system` gets
  there with the mouse alone; `tools\fa_build.ps1` builds and prints the
  compiler's errors; `--acfa_log_mouse_menu=true` logs the top dialog's
  controls and what the pointer did.

## 0.3.0 – 2026-12-06

Keyboard and mouse settings.

- New: KEYBOARD / MOUSE in the System menu, below VIDEO OPTIONS. INPUT DEVICE
  (CONTROLLER, KEYBOARD, KEY + CON), MOUSE LOOK, MOUSE SPEED, VERTICAL SPEED,
  DEAD ZONE FIX, and KEY CONFIGURATION. Changes are held until OK and saved to
  `acfa.toml`.
- New: KEY CONFIGURATION. A group selector (MOVE, CAMERA, BUTTONS, TRIGGERS,
  D-PAD, START) and a row for each controller input of the group with its
  keys. A on a row asks for a key ("PRESS A KEY"; Esc cancels) and the next key
  pressed becomes the row's key. OK applies and saves the keys and returns to
  KEYBOARD / MOUSE; B asks before dropping changes. The rows are named after
  the controller's inputs, because what each input does in the game is chosen
  on the game's own CONTROL OPTIONS and KEY ASSIGN screens. The standard keys
  are the Armored Core 4 port's (W A S D, mouse buttons, Space, ...).
- Watched with the virtual pad and the highlight log: both pages, stepping
  INPUT DEVICE and MOUSE LOOK, opening KEY CONFIGURATION, choosing a key (J
  for LEFT STICK UP arrived by itself), changing group, B with a change
  (prompt, OK: back on KEYBOARD / MOUSE and the key was W again in the file),
  KEY + CON kept with OK (`mnk_mode = true` in the file) and then the
  keyboard's Down moving the System menu's highlight.
  Not watched: KEYBOARD (pads ignored: the test pad stops working, which is
  what happened the first time), playing a mission with keys, MOUSE LOOK in a
  mission, DEFAULT on these pages.
- The port's settings screens are now pages of one dialog and one script
  (`acfa_port_menu.cpp`): VIDEO OPTIONS, KEYBOARD / MOUSE and KEY
  CONFIGURATION say what their rows are; the script shows whichever page is
  current, hides the rows a page does not use and asks again after every
  change. A row's button reports A to the script (the slider rows it was
  copied from do not).
- For testing: `--acfa_log_state=true` logs the top dialog and its highlighted
  control whenever they change (`[acfa] state: dialog 411B9FE0 focus 2328`),
  read from the game's own dialog lists. `tools\fa_nav.ps1` has `Fa-Focus`,
  `Fa-FocusTo`, `Fa-Press`; `tools\fa_goto.ps1` follows the highlight instead
  of counting presses. `tools\fa_scr.py` finds the function behind a script
  call.

## 0.2.2 – 2026-12-06

The ACSIS menu, and regulations 1.30 / 1.40.

- Fixed: the ACSIS (garage) top screen showed only the AC. Its menu (ASSEMBLE,
  TUNE, STABILIZER, PAINT, SHOP, DESIGN, AC TEST, OPTION), title and frames
  were not drawn, though the buttons worked. It happened with the game's own
  unpatched files too. The SDK's exact way of drawing into render targets
  (`render_target_path_d3d12 = "rov"`) draws it all. Watched: the whole ACSIS
  screen, ASSEMBLE, TUNE, OPTION and REGULATIONS; a mission still looks right.
- The two graphics settings the game needs (that one, and `readback_resolve =
  "fast"` from 0.2.1) are now written to `acfa.toml` once, if the file does
  not name them: they are read when the graphics start, before the port's
  code can set them. (0.2.1 set the read-back from code, which worked for it;
  the render-target path cannot be set that late.)
- Regulations: the disc has 1.00, 1.10, 1.15 and 1.20. The later ones came
  from Xbox Live and were kept on the console as a save, "Regulations Data
  v1.40" (content `REGULAT0000`, holding `REGU.DAT`). New tool
  `tools\fa_regulation.py <package or zip>` unpacks a console's copy of that
  save into the player's folder. When one is there the game is told at the
  title to use the downloaded file instead of the disc's, and reads it when a
  game is loaded. Watched: after LOAD GAME, OPTION > REGULATIONS lists 1.40
  with its description (before the change it took X on that screen to load
  it). Not done: fetching the file automatically (no public copy is known to
  me), choosing 1.40 and playing with it.
- Tools: `tools\fa_goto.ps1 -To acsis`, `tools\fa_try.ps1` (start with given
  settings, walk somewhere, screenshot), `tools\fa_fmg.py` (the game's
  texts), `tools\fa_lua.py` (a scene script without its boilerplate).
- Known: `acfa_menu_test` has two more switches (32 and 64: the game reads its
  own scene / menu archives).

## 0.2.1 – 2026-12-06

The AC in missions.

- Fixed: in a mission the player's AC was black with red stripes (its
  textures were garbage), while the same AC in the garage looked right. The
  game paints the mission's AC by drawing its textures on the graphics card and
  reading the result back, and the SDK does not read such results back unless
  told to. The port now turns that on (`readback_resolve = "fast"`) once the
  graphics plugin has loaded. Watched in "Attack on Line Ark": the AC is its
  tan colour; 60 frames a second with "fast", 58 with "full".
- Watched in the same mission: FIELD OF VIEW (the AC is clearly smaller on
  screen at 120 than at 100) and the PERFORMANCE OVERLAY's FPS readout. The
  briefing video, "Accept this mission?", the pause menu, "Abandon the
  mission?" and RETRY / GIVE UP all work.
- Still logged once when a mission starts: `Resolve region is empty` and a
  failed draw (the Armored Core 4 port has the same two lines now and then). No
  effect seen.

## 0.2.0 – 2026-12-06

VIDEO OPTIONS, and the on-screen keyboard.

- New: VIDEO OPTIONS in the System menu, between GAME SETTINGS and QUIT TO
  TITLE. Eleven settings, the same as the Armored Core 4 port's: display mode,
  resolution, aspect ratio, field of view, render scale, anti-aliasing, texture
  filtering, VSync, frame rate, variable refresh and performance overlay. Left
  and right change the highlighted row and the change applies at once; OK
  saves to `acfa.toml`; DEFAULT restores the standard values; B asks before
  leaving if anything was changed; a change that needs a restart offers one.
  Watched with the virtual pad: opening it, moving through the rows, changing
  ASPECT RATIO, FIELD OF VIEW and RENDER SCALE, B with a change (prompt, OK
  leaves and puts the value back), OK (saved: `resolution_scale = 2` was in
  the file), the restart prompt, CANCEL, and OK on it (the game started again), DEFAULT
  (FIELD OF VIEW went from 120 back to GAME DEFAULT).
  Not watched yet: the effect of each setting in a mission, FULLSCREEN and
  WINDOWED, a resolution change.
- How (For Answer's menus are Lua scripts, unlike Armored Core 4's):
  - the layout gets a `@VideoOptionDlg` dialog, made from the GAME SETTINGS
    dialog, and a row frame without the slider track (`acfa_menu_patch.cpp`);
  - the System menu's script gets a handler that opens it and handlers for its
    rows and buttons (`acfa_scripts.cpp`); a copy of `bind\scene.bnd` with that
    script is read in place of the game's;
  - the script asks the port for texts and actions through the game's own
    "get a string" script call with a category of its own, and for yes / no
    answers through a debug call that otherwise returns 0.
- New: name entry (pilot name) uses the port's on-screen keyboard, drawn with
  For Answer's own font (`bind\boot.bnd`, `Font\e1`, three texture pages).
  Watched: it opens, X deletes, A types, START accepts and the game goes on to
  CLIENT SELECT.
- Found on the way: a script put back into `scene.bnd` in a zlib wrapper of
  stored blocks crashes the game when the System menu loads; stored
  uncompressed it loads. A copied dialog must not keep the original's opening
  animation. Developer switch `--acfa_menu_test=N` leaves parts of the menu
  additions out (see `acfa_menu_patch.cpp`).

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
