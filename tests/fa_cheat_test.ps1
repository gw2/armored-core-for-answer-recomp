# Armored Core: For Answer: cheating in a match is seen, in the real game as players play it. Two copies of the test's own build (tools\fuzz_build.ps1,
# never the one for playing) go through ONLINE and the matchmaking server (tools\fa_mp2.ps1: real menus, a virtual pad each) into a match, a round for
# each cheat: one copy falsifies what it sends of its own match (acfa\src\acfa_cheat_test.cpp, --acfa_cheat), the other plays honestly.
# (The same test as Armored Core 4's.)
#
#   powershell -File tools\run_tests.ps1 -Cheats        (this file is run by it)
#   ... -Cheats ap,speed   only these     ... -Count   prints how many checks it makes, and runs nothing
#
# First the build (1 check). Then each round (6): both in the lobby; the match played to its end on both; the cheat began; the honest copy saw
# that cheat; the cheating copy saw nothing wrong with the honest one (but see below for speed and blade); the server did not count the match, knew whose game it was, and both
# players were told in the lobby. Only the host can send a false result, so A cheats there, and B elsewhere. The honest pilot fires, or, when
# the cheat hides where the cheating AC is, the cheating one, so that the match ends.
# Prints each check and "n checks, n failed" (work\fa_cheat_test.txt); the exit code is the number of failures. Each round's logs are kept
# in work\fa_cheat\<cheat>.
param([string]$Server = 'acmp.duckdns.org', [string[]]$Cheats = @('ap', 'shield', 'speed', 'clock', 'result', 'tuning', 'blade'), [int]$MatchMinutes = 9, [switch]$Count)
$Cheats = @($Cheats | ForEach-Object { $_ -split ',' } | Where-Object { $_ })   # (-File gives a list as one word)
$Declared = 1 + $Cheats.Count * 6
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
$logs = @{ A = "$root\acfa\run.log"; B = "$env:USERPROFILE\acfa_prof_b\b.log" }
$out = "$root\work\fa_cheat_test$(if ($Cheats.Count -eq 1) { "_$Cheats" }).txt"; $keep = "$root\work\fa_cheat"; New-Item -ItemType Directory -Force $keep | Out-Null
$res = @(); $fails = 0
function Asked { [bool](Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq 'Windows Security' }) }   # (a Windows Security question is open: the window itself, the launcher's words do not always tell)
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
function Last([string]$copy, [string]$pattern) { "$(Select-String -LiteralPath $logs[$copy] -Pattern $pattern -ErrorAction SilentlyContinue | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Value })" }
function Stop-Copies { . "$root\tools\fa_nav.ps1"; foreach ($i in @(Get-Content "$root\work\mp2_pids.txt" -ErrorAction SilentlyContinue)) { Get-Process -Id ([int]$i) -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force -ErrorAction SilentlyContinue }; Nav-PadsStop }

"the test's build (tools\fuzz_build.ps1)"
$built = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\fuzz_build.ps1" 2>&1 | ForEach-Object { "$_" }); $code = $LASTEXITCODE
$built | ForEach-Object { "      $_" }
$exe = "$root\acfa\out\build\fuzz\acfa.exe"
$ok = $code -eq 0 -and (Test-Path $exe) -and (Select-String -LiteralPath $exe -SimpleMatch 'testing the cheat detection' -Quiet)
. "$root\tools\test_build.ps1"; if ($ok) { $exe = "$(Test-Build (Split-Path $exe))\acfa.exe" }   # (tests run it from a fixed folder: tools\test_build.ps1)
Check 'the test''s build is made and up to date, with the cheats in it' $ok (($built | Select-Object -Last 3) -join ' | ')

foreach ($cheat in $Cheats) {
    "cheat: $cheat"
    $names = 'both are in the lobby through ONLINE and the server', 'the match is played to its end on both', 'the cheat began', 'the honest copy saw it', 'the cheating copy saw nothing wrong with the honest one',
             'the server did not count the match, knew whose game it was, and both players were told'
    if (-not $ok) { foreach ($n in $names) { Check "${cheat}: $n" $false 'no build, or Windows'' question is still open' }; continue }
    $cheater, $honest = if ($cheat -eq 'result') { 'A', 'B' } else { 'B', 'A' }
    $said = @(); $procs = @()
    try {
        $mp2 = @{ Online = $true; Server = $Server; Join = $true; Ready = $true; Fight = $true; Exe = $exe; "GameArgs$cheater" = @("--acfa_cheat=$cheat"); Shooter = $(if ($cheat -in 'speed', 'blade') { $cheater } else { $honest }) }
        # (a build of its own is a new program to Windows, whose firewall asks about it once: the question is the user's to answer, also one about the other game. The round
        # waits for that, up to 15 minutes, with its copies left up, or the question would go with them, and is then played from its start)
        for ($try = 1; $try -le 4; $try++) {
            $said = @(try { & "$root\tools\fa_mp2.ps1" @mp2 2>&1 | ForEach-Object { "$_" } } catch { "$_" })
            if ($try -eq 4 -or -not (Asked)) { break }
            Write-Host '      Windows'' firewall asks about the test build: waiting for the user''s answer'
            $until = (Get-Date).AddMinutes(15)
            while ((Get-Date) -lt $until -and (Asked)) { Start-Sleep -Seconds 2 }
        }
        if (Asked) { $ok = $false; '      the question is still open: no other cheat is tried' }
        $said | ForEach-Object { "      $_" }
        $procs = @(Get-Content "$root\work\mp2_pids.txt" | ForEach-Object { Get-Process -Id ([int]$_) -ErrorAction SilentlyContinue })
        $other = @($procs | Where-Object { $_.Path -ne $exe }); if ($other.Count) { throw "a copy runs another build, not the test's: $($other[0].Path)" }
        $end = (Get-Date).AddMinutes($MatchMinutes)
        while (($said -match 'both pilots fight') -and (Get-Date) -lt $end -and @($procs | Where-Object { -not $_.HasExited }).Count -eq 2 -and -not ((Last 'A' 'online: match over: \S+ \d+ of') -and (Last 'B' 'online: match over: \S+ \d+ of'))) { Start-Sleep -Seconds 1 }
        if ((Last 'A' 'online: match over: \S+ \d+ of') -and (Last 'B' 'online: match over: \S+ \d+ of')) {
            # (through the results to the lobby, both at once, where the game says why the match does not count)
            $run = foreach ($c in 'A', 'B') { Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$root\work\cheat_$c.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\fa_mp2.ps1`"", '-Phase', 'lobby', '-Copy', $c, '-CopyPid', $procs[[int]($c -eq 'B')].Id, '-Online' }
            $run | Wait-Process
            foreach ($c in 'A', 'B') { Get-Content "$root\work\cheat_$c.txt" -ErrorAction SilentlyContinue | ForEach-Object { "      $_" } }
            $end = (Get-Date).AddSeconds(40)
            while ((Get-Date) -lt $end -and -not ((Last 'A' 'told the player: This match does not count') -and (Last 'B' 'told the player: This match does not count'))) { Start-Sleep -Milliseconds 500 }
        }
    } catch { "      $_"; $said += "$_" }
    Check "${cheat}: $($names[0])" (($said -match '^A: in the lobby').Count -and ($said -match '^B: in the lobby').Count) (($said | Select-Object -Last 2) -join ' | ')
    $over = @{}; foreach ($c in 'A', 'B') { $over[$c] = Last $c 'online: match over: \S+ \d+ of.*$'; if ($over[$c]) { "      ${c}: $($over[$c])" } }
    Check "${cheat}: $($names[1])" ($over.A -and $over.B -and @($procs | Where-Object { -not $_.HasExited }).Count -eq 2) "A: '$($over.A)', B: '$($over.B)', $(@($procs | Where-Object { -not $_.HasExited }).Count) copies running"
    Check "${cheat}: $($names[2])" ([bool](Last $cheater "cheat: '$cheat' (begins|sent)")) "nothing about it in $cheater's log"
    $seen = Last $honest 'watch: the pilot at \d+: .*$'; $back = Last $cheater 'watch: the pilot at \d+: .*$'
    "      $honest saw: $seen"; "      $cheater saw: $back"
    Check "${cheat}: $($names[3])" ($seen -match 'CHEATING \(([^)]*)\)' -and ($Matches[1] -split ', ') -contains $cheat) $seen
    # (speed, blade: that copy lies about where it is, so what it hits on its own screen the honest pilot never felt. "shield" is then what it must see
    # after enough hits, and only that; the server's caught list shows both, and by whom)
    Check "${cheat}: $($names[4])" ($back -match ': nothing wrong: ' -or ($cheat -in 'speed', 'blade' -and $back -match ': CHEATING \(shield\): ')) $back
    $told = @{}; foreach ($c in 'A', 'B') { $told[$c] = Last $c '(result \w+ reported for match|\w+ reported for room|asked again about \w+) .*"caught".*$'; "      ${c}: the server: $($told[$c])" }
    $words = @('A', 'B' | Where-Object { Last $_ 'told the player: This match does not count' })
    Check "${cheat}: $($names[5])" ($told[$cheater] -match '"who": ?"you"' -and $told[$honest] -match '"who": ?"other"' -and $words.Count -eq 2) "told in the lobby: $($words -join ', '); $cheater`: $($told[$cheater]); $honest`: $($told[$honest])"
    $d = "$keep\$cheat"; New-Item -ItemType Directory -Force $d | Out-Null
    foreach ($c in 'A', 'B') { Copy-Item -LiteralPath $logs[$c] "$d\$c.log" -Force -ErrorAction SilentlyContinue }
    Stop-Copies   # (the round's two copies and their pads; the next round starts its own)
}
$res + "$($res.Count) checks, $fails failed" | Set-Content $out
"$($res.Count) checks, $fails failed"
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
