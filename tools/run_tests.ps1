# Armored Core: For Answer: the one script that runs the tests. Pick the tests with switches (several at once are
# fine); with none, all of them run. It calls the test scripts of tools\ and tests\ one after the other, shows how
# far it is in a small status window (on the screen the game windows are not on, never made the active window),
# and ends with one table: each test's result and time. Results also go to work\run_tests\results.txt, and each
# test's own output to work\run_tests\<test>.txt. The exit code is the number of tests that failed.
#
#   powershell -File tools\run_tests.ps1 [switches]
#     -SelfTest   the suite's own tests, no game (tests\fa_suite_selftest.ps1)
#     -OwnPad     a copy hears its own virtual pad and no other (tools\fa_own_pad_test.ps1)
#     -Menus      the menu suite with the pad (tools\fa_menu_suite.ps1); -Copies 2 shares it between two copies
#     -Online     two copies through ONLINE and the matchmaking server (tools\fa_mp2.ps1 -Online -Join -Ready)
#     -Lan        two copies through SYSTEM LINK on the test LAN adapter (tools\fa_mp2.ps1 -Lan -Join -Ready -Fight)
#     -SameSave   two identical pilots, over SYSTEM LINK and over ONLINE (tools\fa_same_save_test.ps1)
#     -Security   the sealed ONLINE match against others, in the real game through the server (tests\fa_security_test.ps1):
#                 a stranger flooding the host, somebody on the way changing or replaying datagrams, and the server-only path
#     -TestInput  a copy's own mouse and keyboard (--acfa_test_input): it ignores the real ones and takes its own (tests\fa_test_input_check.ps1)
#     -SkipIntro  the game starts at the title with acfa_skip_intro (the run's game copy, by pad), and with the opening movie without it
#                 (tools\fa_skip_intro_off_test.ps1)
#     -Fuzz       damaged online data (no script in the repository yet: listed as skipped)
#     -Tunnel     ONLINE's protocol (tools\test_tunnel.bat)
#     -Https      the HTTPS client (tools\test_https.bat)
#     -Server     the matchmaking server's own tests, from the Armored Core 4 repository beside this one (the server's code is there):
#                 python -I ..\ac4_gh\server\test_server.py, test_relay.py, test_https_keeper.py
#     -All        every one of these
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
#     -ServerName <name>  the matchmaking server for the online tests (default acmp.duckdns.org, over HTTPS)
#     -ShowTotals each test's total, counted as a run counts it before it starts (tools\test_counts.ps1), and stop
#     -List       what would run, and how, and stop          -NoWindow   no status window (the console only)
#     -Demo       no test, no game: the status window with made-up progress for -DemoSeconds (20), to look at
#
# Every game copy these tests start listens to a virtual pad of its own (tools\pads.ps1), plays from copies of the
# saves, writes its own log and is muted. The online tests go through the matchmaking server only.
param([switch]$SelfTest, [switch]$OwnPad, [switch]$TestInput, [switch]$Menus, [switch]$SkipIntro, [switch]$Fuzz, [switch]$Online, [switch]$Lan, [switch]$SameSave, [switch]$Security, [switch]$Tunnel,
      [switch]$Https, [switch]$Server, [switch]$All, [string]$Only = '', [string]$MenuOnly = '', [switch]$MenuRead, [switch]$Full, [switch]$Short, [switch]$Mouse, [switch]$Keyboard,
      [ValidateRange(1, 2)][int]$Copies = 1, [string]$ServerName = 'acmp.duckdns.org', [switch]$List, [switch]$ShowTotals, [switch]$NoWindow, [switch]$Demo, [int]$DemoSeconds = 20)
$root = Split-Path $PSScriptRoot -Parent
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
    'tunnel 0.20' | Set-Content "$dir\times.txt"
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
$byExit = { param($code, $text) if ($code -eq 0) { '' } else { $m = [regex]::Matches($text, '(\d+) checks, (\d+) failed'); "exit code $code$(if ($m.Count) { $l = $m[$m.Count - 1]; " ($($l.Groups[2].Value) of $($l.Groups[1].Value) checks failed)" })" } }   # (the LAST total: a two-copy run passes each copy's own on first)
$bothInLobby = { param($code, $text)
    $why = @()
    if ($text -notmatch 'A: in the lobby') { $why += 'A did not reach the lobby' }
    if ($text -notmatch 'B: in the lobby') { $why += 'B did not reach the lobby' }
    if ($text -notmatch 'both ready') { $why += 'the match was not started' }
    # (and played: both copies in it, to MATCH RESULTS, with one winner)
    if ($text -match '(?m)^MATCH BAD: (.*)$') { $why += $Matches[1].Trim() } elseif ($text -notmatch '(?m)^MATCH OK') { $why += 'the match has no result' }
    $why -join '; ' }
$passLines = { param($code, $text) $f = @($text -split "`n" | Where-Object { $_ -match '^FAIL' }); if ($f.Count) { $f -join '; ' } elseif ($text -match '(?m)^PASS') { '' } else { 'no PASS line' } }
$ac4Root = [IO.Path]::GetFullPath("$root\..\ac4_gh")
$noAc4 = { if (-not (Test-Path "$ac4Root\server\test_server.py")) { "the Armored Core 4 repository is not beside this one ($ac4Root\server)" } }
$menuArgs = @(); if ($Mouse) { $menuArgs += '-Mouse' }; if ($Keyboard) { $menuArgs += '-Keyboard' }; if ($Copies -eq 2) { $menuArgs += '-Copies', '2' }
$tests = @(
    # (Total: how many results the test gives, counted from the test itself before the run starts; Rule: how its results are read
    # as it runs; Row: the status window's row it is shown in. tools\test_counts.ps1, the same in both games)
    @{ Name = 'selftest'; Row = 'Core'; On = $SelfTest; File = 'tests\fa_suite_selftest.ps1'; Args = @(); Pass = $byExit; Rule = 'lines'; Total = { Count-Of 'tests\fa_suite_selftest.ps1' } }
    # (Shared: the test plays on the run's one game copy, started once (Start-Shared), never on a copy of its own)
    # (ownpad: a copy of its own, not the run's shared one: it is the one test with controllers in Windows, kept short and first)
    @{ Name = 'ownpad'; Row = 'Core'; On = $OwnPad; File = 'tools\fa_own_pad_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tools\fa_own_pad_test.ps1' } }
    @{ Name = 'skipintro'; Row = 'Menus'; On = $SkipIntro; File = ''; Args = @(); Pass = $byExit; Game = $true; Shared = $true; Check = { Test-SkipIntro }; Rule = 'state'; Total = { 1 } }
    @{ Name = 'menus'; Row = 'Menus'; On = $Menus; File = 'tools\fa_menu_suite.ps1'; Args = ($menuArgs + '-NoBoot', '-KeepRunning'); Pass = $byExit; Game = $true; Shared = $true; Rule = 'suite'
       # (the suite's own list of the cases this run plays: Short, picked or Full, and the mouse and keyboard groups when asked for)
       Total = { @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\fa_menu_suite.ps1" -List @($script:suitePick) @(if ($Mouse) { '-Mouse' }) @(if ($Keyboard) { '-Keyboard' }) | Where-Object { $_ -match '^\s{4}\S' }).Count } }
    # (after the shared tests: a copy of its own, started without acfa_skip_intro; the shared copy is closed before it)
    @{ Name = 'skipintro-off'; Row = 'Menus'; On = $SkipIntro; File = 'tools\fa_skip_intro_off_test.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tools\fa_skip_intro_off_test.ps1' } }
    # (a copy of its own: its own mouse and keyboard, --acfa_test_input, and a control copy without them)
    @{ Name = 'testinput'; Row = 'Core'; On = $TestInput; File = 'tests\fa_test_input_check.ps1'; Args = @(); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_test_input_check.ps1' } }
    @{ Name = 'online'; Row = 'Multiplayer'; On = $Online; File = 'tools\fa_mp2.ps1'; Args = @('-Online', '-Server', $ServerName, '-Join', '-Ready', '-Fight', '-Result'); Pass = $bothInLobby; Game = $true; Rule = 'state'; Total = { 1 } }
    @{ Name = 'lan'; Row = 'Multiplayer'; On = $Lan; File = 'tools\fa_mp2.ps1'; Args = @('-Lan', '-Join', '-Ready', '-Fight', '-Result'); Pass = $bothInLobby; Game = $true; Rule = 'state'; Total = { 1 }
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.4 -ErrorAction SilentlyContinue)) { 'the test LAN adapter has no 10.250.0.3/.4 (For Answer''s addresses on the AC Test LAN adapter)' } } }
    @{ Name = 'samesave-lan'; Row = 'Multiplayer'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Lan'); Pass = $passLines; Game = $true; Rule = 'state'; Total = { 1 }
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.4 -ErrorAction SilentlyContinue)) { 'the test LAN adapter has no 10.250.0.3/.4' } } }
    @{ Name = 'samesave-online'; Row = 'Multiplayer'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Server', $ServerName); Pass = $passLines; Game = $true; Rule = 'state'; Total = { 1 } }
    @{ Name = 'security-strangers'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'strangers', '-Server', $ServerName); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'strangers') } }
    @{ Name = 'security-damage'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'damage', '-Server', $ServerName); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'damage') } }
    @{ Name = 'security-replay'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'replay', '-Server', $ServerName); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'replay') } }
    @{ Name = 'security-relay'; Row = 'Multiplayer'; On = $Security; File = 'tests\fa_security_test.ps1'; Args = @('-Kind', 'relay', '-Server', $ServerName); Pass = $byExit; Game = $true; Rule = 'lines'; Total = { Count-Of 'tests\fa_security_test.ps1' @('-Kind', 'relay') } }
    @{ Name = 'fuzz'; Row = 'Network code'; On = $Fuzz; File = ''; Args = @(); Pass = $byExit; Rule = 'state'; Total = { 0 }; Skip = { 'no fuzz script in the repository yet (the old runs, work\fa_fuzz_loop.ps1, went by address, which no longer counts)' } }
    @{ Name = 'tunnel'; Row = 'Network code'; On = $Tunnel; File = 'tools\test_tunnel.bat'; Args = @(); Pass = $byExit; Rule = 'lines'; Total = { Count-Of 'tools\test_tunnel.bat' } }
    @{ Name = 'https'; Row = 'Network code'; On = $Https; File = 'tools\test_https.bat'; Args = @(); Pass = $byExit; Rule = 'unittest'; Total = { Count-Of 'tools\test_https.bat' } }
    # (the server's code and tests are in the Armored Core 4 repository, work\ac4_gh beside this one: run there, as its own run_tests.ps1 runs them)
    @{ Name = 'server'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_server.py'; Args = @(); Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_server.py' } }
    @{ Name = 'server-relay'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_relay.py'; Args = @(); Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_relay.py' } }
    @{ Name = 'server-https'; Row = 'Server'; On = $Server; File = '..\ac4_gh\server\test_https_keeper.py'; Args = @(); Pass = $byExit; Skip = $noAc4; Rule = 'unittest'; Total = { Count-Of '..\ac4_gh\server\test_https_keeper.py' } }
)
$picked = $SelfTest -or $OwnPad -or $TestInput -or $Menus -or $SkipIntro -or $Fuzz -or $Online -or $Lan -or $SameSave -or $Security -or $Tunnel -or $Https -or $Server
$run = @($tests | Where-Object { ($All -or -not $picked -or $_.On) -and (-not $Only -or $_.Name -match $Only) })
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
function Command-Of($t) { if ($t.Check) { "(a check of the run's game copy)" } elseif ($t.File -like '*.py') { "python -I $($t.File)" } elseif ($t.File -like '*.bat') { "cmd /c $($t.File) $($t.Args -join ' ')" } elseif ($t.File) { "powershell -File $($t.File) $($t.Args -join ' ')" } else { '(none)' } }
if ($List) { foreach ($t in $run) { '{0,-16} {1}' -f $t.Name, (Command-Of $t) }; if ($script:menuScope) { "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }; return }
if (-not $run.Count) { 'no test picked'; exit 0 }

# --- every test's total, counted before the run starts (tools\test_counts.ps1, the same in both games) ---
# Each test says how many results it gives, without running: a PowerShell test with -Count, a .bat with "count", a Python test
# through tools\count_tests.py (its unittest cases), the menu suite by its list. Written to totals.txt once, before the status window
# opens; nothing changes it during the run. A test that cannot be counted stops the run before anything is started.
. "$PSScriptRoot\test_counts.ps1"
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

# --- the run's one game copy ---------------------------------------------------------------------------------------------
# The tests marked Shared play on ONE copy of the game, started once for the whole run with its own pad (pad 1 of two: pad 2
# is the other pad the own-pad test presses), placed once, booted to the mission menu once. Each of those tests attaches to it
# (NAV_PID / NAV_LOG / NAV_PAD) and starts from wherever the last one left it (goto finds the way). It is started again only if
# it has closed (a crash): that is shown in the NOTE of the test it happened before, and counted. The two-copy tests (ONLINE,
# SYSTEM LINK) start their own two copies with the settings they need; the shared copy is closed before them.
# RUN_TESTS_FAKE_GAME (the self-tests): a stand-in process instead of the game, and a stub instead of each shared test.
$script:launches = 0; $script:sharedPid = 0; $script:bootLog = ''
if ($run | Where-Object { $_.Shared }) { . "$PSScriptRoot\fa_nav.ps1" }
function Start-Shared {
    $script:launches++
    if ($env:RUN_TESTS_FAKE_GAME) {
        $fake = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 600'
        $script:sharedPid = $fake.Id; $env:NAV_PID = "$($fake.Id)"; $env:NAV_PAD = '1'; $script:bootLog = 'at the mission menu'
        Add-Content "$dir\fake_launches.txt" $fake.Id
        return $true
    }
    Nav-PadsStart 2 | Out-Null
    Fa-LaunchTest -Copy 'a' -Pad 1 | Out-Null
    $script:sharedPid = [int]$env:NAV_PID
    $script:bootLog = Fa-PadBoot
    return ($script:bootLog -eq 'at the mission menu')
}
function Test-SharedAlive { [bool]($script:sharedPid -and (Get-Process -Id $script:sharedPid -ErrorAction SilentlyContinue)) }
function Stop-Shared {
    if ($script:sharedPid) { Stop-Process -Id $script:sharedPid -Force -ErrorAction SilentlyContinue; $script:sharedPid = 0 }
    if (-not $env:RUN_TESTS_FAKE_GAME) { Nav-PadsStop }
    Remove-Item Env:NAV_PID, Env:NAV_LOG, Env:NAV_PAD -ErrorAction SilentlyContinue
}
# skipintro: the shared copy is started with acfa_skip_intro: its boot must have reached the mission menu through the title,
# and no movie but the title's own may have been opened before the title.
function Test-SkipIntro {
    if ($env:RUN_TESTS_FAKE_GAME) { return '' }
    if ($script:bootLog -ne 'at the mission menu') { return "the boot did not reach the mission menu: $script:bootLog" }
    $l = @(Get-Content $env:NAV_LOG -ErrorAction SilentlyContinue)
    $title = $l | Select-String 'movie open: .*title_nosound' | Select-Object -First 1
    if (-not $title) { return 'no title movie in the log' }
    $before = @(if ($title.LineNumber -gt 1) { $l[0..($title.LineNumber - 2)] | Where-Object { $_ -match 'movie open:' } })
    if ($before.Count) { return "a movie was opened before the title: $($before[0] -replace '^.*movie open: ', '')" }
    return ''
}

# The virtual pads of this repository's tools (tools\pads.ps1 of For Answer), stopped after each game test of its own copies: a pad
# left connected holds one of Windows' four controller slots, and the next test, or Armored Core 4's, then gets none. fa_mp2.ps1 and
# fa_goto.ps1 leave theirs up on purpose, for driving the copies afterwards; they go here. Armored Core 4's pads are never touched.
function Stop-TestPads {
    foreach ($d in @(Get-ChildItem "$root\work" -Directory -Filter 'pads*' -ErrorAction SilentlyContinue)) { if (Test-Path "$($d.FullName)\slots.txt") { Set-Content "$($d.FullName)\quit" 'quit' } }
    $end = (Get-Date).AddSeconds(5); $mine = "$root\tools\pads.ps1"
    do { $left = @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -and $_.CommandLine.Contains($mine) }); if ($left.Count) { Start-Sleep -Milliseconds 200 } } while ($left.Count -and (Get-Date) -lt $end)
    $left | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}
# --- the status: a file the status window reads (tools\run_tests_status.ps1) ---
$status = "$dir\status.txt"
$clock = [Diagnostics.Stopwatch]::StartNew()
$rows = [ordered]@{}; foreach ($t in $run) { $rows[$t.Name] = @{ State = 'waiting'; Time = ''; Why = '' } }
if ($script:menuScope) { $rows['menus'].Why = "$($script:menuScope.Scope): $($script:menuScope.Why)"; "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }
function Write-Status([string]$now) {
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
if (@($run | Where-Object { $_.Game }).Count -and -not $env:RUN_TESTS_FAKE_GAME) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\raise_clicked.ps1`"", '-RunPid', "$PID" | Out-Null }

foreach ($t in $run) {
    $name = $t.Name
    if ($t.Skip) { $why = & $t.Skip; if ($why) { $rows[$name].State = 'SKIP'; $rows[$name].Why = $why; Write-Status "skipped $name"; "SKIP  $name : $why"; continue } }
    $note = ''
    if ($env:RUN_TESTS_FAKE_CRASH_BEFORE -eq $name -and $env:RUN_TESTS_FAKE_GAME -and $script:sharedPid) { Stop-Process -Id $script:sharedPid -Force; Start-Sleep -Milliseconds 300 }   # (the self-tests: a crash)
    if ($t.Shared) {
        if (-not $script:sharedPid) {
            Write-Status "starting the run's game copy"
            if (-not (Start-Shared)) { "the run's game copy did not boot: $script:bootLog" }
        } elseif (-not (Test-SharedAlive)) {
            $note = "the game had closed: started again (launch $($script:launches + 1)). "
            Write-Status 'the game closed: starting it again'
            if (-not (Start-Shared)) { "the run's game copy did not boot again: $script:bootLog" }
        }

    } elseif ($t.Game -and $script:sharedPid) { Stop-Shared }
    if ($env:RUN_TESTS_FAKE_GAME -and $t.Game -and $t.File) { $t = $t.Clone(); $t.File = 'tests\run_tests_stub.ps1'; $t.Args = @(); $t.Skip = $null }   # (the self-tests: a stub, no game)
    $rows[$name].State = 'running'; Write-Status "running $name"
    "...   $name  ($(Command-Of $t))"
    $log = "$dir\$name.txt"
    $tt = [Diagnostics.Stopwatch]::StartNew()
    if ($t.Check) {   # (a check made here, on the run's game copy)
        $why = (& $t.Check)
        $rows[$name].State = if ($why) { 'FAIL' } else { 'PASS' }
        $rows[$name].Why = ($note + $why).Trim(); $rows[$name].Time = "$([math]::Round($tt.Elapsed.TotalMinutes, 1)) min"
        Write-Status "finished $name"; '{0,-5} {1}{2}' -f $rows[$name].State, $name, $(if ($rows[$name].Why) { " : $($rows[$name].Why)" }); continue
    }
    $p = $null
    try {
    if ($t.File -like '*.py') {   # (in the Armored Core 4 repository's folder, as there)
        $p = Start-Process python -PassThru -WindowStyle Hidden -WorkingDirectory $ac4Root -RedirectStandardOutput $log -RedirectStandardError "$log.err" -ArgumentList '-I', "`"$([IO.Path]::GetFullPath("$root\$($t.File)"))`""
    } elseif ($t.File -like '*.bat') {
        $p = Start-Process cmd -PassThru -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$log.err" -ArgumentList (@('/c', "`"$root\$($t.File)`"") + @($t.Args | Where-Object { $_ }))
    } else {
        $p = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput $log -RedirectStandardError "$log.err" -ArgumentList (@('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\$($t.File)`"") + $t.Args)
    }
    } catch { $p = $null; "$_" | Set-Content "$log.err" }
    if (-not $p) {   # (it did not start: a failure, never a pass)
        $rows[$name].State = 'FAIL'; $rows[$name].Why = "did not start: $(Get-Content "$log.err" -ErrorAction SilentlyContinue | Select-Object -First 1)"; $rows[$name].Time = '0 min'
        Write-Status "finished $name"; "FAIL  $name : $($rows[$name].Why)"; continue
    }
    $null = $p.Handle   # (without this, Windows PowerShell 5.1 forgets the exit code of a process started with -RedirectStandardOutput)
    while (-not $p.HasExited) {
        Start-Sleep -Seconds 1
        $last = Get-Content $log -Tail 1 -ErrorAction SilentlyContinue
        Write-Status "running $name ($([math]::Round($tt.Elapsed.TotalMinutes, 1)) min): $last"
    }
    $p.WaitForExit()
    # (a case that restarted the game on purpose, an option kept after a restart: the run's copy is now that one)
    if ($t.Shared -and (Test-Path "$dir\shared_pid.txt")) { $script:sharedPid = [int](Get-Content "$dir\shared_pid.txt" | Select-Object -First 1); $env:NAV_PID = "$script:sharedPid"; Remove-Item "$dir\shared_pid.txt" }
    # (a game test leaves no copy behind: the test copies, each started with its own pad, are closed; no other game is touched)
    # (the shared copy stays up for the next test)
    if ($t.Game -and -not $t.Shared) { Get-CimInstance Win32_Process -Filter "Name='acfa.exe'" | Where-Object { $_.CommandLine -match '--acfa_test_pad=\d' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue } }
    if ($t.Game -and -not $t.Shared -and -not $env:RUN_TESTS_FAKE_GAME) { Stop-TestPads }   # (nor any pad of its own)
    $text = (@(Get-Content $log -ErrorAction SilentlyContinue) + @(Get-Content "$log.err" -ErrorAction SilentlyContinue)) -join "`n"
    $why = & $t.Pass $p.ExitCode $text
    # (its results must come to exactly the total counted before the run: one more or fewer is a failure of its own, so a total that is
    # wrong, or a test that stopped part way, never passes unseen)
    $c = Get-Counts $dir $name $script:totals[$name].Rule $(if ($why) { 'FAIL' } else { 'PASS' })
    # (not for a stand-in of the self-tests, RUN_TESTS_FAKE_GAME: tests\run_tests_stub.ps1 plays no case and gives no result)
    if ($env:RUN_TESTS_FAKE_GAME -and $t.File -eq 'tests\run_tests_stub.ps1') { $c.Done = $script:totals[$name].Total }
    if ($c.Done -ne $script:totals[$name].Total) { $why = ("$why; $($c.Done) results, $($script:totals[$name].Total) counted before the run").TrimStart('; ') }
    $rows[$name].State = if ($why) { 'FAIL' } else { 'PASS' }
    # (what the test got past without failing: presses sent again, late answers and stalls, each a line of its own in the test's output)
    $rt = [regex]::Matches($text, '(?m)^\s*RETRY\s').Count; $sl = [regex]::Matches($text, '(?m)^\s*SLOW\s').Count
    $script:retries += $rt; $script:slow += $sl; $rows[$name].Notes = "$rt retries, $sl slow"
    $rows[$name].Why = ($note + $(if ($rt + $sl) { "$rt retries, $sl slow answers. " }) + $why).Trim()
    $rows[$name].Time = "$([math]::Round($tt.Elapsed.TotalMinutes, 1)) min"
    if ($name -eq 'menus' -and $script:menuScope) {   # (which suite, and why; a Full run is recorded with its result for the 7-day rule)
        $rows[$name].Why = ("$($script:menuScope.Scope) suite ($($script:menuScope.Why)). " + $rows[$name].Why).Trim()
        if ($script:menuScope.Scope -eq 'Full') { Add-FullRun $script:fullRuns $rows[$name].State "$(& git -C $root rev-parse --short HEAD 2>$null)" $script:menuScope.Why }
    }
    Write-Status "finished $name"
    # (each test's time, for the status window's estimate of the time left in the next runs)
    $tm = @{}; foreach ($l in @(Get-Content "$dir\times.txt" -ErrorAction SilentlyContinue)) { $q = $l -split '\s+'; if ($q.Count -ge 2) { $tm[$q[0]] = $q[1] } }
    $tm[$name] = '{0:0.00}' -f $tt.Elapsed.TotalMinutes; $tm.Keys | Sort-Object | ForEach-Object { "$_ $($tm[$_])" } | Set-Content "$dir\times.txt"
    '{0,-5} {1} ({2}){3}' -f $rows[$name].State, $name, $rows[$name].Time, $(if ($why) { " : $why" })
}
if ($script:sharedPid) { Stop-Shared }
$table = @('', 'test             result     time  why', '---------------- -------- -------  ---')
foreach ($k in $rows.Keys) { $table += '{0,-16} {1,-8} {2,7}  {3}' -f $k, $rows[$k].State, $rows[$k].Time, $rows[$k].Why }
$failed = @($rows.Values | Where-Object State -eq 'FAIL').Count
if ($script:menuScope) { $table += '', "menu suite: $($script:menuScope.Scope) ($($script:menuScope.Why))" }
$noted = @(foreach ($t in $run) { $f = "$dir\$($t.Name).txt"; if ($rows[$t.Name].Notes -and $rows[$t.Name].Notes -ne '0 retries, 0 slow') { "$($t.Name):"; Get-Content $f -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\s*(RETRY|SLOW)\s' } } })
$table += '', "retries: $script:retries, slow answers: $script:slow$(if ($noted.Count) { ' (each one in notes.txt)' })"
Set-Content "$dir\notes.txt" $noted
$table += '', "launches of the run's game copy: $script:launches", "$(@($rows.Values | Where-Object State -eq 'PASS').Count) passed, $failed failed, $(@($rows.Values | Where-Object State -eq 'SKIP').Count) skipped, $([math]::Round($clock.Elapsed.TotalMinutes, 1)) min$(if ($run | Where-Object { $_.Name -match 'online' }) { "; online tests against $ServerName" })"
$table
$table | Set-Content "$dir\results.txt"
Write-Status 'done'
exit $failed
