# Armored Core: For Answer, SYSTEM LINK's match types and rules: four copies as four PCs on one LAN (the test LAN adapter, 10.250.0.1 to .4), through the real
# menus, each with its own controller, folder and window spot. The first creates the room, the others find it by the game's own broadcast. Two matches are
# fought in it (tools\pad_duel.ps1), the second after the host has changed the lobby's RULES, and every copy must tell the same match: the same rules, the same sides,
# the same winner, and the one the game's rules make the winner (tools\fa_match_check.ps1, Fa-JudgeSides).
#
#   -Kind teams    TEAM MATCH, ALL ENEMIES, in a room for 4 PLAYERS. All in one team: the game does not begin. TEAM CHANGE: two against two, SURVIVAL; then one
#                  against three, RESPAWNING, to the end of the time (3 MIN)
#   -Kind leaders  TEAM MATCH, LEADER, in a room for 8 PLAYERS with four in it: the game asks whether to begin without the rest. Without leaders it does not begin.
#                  A leader for each team, SURVIVAL: it ends with a leader; then RESPAWNING, one team with another leader
#   -Kind battle   BATTLE ROYALE with LIMITED BULLETS in a room for 4 PLAYERS: SURVIVAL, then RESPAWNING
# (More than four players need more PCs: this one has room for four copies.)
#
#   powershell -File tools\run_tests.ps1 -LinkTypes        (this file is run by it, once for each)
#   ... -Count   prints how many results it gives, and runs nothing
param([ValidateSet('teams', 'leaders', 'battle')][string]$Kind = 'teams', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = @{ teams = 11; leaders = 12; battle = 10 }[$Kind]
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_link$n\run.log" }
# Everything pressed from here on goes to copy $n.
function Use-Copy([int]$n) { $env:NAV_PID = "$($id[$n])"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $($Then -join ' or ')" }
    Start-Sleep -Milliseconds 700
}
$id = @{}
if ($Worker) {   # --- one copy's way to SYSTEM LINK's page, all copies at the same time, each in a PowerShell of its own
    $id[$Worker] = $CopyPid; $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; Use-Copy $Worker; Nav-PadConnect
    try {
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }   # (past the logos, the opening movie and PRESS START)
        if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0006') 12)) { throw "no question about the game progress (highlight on $(Fa-Focus))" }   # "Load game progress?" NO
        Start-Sleep -Seconds 1; if (-not (Fa-FocusTo '0007' 'right' 4)) { throw "NO could not be reached (highlight on $(Fa-Focus))" }; Nav-Keys 'space'
        if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1
        Go '1B59' @('1B78', '1B79')
        "copy ${Worker}: at SYSTEM LINK"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
. "$root\tools\fa_match_check.ps1"
$all = 1..4; $names = @($all | ForEach-Object { "link$_" }); $lobby = '1B8A', '1B8B', '1B8C', '1B95', '1B96', '1B94', '1B9F', '1BA0'
$work = "$root\work\link"; New-Item -ItemType Directory -Force $work | Out-Null
# A copy's log from a place in it on (bytes), and where every copy's log ends now.
function Ends { $e = @{}; foreach ($n in $all) { $e[$n] = (Get-Item -LiteralPath (Log-Of $n)).Length }; $e }
function Text([int]$n, [long]$from = 0) { $s = [IO.File]::Open((Log-Of $n), 'Open', 'Read', 'ReadWrite,Delete'); try { [void]$s.Seek([math]::Min($from, $s.Length), 'Begin'); (New-Object IO.StreamReader($s, [Text.Encoding]::UTF8)).ReadToEnd() } finally { $s.Close() } }
function Said([int]$n, [long]$from, [string]$rx, [double]$Seconds) { $end = (Get-Date).AddSeconds($Seconds); do { if ((Text $n $from) -match $rx) { return $true }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end); $false }
function Up { @($all | Where-Object { $id[$_] -and (Get-Process -Id $id[$_] -ErrorAction SilentlyContinue) }).Count }
function Shots([string]$name) { foreach ($n in $all) { if ($id[$n] -and (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue)) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "link\${Kind}_${name}_$n" | Out-Null } } }
# A row of the rules (the host's CREATE MATCH, or the lobby's RULES) turned to the right until it says this. A row says what it is only when it changes.
function Set-Row([string]$Row, [string]$Value, [int]$Max) {
    if (-not (Fa-FocusTo $Row)) { throw "the row $Row could not be reached (highlight on $(Fa-Focus))" }
    $say = ''
    for ($i = 0; $i -lt $Max; $i++) {
        $from = (Get-Item -LiteralPath $script:FaLog).Length; Nav-Keys 'right'
        if (Said $env:NAV_PAD $from "state: value $Row " 1.5) { $say = [regex]::Match((Text $env:NAV_PAD $from), "state: value $Row ([^\r\n]*)").Groups[1].Value.Trim() }
        if ($say -match "^$Value\b") { "  $Row says $say" | Write-Host; return }
        Start-Sleep -Milliseconds 250
    }
    throw "the row $Row never said $Value, last '$say'"
}
# OK on every message (0001) these copies show within $Seconds. ("The match rules have been altered", ...)
function Clear-Notes([int[]]$who, [double]$Seconds) {
    $end = (Get-Date).AddSeconds($Seconds); $left = $who
    while ($left.Count -and (Get-Date) -lt $end) { foreach ($n in $left) { Use-Copy $n; if ((Fa-Focus) -eq '0001') { Start-Sleep -Milliseconds 600; Nav-Keys 'space'; $null = Fa-WaitFocus $lobby 8; $left = @($left | Where-Object { $_ -ne $n }) } }; Start-Sleep -Milliseconds 200 }
}
# The lobby's RULES on the host: each of these rows, OK, and the message on every copy. (Soon after another change the game asks for half a minute: 50110.)
function Set-Rules($rows) {
    Use-Copy 1; $from = (Get-Item -LiteralPath (Log-Of 1)).Length
    for ($i = 0; ; $i++) {
        if (-not (Fa-FocusTo '1B95')) { throw "copy 1: RULES could not be reached (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; if (-not (Fa-WaitFocus @('1B81', '0001') 15)) { throw "copy 1: RULES did not open (highlight on $(Fa-Focus))" }
        Start-Sleep -Milliseconds 800; if ((Fa-Focus) -eq '1B81') { break }
        if ($i -ge 4) { throw 'copy 1: RULES stays shut' }; Nav-Keys 'space'; Start-Sleep -Seconds 9
    }
    foreach ($r in $rows) { Set-Row @r }
    Go '1BB4'; $ends = (Get-Date).AddSeconds(15); $told = @()
    while ($told.Count -lt 4 -and (Get-Date) -lt $ends) { foreach ($n in $all | Where-Object { $_ -notin $told }) { Use-Copy $n; if ((Fa-Focus) -eq '0001') { $told += $n; Start-Sleep -Milliseconds 600; Nav-Keys 'space'; $null = Fa-WaitFocus $lobby 8 } }; Start-Sleep -Milliseconds 200 }
    if ($told.Count -lt 4) { throw "only these copies were told of the new rules: $($told -join ', ')" }
}
function Not-Ready([int]$n) { Use-Copy $n; if ((Fa-FocusTo '1BA0' 's' 8)) { Go '1BA0' @('1B8A') 10 } }
# TEAM CHANGE on a copy: RED 1B97, BLUE 1B98, RED LEADER 1B99, BLUE LEADER 1B9A. The window opens on the team the player is in.
$team = @{ RED = '1B97'; BLUE = '1B98'; 'RED LEADER' = '1B99'; 'BLUE LEADER' = '1B9A' }
function Set-Team([int]$n, [string]$To) {
    Use-Copy $n; if ((Fa-Focus) -eq '0001') { Clear-Notes $n 5 }; if ((Fa-Focus) -notin '1B8A', '1B8B', '1B8C', '1B95', '1B96', '1B94') { Not-Ready $n }
    Go '1B8B' @($team.Values) 10; $was = Fa-Focus
    if (-not (Fa-FocusTo $team[$To] 's' 5) -and -not (Fa-FocusTo $team[$To] 'w' 5)) { throw "copy ${n}: TEAM CHANGE has no $To (highlight on $(Fa-Focus))" }
    if ($was -ne $team[$To]) { Nav-Keys 'space'; Start-Sleep -Milliseconds 700 }; Nav-Keys 'backspace'   # (A joins the team and leaves the window open: B shuts it)
    if (-not (Fa-WaitFocus $lobby 10)) { throw "copy ${n}: TEAM CHANGE stays open (highlight on $(Fa-Focus))" }; Start-Sleep -Milliseconds 700
    "  copy ${n}: from $(@($team.Keys | Where-Object { $team[$_] -eq $was })[0]) to $To"
}
function Ready([int[]]$who) { foreach ($n in $who) { Use-Copy $n; if ((Fa-Focus) -in '1BA0', '1B9F') { continue }; Go '1B8A'; $null = Fa-WaitFocus @('1BA0', '1B9F') 3; "  copy $n after READY: highlight on $(Fa-Focus)" } }
# All READY and the host's START, which the game answers with this message instead of a match.
function Refused([int]$Message) {
    $from = Ends; Ready 4, 3, 2, 1; Use-Copy 1; $end = (Get-Date).AddSeconds(20)
    while (-not (Said 1 $from[1] "message: $Message '" 0.5) -and (Get-Date) -lt $end -and (Text 1 $from[1]) -notmatch 'state: match AP') {
        $f = Fa-Focus; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' } elseif ($f -in '1B9F', '0001') { Nav-Keys 'space' }; Start-Sleep -Milliseconds 700
    }
    $ok = Said 1 $from[1] "message: $Message '" 1; $said = @([regex]::Matches((Text 1 $from[1]), "message: (\d+) '") | ForEach-Object { $_.Groups[1].Value }) -join ', '
    Shots "refused"; Clear-Notes 1, 2, 3, 4 4   # (every copy may be told)
    [pscustomobject]@{ Ok = $ok -and (Text 1 $from[1]) -notmatch 'state: match AP'; Says = "the host's messages: $said; highlight on $(Fa-Focus)" }
}
# All READY, START, the fight to its end, and back to the lobby. $script:from: where the match begins in each log.
function Play([string]$name, [int]$Minutes, [switch]$Asks) {
    $script:from = Ends; Ready 4, 3, 2, 1; Use-Copy 1; $end = (Get-Date).AddSeconds(25)
    while ((Get-Date) -lt $end -and -not (Said 1 $script:from[1] 'state: match AP' 0.5)) { $f = Fa-Focus; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' } elseif ($f -in '1B9F', '0001') { Nav-Keys 'space' }; Start-Sleep -Milliseconds 700 }
    if ($Asks) { Result "$name`: with places empty the game asks whether to begin with these members" ((Text 1 $script:from[1]) -match "message: 50034 '") "highlight on $(Fa-Focus)" }
    foreach ($n in $all) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$(Log-Of $n)`"", '-Behind', "$($script:from[$n])", '-Fire', 'A,X', '-First', 'LeftShoulder', '-Alone', '-Seconds', "$(60 * $Minutes + 90)" | Out-Null }
    $end = (Get-Date).AddSeconds(75)
    do { $pilots = @(foreach ($n in $all) { $m = [regex]::Match((Text $n $script:from[$n]), 'state: match AP((?: -?\d+)+)'); if ($m.Success) { @($m.Groups[1].Value.Trim() -split ' ').Count } else { 0 } }); if (-not @($pilots | Where-Object { $_ -ne 4 }).Count) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end)
    Result "$name begins, with all four pilots on every copy" (-not @($pilots | Where-Object { $_ -ne 4 }).Count) "pilots seen by each copy: $($pilots -join ', '); highlight on the host: $(Fa-Focus)"
    if (@($pilots | Where-Object { $_ -ne 4 }).Count) { throw "$name did not begin" }
    $end = (Get-Date).AddMinutes($Minutes + 1)
    while ((Get-Date) -lt $end -and (Up) -eq 4 -and @($all | Where-Object { (Text $_ $script:from[$_]) -notmatch 'match over.*: pilot \d+ of \d+: ' }).Count) { Start-Sleep -Seconds 1 }
    Start-Sleep -Seconds 1; $script:texts = @{}; foreach ($n in $all) { $script:texts[$n] = Text $n $script:from[$n] }; $script:M = @($all | ForEach-Object { , (Fa-ReadSides $script:texts[$_]) })
    foreach ($n in $all) { $c = $script:M[$n - 1]; if ($c) { "  copy ${n}: place $($c.Place), $($c.Outcome), AP $($c.Ap), kills $($c.Kills), deaths $($c.Deaths), $($c.Seconds) s; sides $($c.Sides -join ' '), destroyed $($c.Falls -join ' '), back $($c.Returns -join ' ')" } }
}
# What the cheat detection says of these honest pilots: nothing ('' ), or what is wrong.
function Honest { $bad = @(foreach ($n in $all) { $l = "$work\${Kind}_part$n.log"; [IO.File]::WriteAllText($l, $script:texts[$n]); Fa-JudgeWatch $l "copy $n" }); $bad -join '; ' }
function Back-To-Lobby {   # (A on MATCH RESULTS, on every copy, until the lobby's buttons have the highlight again)
    $at = @{}; foreach ($n in $all) { $at[$n] = $script:from[$n] + [Text.Encoding]::UTF8.GetByteCount($script:texts[$n]) }; $end = (Get-Date).AddSeconds(75); $left = $all
    while ($left.Count -and (Get-Date) -lt $end -and (Up) -eq 4) { foreach ($n in $left) { if ((Text $n $at[$n]) -match 'state: dialog \w+ focus (1B8A|1B95|1B94)\b') { $left = @($left | Where-Object { $_ -ne $n }) } else { Use-Copy $n; Nav-Keys 'space' } }; Start-Sleep -Milliseconds 900 }
    $left
}
# The sides as each copy's player chose them, against what the match had: $want is 'RED', 'BLUE LEADER', ... for copies 1 to 4.
function Sides-Are([string[]]$want) {
    $code = @{ RED = '1'; BLUE = '2'; 'RED LEADER' = '1L'; 'BLUE LEADER' = '2L' }
    @(foreach ($n in $all) { $c = $script:M[$n - 1]; if ($c -and $c.Sides[$c.Place] -ne $code[$want[$n - 1]]) { "copy $n chose $($want[$n - 1]) and played on side $($c.Sides[$c.Place])" } }) -join '; '
}
try {
    if (@($all | Where-Object { -not (Get-NetIPAddress -IPAddress "10.250.0.$_" -ErrorAction SilentlyContinue) }).Count) { throw 'the test LAN adapter does not have 10.250.0.1 to .4' }
    Nav-PadsStart 4 | Out-Null
    foreach ($n in $all) {
        $p = Fa-LaunchTest -Copy "link$n" -Pad $n -GameArgs (@('--acfa_log_net=true', "--acfa_net_ip=10.250.0.$n") + @(Nav-GameArgs $n)); $id[$n] = $p.Id
        $at = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ }); if ($at.Count -ge $n) { $keep = $env:TEST_PLACES; $env:TEST_PLACES = $at[$n - 1]; Fa-PlaceTest $p.Id 'B'; $env:TEST_PLACES = $keep }
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Kind', $Kind, '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\boot$n.txt" | ForEach-Object { "  $_" } }
    $there = -not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count
    Result 'all four copies reach SYSTEM LINK' $there; if (-not $there) { throw 'no way on' }
    # --- CREATE MATCH: its page has every rule ---
    $places = if ($Kind -eq 'leaders') { 8 } else { 4 }; $type = if ($Kind -eq 'battle') { 'BATTLE ROYALE' } else { 'TEAM MATCH' }; $target = if ($Kind -eq 'leaders') { 'LEADER' } else { 'ALL ENEMIES' }; $bullets = if ($Kind -eq 'battle') { 'LIMITED' } else { 'UNLIMITED' }
    Use-Copy 1; Go '1B79' @('1B88') 15; Start-Sleep -Milliseconds 800; $wrong = ''
    try {
        Set-Row '1B88' "$places PLAYERS" 6
        if ($Kind -ne 'battle') { Set-Row '1B81' $type 4 }; if ($Kind -eq 'leaders') { Set-Row '1B89' $target 4 }
        if ($Kind -ne 'battle') { Set-Row '1B7E' $bullets 4 }; Set-Row '1B85' 'DESERT' 24
    } catch { $wrong = "$_" }
    Shots 'create'; Result "CREATE MATCH takes the rules: $places PLAYERS, $type, $target, $bullets BULLETS, DESERT" (-not $wrong) $wrong; if ($wrong) { throw 'no room' }
    Go '1BB2' @('1B8A') 30 'up'
    $in = @(1); foreach ($n in 2, 3, 4) { try { Use-Copy $n; Go '1B78' @('1B8A') 45; $in += $n } catch { "  $_" } }
    Result 'the other three find the room and are in its lobby' ($in.Count -eq 4) "in: $($in -join ', ')"; if ($in.Count -lt 4) { throw 'not all in' }
    Start-Sleep -Seconds 1; Clear-Notes 1, 2, 3, 4 1
    # --- the teams ---
    $want = @()
    if ($Kind -eq 'teams') {
        foreach ($n in $all) { Set-Team $n 'RED' }; $r = Refused 50040
        Result 'with all of them in one team the game does not begin, and says why' $r.Ok $r.Says
        $want = 'RED', 'RED', 'BLUE', 'BLUE'; foreach ($n in $all) { Set-Team $n $want[$n - 1] }   # (all of them: the game had shared them out between the teams again)
    } elseif ($Kind -eq 'leaders') {
        Set-Team 1 'RED'; Set-Team 2 'RED'; Set-Team 3 'BLUE'; Set-Team 4 'BLUE'; $r = Refused 50101
        Result 'without a leader in each team the game does not begin, and says why' $r.Ok $r.Says
        $want = 'RED LEADER', 'RED', 'BLUE LEADER', 'BLUE'; foreach ($n in $all) { Set-Team $n $want[$n - 1] }
    }
    Shots 'lobby'
    # --- the first match: SURVIVAL (the time as the page has it, 5 MIN) ---
    Play 'the SURVIVAL match' 5 -Asks:($Kind -eq 'leaders')
    $bad = @(Fa-JudgeSides $script:M $type $target 'SURVIVAL' $bullets 5) + @(@(if ($want) { Sides-Are $want }) | Where-Object { $_ })
    Result 'every copy tells the same match, by these rules, and shots decided it' (-not $bad.Count) ($bad -join '; ')
    $honest = @(Honest); Shots 'over'
    $away = @(Back-To-Lobby); Result 'all four are in the lobby again' (-not $away.Count) "not back: copies $($away -join ', ')"; if ($away.Count) { throw 'no second match' }
    # --- the second: RESPAWNING, 3 MIN ---
    Set-Rules @(@('1B7F', 'RESPAWNING', 4), @('1B86', '3 MIN', 6))
    if ($Kind -eq 'teams') { $want = 'RED', 'BLUE', 'BLUE', 'BLUE' } elseif ($Kind -eq 'leaders') { $want = 'RED', 'RED LEADER', 'BLUE LEADER', 'BLUE' }
    if ($want) { foreach ($n in $all) { Set-Team $n $want[$n - 1] } }
    Play 'the RESPAWNING match' 3
    $bad = @(Fa-JudgeSides $script:M $type $target 'RESPAWNING' $bullets 3) + @(@(if ($want) { Sides-Are $want }) | Where-Object { $_ })
    Result 'every copy tells the same match, by these rules: destroyed pilots fly again, and it goes on for its 3 minutes' (-not $bad.Count) ($bad -join '; ')
    $honest += @(Honest); $honest = @($honest | Where-Object { $_ }); Shots 'over2'
    Result 'the cheat detection finds nothing wrong with any of these honest pilots' (-not $honest.Count) ($honest -join '; ')
    $away = @(Back-To-Lobby)
    Result 'all four are in the lobby once more, and no copy closed or crashed' (-not $away.Count -and (Up) -eq 4 -and -not @($all | Where-Object { (Text $_) -match '\[acfa\] crash:' }).Count) "not back: copies $($away -join ', '); running: $(Up)"
} catch { "stopped: $_"; Shots 'stuck' } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\${Kind}_copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
