# Armored Core: For Answer, ONLINE: the host leaves, and the others stay together under a new one. Four copies on this PC through the real menus and the
# matchmaking server, each with its own controller, folder, pilot (Team1 to 4) and window spot, as in tests\fa_more_players_test.ps1. The copies' pings to the
# server are made different (--acfa_test_ping), so that which of them must be the next host is known: copy 3, then copy 1.
#   In the lobby: copy 1, the host, leaves. Copy 3 must be told that it is the host now, and have a host's menus (KICK OUT and INVITE among the MEMBERS,
#   RULES that can be changed, START), the others not; the server must have the same room under its name; and copy 1 must find it and come back.
#   In the fight: copy 3's game is closed. Copy 1 must be the host, the fight must go on for the three who are left until it is over, and they must be in
#   the lobby together again.
#   Voice chat, each time a new host has taken over (in the lobby, in the fight, and back in the lobby): each player in turn holds the talk button (PUSH TO
#   TALK), and all the others must hear them. A tone of each copy's own stands in for its microphone, which is never opened.
#
#   powershell -File tools\run_tests.ps1 -NewHost        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = 22
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_team$n\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
if ($Worker) {   # --- one copy's way to ONLINE's PLAYER MATCH, all copies at the same time, each in a PowerShell of its own
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; Use-Copy $Worker $CopyPid; Nav-PadConnect
    try {
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
        if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; Start-Sleep -Seconds 6                                                    # "Load game progress?" NO
        Nav-Keys 'right'; Start-Sleep -Milliseconds 400; Nav-Keys 'space'
        if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1
        Go '1B58' @('1B6C', '1B6D', '1B71'); Go '1B6D' @('1B7A', '1B76', '1B77')
        "copy ${Worker}: at PLAYER MATCH"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
$all = 1..4; $id = @{}; $names = @($all | ForEach-Object { "team$_" }); $pings = @{ 1 = 100; 2 = 300; 3 = 50; 4 = 200 }
$work = "$root\work\newhost"; New-Item -ItemType Directory -Force $work | Out-Null
$lobby = '1B8A', '1B94', '1B95', '1B96'
function Lines([int]$n, [int]$From = 0) { @(Get-Content (Log-Of $n) -ErrorAction SilentlyContinue | Select-Object -Skip $From) }
function Wait-In([int]$n, [string]$rx, [int]$Seconds, [int]$From = 0) { $end = (Get-Date).AddSeconds($Seconds); do { $m = Lines $n $From | Select-String -Pattern $rx | Select-Object -Last 1; if ($m) { return $m.Matches[0] }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end -and (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue)); $null }
# What a copy told its player since line $From, the lines of each message joined with " / ".
function Told([int]$n, [int]$From = 0) {
    $m = $null
    foreach ($l in (Lines $n $From)) { if ($l -match 'told the player: (.*)$') { if ($m) { $m }; $m = $Matches[1] } elseif ($m -and $l -notmatch '^\[\d') { $m += " / $l" } elseif ($m) { $m; $m = $null } }
    if ($m) { $m }
}
function Wait-Told([int]$n, [string]$text, [int]$Seconds, [int]$From = 0) { $end = (Get-Date).AddSeconds($Seconds); do { if (@(Told $n $From) -ccontains $text) { return $true }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end); $false }
function Marks { $m = @{}; foreach ($n in $all) { $m[$n] = (Lines $n).Count }; $m }
# The room as the server's list has it now (with a test pilot's key): its line, or nothing.
function On-List { $key = [regex]::Match((Get-Content "$(Fa-TestFolder 'team2')\online_key.txt" -Raw), '[A-Za-z0-9_-]{32}').Value
    try { Invoke-RestMethod -Uri "https://$Server/v1/matches?version=6&game=acfa" -Headers @{ 'X-Key' = $key } -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.id -eq $script:room } } catch { "  asking for the list: $_" | Write-Host } }
function Wait-List([scriptblock]$want, [int]$Seconds = 15) { $end = (Get-Date).AddSeconds($Seconds); do { $o = On-List; if (& $want $o) { break }; Start-Sleep -Seconds 1 } while ((Get-Date) -lt $end); $o }
function Json($o) { "the list has: $($o | ConvertTo-Json -Compress)" }
function Enter-Room([int]$n) {   # CUSTOM MATCH, OK on the conditions, the first room of the list
    Use-Copy $n $id[$n]; Go '1B76'; Fa-Form 'connect' $Server | Write-Host; Start-Sleep -Seconds 5
    Nav-Keys 'up'; Start-Sleep -Milliseconds 500; Go '' @('1BA8') 20; Go ''
    if (-not (Fa-WaitFocus @('1B8A') 45)) { throw "copy ${n}: not in the lobby (highlight on $(Fa-Focus))" }
}
function Clear-Notes([int[]]$who, [int]$Seconds) { foreach ($n in $who) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('0001') $Seconds) { Start-Sleep -Milliseconds 700; Nav-Keys 'space'; Start-Sleep -Milliseconds 900 } } }
function To-Lobby([int]$n) { Use-Copy $n $id[$n]; for ($i = 0; $i -lt 6 -and (Fa-Focus) -notin $lobby; $i++) { Nav-Keys $(if ((Fa-Focus) -eq '0001') { 'space' } else { 'backspace' }); Start-Sleep -Milliseconds 900 }; (Fa-Focus) -in $lobby }
# The buttons MEMBERS offers this copy's player: the highlight walks down through them.
function Members([int]$n) {
    if (-not (To-Lobby $n)) { throw "copy ${n}: not in the lobby (highlight on $(Fa-Focus))" }
    Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15; $seen = @(Fa-Focus)
    for ($i = 0; $i -lt 6; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 500; $seen += Fa-Focus }
    $null = To-Lobby $n; @($seen | Select-Object -Unique)
}
# The address by which the connection knows each copy, and which of them it says hosts next.
function Address-Of([int]$n) { (Lines $n | Select-String -Pattern 'this copy is (100\.\d+\.\d+\.\d+)' | Select-Object -Last 1).Matches[0].Groups[1].Value }
function Next-Of([int]$n) { $m = Lines $n | Select-String -Pattern 'who hosts next: (100\.\d+\.\d+\.\d+)' | Select-Object -Last 1; if ($m) { $m.Matches[0].Groups[1].Value } }
function Wait-Next([int[]]$who, [int]$next, [int]$Seconds) { $a = Address-Of $next; $end = (Get-Date).AddSeconds($Seconds); do { $bad = @($who | Where-Object { (Next-Of $_) -ne $a }); if (-not $bad.Count) { return $true }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $false }
# Each of these players talks in turn: '' when all the others heard each of them, or who did not hear whom.
$tones = @{ 1 = 600; 2 = 800; 3 = 1000; 4 = 1200 }
function Deaf([int[]]$who) {
    $bad = @(foreach ($n in $who) {
        $from = Marks; Nav-PadHold $n '0 0 0 0 0 0 Back' -Seconds 15
        $others = @($who | Where-Object { $_ -ne $n }); $end = (Get-Date).AddSeconds(10)
        do {
            Start-Sleep -Milliseconds 400
            $deaf = @($others | Where-Object { -not @(Lines $_ $from[$_] | Where-Object { $_ -match 'voice: heard level \d+, tone (\d+) Hz' -and [math]::Abs([int]$Matches[1] - $tones[$n]) -le 40 }).Count })
        } while ($deaf.Count -and (Get-Date) -lt $end)
        Nav-PadHold $n '0 0 0 0 0 0'; Start-Sleep -Milliseconds 1500                                # (what is on its way is played before the next one talks)
        foreach ($d in $deaf) { "copy $d did not hear copy $n (it played: $(@(Lines $d $from[$d] | Select-String 'voice: heard level' | Select-Object -Last 2) -join ' | '))" }
    })
    $bad -join '; '
}
function Last-Ap([int]$n) { $m = Lines $n | Select-String -Pattern 'state: match AP((?: -?\d+)+)\s*$' | Select-Object -Last 1; if ($m) { $m.Matches[0].Groups[1].Value.Trim() } }
try {
    Nav-PadsStart 4 | Out-Null
    foreach ($n in $all) {
        $k = "$(Fa-TestFolder "team$n")\online_key.txt"; $kept = "$env:USERPROFILE\ac4_team_online\$n\online_key.txt"
        if (-not (Test-Path $k) -and (Test-Path $kept)) { New-Item -ItemType Directory -Force (Split-Path $k) | Out-Null; Copy-Item $kept $k }
        $p = Fa-LaunchTest -Copy "team$n" -Pad $n -KeepData -GameArgs (@("--acfa_online_name=Team$n", "--acfa_test_ping=$($pings[$n])", '--acfa_log_net=true', '--acfa_log_voice=true', '--acfa_voice_mic=push', "--acfa_voice_test_tone=$($tones[$n])", "--acfa_net_ip=127.0.0.$(3 + $n)") + @(Nav-GameArgs $n))
        $id[$n] = $p.Id
        $at = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ }); if ($at.Count -ge $n) { $keep = $env:TEST_PLACES; $env:TEST_PLACES = $at[$n - 1]; Fa-PlaceTest $p.Id 'B'; $env:TEST_PLACES = $keep }
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\boot$n.txt" | ForEach-Object { "  $_" } }
    if (@($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count) { throw 'not every copy reached PLAYER MATCH' }
    # --- copy 1 makes a room for 4, the others enter ---
    Use-Copy 1 $id[1]
    Go '1B77'; Fa-Form 'host' $Server
    if (-not (Fa-WaitFocus @('1B80', '1BB2') 20)) { throw "no conditions page after the form (highlight on $(Fa-Focus))" }
    $said = ''
    Start-Sleep -Seconds 1; for ($i = 0; $i -lt 8 -and (Fa-Focus) -in '1BB2', '1B80', '1B83'; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
    for ($i = 0; $i -lt 8 -and $said -notmatch '^4 PLAYERS'; $i++) { $from = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 700; $said = "$(@(Lines 1 $from) -match 'state: value ' | Select-Object -First 1)" -replace '^.*state: value \w+ ', '' }
    if ($said -notmatch '^4 PLAYERS') { throw "PLAYERS did not go to 4 ('$said')" }
    Go '1BB2' @('1B8A') 30 'up'
    $listed = Wait-In 1 'server: room listed as (\w+) on' 60; if (-not $listed) { throw 'the room was not listed' }; $script:room = $listed.Groups[1].Value
    foreach ($n in 2, 3, 4) { $null = Wait-List { param($o) $o -and $o.players -eq $n - 1 }; Enter-Room $n; "  copy ${n}: in the lobby" }
    Result 'four players are in the lobby, and all of them know that copy 3, with the best ping to the server, hosts next' (Wait-Next (1..4) 3 30) "next as each copy has it: $(@($all | ForEach-Object { Next-Of $_ }) -join ', '); copy 3 is $(Address-Of 3)"
    $before = Members 3; "  MEMBERS on copy 3 before: $($before -join ', ')"
    # --- the host leaves the lobby ---
    $mark = Marks
    if (-not (To-Lobby 1)) { throw 'copy 1 is not in the lobby' }
    Go '1B94'; $end = (Get-Date).AddSeconds(30)
    while ((Fa-Focus) -notin '1B7A', '1B76', '1B77' -and (Get-Date) -lt $end) { $f = Fa-Focus; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400 }; if ($f -in '0001', '0002', '0006', '0007') { Nav-Keys 'space' }; Start-Sleep -Milliseconds 900 }
    $new = 'The host left. / You are the host now.'
    Result 'the host leaves the lobby: copy 3 is told that it is the host now' (Wait-Told 3 $new 40 $mark[3]) "told: $(@(Told 3 $mark[3]) -join ' | ')"
    Start-Sleep -Seconds 3
    Result 'nobody else is told so' (-not @(2, 4 | Where-Object { @(Told $_ $mark[$_]) -ccontains $new }).Count) "copy 2: $(@(Told 2 $mark[2]) -join ' | '); copy 4: $(@(Told 4 $mark[4]) -join ' | ')"
    $o = Wait-List { param($o) $o -and $o.host_name -eq 'Team3' -and $o.players -eq 3 } 45
    Result 'the server has the same room under the new host, with the three who are left, and offers its free place' ($o -and $o.host_name -eq 'Team3' -and $o.players -eq 3) (Json $o)
    Clear-Notes 2, 3, 4 2
    $still = @(2, 3, 4 | Where-Object { To-Lobby $_ })
    Result 'the three are still in the lobby' ($still.Count -eq 3) "in it: $($still -join ', ')"
    # --- the new host's menus ---
    $m3 = Members 3; $m2 = Members 2; "  MEMBERS: copy 3 $($m3 -join ', '); copy 2 $($m2 -join ', ')"
    Result 'the new host has KICK OUT and INVITE among the MEMBERS, which it did not have before, and another player does not' ('1B8F' -in $m3 -and '1B93' -in $m3 -and '1B8F' -notin $before -and '1B93' -notin $before -and '1B8F' -notin $m2 -and '1B93' -notin $m2) "before: $($before -join ', '); now: $($m3 -join ', '); copy 2: $($m2 -join ', ')"
    Use-Copy 3 $id[3]; $from = (Lines 3).Count; Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15; $ok = Fa-FocusTo '1B93'; if ($ok) { Nav-Keys 'space' }
    Result 'INVITE tells the new host how friends find the room' ($ok -and (Wait-Told 3 "Friends find this room with CUSTOM MATCH on / $Server." 10 $from)) "told: $(@(Told 3 $from) -join ' | ')"
    # --- the one who left comes back, as anybody may ---
    $why = ''; try { Enter-Room 1 } catch { $why = "$_" }
    $end = (Get-Date).AddSeconds(15); do { Start-Sleep -Seconds 1; $o = On-List } while ($o -and (Get-Date) -lt $end)
    Result 'the player who left finds the room again and is in its lobby: the room is full' (-not $why -and -not $o) "$why; $(Json $o)"
    Result 'and hosts next, with the best ping of the others' (Wait-Next (1..4) 1 30) "next as each copy has it: $(@($all | ForEach-Object { Next-Of $_ }) -join ', '); copy 1 is $(Address-Of 1)"
    $deaf = Deaf (1..4); foreach ($n in $all) { $null = To-Lobby $n }
    Result 'voice chat under the new host: each of the four is heard by all the others' (-not $deaf) $deaf
    # --- the new host's RULES and START ---
    $null = To-Lobby 3; $rules = ''
    try {
        Go '1B95' @('1B81') 15
        foreach ($r in @(@('1B7E', 'UNLIMITED', 3), @('1B85', 'DESERT', 20))) {
            if (-not (Fa-FocusTo $r[0])) { throw "RULES: $($r[0]) could not be reached (highlight on $(Fa-Focus))" }
            $from = Fa-LogCount; for ($i = 0; $i -lt $r[2] -and -not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 0.3 $from); $i++) { Nav-Keys 'right'; Start-Sleep -Milliseconds 500 }
            if (-not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 1 $from)) { throw "RULES: $($r[1]) did not come up" }
        }
        Go '1BB4'
        $heard = @(foreach ($n in $all) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('0001') 15) { $n; Start-Sleep -Milliseconds 700; Go '0001' $lobby 15 } })
        if ($heard.Count -ne 4) { throw "told of the new rules: $($heard -join ', ')" }
    } catch { $rules = "$_" }
    Result 'the new host changes the RULES, and all four hear of it' (-not $rules) $rules
    if ($rules) { throw 'no rules' }
    foreach ($n in 1, 2, 4, 3) { Use-Copy $n $id[$n]; Go '1B8A'; Start-Sleep -Milliseconds 500 }
    Use-Copy 3 $id[3]; $end = (Get-Date).AddSeconds(20)
    while ((Get-Date) -lt $end -and -not (Fa-WaitLog 'state: match AP' 1 0)) { $f = Fa-Focus; "  the new host: highlight on $f"; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' } elseif ($f -in '1B9F', '0001') { Nav-Keys 'space' }; Start-Sleep -Seconds 1 }
    $end = (Get-Date).AddSeconds(75)
    do { $pilots = @(foreach ($n in $all) { @("$(Last-Ap $n)" -split ' ' | Where-Object { $_ }).Count }); if (-not @($pilots | Where-Object { $_ -ne 4 }).Count) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end)
    Result 'the new host starts the match, with all four pilots on every copy' (-not @($pilots | Where-Object { $_ -ne 4 }).Count) "pilots seen by each copy: $($pilots -join ', ')"
    if (@($pilots | Where-Object { $_ -ne 4 }).Count) { throw 'no match' }
    Result 'the server knows who plays it' ([bool](Wait-In 3 'server: it knows the 4 pilots of match \d+: 200' 20)) "$(@(Lines 3 | Select-String 'server: ' | Select-Object -Last 3) -join ' | ')"
    # --- the host's game is closed in the fight ---
    $mark = Marks; $id3 = $id[3]; Start-Sleep -Seconds 3
    Stop-Process -Id $id3 -Force; "  copy 3, the host, is closed in the fight"; $left = 1, 2, 4; $closed = Get-Date
    Result 'the host is gone in the fight: copy 1, with the best ping of the others, is told that it is the host now' (Wait-Told 1 $new 60 $mark[1]) "told: $(@(Told 1 $mark[1]) -join ' | '); chosen: $(@(Lines 1 $mark[1] | Select-String 'next host' | Select-Object -Last 4) -join ' | ')"
    "  $([int]((Get-Date) - $closed).TotalSeconds) s after it was closed"
    Result 'nobody else is told so' (-not @(2, 4 | Where-Object { @(Told $_ $mark[$_]) -ccontains $new }).Count) "copy 2: $(@(Told 2 $mark[2]) -join ' | '); copy 4: $(@(Told 4 $mark[4]) -join ' | ')"
    $deaf = Deaf $left
    Result 'voice chat in the fight, after its host is gone: each of the three is heard by the others' (-not $deaf) $deaf
    # (the new host's pilot stands still, so that another one wins: a result that goes to the wrong pilot shows)
    foreach ($n in 2, 4) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$(Log-Of $n)`"", '-Fire', 'A,X', '-First', 'LeftShoulder', '-Alone' | Out-Null }
    # (they are three in the fight as before: shots land, and all three see the same AP. Nothing for 90 s: it is stuck, or over)
    $from = Marks; $over = 'online: match over: pilot (\d+) of (\d+): (win|loss|draw), AP (-?\d+), kills (\d+), deaths (\d+), (\d+) s'; $end = (Get-Date).AddMinutes(7); $quiet = (Get-Date).AddSeconds(90); $seen = ''
    while ((Get-Date) -lt $end -and (Get-Date) -lt $quiet -and @($left | Where-Object { -not (Lines $_ $from[$_] | Select-String -Pattern $over -Quiet) }).Count -and @($left | Where-Object { Get-Process -Id $id[$_] -ErrorAction SilentlyContinue }).Count -eq 3) {
        $now = @($left | ForEach-Object { Last-Ap $_ }) -join ' | '; if ($now -ne $seen) { $seen = $now; $quiet = (Get-Date).AddSeconds(90) }; Start-Sleep -Seconds 1 }
    $res = @(foreach ($n in $left) { $m = Lines $n $from[$n] | Select-String -Pattern $over | Select-Object -Last 1; if ($m) { $g = $m.Matches[0].Groups; "  copy $($n): $($g[3].Value), pilot $($g[1].Value) of $($g[2].Value), AP $($g[4].Value), kills $($g[5].Value), deaths $($g[6].Value), $($g[7].Value) s" | Write-Host; [pscustomobject]@{ Copy = $n; Outcome = $g[3].Value; Ap = [int]$g[4].Value; Kills = [int]$g[5].Value; Deaths = [int]$g[6].Value; Seconds = [int]$g[7].Value; Left = [int]((Last-Ap $n) -split ' +' | Where-Object { $_ -match '^-?\d+$' } | Select-Object -First 1)
        Others = "$(Lines $n $from[$n] | Select-String 'match over: the others: (.*)' | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Groups[1].Value })" } } })
    $alive = @($left | Where-Object { Get-Process -Id $id[$_] -ErrorAction SilentlyContinue })
    Result 'the fight goes on for the three who are left: shots land after the host is gone' (@($left | Where-Object { @(Lines $_ $from[$_] | Select-String 'state: match AP').Count -ge 2 }).Count -eq 3) "last AP: $seen; still running: $($alive -join ', ')"
    $sec = $res.Seconds | Measure-Object -Minimum -Maximum; $won = @($res | Where-Object Outcome -eq 'win').Count; $drew = @($res | Where-Object Outcome -eq 'draw').Count
    # (the winner is the one whose AC was left standing, with the AP it had; the other two were brought down once each, by somebody; and the others' lists say the same)
    $w = @($res | Where-Object Outcome -eq 'win'); $right = $w.Count -eq 1 -and $w[0].Left -gt 0 -and $w[0].Ap -eq $w[0].Left -and $w[0].Kills -ge 1 -and -not $w[0].Deaths -and -not @($res | Where-Object { $_.Outcome -ne 'win' -and ($_.Outcome -ne 'loss' -or $_.Left -gt 0 -or $_.Ap -gt 0 -or $_.Deaths -ne 1 -or $_.Others -notmatch "win $($w[0].Ap)\b") }).Count -and ($res | Measure-Object -Sum Kills).Sum -eq 2
    Result 'and is played to its end on all three, in the same time, with the right winner, kills and deaths, or a draw' ($res.Count -eq 3 -and $sec.Maximum - $sec.Minimum -le 2 -and ($right -or $drew -eq 3)) "$($res.Count) results: $($res.Outcome -join ', '), seconds: $($res.Seconds -join ', '); the lists of the others: $($res.Others -join ' / '); last AP: $seen"
    $said = @(foreach ($n in $left) { Told $n $mark[$n] | Where-Object { $_ -match 'cheating' } | ForEach-Object { "copy ${n}: $_" } })
    Result 'nobody is told of cheating because the host left' (-not $said.Count) ($said -join ' | ')
    # --- back in the lobby together ---
    $end = (Get-Date).AddSeconds(60); $back = @()
    do { $back = @(foreach ($n in $left) { Use-Copy $n $id[$n]; $f = Fa-Focus; if ($f -in $lobby) { $n } else { Nav-Keys 'space'; Start-Sleep -Milliseconds 700 } }) } while ($back.Count -lt 3 -and (Get-Date) -lt $end)
    $o = Wait-List { param($o) $o -and $o.host_name -eq 'Team1' -and $o.players -eq 3 } 45
    Result 'the three are in the lobby together again, and the server offers the room under its new host' ($back.Count -eq 3 -and $o -and $o.host_name -eq 'Team1' -and $o.players -eq 3) "in the lobby: $($back -join ', '); $(Json $o)"
    $deaf = Deaf $left; foreach ($n in $left) { $null = To-Lobby $n }
    Result 'voice chat back in the lobby: each of the three is heard by the others' (-not $deaf) $deaf
    $m1 = Members 1
    Result 'who is the host since the fight has KICK OUT and INVITE' ('1B8F' -in $m1 -and '1B93' -in $m1) "MEMBERS on copy 1: $($m1 -join ', ')"
} catch { "stopped: $_"; foreach ($n in $all) { if ($id[$n] -and (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue)) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "newhost\stuck$n" | Out-Null; "  copy ${n}: highlight on $(Use-Copy $n $id[$n]; Fa-Focus)" } } } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
