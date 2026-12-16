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
#     -SkipIntro  the game starts at the title, by pad (tools\fa_goto.ps1 -To title, acfa_skip_intro)
#     -Fuzz       damaged online data (no script in the repository yet: listed as skipped)
#     -Tunnel     ONLINE's protocol (tools\test_tunnel.bat)
#     -Https      the HTTPS client (tools\test_https.bat)
#     -Server     the matchmaking server's own tests (they are in the Armored Core 4 repository: listed as skipped here)
#     -All        every one of these
#     -Only <regex>   of the tests picked, only those whose name matches
#     -Mouse, -Keyboard   the menu suite's mouse / keyboard groups too (off unless asked for: they move the real mouse,
#                 press real keys)
#     -ServerName <name>  the matchmaking server for the online tests (default acmp.duckdns.org, over HTTPS)
#     -List       what would run, and how, and stop          -NoWindow   no status window (the console only)
#     -Demo       no test, no game: the status window with made-up progress for -DemoSeconds (20), to look at
#
# Every game copy these tests start listens to a virtual pad of its own (tools\pads.ps1), plays from copies of the
# saves, writes its own log and is muted. The online tests go through the matchmaking server only.
param([switch]$SelfTest, [switch]$OwnPad, [switch]$Menus, [switch]$SkipIntro, [switch]$Fuzz, [switch]$Online, [switch]$Lan, [switch]$SameSave, [switch]$Tunnel,
      [switch]$Https, [switch]$Server, [switch]$All, [string]$Only = '', [switch]$Mouse, [switch]$Keyboard,
      [ValidateRange(1, 2)][int]$Copies = 1, [string]$ServerName = 'acmp.duckdns.org', [switch]$List, [switch]$NoWindow, [switch]$Demo, [int]$DemoSeconds = 20)
$root = Split-Path $PSScriptRoot -Parent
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
$byExit = { param($code, $text) if ($code -eq 0) { '' } else { "exit code $code$(if ($text -match '(\d+) checks, (\d+) failed') { " ($($Matches[2]) of $($Matches[1]) checks failed)" })" } }
$bothInLobby = { param($code, $text)
    $why = @()
    if ($text -notmatch 'A: in the lobby') { $why += 'A did not reach the lobby' }
    if ($text -notmatch 'B: in the lobby') { $why += 'B did not reach the lobby' }
    if ($text -notmatch 'both ready') { $why += 'the match was not started' }
    $why -join '; ' }
$passLines = { param($code, $text) $f = @($text -split "`n" | Where-Object { $_ -match '^FAIL' }); if ($f.Count) { $f -join '; ' } elseif ($text -match '(?m)^PASS') { '' } else { 'no PASS line' } }
$menuArgs = @(); if ($Mouse) { $menuArgs += '-Mouse' }; if ($Keyboard) { $menuArgs += '-Keyboard' }; if ($Copies -eq 2) { $menuArgs += '-Copies', '2' }
$tests = @(
    @{ Name = 'selftest'; On = $SelfTest; File = 'tests\fa_suite_selftest.ps1'; Args = @(); Pass = $byExit }
    @{ Name = 'ownpad'; On = $OwnPad; File = 'tools\fa_own_pad_test.ps1'; Args = @(); Pass = $byExit; Game = $true }
    @{ Name = 'menus'; On = $Menus; File = 'tools\fa_menu_suite.ps1'; Args = $menuArgs; Pass = $byExit; Game = $true }
    @{ Name = 'skipintro'; On = $SkipIntro; File = 'tools\fa_goto.ps1'; Args = @('-To', 'title'); Pass = $byExit; Game = $true }
    @{ Name = 'online'; On = $Online; File = 'tools\fa_mp2.ps1'; Args = @('-Online', '-Server', $ServerName, '-Join', '-Ready'); Pass = $bothInLobby; Game = $true }
    @{ Name = 'lan'; On = $Lan; File = 'tools\fa_mp2.ps1'; Args = @('-Lan', '-Join', '-Ready', '-Fight'); Pass = $bothInLobby; Game = $true
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.2 -ErrorAction SilentlyContinue)) { 'the test LAN adapter is not there (tools\test_lan.ps1 of the Armored Core 4 repository adds it)' } } }
    @{ Name = 'samesave-lan'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Lan'); Pass = $passLines; Game = $true
       Skip = { if (-not (Get-NetIPAddress -IPAddress 10.250.0.2 -ErrorAction SilentlyContinue)) { 'the test LAN adapter is not there' } } }
    @{ Name = 'samesave-online'; On = $SameSave; File = 'tools\fa_same_save_test.ps1'; Args = @('-Server', $ServerName); Pass = $passLines; Game = $true }
    @{ Name = 'fuzz'; On = $Fuzz; File = ''; Args = @(); Pass = $byExit; Skip = { 'no fuzz script in the repository yet (the old runs, work\fa_fuzz_loop.ps1, went by address, which no longer counts)' } }
    @{ Name = 'tunnel'; On = $Tunnel; File = 'tools\test_tunnel.bat'; Args = @(); Pass = $byExit }
    @{ Name = 'https'; On = $Https; File = 'tools\test_https.bat'; Args = @(); Pass = $byExit }
    @{ Name = 'server'; On = $Server; File = ''; Args = @(); Pass = $byExit; Skip = { "the matchmaking server's tests are in the Armored Core 4 repository" } }
)
$picked = $SelfTest -or $OwnPad -or $Menus -or $SkipIntro -or $Fuzz -or $Online -or $Lan -or $SameSave -or $Tunnel -or $Https -or $Server
$run = @($tests | Where-Object { ($All -or -not $picked -or $_.On) -and (-not $Only -or $_.Name -match $Only) })
function Command-Of($t) { if ($t.File -like '*.bat') { "cmd /c $($t.File) $($t.Args -join ' ')" } elseif ($t.File) { "powershell -File $($t.File) $($t.Args -join ' ')" } else { '(none)' } }
if ($List) { foreach ($t in $run) { '{0,-16} {1}' -f $t.Name, (Command-Of $t) }; return }
if (-not $run.Count) { 'no test picked'; exit 0 }

# --- the status: a file the status window reads (tools\run_tests_status.ps1) ---
$status = "$dir\status.txt"
$clock = [Diagnostics.Stopwatch]::StartNew()
$rows = [ordered]@{}; foreach ($t in $run) { $rows[$t.Name] = @{ State = 'waiting'; Time = ''; Why = '' } }
function Write-Status([string]$now) {
    $p = @($rows.Values | Where-Object State -eq 'PASS').Count; $f = @($rows.Values | Where-Object State -eq 'FAIL').Count
    $lines = @("Armored Core: For Answer tests", "$now", "passed $p   failed $f   of $($rows.Count)   elapsed $([math]::Floor($clock.Elapsed.TotalMinutes)):$('{0:00}' -f $clock.Elapsed.Seconds)", '')
    foreach ($k in $rows.Keys) { $lines += '{0,-16} {1,-8} {2,7}  {3}' -f $k, $rows[$k].State, $rows[$k].Time, $rows[$k].Why }
    for ($i = 0; $i -lt 10; $i++) { try { Set-Content "$status.new" $lines -Encoding UTF8 -ErrorAction Stop; Move-Item "$status.new" $status -Force -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 50 } }
}
Write-Status 'starting'
if (-not $NoWindow) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\run_tests_status.ps1`"", '-StatusFile', "`"$status`"", '-Title', "`"For Answer tests`"", '-Suite', "`"$PSScriptRoot\fa_menu_suite.ps1`"", '-Row', '1', '-Game', 'acfa' | Out-Null }

foreach ($t in $run) {
    $name = $t.Name
    if ($t.Skip) { $why = & $t.Skip; if ($why) { $rows[$name].State = 'SKIP'; $rows[$name].Why = $why; Write-Status "skipped $name"; "SKIP  $name : $why"; continue } }
    $rows[$name].State = 'running'; Write-Status "running $name"
    "...   $name  ($(Command-Of $t))"
    $log = "$dir\$name.txt"
    $tt = [Diagnostics.Stopwatch]::StartNew()
    $p = $null
    try {
    if ($t.File -like '*.bat') {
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
    # (a game test leaves no copy behind: the test copies, each started with its own pad, are closed; no other game is touched)
    if ($t.Game) { Get-CimInstance Win32_Process -Filter "Name='acfa.exe'" | Where-Object { $_.CommandLine -match '--acfa_test_pad=\d' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue } }
    $text = (@(Get-Content $log -ErrorAction SilentlyContinue) + @(Get-Content "$log.err" -ErrorAction SilentlyContinue)) -join "`n"
    $why = & $t.Pass $p.ExitCode $text
    $rows[$name].State = if ($why) { 'FAIL' } else { 'PASS' }
    $rows[$name].Why = $why
    $rows[$name].Time = "$([math]::Round($tt.Elapsed.TotalMinutes, 1)) min"
    Write-Status "finished $name"
    # (each test's time, for the status window's estimate of the time left in the next runs)
    $tm = @{}; foreach ($l in @(Get-Content "$dir\times.txt" -ErrorAction SilentlyContinue)) { $q = $l -split '\s+'; if ($q.Count -ge 2) { $tm[$q[0]] = $q[1] } }
    $tm[$name] = '{0:0.00}' -f $tt.Elapsed.TotalMinutes; $tm.Keys | Sort-Object | ForEach-Object { "$_ $($tm[$_])" } | Set-Content "$dir\times.txt"
    '{0,-5} {1} ({2}){3}' -f $rows[$name].State, $name, $rows[$name].Time, $(if ($why) { " : $why" })
}
$table = @('', 'test             result     time  why', '---------------- -------- -------  ---')
foreach ($k in $rows.Keys) { $table += '{0,-16} {1,-8} {2,7}  {3}' -f $k, $rows[$k].State, $rows[$k].Time, $rows[$k].Why }
$failed = @($rows.Values | Where-Object State -eq 'FAIL').Count
$table += '', "$(@($rows.Values | Where-Object State -eq 'PASS').Count) passed, $failed failed, $(@($rows.Values | Where-Object State -eq 'SKIP').Count) skipped, $([math]::Round($clock.Elapsed.TotalMinutes, 1)) min$(if ($run | Where-Object { $_.Name -match 'online' }) { "; online tests against $ServerName" })"
$table
$table | Set-Content "$dir\results.txt"
Write-Status 'done'
exit $failed
