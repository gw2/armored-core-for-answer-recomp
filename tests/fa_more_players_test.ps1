# Armored Core: For Answer, ONLINE with more than two players: three or four copies on this PC through the real menus and the matchmaking server, each with its
# own controller, folder, pilot (Team1 to 4, signed up once and kept: Armored Core 4's test ones, if they are there) and window spot. The first creates a
# room for 4 PLAYERS (the game offers 2, 4 and 8; BATTLE ROYALE, DESERT, unlimited bullets), the others choose it in CUSTOM MATCH's list. The last to come leaves the lobby and comes back. All READY, the host
# starts, and every copy fights (tools\pad_duel.ps1) until the match is over; every copy must tell the same match. The server is asked too:
# how many places the room has and how many are in it, that nobody is offered it once it is full or played, and that it counts the match.
#
#   powershell -File tools\run_tests.ps1 -MorePlayers        (this file is run by it: once with three copies, once with four)
#   ... -Count   prints how many results it gives, and runs nothing
param([ValidateRange(3, 4)][int]$Players = 4, [string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = 14
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_team$n\run.log" }
# Everything pressed from here on goes to copy $n.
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
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }   # (past the logos, the opening movie and PRESS START)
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
. "$root\tools\fa_match_check.ps1"
$Room = 4; $all = 1..$Players; $id = @{}; $names = @($all | ForEach-Object { "team$_" })
$missing = $Players -lt $Room; $rest = if ($missing) { $Players } else { 0 }   # (what the list says with everybody in: how many, or 0, not offered)
$work = "$root\work\team"; New-Item -ItemType Directory -Force $work | Out-Null
# The room as the server's list has it now, for anybody who asks (with a test pilot's key: copy 2's): its line, or nothing.
function On-List { $m = Select-String -LiteralPath (Log-Of 1) -Pattern 'server: room listed as (\w+) on' | Select-Object -Last 1; if (-not $m) { return }
    $key = [regex]::Match((Get-Content "$(Fa-TestFolder 'team2')\online_key.txt" -Raw), '[A-Za-z0-9_-]{32}').Value
    Invoke-RestMethod -Uri "https://$Server/v1/matches?version=5&game=acfa" -Headers @{ 'X-Key' = $key } -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.id -eq $m.Matches[0].Groups[1].Value } }
function Wait-List([int]$want) { $end = (Get-Date).AddSeconds(12); do { $o = On-List; if ($(if ($want) { $o -and $o.players -eq $want } else { -not $o })) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $o }
function Json($o) { "the list has: $($o | ConvertTo-Json -Compress)" }
# CUSTOM MATCH, OK on the conditions, the first room of the list.
function Enter-Room([int]$n) {
    Use-Copy $n $id[$n]; Go '1B76'; Fa-Form 'connect' $Server | Write-Host; Start-Sleep -Seconds 5
    Nav-Keys 'up'; Start-Sleep -Milliseconds 500; Go '' @('1BA8') 20; Go ''
    if (-not (Fa-WaitFocus @('1B8A') 45)) { throw "copy ${n}: not in the lobby (highlight on $(Fa-Focus))" }
}
# "...": OK on every copy that shows a message (0001).
function Clear-Notes([int[]]$who, [int]$Seconds, [switch]$Must) { foreach ($n in $who) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('0001') $Seconds) { Start-Sleep -Milliseconds 700; Go '0001' @('1B8A', '1B95', '1B8F') 15 } elseif ($Must) { throw "copy ${n}: no message about the new rules (highlight on $(Fa-Focus))" } } }
try {
    Nav-PadsStart $Players | Out-Null
    foreach ($n in $all) {
        # (a pilot belongs to the server, not to a game: the same four serve both games' tests)
        $k = "$(Fa-TestFolder "team$n")\online_key.txt"; $kept = "$env:USERPROFILE\ac4_team_online\$n\online_key.txt"
        if (-not (Test-Path $k) -and (Test-Path $kept)) { New-Item -ItemType Directory -Force (Split-Path $k) | Out-Null; Copy-Item $kept $k }
        $p = Fa-LaunchTest -Copy "team$n" -Pad $n -KeepData -GameArgs (@("--acfa_online_name=Team$n", '--acfa_log_net=true', "--acfa_net_ip=127.0.0.$(3 + $n)") + @(Nav-GameArgs $n))
        $id[$n] = $p.Id
        $at = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ }); if ($at.Count -ge $n) { $keep = $env:TEST_PLACES; $env:TEST_PLACES = $at[$n - 1]; Fa-PlaceTest $p.Id 'B'; $env:TEST_PLACES = $keep }
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Players', $Players, '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\boot$n.txt" | ForEach-Object { "  $_" } }
    Result "all $Players copies reach ONLINE, PLAYER MATCH" (-not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count)
    # --- the host: CREATE MATCH, PLAYERS, OK ---
    Use-Copy 1 $id[1]
    Go '1B77'; Fa-Form 'host' $Server
    if (-not (Fa-WaitFocus @('1B80', '1BB2') 20)) { throw "no conditions page after the form (highlight on $(Fa-Focus))" }
    $said = ''   # (PLAYERS is the third row: STATUS, AREA, PLAYERS; right on it says "<n> PLAYERS")
    Start-Sleep -Seconds 1; for ($i = 0; $i -lt 8 -and (Fa-Focus) -in '1BB2', '1B80', '1B83'; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }   # (a page just up does not hear every press)
    for ($i = 0; $i -lt 8 -and $said -notmatch "^$Room PLAYERS"; $i++) {
        $from = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 700
        $said = "$(@(Get-Content (Log-Of 1) | Select-Object -Skip $from) -match 'state: value ' | Select-Object -First 1)" -replace '^.*state: value \w+ ', ''; "  row $(Fa-Focus): '$said'"
        if ($said -and $said -notmatch 'PLAYERS') { break }
    }
    Result "the host sets PLAYERS to $Room" ($said -match "^$Room PLAYERS") "it says '$said'"
    Go '1BB2' @('1B8A') 30 'up'
    $null = Fa-WaitLog 'server: room listed as' 60 0; $on = Wait-List 1
    Result "the room is on the server's list for $Room players" ($on -and $on.max_players -eq $Room -and $on.players -eq 1) (Json $on)
    # --- the others enter; the last one leaves and comes back ---
    $in = @(); foreach ($n in $all | Select-Object -Skip 1) { try { Enter-Room $n; $in += $n; "  copy ${n}: in the lobby"; if ($n -lt $Players) { $on = Wait-List $n } } catch { "  $_" } }
    Result "all $($Players - 1) others find the room and are in its lobby" ($in.Count -eq $Players - 1) "in: $($in -join ', ')"
    Result "before the last one came the list showed $($Players - 1) of $Room" ($on -and $on.players -eq $Players - 1 -and $on.max_players -eq $Room) (Json $on)
    $on = Wait-List $rest
    Result $(if ($missing) { "then it shows $Players of $Room, and still offers the room" } else { 'then the room is full, and the list offers it to nobody' }) $(if ($missing) { $on -and $on.players -eq $Players } else { -not $on }) (Json $on)
    $n = $Players; Use-Copy $n $id[$n]; Nav-Shot "team\p${Players}_lobby" | Out-Null
    Go '1B94'; $end = (Get-Date).AddSeconds(30)
    while ((Fa-Focus) -notin '1B7A', '1B76', '1B77', '1B78', '1B79', '1B58' -and (Get-Date) -lt $end) { $f = Fa-Focus; "  copy $n leaves: highlight on $f"; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400 }; if ($f -in '0001', '0002', '0006', '0007') { Nav-Keys 'space' }; Start-Sleep -Milliseconds 900 }
    Clear-Notes ($all | Where-Object { $_ -ne $n }) 4
    $on = Wait-List ($Players - 1)
    Result "a player leaves the lobby: the list shows $($Players - 1) of $Room and offers the place" ($on -and $on.players -eq $Players - 1) (Json $on)
    Use-Copy $n $id[$n]; $end = (Get-Date).AddSeconds(30)
    while ((Fa-Focus) -notin '1B7A', '1B76', '1B77' -and (Get-Date) -lt $end) { $f = Fa-Focus; "  copy $n goes back: highlight on $f"; if ($f -in '1B58', '1B59') { Go '1B58' @('1B6C', '1B6D', '1B71') } elseif ($f -in '1B6C', '1B6D', '1B71') { Go '1B6D' @('1B7A', '1B76', '1B77') }; Start-Sleep -Milliseconds 900 }
    $back = ''; try { Enter-Room $n } catch { $back = "$_" }
    $on = Wait-List $rest
    Result 'and takes it again: the list is as it was before' (-not $back -and $(if ($missing) { $on -and $on.players -eq $Players } else { -not $on })) "$back; $(Json $on)"
    # --- RULES: DESERT, an open map, and unlimited bullets (tools\fa_mp2.ps1 -Fight) ---
    Use-Copy 1 $id[1]
    Go '1B95' @('1B81') 15
    foreach ($r in @(@('1B7E', 'UNLIMITED', 3), @('1B85', 'DESERT', 20))) {
        if (-not (Fa-FocusTo $r[0])) { throw "RULES: $($r[0]) could not be reached (highlight on $(Fa-Focus))" }
        $from = Fa-LogCount; for ($i = 0; $i -lt $r[2] -and -not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 0.3 $from); $i++) { Nav-Keys 'right'; Start-Sleep -Milliseconds 500 }
        if (-not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 1 $from)) { throw "RULES: $($r[1]) did not come up" }
    }
    Go '1BB4'; Clear-Notes $all 15 -Must
    # --- READY on all, the host's START, the fight ---
    foreach ($n in $all | Sort-Object -Descending) { Use-Copy $n $id[$n]; Go '1B8A'; Start-Sleep -Milliseconds 500; "  copy $n after READY: highlight on $(Fa-Focus)" }
    # (the host's START, where the game asks for it, and its question when a place is empty: OK is left of CANCEL)
    Use-Copy 1 $id[1]; $end = (Get-Date).AddSeconds(12)
    while ((Get-Date) -lt $end -and -not (Fa-WaitLog 'state: match AP' 1 0)) { $f = Fa-Focus; "  the host: highlight on $f"; if ($f -in '0002', '0007') { Nav-Shot "team\p${Players}_question" | Out-Null; Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' } elseif ($f -in '1B9F', '0001') { Nav-Keys 'space' }; Start-Sleep -Seconds 1 }
    foreach ($n in $all) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$(Log-Of $n)`"", '-Fire', 'A,X', '-First', 'LeftShoulder', '-Alone' | Out-Null }
    $ap = 'state: match AP((?: -?\d+)+)\s*$'; $end = (Get-Date).AddSeconds(75)
    do { $pilots = @(foreach ($n in $all) { $m = Select-String -LiteralPath (Log-Of $n) -Pattern $ap | Select-Object -Last 1; if ($m) { @($m.Matches[0].Groups[1].Value.Trim() -split ' ').Count } else { 0 } }); if (-not @($pilots | Where-Object { $_ -ne $Players }).Count) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end)
    Result "the match starts, with all $Players pilots on every copy" (-not @($pilots | Where-Object { $_ -ne $Players }).Count) "pilots seen by each copy: $($pilots -join ', ')"
    $on = Wait-List 0
    Result 'while it is played the list offers it to nobody' (-not $on) (Json $on)
    # --- to the end ---
    $over = 'online: match over: pilot (\d+) of (\d+): (win|loss|draw), AP (-?\d+), kills (\d+), deaths (\d+), (\d+) s'; $end = (Get-Date).AddMinutes(7)
    while ((Get-Date) -lt $end -and @($all | Where-Object { -not (Select-String -LiteralPath (Log-Of $_) -Pattern $over -Quiet) }).Count -and @($all | Where-Object { Get-Process -Id $id[$_] -ErrorAction SilentlyContinue }).Count -eq $Players) { Start-Sleep -Seconds 1 }
    $res = @(foreach ($n in $all) { $m = Select-String -LiteralPath (Log-Of $n) -Pattern $over | Select-Object -Last 1; if ($m) { $g = $m.Matches[0].Groups; "  copy $($n): $($g[3].Value), pilot $($g[1].Value) of $($g[2].Value), AP $($g[4].Value), kills $($g[5].Value), deaths $($g[6].Value), $($g[7].Value) s" | Write-Host; [pscustomobject]@{ Of = [int]$g[2].Value; Outcome = $g[3].Value; Ap = [int]$g[4].Value; Kills = [int]$g[5].Value; Deaths = [int]$g[6].Value; Seconds = [int]$g[7].Value } } })
    $sec = $res.Seconds | Measure-Object -Minimum -Maximum
    Result 'the match is played to its end on every copy, in the same time' ($res.Count -eq $Players -and -not @($res | Where-Object { $_.Of -ne $Players }).Count -and $sec.Minimum -ge 10 -and $sec.Maximum - $sec.Minimum -le 2) "$($res.Count) results, seconds: $($res.Seconds -join ', ')"
    $won = @($res | Where-Object Outcome -eq 'win').Count; $drew = @($res | Where-Object Outcome -eq 'draw').Count
    Result 'the results fit each other: one winner and the others beaten, or a draw; and shots decided it' ($res.Count -eq $Players -and ($won -eq 1 -and -not $drew -or $drew -eq $Players) -and ($res.Kills | Measure-Object -Sum).Sum -ge 1 -and ($res.Kills | Measure-Object -Sum).Sum -le ($res.Deaths | Measure-Object -Sum).Sum) "$($res.Outcome -join ', '); kills $($res.Kills -join ', '), deaths $($res.Deaths -join ', ')"
    $end = (Get-Date).AddSeconds(40)
    do { $told = @(foreach ($n in $all) { "$(Select-String -LiteralPath (Log-Of $n) -Pattern 'server: \w+ reported for room .*$' | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Value })" }); if (@($told | Where-Object { $_ }).Count -eq $Players) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end)
    $watch = @(foreach ($n in $all) { Fa-JudgeWatch (Log-Of $n) "copy $n" })   # (the cheat detection, on honest pilots)
    Result 'every copy reports it, and the server counts it once' (@($told -match ' 200 ').Count -eq $Players -and @($told -match '"counted"').Count -eq 1 -and -not $watch.Count) (($told + $watch) -join ' | ')
    $knows = @($all | ForEach-Object { Select-String -LiteralPath (Log-Of $_) -Pattern "server: it knows the $Players pilots of match \d+: 200" | Select-Object -Last 1 }).Count; $saw = @($all | Where-Object { "$(Select-String -LiteralPath (Log-Of $_) -Pattern 'match over: the others: ' | Select-Object -Last 1 | ForEach-Object Line)" -match "match over: the others: (win|loss|draw) \d+(, (win|loss|draw) \d+){$($Players - 2)}\s*$" })
    Result 'the host tells the server who plays, and every copy says what it saw of the others' ($knows -eq 1 -and $saw.Count -eq $Players) "copies that told the server: $knows; copies that saw all the others: $($saw -join ', ')"
    foreach ($n in $all) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "team\p${Players}_copy$n" | Out-Null }
} catch { "stopped: $_"; foreach ($n in $all) { if ($id[$n]) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "team\p${Players}_stuck$n" | Out-Null } } } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\p${Players}_copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
