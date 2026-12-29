# Armored Core: For Answer: the one script that runs the tests. Pick the tests with switches (several at once are
# fine); with none, all of them run. It puts them in the test queue both games share (X360 decomp\tools\test_master.ps1), which plays
# up to four game copies at once; shows how far it is in a small status window (never made the active window),
# and ends with one table: each test's result and time. Results also go to work\run_tests\results.txt, and each
# test's own output to work\run_tests\<test>.txt. The exit code is the number of tests that failed.
#
#   powershell -File tools\run_tests.ps1 [switches]
#     -SelfTest   the suite's own tests, no game (tests\fa_suite_selftest.ps1)
#     -Documents  every setting, key and menu name in acfa\PLAYING.md is really there: looked up in the port's source and the game's files,
#                 no game started (tests\playing_test.py)
#     -OwnPad     a copy hears its own virtual pad and no other (tools\fa_own_pad_test.ps1)
#     -Menus      the menu suite with the pad (tools\fa_menu_suite.ps1); its groups are shared by as many copies as there are free spots
#     -Online     two copies through ONLINE and the matchmaking server (tools\fa_mp2.ps1 -Online -Join -Ready; once by CUSTOM MATCH and once by QUICK MATCH)
#     -Lan        two copies through SYSTEM LINK on the test LAN adapter (tools\fa_mp2.ps1 -Lan -Join -Ready -Fight)
#     -LinkTypes  SYSTEM LINK's match types and rules, four copies on the test LAN adapter: TEAM MATCH with ALL ENEMIES and with LEADER, BATTLE ROYALE, each in
#                 SURVIVAL and RESPAWNING, the last with LIMITED BULLETS (tests\fa_link_types_test.ps1, once for each -Kind): all four window spots
#     -SameSave   two identical pilots, over SYSTEM LINK and over ONLINE (tools\fa_same_save_test.ps1)
#     -Security   the sealed ONLINE match against others, in the real game through the server (tests\fa_security_test.ps1):
#                 a stranger flooding the host, somebody on the way changing or replaying datagrams, and the server-only path
#     -TestInput  a copy's own mouse and keyboard (--acfa_test_input): it ignores the real ones and takes its own (tests\fa_test_input_check.ps1)
#     -SkipIntro  the game starts at the title with acfa_skip_intro (tools\fa_skip_intro_on_test.ps1), and with the opening movie without it
#                 (tools\fa_skip_intro_off_test.ps1)
#     -Startup    a first start with a bad network: it is not held up, and each download is given up after 5 s (tests\fa_startup_test.ps1)
#     -DefaultServer  the server for everybody is on every ONLINE form and in LEADERBOARDS until the player names or picks another, which is
#                 kept (tests\fa_default_server_test.ps1)
#     -Regulation  regulations 1.30 and 1.40: from a console's regulation save, installed, chosen, kept, used (tests\fa_regulation_test.ps1); and downloaded
#                 from archive.org when they are not there, with a bad network, a wrong file and the real one (tests\fa_regulation_download_test.ps1)
#     -Split      SPLIT-SCREEN with two controllers: each player's own saves, schematics and paint data (tests\fa_split_test.ps1)
#     -NewGame    a NEW GAME alone, with the pad: its settings, the training, a name, the first mission won, saved, started again (tests\fa_new_game_test.ps1)
#     -MousePlay  whole paths with the mouse alone: a NEW GAME to its first mission's report, saved, loaded and deleted (tests\fa_new_game_mouse_test.ps1);
#                 PARTNERSHIP through the server, a mission won in it (tests\fa_coop_mouse_test.ps1); a SPLIT-SCREEN match to MATCH RESULTS and
#                 the next one (tests\fa_split_results_test.ps1)
#     -ConsoleSaves  an Xbox 360's own saves put in with tools\fa_console_save.py and played (tests\fa_console_saves_test.ps1; skipped without
#                 GAMEDAT0000, ASSMBLY0000 and PAINT0000 in X360 decomp\downloads\fa_console_saves)
#     -Video      FRAME RATE and ASPECT RATIO in the menus, a movie and a mission: the rate, the game's time against the clock, the picture's shape (tests\fa_video_test.ps1)
#     -PlayerData PAINT and DESIGN for a pilot without data, no storage device anywhere, and IMPORT DATA from Armored Core 4 (tests\fa_player_data_test.ps1)
#     -Language   the game in French and in Spanish, with the port's own pages (tests\fa_language_test.ps1)
#     -PilotPage  a pilot's page in LEADERBOARDS, every number against the server's (tests\fa_pilot_page_test.ps1)
#     -Rooms      ONLINE's rooms, two copies through the server: the search's conditions, versus and partnership rooms apart, a full room off the list; the
#                 lobby's RULES, a schematic traded, KICK OUT; whom PARTNERSHIP does not let in: no mission finished, not this mission, another
#                 regulation (tests\fa_rooms_test.ps1)
#     -ByAddress  SYSTEM LINK with the other copy's address typed on NETWORK, and the pilots' names in its lobby (tests\fa_by_address_test.ps1)
#     -FastFight  an ONLINE match, one copy at FRAME RATE 90, the other at 60 (tests\fa_fast_fight_test.ps1)
#     -Rematch    two ONLINE matches one after the other in the same room, each counted by the server (tests\fa_rematch_test.ps1)
#     -SavePlace  the player's files without a folder given: in Saved Games, a folder of the test standing in for it (tests\fa_save_place_test.ps1)
#     -CleanBuild the port built from a clean folder by the README's steps, as a release, and played into a mission (tests\fa_clean_build_test.ps1).
#                 Only when asked for by name: it builds everything, on all processors
#     -MorePlayers  three copies, and four, ONLINE through the server in a room of that many PLAYERS (tests\fa_more_players_test.ps1): all four window spots
#     -NewHost    four copies ONLINE through the server: the host leaves the lobby, and the next one is closed in the fight; each time the player with
#                 the best ping to the server is the new host, and the others stay together (tests\fa_new_host_test.ps1): all four window spots
#     -Ranked     RANKED MATCH through the server, 1 VS 1 and 4 PILOTS, to its leaderboard and the pilots' statistics; the same between
#                 two players on one address, which is not rated; four matches against the same opponent, which give fewer points; and a PRIVATE room with its password (tests\fa_ranked_test.ps1)
#     -Messages   what ONLINE tells the players about finding a room: a room that cannot be listed, and INVITE (tests\fa_ranked_test.ps1 -Kind messages);
#                 INVITE in PARTNERSHIP's lobby (tools\fa_mp2.ps1 -Coop -Invite)
#     -Coop       co-op (PARTNERSHIP) through the server: a mission won, one lost and the partner gone in the next, the connection broken off, and a
#                 story mission won with a partner; and a PRIVATE room with its password (tests\fa_coop_test.ps1)
#     -MouseMatch a whole ONLINE match with the mouse alone: the list of rooms, RULES, MEMBERS and TRADE, READY, MATCH RESULTS (tests\fa_mouse_match_test.ps1)
#     -Voice      voice chat with two copies and made-up voices: the lobby, microphone OFF, a match, a co-op mission, and none over SYSTEM LINK (tests\fa_voice_test.ps1 -Kind)
#     -Fuzz       damaged online data, from the inside: two copies of the test's own build (tools\fuzz_build.ps1, never the one for
#                 playing) through ONLINE and the matchmaking server, B damaging what it receives, 3 matches (tests\fa_fuzz_test.ps1)
#     -Cheats     cheating in a match is seen: two copies of the test's own build through ONLINE and the matchmaking server, one of them
#                 cheating, a match for each cheat in one room (tests\fa_cheat_test.ps1; -Cheat ap,speed: only these); and the judging alone, without the game (tools\test_watch.bat)
#     -Tunnel     ONLINE's protocol (tools\test_tunnel.bat)
#     -Https      the HTTPS client (tools\test_https.bat)
#     -Server     the matchmaking server's own tests, from the Armored Core 4 repository beside this one (the server's code is there):
#                 python -I ..\ac4_gh\server\test_server.py, test_relay.py, test_https_keeper.py
#     -All        every one of these but -CleanBuild
#     -Copies <1-4>  at most so many copies for the menu suite (4: as many as there are free spots)
#     -MenuOnly <regex>  of the menu suite, only the groups / cases whose name matches (the suite's -Only)
#     -MenuRead   the menu suite's reading pass instead of its cases (tests\fa_menu_read.ps1): it checks nothing, it reads each
#                 screen's rows, pages and values from the game, for the map and the extremes' cases
#     -Full       the whole menu suite. Without it -Menus plays the short suite, unless this branch changes menu files vs main,
#                 no Full run has passed in 7 days, or the mouse / keyboard groups are asked for (tools\menu_scope.ps1 says
#                 exactly when); the output, the status window and results.txt say Short or Full and why
#     -Short      the short menu suite, whatever the automatic pick above says (not with -Full)
#     -Only <regex>   of the tests picked, only those whose name matches
#     -Mouse, -Keyboard   the menu suite's mouse / keyboard groups too (off unless asked for). They use each copy's own mouse and
#                 keyboard: the real ones are never moved or pressed
#     -GameArgs '<options>'  options for each copy of -MorePlayers and -Garage, as '--name=value --name=value'; a set for each copy with | between
#     -ServerName <name>  the matchmaking server for the online tests (default acmp.duckdns.org, over HTTPS)
#     -ShowTotals each test's total, counted as a run counts it before it starts (tools\test_counts.ps1), and stop
#     -List       what would run, and how, and stop          -NoWindow   no status window (the console only)
#     -Demo       no test, no game: the status window with made-up progress for -DemoSeconds (20), to look at
#
# Every game copy these tests start listens to a virtual pad of its own (tools\pads.ps1), plays from copies of the
# saves, writes its own log and is muted. The online tests go through the matchmaking server only.
param([switch]$SelfTest, [switch]$Documents, [switch]$OwnPad, [switch]$TestInput, [switch]$Menus, [switch]$SkipIntro, [switch]$Startup, [switch]$DefaultServer, [switch]$Regulation, [switch]$Split, [switch]$NewGame, [switch]$MousePlay, [switch]$ConsoleSaves, [switch]$Video, [switch]$PlayerData, [switch]$Language, [switch]$PilotPage, [switch]$Rooms, [switch]$ByAddress, [switch]$FastFight, [switch]$Rematch, [switch]$SavePlace, [switch]$CleanBuild, [switch]$MorePlayers, [switch]$NewHost, [switch]$Ranked, [switch]$Messages, [switch]$Coop, [switch]$MouseMatch, [switch]$Voice, [switch]$Fuzz, [switch]$Cheats, [switch]$Online, [switch]$Lan, [switch]$LinkTypes, [switch]$SameSave, [switch]$Security, [switch]$Tunnel,
      [switch]$Https, [switch]$Server, [switch]$All, [string]$Only = '', [string]$Cheat = '', [string]$MenuOnly = '', [switch]$MenuRead, [switch]$Full, [switch]$Short, [switch]$Mouse, [switch]$Keyboard,
      [ValidateRange(1, 4)][int]$Copies = 4, [string]$ServerName = 'acmp.duckdns.org', [string]$GameArgs = '', [switch]$Garage, [switch]$List, [switch]$ShowTotals, [switch]$NoWindow, [switch]$Demo, [int]$DemoSeconds = 20)
$root = Split-Path $PSScriptRoot -Parent
$env:NAV_GAME_ARGS = $GameArgs   # (the queue hands NAV_ settings on to each test: tools\nav.ps1 Nav-GameArgs)
# (every game copy a test starts, here or in a script started from here, inherits these: SDL does not make its window the active one when it
# is shown or raised, so a test copy never takes the focus from the person's window. 2026-12-17: a copy did, on opening)
$env:SDL_WINDOW_ACTIVATE_WHEN_SHOWN = '0'
$env:SDL_WINDOW_ACTIVATE_WHEN_RAISED = '0'
$dir = if ($env:RUN_TESTS_DIR) { $env:RUN_TESTS_DIR } else { "$root\work\run_tests" }   # (RUN_TESTS_DIR: the self-tests' runs, beside a real one)
New-Item -ItemType Directory -Force $dir | Out-Null

# -Demo: no test and no game: the status window, with made-up progress, for a person to look at (and the self-tests).
if ($Demo) {
    $dir = if ($env:RUN_TESTS_DIR) { $env:RUN_TESTS_DIR } else { "$root\work\run_tests_demo" }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $st = "$dir\status.txt"; $mt = "$dir\menus.txt"
    @('param([switch]$List)', '"[pretend group 1]"', '1..30 | % { "    case $_" }', '"[pretend group 2]"', '1..30 | % { "    case $_" }') | Set-Content "$dir\suite.ps1"
    @{ Time = "$(Get-Date -Format o)"; Minutes = 1.2; Unknown = @(); Tests = @{ menus = 1.0 } } | ConvertTo-Json | Set-Content "$dir\left.txt"
    Set-Content $mt ''
    $show = { param($n, $state)
        $fmt = '{0,-16} {1,-8} {2,7}  {3}'
        $rows = @(($fmt -f 'selftest', 'PASS', '0.3 min', ''), ($fmt -f 'ownpad', 'FAIL', '0.6 min', '6 cases failed: CONTROL OPTIONS rows'),
                  ($fmt -f 'lan', 'SKIP', '', 'skipped: no LAN adapter'), ($fmt -f 'https', 'FAIL', '0.2 min', 'exit code 1 (0 of 24 checks failed) and a long note that goes on past the edge of the window'),
                  ($fmt -f 'menus', $state, '', ''), ($fmt -f 'tunnel', 'waiting', '', ''))
        @('Demo', "running menus ($([math]::Round($n / 60.0, 1)) min): demo", "passed 1   failed 2   of 6   elapsed 0:$('{0:00}' -f [math]::Min(59, $n + 18))", '') + $rows | Set-Content $st }
    & $show 0 'running'
    $title = if ($root -match 'fa_online') { 'For Answer tests' } else { 'Armored Core 4 tests' }
    $game = if ($root -match 'fa_online') { 'acfa' } else { 'ac4' }
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\run_tests_status.ps1`"", '-StatusFile', "`"$st`"", '-Title', "`"$title`"", '-Suite', "`"$dir\suite.ps1`"", '-Game', $game | Out-Null
    for ($n = 1; $n -le $DemoSeconds; $n++) {
        Start-Sleep -Seconds 1
        Add-Content $mt $(if ($n % 15 -eq 7) { "    FAIL  case $n : pretend failure" } else { "    ok  case $n" })
        if ($n -eq 1) { Add-Content $mt '[pretend group 1]' }
        & $show $n 'running'
    }
    "demo over: the window stays up until it is closed"
    return
}
# --- the tests: name, switch, how it is run, and how its output says it passed ---
# Pass: a script block given the exit code and the output; it returns '' when the test passed, else why not.
$byExit = { param($code, $text) if ($code -eq 0) { '' } else { $m = [regex]::Matches($text, '(\d+) checks, (\d+) failed'); "exit code $code$(if ($m.Count) { " ($(($m | ForEach-Object { [int]$_.Groups[2].Value } | Measure-Object -Sum).Sum) of $(($m | ForEach-Object { [int]$_.Groups[1].Value } | Measure-Object -Sum).Sum) checks failed)" })" } }   # (the menu suite's copies, added up)
$bothInLobby = { param($code, $text)
    $why = @()
    if ($text -notmatch 'A: in the lobby') { $why += 'A did not reach the lobby' }
    if ($text -notmatch 'B: in the lobby') { $why += 'B did not reach the lobby' }
    if ($text -match '(?m)^LIST BAD: (.*)$') { $why += "the list of rooms: $($Matches[1].Trim())" }
    if ($text -notmatch 'both ready') { $why += 'the match was not started' }
    # (and played: both copies in it, to MATCH RESULTS, with one winner)
    if ($text -match '(?m)^MATCH BAD: (.*)$') { $why += $Matches[1].Trim() } elseif ($text -notmatch '(?m)^MATCH OK') { $why += 'the match has no result' }
    $why -join '; ' }
$passLines = { param($code, $text) $f = @($text -split "`n" | Where-Object { $_ -match '^FAIL' }); if ($f.Count) { $f -join '; ' } elseif ($text -match '(?m)^PASS') { '' } else { 'no PASS line' } }
$inviteSays = { param($code, $text)
    $why = @()
    if ($text -match '(?m)^LIST BAD: (.*)$') { $why += "the list of rooms: $($Matches[1].Trim())" }
    if ($text -notmatch [regex]::Escape("A: INVITE says: Friends find this room with CUSTOM MATCH on / $ServerName.")) { $why += 'the host''s INVITE is not as it should be' }
    if ($text -notmatch 'B: INVITE says: Friends find this room with CUSTOM MATCH, / on the server you joined it through\.' -and $text -notmatch 'B: INVITE is not offered') { $why += 'INVITE for who joined is not as it should be' }
    $why -join '; ' }
$ac4Root = [IO.Path]::GetFullPath("$root\..\ac4_gh")
$noAc4 = { if (-not (Test-Path "$ac4Root\server\test_server.py")) { "the Armored Core 4 repository is not beside this one ($ac4Root\server)" } }
$noLan4 = { if (@(1..4 | Where-Object { -not (Get-NetIPAddress -IPAddress "10.250.0.$_" -ErrorAction SilentlyContinue) }).Count) { 'the test LAN adapter does not have all of 10.250.0.1 to .4' } }
$menuArgs = @(); if ($Mouse) { $menuArgs += '-Mouse' }; if ($Keyboard) { $menuArgs += '-Keyboard' }
$tests = @(
    # (Total: how many results the test gives, counted from the test itself before the run starts; Rule: how its results are read
    # as it runs; Row: the status window's row it is shown in. tools\test_counts.ps1, the same in both games)
    @{ Name = 'selftest'; Row = 'Core'; On = $SelfTest; File = 'tests\fa_suite_selftest.ps1'; Args = @(); Pass = $byExit; Rule = 'lines'; Total = { Count-Of 'tests\fa_suite_selftest.ps1' } }
    @{ Name = 'playing'; Row = 'Core'; On = $Documents; File = 'tests\playing_test.py'; Args = @(); Pass = $byExit; Rule = 'unittest'; Total = { Count-Of 'tests\playing_test.py' } }
    # (ownpad: the one test with controllers in Windows, kept short)
    @{ Name = 'ownpad'; Row = 'Core'; On = $OwnPad; File = 'tools\fa_own_pad_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Key = 'real-pads'; Rule = 'lines'; Total = { Count-Of 'tools\fa_own_pad_test.ps1' } }
    @{ Name = 'skipintro'; Row = 'Menus'; On = $SkipIntro; File = 'tools\fa_skip_intro_on_test.ps1'; Args = @(); Pass = $passLines; Game = $true; Rule = 'state'; Total = { 1 } }
    @{ Name = 'menus'; Row = 'Menus'; On = $Menus; File = 'tools\fa_menu_suite.ps1'; Args = $menuArgs; Pass = $byExit; Game = $true; Rule = 'suite'
       # (the suite's own list of the cases this run plays: Short, picked or Full, and the mouse and keyboard groups when asked for)
       Total = { $script:suiteList = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\fa_menu_suite.ps1" -List @($script:suitePick) @(if ($Mouse) { '-Mouse' }) @(if ($Keyboard) { '-Keyboard' })); @($script:suiteList | Where-Object { $_ -match '^\s{4}\S' }).Count } }
    @{ Name = 'skipintro-off'; Row = 'Menus'; On = $SkipIntro; File = 'tools\fa_skip_intro_off_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tools\fa_skip_intro_off_test.ps1' } }
    # (a copy of its own: its own mouse and keyboard, --acfa_test_input, and a control copy without them)
    @{ Name = 'testinput'; Row = 'Core'; On = $TestInput; File = 'tests\fa_test_input_check.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_test_input_check.ps1' } }
    @{ Name = 'startup'; Row = 'Core'; On = $Startup; File = 'tests\fa_startup_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_startup_test.ps1' } }
    @{ Name = 'default-server'; Row = 'Multiplayer'; On = $DefaultServer; File = 'tests\fa_default_server_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_default_server_test.ps1' } }
    @{ Name = 'garage'; Row = 'Menus'; On = $Garage; File = 'tests\fa_garage_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_garage_test.ps1' } }
    @{ Name = 'regulation-download'; Row = 'Core'; On = $Regulation; File = 'tests\fa_regulation_download_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_regulation_download_test.ps1' } }
    @{ Name = 'regulation'; Row = 'Core'; On = $Regulation; File = 'tests\fa_regulation_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_regulation_test.ps1' }
       Skip = { if (-not (Test-Path "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_reg\REGULAT0000")) { 'no regulation save off a console (downloads\fa_reg\REGULAT0000)' } } }
    @{ Name = 'split'; Row = 'Core'; On = $Split; File = 'tests\fa_split_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_split_test.ps1' } }
    @{ Name = 'new-game'; Row = 'Core'; On = $NewGame; File = 'tests\fa_new_game_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_new_game_test.ps1' } }
    @{ Name = 'new-game-mouse'; Row = 'Core'; On = $MousePlay; File = 'tests\fa_new_game_mouse_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_new_game_mouse_test.ps1' } }
    @{ Name = 'split-results'; Row = 'Core'; On = $MousePlay; File = 'tests\fa_split_results_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_split_results_test.ps1' } }
    @{ Name = 'console-saves'; Row = 'Core'; On = $ConsoleSaves; File = 'tests\fa_console_saves_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_console_saves_test.ps1' }
       Skip = { $at = "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_console_saves"; if (@('GAMEDAT0000', 'ASSMBLY0000', 'PAINT0000' | Where-Object { -not (Test-Path "$at\$_") }).Count) { "no console's saves in $at" } } }
    @{ Name = 'video'; Row = 'Core'; On = $Video; File = 'tests\fa_video_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_video_test.ps1' } }
    @{ Name = 'save-place'; Row = 'Core'; On = $SavePlace; File = 'tests\fa_save_place_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_save_place_test.ps1' } }
    @{ Name = 'player-data'; Row = 'Core'; On = $PlayerData; File = 'tests\fa_player_data_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_player_data_test.ps1' }
       Skip = { if (-not (Test-Path "$env:USERPROFILE\Saved Games\Armored Core 4\B13EBABEBABEBABE\465307D6\00000001\ASSMBLY0000\DESDOC.DAT")) { 'no Armored Core 4 schematics to import' } } }
    @{ Name = 'language'; Row = 'Core'; On = $Language; File = 'tests\fa_language_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_language_test.ps1' } }
    @{ Name = 'pilot-page'; Row = 'Core'; On = $PilotPage; File = 'tests\fa_pilot_page_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_pilot_page_test.ps1' } }
    @{ Name = 'cleanbuild'; Row = 'Core'; On = $CleanBuild; Asked = $true; File = 'tests\fa_clean_build_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_clean_build_test.ps1' } }
    @{ Name = 'online'; Row = 'Multiplayer'; On = $Online; File = 'tools\fa_mp2.ps1'; Args = @('-Online', '-Server', $ServerName, '-Type', '-Join', '-Ready', '-Fight', '-Result'); Pass = $bothInLobby; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 } }
    @{ Name = 'quick'; Row = 'Multiplayer'; On = $Online; File = 'tools\fa_mp2.ps1'; Args = @('-Online', '-Quick', '-Server', $ServerName, '-Join', '-Ready', '-Fight', '-Result'); Pass = $bothInLobby; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 } }
    @{ Name = 'online-3'; Row = 'Multiplayer'; On = $MorePlayers; File = 'tests\fa_more_players_test.ps1'; Args = @('-Players', '3', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_more_players_test.ps1' } }
    @{ Name = 'online-4'; Row = 'Multiplayer'; On = $MorePlayers; File = 'tests\fa_more_players_test.ps1'; Args = @('-Players', '4', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_more_players_test.ps1' } }
    @{ Name = 'rooms'; Row = 'Multiplayer'; On = $Rooms; File = 'tests\fa_rooms_test.ps1'; Args = @('-Kind', 'rooms', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rooms_test.ps1' @('-Kind', 'rooms') } }
    @{ Name = 'lobby'; Row = 'Multiplayer'; On = $Rooms; File = 'tests\fa_rooms_test.ps1'; Args = @('-Kind', 'lobby', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rooms_test.ps1' @('-Kind', 'lobby') } }
    @{ Name = 'coop-asks'; Row = 'Multiplayer'; On = $Rooms; File = 'tests\fa_rooms_test.ps1'; Args = @('-Kind', 'coop', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rooms_test.ps1' @('-Kind', 'coop') } }
    @{ Name = 'coop-unfinished'; Row = 'Multiplayer'; On = $Rooms; File = 'tests\fa_rooms_test.ps1'; Args = @('-Kind', 'unfinished', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rooms_test.ps1' @('-Kind', 'unfinished') } }
    @{ Name = 'coop-regulation'; Row = 'Multiplayer'; On = $Rooms; File = 'tests\fa_rooms_test.ps1'; Args = @('-Kind', 'regulation', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rooms_test.ps1' @('-Kind', 'regulation') }
       Skip = { if (-not (Test-Path "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_reg\REGULAT0000")) { 'no regulation save off a console (downloads\fa_reg\REGULAT0000)' } } }
    @{ Name = 'by-address'; Row = 'Multiplayer'; On = $ByAddress; File = 'tests\fa_by_address_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_by_address_test.ps1' } }
    @{ Name = 'fast-fight'; Row = 'Multiplayer'; On = $FastFight; File = 'tests\fa_fast_fight_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_fast_fight_test.ps1' } }
    @{ Name = 'rematch'; Row = 'Multiplayer'; On = $Rematch; File = 'tests\fa_rematch_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_rematch_test.ps1' } }
    @{ Name = 'new-host'; Row = 'Multiplayer'; On = $NewHost; File = 'tests\fa_new_host_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_new_host_test.ps1' } }
    @{ Name = 'ranked'; Row = 'Multiplayer'; On = $Ranked; File = 'tests\fa_ranked_test.ps1'; Args = @('-Kind', 'duel', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_test.ps1' @('-Kind', 'duel') } }
    @{ Name = 'ranked-address'; Row = 'Multiplayer'; On = $Ranked; File = 'tests\fa_ranked_test.ps1'; Args = @('-Kind', 'address', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_test.ps1' @('-Kind', 'address') } }
    @{ Name = 'ranked-points'; Row = 'Multiplayer'; On = $Ranked; File = 'tests\fa_ranked_points_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_points_test.ps1' } }
    @{ Name = 'ranked-4'; Row = 'Multiplayer'; On = $Ranked; File = 'tests\fa_ranked_test.ps1'; Args = @('-Kind', 'four', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_test.ps1' @('-Kind', 'four') } }
    @{ Name = 'private-room'; Row = 'Multiplayer'; On = $Ranked; File = 'tests\fa_ranked_test.ps1'; Args = @('-Kind', 'private', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_test.ps1' @('-Kind', 'private') } }
    @{ Name = 'messages'; Row = 'Multiplayer'; On = $Messages; File = 'tests\fa_ranked_test.ps1'; Args = @('-Kind', 'messages', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_ranked_test.ps1' @('-Kind', 'messages') } }
    @{ Name = 'messages-partner'; Row = 'Multiplayer'; On = $Messages; File = 'tools\fa_mp2.ps1'; Args = @('-Online', '-Server', $ServerName, '-Coop', '-Load', '-Create', '-Join', '-Invite'); Pass = $inviteSays; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 } }
    @{ Name = 'coop-win'; Row = 'Multiplayer'; On = $Coop; File = 'tests\fa_coop_test.ps1'; Args = @('-Kind', 'win', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_test.ps1' @('-Kind', 'win') } }
    @{ Name = 'coop-failure'; Row = 'Multiplayer'; On = $Coop; File = 'tests\fa_coop_test.ps1'; Args = @('-Kind', 'failure', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_test.ps1' @('-Kind', 'failure') } }
    @{ Name = 'coop-lost'; Row = 'Multiplayer'; On = $Coop; File = 'tests\fa_coop_test.ps1'; Args = @('-Kind', 'lost', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_test.ps1' @('-Kind', 'lost') } }
    @{ Name = 'coop-story'; Row = 'Multiplayer'; On = $Coop; File = 'tests\fa_coop_test.ps1'; Args = @('-Kind', 'story', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_test.ps1' @('-Kind', 'story') } }
    @{ Name = 'coop-private'; Row = 'Multiplayer'; On = $Coop; File = 'tests\fa_coop_test.ps1'; Args = @('-Kind', 'private', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_test.ps1' @('-Kind', 'private') } }
    @{ Name = 'coop-mouse'; Row = 'Multiplayer'; On = $MousePlay; File = 'tests\fa_coop_mouse_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_coop_mouse_test.ps1' } }
    @{ Name = 'mouse-match'; Row = 'Multiplayer'; On = $MouseMatch; File = 'tests\fa_mouse_match_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_mouse_match_test.ps1' } }
    @{ Name = 'voice-lobby'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'lobby', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'lobby') } }
    @{ Name = 'voice-off'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'off', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'off') } }
    @{ Name = 'voice-fight'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'fight', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'fight') } }
    @{ Name = 'voice-coop'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'coop', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'coop') } }
    @{ Name = 'voice-link'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'link', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'link') } }
    @{ Name = 'voice-speech'; Row = 'Multiplayer'; On = $Voice; File = 'tests\fa_voice_test.ps1'; Args = @('-Kind', 'speech', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_voice_test.ps1' @('-Kind', 'speech') } }
    @{ Name = 'lan'; Row = 'Multiplayer'; On = $Lan; File = 'tools\fa_mp2.ps1'; Args = @('-Lan', '-Join', '-Ready', '-Fight', '-Result', '-Again'); Pass = $bothInLobby; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 }
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.4 -ErrorAction SilentlyContinue)) { 'the test LAN adapter has no 10.250.0.3/.4 (For Answer''s addresses on the AC Test LAN adapter)' } } }
    @{ Name = 'link-teams'; Row = 'Multiplayer'; On = $LinkTypes; File = 'tests\fa_link_types_test.ps1'; Args = @('-Kind', 'teams'); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Skip = $noLan4; Total = { Count-Of 'tests\fa_link_types_test.ps1' @('-Kind', 'teams') } }
    @{ Name = 'link-leaders'; Row = 'Multiplayer'; On = $LinkTypes; File = 'tests\fa_link_types_test.ps1'; Args = @('-Kind', 'leaders'); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Skip = $noLan4; Total = { Count-Of 'tests\fa_link_types_test.ps1' @('-Kind', 'leaders') } }
    @{ Name = 'link-battle'; Row = 'Multiplayer'; On = $LinkTypes; File = 'tests\fa_link_types_test.ps1'; Args = @('-Kind', 'battle'); Pass = $byExit; Game = $true; Copies = 4; Rule = 'lines'; Skip = $noLan4; Total = { Count-Of 'tests\fa_link_types_test.ps1' @('-Kind', 'battle') } }
    @{ Name = 'samesave-lan'; Row = 'Multiplayer'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Lan'); Pass = $passLines; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 }
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.4 -ErrorAction SilentlyContinue)) { 'the test LAN adapter has no 10.250.0.3/.4' } } }
    @{ Name = 'samesave-online'; Row = 'Multiplayer'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Server', $ServerName); Pass = $passLines; Game = $true; Copies = 2; Rule = 'state'; Total = { 1 } }
    @{ Name = 'security-strangers'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'strangers', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'strangers') } }
    @{ Name = 'security-damage'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'damage', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'damage') } }
    @{ Name = 'security-replay'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'replay', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'replay') } }
    @{ Name = 'security-relay'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'relay', '-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'relay') } }
    # (two copies of the test's own build, tools\fuzz_build.ps1, made or brought up to date first; B damages what it receives)
    @{ Name = 'fuzz'; Row = 'Network code'; On = $Fuzz; File = 'tests\fa_fuzz_test.ps1'; Args = @('-Server', $ServerName); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_fuzz_test.ps1' } }
    @{ Name = 'cheats'; Row = 'Network code'; On = $Cheats; File = 'tests\fa_cheat_test.ps1'; Args = @($(if ($Cheat) { '-Cheats', $Cheat }) + @('-Server', $ServerName)); Pass = $byExit; Game = $true; Copies = 2; Rule = 'lines'; Total = { Count-Of 'tests\fa_cheat_test.ps1' $(if ($Cheat) { '-Cheats', $Cheat } else { @() }) } }
    @{ Name = 'watch'; Row = 'Network code'; On = $Cheats; File = 'tools\test_watch.bat'; Args = @(); Pass = $byExit; Rule = 'lines'; Total = { Count-Of 'tools\test_watch.bat' } }
    @{ Name = 'tunnel'; Row = 'Network code'; On = $Tunnel; File = 'tools\test_tunnel.bat'; Args = @(); Pass = $byExit; Rule = 'lines'; Total = { Count-Of 'tools\test_tunnel.bat' } }
    @{ Name = 'https'; Row = 'Network code'; On = $Https; File = 'tools\test_https.bat'; Args = @(); Pass = $byExit; Rule = 'unittest'; Total = { Count-Of 'tools\test_https.bat' } }
    # (the server's code and tests are in the Armored Core 4 repository, work\ac4_gh beside this one: run there, as its own run_tests.ps1 runs them)
    @{ Name = 'server'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_server.py'; Args = @(); Key = 'server'; Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_server.py' } }
    @{ Name = 'server-relay'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_relay.py'; Args = @(); Key = 'server'; Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_relay.py' } }
    @{ Name = 'server-https'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_https_keeper.py'; Args = @(); Key = 'server'; Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_https_keeper.py' } }
)
$picked = [bool]@($tests | Where-Object { $_.On }).Count   # (from the list itself: a test added to it later cannot be forgotten here, which once ran them all)
$run = @($tests | Where-Object { ($_.On -or (-not $_.Asked -and ($All -or -not $picked))) -and (-not $Only -or $_.Name -match $Only) })
# --- the menu suite: Short or Full (tools\menu_scope.ps1) ---
# The menu code and the menu test files: a branch that changes any of them (vs main) plays the Full suite.
$menuPaths = @('acfa/src/*menu*', 'tests/fa_menu_*.ps1', 'tools/fa_menu_suite.ps1', 'tools/fa_suite_rules.ps1', 'tools/fa_nav.ps1', 'tools/fa_goto.ps1', 'tools/fa_mouse_menu.ps1', 'tools/menu_scope.ps1')
$script:menuScope = $null; $script:fullRuns = "$dir\full_runs.txt"
$menusRun = @($run | Where-Object { $_.Name -eq 'menus' }) | Select-Object -First 1
if ($menusRun) {
    . "$PSScriptRoot\menu_scope.ps1"
    # (RUN_TESTS_CHANGED, RUN_TESTS_NOW: the self-tests' changed files, "a|b" or "-" for none, and time, "yyyy-MM-dd HH:mm:ss")
    $ch = if ($env:RUN_TESTS_CHANGED) { @{ Files = @(($env:RUN_TESTS_CHANGED -split '\|') | Where-Object { $_ -and $_ -ne '-' }); Error = '' } } else { Get-BranchChanges $root }
    $now = if ($env:RUN_TESTS_NOW) { [datetime]::ParseExact($env:RUN_TESTS_NOW, 'yyyy-MM-dd HH:mm:ss', [Globalization.CultureInfo]::InvariantCulture) } else { Get-Date }
    $script:menuScope = Get-MenuScope -FullAsked:$Full -OtherInputs (@(if ($Mouse) { 'mouse' }; if ($Keyboard) { 'keyboard' }) -join ' and ') -Changed $ch.Files -ChangeError $ch.Error -Patterns $menuPaths -Runs @(Read-FullRuns $script:fullRuns) -Now $now
    if ($Short) {   # (-Short: the short suite, asked for: it overrides the automatic pick)
        if ($Full) { throw 'give -Short or -Full, not both' }
        $script:menuScope = @{ Scope = 'Short'; Why = 'asked for with -Short' }
    }
    # (-MenuOnly / -MenuRead: the cases asked for, neither Short nor Full, and never recorded as a Full run)
    $script:suitePick = @()
    if ($MenuRead) { $script:suitePick += '-CasesFile', "$root\tests\fa_menu_read.ps1" }
    if ($MenuOnly) { $script:suitePick += '-Only', $MenuOnly }
    if ($script:suitePick.Count) {
        $script:menuScope = @{ Scope = 'Picked'; Why = (@(if ($MenuRead) { 'the reading pass (-MenuRead)' }; if ($MenuOnly) { "the cases matching '$MenuOnly' (-MenuOnly)" }) -join ', ') }
        $menusRun.Args = @($menusRun.Args) + @($script:suitePick | ForEach-Object { if ($_ -match '[\s|]') { "`"$_`"" } else { $_ } })
    } elseif ($script:menuScope.Scope -eq 'Short') { $script:suitePick = @('-Short'); $menusRun.Args = @($menusRun.Args) + '-Short' }
}
function Command-Of($t) { if ($t.File -like '*.py') { "python -I $($t.File)" } elseif ($t.File -like '*.bat') { "cmd /c $($t.File) $($t.Args -join ' ')" } elseif ($t.File) { "powershell -File $($t.File) $($t.Args -join ' ')" } else { '(none)' } }
if ($List) { foreach ($t in $run) { '{0,-16} {1}' -f $t.Name, (Command-Of $t) }; if ($script:menuScope) { "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }; return }
if (-not $run.Count) { 'no test picked'; exit 0 }
# (a self-test's run, RUN_TESTS_DIR, never opens a game: its game tests are stand-ins, RUN_TESTS_FAKE_GAME, in a queue of its own, or it is
# refused. 2026-12-19 a self-test's run opened four real copies, with no status window)
$pretend = [bool]$env:RUN_TESTS_FAKE_GAME
# (RUN_TESTS_SKIP, a self-test's run only: the tests whose names match it are listed as skipped and nothing of theirs runs; the self-tests
# check with it how a run shows a skipped test)
if ($env:RUN_TESTS_DIR -and $env:RUN_TESTS_SKIP) { foreach ($t in $run) { if ($t.Name -match "^(?:$env:RUN_TESTS_SKIP)$") { $t.Skip = { 'skipped for the self-test (RUN_TESTS_SKIP)' }; $t.Game = $false } } }
if ($env:RUN_TESTS_DIR -and -not $pretend -and -not $ShowTotals -and @($run | Where-Object { $_.Game }).Count) { 'refused: a self-test''s run (RUN_TESTS_DIR) with a game test in it, and no stand-in for the game (RUN_TESTS_FAKE_GAME)'; exit 1 }
if ($pretend -and -not $env:TEST_QUEUE_DIR) { $env:TEST_QUEUE_DIR = "$dir\queue" }

# --- every test's total, counted before the run starts (tools\test_counts.ps1, the same in both games) ---
# Each test says how many results it gives, without running: a PowerShell test with -Count, a .bat with "count", a Python test
# through tools\count_tests.py (its unittest cases), the menu suite by its list. Written to totals.txt once, before the status window
# opens; nothing changes it during the run. A test that cannot be counted stops the run before anything is started.
. "$PSScriptRoot\test_counts.ps1"
. "$PSScriptRoot\keep_logs.ps1"
$queue = "$(Split-Path (Split-Path $root -Parent) -Parent)\tools\test_queue.ps1"
if (-not (Test-Path $queue)) { throw "the shared test queue is not there: $queue (the tests run through X360 decomp\tools\test_master.ps1, above both games repositories)" }
. $queue
function Count-Of([string]$file, [string[]]$more = @()) {
    $f = [IO.Path]::GetFullPath("$root\$file")
    $o = if ($file -like '*.ps1') { & powershell -NoProfile -ExecutionPolicy Bypass -File $f @more -Count }
         elseif ($file -like '*.bat') { & cmd /c "`"$f`" count" }
         else { & python -I "$root\tools\count_tests.py" $f }
    $n = @($o | Where-Object { "$_" -match '^\s*\d+\s*$' } | Select-Object -Last 1)
    if (-not $n.Count) { throw "the total of $file could not be counted (it said: $($o -join ' '))" }
    return [int]$n[0]
}
$script:totals = @{}
foreach ($t in $run) { $script:totals[$t.Name] = @{ Total = [int](& $t.Total); Rule = $t.Rule; Row = $t.Row } }
if ($ShowTotals) { foreach ($t in $run) { '{0,-16} {1}' -f $t.Name, $script:totals[$t.Name].Total }; return }
Write-Totals $dir $script:totals
"totals: $(($run | ForEach-Object { "$($_.Name) $($script:totals[$_.Name].Total)" }) -join ', ')"

# --- the status: a file the status window reads (tools\run_tests_status.ps1) ---
$status = "$dir\status.txt"
$clock = [Diagnostics.Stopwatch]::StartNew()
$rows = [ordered]@{}; foreach ($t in $run) { $rows[$t.Name] = @{ State = 'waiting'; Time = ''; Why = '' } }
if ($script:menuScope) { $rows['menus'].Why = "$($script:menuScope.Scope): $($script:menuScope.Why)"; "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }
function Write-Status([string]$now, [string[]]$copies = @()) {   # ($copies: what each game copy is doing, "<spot><TAB><test><TAB><text>", copies.txt)
    try { Set-Content "$dir\copies.txt" $copies -Encoding UTF8 -ErrorAction Stop } catch { }
    $p = @($rows.Values | Where-Object State -eq 'PASS').Count; $f = @($rows.Values | Where-Object State -eq 'FAIL').Count
    $lines = @("Armored Core: For Answer tests", "$now", "passed $p   failed $f   of $($rows.Count)   elapsed $([math]::Floor($clock.Elapsed.TotalMinutes)):$('{0:00}' -f $clock.Elapsed.Seconds)", '')
    foreach ($k in $rows.Keys) { $lines += '{0,-16} {1,-8} {2,7}  {3}' -f $k, $rows[$k].State, $rows[$k].Time, $rows[$k].Why }
    for ($i = 0; $i -lt 10; $i++) { try { Set-Content "$status.new" $lines -Encoding UTF8 -ErrorAction Stop; Move-Item "$status.new" $status -Force -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 50 } }
}
Write-Status 'starting'
# (one window per status file: a window an earlier run left open, still counting down or following a stopped run, is closed first)
Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -match 'run_tests_status\.ps1' -and $_.CommandLine.Contains("-StatusFile `"$status`"") } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
if (-not $NoWindow) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\run_tests_status.ps1`"", '-StatusFile', "`"$status`"", '-Title', "`"For Answer tests`"", '-Suite', "`"$PSScriptRoot\fa_menu_suite.ps1`"", '-SuiteArgs', "`"$(if ($script:menuScope) { @($script:suitePick) + @(if ($Mouse) { '-Mouse' }) + @(if ($Keyboard) { '-Keyboard' }) -join "`t" })`"", '-Row', '1', '-Game', 'acfa', '-RunPid', "$PID" | Out-Null }

$script:retries = 0; $script:slow = 0
# (a window the person clicks comes to the front also when a test window covers it: tools\raise_clicked.ps1)
if (@($run | Where-Object { $_.Game }).Count -and -not $pretend) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\raise_clicked.ps1`"", '-RunPid', "$PID" | Out-Null }

# --- the run: every test goes into the shared queue (X360 decomp\tools\test_queue.ps1), which For Answer's and Armored Core 4's runs share ---
# The test master (X360 decomp\tools\test_master.ps1, started when none is up) gives each test its window spots, as many at once as fit on
# four, starts it, keeps track of its game copies and their controllers, and closes all it leaves behind. Matches, with two copies side by
# side, go first, two at a time when For Answer has all four spots; the one-copy tests and the menu suite's groups fill the other spots; the
# tests with no game run beside them. The results are read here, as each test ends.
# (Copies = 2: a match. Key: names of what a test needs for itself, "a,b": two tests with a name in common never run at the same time. "~a" is
# shared: those with "~a" run together, but none of them beside one with "a". X360 decomp\tools\test_queue.ps1)
# Two matches at once have saves, logs, addresses, ports and folders of their own (tools\fa_pair.ps1), so only these are kept apart:
#   acfa-match      "~": a match of a branch from before that, whose test has the name alone, runs beside none of these
#   acfa-lan        SYSTEM LINK: one test LAN, on which a game finds every other by broadcast, with two addresses for For Answer
#   acfa-ranked     the server puts together whoever waits for a ranked match; and the test pilots Team1 to 4 and Rival1 to 4
#   acfa-rooms      "~": makes a room others can see. Alone: QUICK MATCH, which enters any room there is; the match and the co-op with the mouse, which click a
#                   row of the list; messages, which takes all the rooms the server lists for one address
#   acfa-fuzzbuild  the test's own build (tools\fuzz_build.ps1), made by the test itself
#   acfa-<test>     its two pilots' folders are the same for every branch
$script:needs = @{ 'lan' = 'acfa-lan'; 'samesave-lan' = 'acfa-lan'; 'voice-link' = 'acfa-lan'; 'by-address' = 'acfa-lan'
    'link-teams' = 'acfa-lan,ac4-lan'; 'link-leaders' = 'acfa-lan,ac4-lan'; 'link-battle' = 'acfa-lan,ac4-lan'   # (they use Armored Core 4's two addresses too)
    'ranked' = 'acfa-ranked'; 'ranked-address' = 'acfa-ranked'; 'ranked-points' = 'acfa-ranked'; 'private-room' = 'acfa-ranked,~acfa-rooms'; 'messages' = 'acfa-ranked,acfa-rooms'
    'quick' = 'acfa-rooms'; 'mouse-match' = 'acfa-rooms'; 'coop-mouse' = 'acfa-rooms'; 'fuzz' = 'acfa-fuzzbuild,~acfa-rooms'; 'cheats' = 'acfa-fuzzbuild,~acfa-rooms'
    'rooms' = 'acfa-rooms-test,~acfa-rooms'; 'lobby' = 'acfa-lobby,~acfa-rooms'; 'coop-asks' = 'acfa-coop-asks,~acfa-rooms'; 'coop-unfinished' = 'acfa-coop-unfinished,~acfa-rooms'; 'coop-regulation' = 'acfa-coop-regulation,~acfa-rooms' }
function Match-Key([string]$Name) { "~acfa-match,$(if ($script:needs[$Name]) { $script:needs[$Name] } else { '~acfa-rooms' })" }
if ($menusRun) { Remove-Item "$root\work\suite_failures.txt", "$dir\menus.txt" -ErrorAction SilentlyContinue }
$queued = [ordered]@{}; $outs = @{}; $script:kept = @(); $script:since = @{}
foreach ($t in @($run | Sort-Object { if ($_.Copies -ge 2) { 0 } else { 1 } }, { [array]::IndexOf($run, $_) })) {
    $name = $t.Name
    if ($t.Skip) { $why = & $t.Skip; if ($why) { $rows[$name].State = 'SKIP'; $rows[$name].Why = $why; Write-Status "skipped $name"; "SKIP  $name : $why"; continue } }
    $log = "$dir\$name.txt"; Remove-Item $log, "$log.err" -ErrorAction SilentlyContinue; $outs[$name] = $log
    $file = [IO.Path]::GetFullPath("$root\$($t.File)"); $cwd = $root
    if ($t.File -like '*.py') { $exe = 'python'; $line = Join-Args @('-I', $file); $cwd = $ac4Root }
    elseif ($t.File -like '*.bat') { $exe = 'cmd'; $line = Join-Args (@('/c', $file) + $t.Args) }
    else { $exe = 'powershell'; $line = Join-Args (@('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $file) + $t.Args) }
    if ($pretend -and $t.Game) {
        $exe = 'powershell'; $line = Join-Args @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "$(Split-Path (Split-Path $queue -Parent) -Parent)\tests\pretend_test.ps1", '-Name', $name, '-Results', $script:totals[$name].Total)
        if ($name -eq 'menus') { Set-Content "$dir\suite_list.txt" $script:suiteList; $line += ' ' + (Join-Args @('-List', "$dir\suite_list.txt")) }
    }
    $need = if (-not $t.Game) { 0 } elseif ($t.Copies -gt 2) { 4 } elseif ($t.Copies -eq 2) { 2 } else { 1 }
    $key = if ($t.Key) { $t.Key } elseif ($need -ge 2) { Match-Key $name } elseif ($need -eq 0) { "acfa-code" } else { '' }
    $order = @(); if ($name -eq 'menus') { $order = @(Get-GroupOrder @($script:suiteList | Where-Object { $_ -match '^\[(.+?)\]' } | ForEach-Object { [void]($_ -match '^\[(.+?)\]'); $Matches[1] }) (Get-GroupTimesFile acfa $script:menuScope.Scope)) }
    # (each test its own pads: no test finds or closes another's game)
    $mine = @{ NAV_PADS_DIR = if ($order.Count) { "$root\work\pads_w{n}" } else { "$root\work\pads_$($name -replace '\W', '')" } }
    # (and its own folder for its copies' logs, which is kept when it fails: tools\keep_logs.ps1. What is in it now is of a run that was stopped)
    $mine.RUN_TESTS_LOGS = "$dir\logs\$name"; Remove-Item -LiteralPath $mine.RUN_TESTS_LOGS -Recurse -Force -ErrorAction SilentlyContinue
    $queued[$name] = Submit-Job -Game acfa -Name $name -Need $need -Exe $exe -CommandLine $line -Cwd $cwd -Out $log -Env $mine -Key $key -Groups $order -Cap $Copies -GroupNames @(if ($order.Count) { $script:suiteList | Where-Object { $_ -match '^\[(.+?)\]' } | ForEach-Object { [void]($_ -match '^\[(.+?)\]'); $Matches[1] } }) -TimesOf $(if ($order.Count) { $script:menuScope.Scope } else { '' })
}
$onStart = { param($name) $script:since[$name] = Get-Date; $rows[$name].State = 'running'; Write-Host "...   $name  ($(Command-Of ($run | Where-Object { $_.Name -eq $name })))" }
$onTick = { param($now, $lines)
    if (-not $now.Count) { Write-Status 'waiting for a free spot' $lines; return }
    $main = if ($now -contains 'menus') { 'menus' } else { $now[0] }
    Write-Status "running $($now -join ',') ($([math]::Round(((Get-Date) - $script:since[$main]).TotalMinutes, 1)) min): $(if ($main -ne 'menus') { @(Read-Shared $outs[$main]) | Select-Object -Last 1 })" $lines }
$onDone = { param($name, $code, $minutes, $stopped)
    $t = $run | Where-Object { $_.Name -eq $name }; $log = "$dir\$name.txt"
    $text = (@(Get-Content $log -ErrorAction SilentlyContinue) + @(Get-Content "$log.err" -ErrorAction SilentlyContinue)) -join "`n"
    $why = (@($stopped; & $t.Pass $code $text) | Where-Object { $_ }) -join '; '
    # (its results must come to exactly the total counted before the run: one more or fewer is a failure of its own, so a total that is
    # wrong, or a test that stopped part way, never passes unseen)
    $c = Get-Counts $dir $name $script:totals[$name].Rule $(if ($why) { 'FAIL' } else { 'PASS' })
    if ($c.Done -ne $script:totals[$name].Total) { $why = ("$why; $($c.Done) results, $($script:totals[$name].Total) counted before the run").TrimStart('; ') }
    $rows[$name].State = if ($why) { 'FAIL' } else { 'PASS' }
    # (what the test got past without failing: presses sent again, groups played again, late answers and stalls, each a line of its own in the test's output)
    $rt = [regex]::Matches($text, '(?m)^\s*RETRY\s').Count; $sl = [regex]::Matches($text, '(?m)^\s*SLOW\s').Count
    $script:retries += $rt; $script:slow += $sl; $rows[$name].Notes = "$rt retries, $sl slow"
    if ($rt + $sl) { $why = "$rt retries, $sl slow answers. $why".Trim() }
    $rows[$name].Why = $why
    $rows[$name].Time = "$([math]::Round($minutes, 1)) min"
    if ($name -eq 'menus' -and $script:menuScope) {   # (which suite, and why; a Full run is recorded with its result for the 7-day rule)
        $rows[$name].Why = ("$($script:menuScope.Scope) suite ($($script:menuScope.Why)). " + $rows[$name].Why).Trim()
        if ($script:menuScope.Scope -eq 'Full') { Add-FullRun $script:fullRuns $rows[$name].State "$(& git -C $root rev-parse --short HEAD 2>$null)" $script:menuScope.Why }
        Save-GroupTimes $log (Get-GroupTimesFile acfa $script:menuScope.Scope)
    }
    try { $k = Close-Logs $dir $name "$dir\logs\$name" $log $rows[$name].State $rows[$name].Why; if ($k) { $script:kept += $k } } catch { $script:kept += "NOT KEPT, ${name}: $_" }
    Write-Status "finished $name"
    # (each test's time, for the time left in the next runs of every branch; the menu suite's is its groups', above)
    if ($name -ne 'menus' -and $null -ne $code) { try { Save-TestTime acfa $name $minutes ($rows[$name].State -eq 'PASS') } catch { } }
    Write-Host ('{0,-5} {1} ({2}){3}' -f $rows[$name].State, $name, $rows[$name].Time, $(if ($why) { " : $why" }))
}
if ($queued.Count) { Start-Master; Wait-Jobs $queued "$dir\menus.txt" $onStart $onDone $onTick $outs }
$table = @('', 'test             result     time  why', '---------------- -------- -------  ---')
foreach ($k in $rows.Keys) { $table += '{0,-16} {1,-8} {2,7}  {3}' -f $k, $rows[$k].State, $rows[$k].Time, $rows[$k].Why }
$failed = @($rows.Values | Where-Object State -eq 'FAIL').Count
if ($script:menuScope) { $table += '', "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }
$noted = @(foreach ($t in $run) { $f = "$dir\$($t.Name).txt"; if ($rows[$t.Name].Notes -and $rows[$t.Name].Notes -ne '0 retries, 0 slow') { "$($t.Name):"; Get-Content $f -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\s*(RETRY|SLOW)\s' } } })
$table += '', "retries: $script:retries, slow answers: $script:slow$(if ($noted.Count) { ' (each one in notes.txt)' })"
Set-Content "$dir\notes.txt" $noted
if ($script:kept.Count) { $table += '', 'logs of the failed tests, kept:'; $table += @($script:kept | ForEach-Object { "  $_" }) }
$table += '', "$(@($rows.Values | Where-Object State -eq 'PASS').Count) passed, $failed failed, $(@($rows.Values | Where-Object State -eq 'SKIP').Count) skipped, $([math]::Round($clock.Elapsed.TotalMinutes, 1)) min$(if ($run | Where-Object { $_.Name -match 'online' }) { "; online tests against $ServerName" })"
$table
$table | Set-Content "$dir\results.txt"
Write-Status 'done'
exit $failed
