# Armored Core: For Answer, ONLINE's co-op (PARTNERSHIP): two copies on this PC through the real menus and the matchmaking server, each with its own
# controller, folder and pilot. The first makes the room, the second finds it, both take off, and the mission is played to its end (tools\pad_duel.ps1
# flies them). What happened comes from both copies' logs (acfa_log_state, acfa\src\acfa_mission_log.cpp), their saves and the server's list.
#
#   -Kind win      a mission of the free mode won together (Defeat Wonderful Body, won by beating one NEXT): the same results on both,
#                  back in the lobby, nothing saved (the game says so: no rewards in the free mode), and the partner leaves the lobby
#   -Kind failure  a mission lost together (Attack on Richland), another one from the same lobby, and the partner's game closed in the middle of it
#   -Kind lost     the connection breaks in the middle of a mission (the host's game stands still for 40 s): both are told, and play together again
#   -Kind story    a NEW GAME, and its first mission (Attack on Line Ark) played and won with a partner: rewards and progress on both, and saved
#   -Kind private  a PRIVATE room: on the partner's list with its host's name, a wrong password refused, the right one taken, and the mission begins
#
#   powershell -File tools\run_tests.ps1 -Coop        (this file is run by it, once for each)
#   ... -Count   prints how many results it gives, and runs nothing
param([ValidateSet('win', 'failure', 'lost', 'story', 'private')][string]$Kind = 'win', [string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = @{ win = 10; failure = 9; lost = 7; story = 9; private = 7 }[$Kind]
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"; $first = 2 * $FaPair.Number - 2   # (the first pair's pilots and folders are coop1 and coop2, the second's coop3 and coop4)
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_coop$($first + $n)\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
# A movie or a briefing: A until the highlight is on one of these.
function Skip-To([string[]]$Ids, [int]$Seconds = 60) {
    $end = (Get-Date).AddSeconds($Seconds); while ((Get-Date) -lt $end) { if (Fa-WaitFocus $Ids 1.5) { Start-Sleep -Milliseconds 700; return }; if ((Fa-Focus) -eq '0000') { Nav-Keys 'space' } }
    throw "$($script:who): $($Ids -join ' or ') did not come up (highlight on $(Fa-Focus))"
}
# From the title menu: NEW GAME, its settings as they are, the training left, the name as it is, the first client, and past the movie to the mission menu.
function New-Game {
    if (-not (Fa-FocusTo '01F4' 'w')) { throw 'NEW GAME could not be highlighted' }
    Go '' @('0001'); Go '' @('2332'); Go '2339' @('2333') 20 'w'
    $n = Fa-LogCount; Go '23B4' @() 20 'w'
    if (-not (Fa-WaitLog 'state: mission begins' 60 $n)) { throw 'the training did not begin' }
    for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '2713'; $i++) { Start-Sleep -Seconds 3; Nav-Keys 'enter'; $null = Fa-WaitFocus @('2713') 2 }   # (START: PAUSE)
    Go '2710' @('0001') 20 'w'
    $n = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'state: opened dialog' 20 $n)) { throw 'the name was not asked for' }
    Start-Sleep -Seconds 2; Nav-Keys 'enter'; if (-not (Fa-WaitFocus @('0001') 15)) { throw 'the name was not taken' }; Start-Sleep -Seconds 1
    Go '' @('02D0'); Go '' @('0001'); Nav-Keys 'space'; Start-Sleep -Seconds 2; Skip-To @('02BC') 90
}
if ($Worker) {   # --- one copy's way to where the room is made or looked for, both at the same time, each in a PowerShell of its own
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; Use-Copy $Worker $CopyPid; Nav-PadConnect
    try {
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }   # (past the logos, the opening movie and PRESS START)
        if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        if ($Worker -eq 1 -and $Kind -eq 'story') { New-Game; "copy 1: a new game, at the mission menu"; exit 0 }
        if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; Start-Sleep -Seconds 6
        Nav-Keys 'space'                                                                            # "Load game progress?" YES
        if (-not (Fa-WaitFocus @('23F0') 15)) { throw "the saves did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; Nav-Keys 'space'; Start-Sleep -Seconds 3; Nav-Keys 'space'; Start-Sleep -Seconds 4
        for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '1B58'; $i++) { Nav-Keys 'space'; Start-Sleep -Seconds 2 }
        if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1
        Go '1B58' @('1B6C', '1B6D', '1B71'); Go '1B71' @('1B76', '1B77')
        "copy ${Worker}: at PARTNERSHIP"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
$all = 1, 2; $id = @{}; $names = "coop$($first + 1)", "coop$($first + 2)"; $mark = @{ 1 = 0; 2 = 0 }
$work = "$root\work\coop"; New-Item -ItemType Directory -Force $work | Out-Null
function Shot([string]$name) { foreach ($n in $all) { if (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "coop\${Kind}_${name}_$n" | Out-Null } } }
# From here on, what both copies say is new.
function Mark-Logs { foreach ($n in $all) { $script:mark[$n] = @(Get-Content (Log-Of $n)).Count } }
# The last line of a copy that says this since then: its match, or nothing.
function Said([int]$n, [string]$pattern) { Get-Content (Log-Of $n) | Select-Object -Skip $script:mark[$n] | Select-String -Pattern $pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
function Wait-Said([string]$pattern, [double]$Seconds, [int[]]$who = $all) { $end = (Get-Date).AddSeconds($Seconds); do { if (-not @($who | Where-Object { -not (Said $_ $pattern) }).Count) { return $true }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $false }
function Time-Of([int]$n, [string]$pattern) { $m = Said $n "^\[\S+ ([\d:.]+)\].*$pattern"; if ($m) { [datetime]::Parse($m.Groups[1].Value) } }
# The room as the server's list has it now, for anybody who asks (with a test pilot's key: copy 2's): its line, or nothing.
function On-List { $m = Select-String -LiteralPath (Log-Of 1) -Pattern 'server: room listed as (\w+) on' | Select-Object -Last 1; if (-not $m) { return }
    $key = [regex]::Match((Get-Content "$(Fa-TestFolder $names[1])\online_key.txt" -Raw), '[A-Za-z0-9_-]{32}').Value
    Invoke-RestMethod -Uri "https://$Server/v1/matches?version=6&game=acfa" -Headers @{ 'X-Key' = $key } -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.id -eq $m.Matches[0].Groups[1].Value } }
function Wait-List([int]$want) { $end = (Get-Date).AddSeconds(15); do { $o = On-List; if ($(if ($want) { $o -and $o.players -eq $want } else { -not $o })) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $o }
function Json($o) { "the list has: $($o | ConvertTo-Json -Compress)" }
function Save-Of([int]$n) { @(Get-ChildItem "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse -File -Filter *.DAT | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" }) -join '; ' }
# CREATE, the mission $Row rows down MISSION SELECT's list, OK.
function Host-Room([int]$Row) {
    Use-Copy 1 $id[1]; Go '1B77'; Fa-Form 'host' $Server
    if (-not (Fa-WaitFocus @('1BB7') 20)) { throw "copy 1: no conditions page (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1
    if ($Row) {
        Go '1B7B' @('0BBA') 10 'up'
        for ($i = 1; $i -le $Row; $i++) { $f = Fa-LogCount; Nav-Keys 'down'; if (-not (Fa-WaitLog "state: grid 0BBA selected 0,$i\s*$" 3 $f)) { throw "MISSION SELECT: row $i did not come up" }; Start-Sleep -Milliseconds 250 }
        Go '' @('1BB7')
    }
    $f = Fa-LogCount; Go '1BB7' @('1B8A') 30; $null = Fa-WaitLog 'server: room listed as' 60 $f
}
# The story: PARTNERSHIP beside the mission list, its first mission, the briefing, "Accept this mission?", the room.
function Host-Story {
    Use-Copy 1 $id[1]
    if (-not (Fa-MoveTo '02C9' (Fa-Edges (Fa-Map)['MISSION']))) { throw "PARTNERSHIP could not be highlighted ($script:FaWhy)" }
    Nav-Keys 'space'; Start-Sleep -Seconds 1; Nav-Keys 'left'; Start-Sleep -Seconds 1; Go '02BC' @() 10 'w'; Start-Sleep -Seconds 2; Skip-To @('0001'); Go '' @('1BB7')
    $f = Fa-LogCount; Nav-Keys 'space'; Fa-Form 'host' $Server
    if (-not (Fa-WaitFocus @('1B94') 30)) { throw "copy 1: not in the lobby (highlight on $(Fa-Focus))" }
    $null = Fa-WaitLog 'server: room listed as' 60 $f
}
# SEARCH, OK on the conditions, copy 1's room in the list, by its host's name.
function Join-Room {
    Use-Copy 2 $id[2]; Go '1B76'; Fa-Form 'connect' $Server; Start-Sleep -Seconds 4
    $asked = Fa-LogCount; Go '' @('1BA8') 20; $null = Fa-ToRoom (Fa-HostOf $Server (Log-Of 1) "$(Fa-TestFolder $names[0])\online_key.txt") $asked; Go ''
    if (-not (Fa-WaitFocus @('1B8A') 45)) { throw "copy 2: not in the lobby (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 2
}
# READY (in the story the host is ready by itself); then the mission begins, with both pilots on both copies.
function Take-Off([int[]]$who = @(2, 1)) {
    Mark-Logs; foreach ($n in $who) { Use-Copy $n $id[$n]; Go '1B8A' }
    $script:off = (Wait-Said 'state: mission begins' 60) -and (Wait-Said 'state: mission AP [1-9]\d* [1-9]\d* ' 30)
}
function AP-Says { "copy 1: '$(Said 1 'mission AP .*')', copy 2: '$(Said 2 'mission AP .*')'$(if ($e = Said 1 'mission enemy AP -?\d+') { ", $e" })" }
# (-Bridges: the first mission's way of flying, as tests\fa_new_game_test.ps1 and tools\fa_new_pilot.ps1 fly it: its targets stand on and under decks)
function Fly([hashtable]$Fire, [int]$PartnerShots = 0, [switch]$Blade, [switch]$Bridges) {
    foreach ($n in $all) { Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$(Log-Of $n)`"",
        '-Fire', "`"$($Fire[$n])`"", '-Shots', "$(if ($n -eq 2) { $PartnerShots } else { 0 })", '-Boost', '-Alone', '-Seconds', '700', $(if ($Blade) { '-Blade -Every 0.8 -Near 5 -Far 45' } elseif ($Bridges) { '-Every 1.2 -Hitless 6 -Near 110 -Far 400 -Bridges' } else { '-Every 1.2 -Hitless 4 -Near 110 -Far 400' }) | Out-Null }
}
$guns = 'RightShoulder|LeftShoulder'   # (the test save's keys: a Kojima blade in each hand, which reaches 4 m)
# The end of the mission, on both, within 3 s.
function Same-End([string]$How, [int]$Seconds, [int]$Stuck = 0) {
    # (nothing lost and no target less for $Stuck s: the pilots are stuck, and it ends there instead of flying on)
    $end = (Get-Date).AddSeconds($Seconds); $last = ''; $since = Get-Date; $script:stuck = ''
    while ((Get-Date) -lt $end -and -not (Wait-Said 'state: mission result \w+' 1)) {
        $ap = AP-Says; if ($ap -ne $last) { $last = $ap; $since = Get-Date }
        if ($Stuck -and ((Get-Date) - $since).TotalSeconds -gt $Stuck) { $script:stuck = "the test pilots are stuck, nothing changed for $Stuck s; "; break }
    }
    $t = @(foreach ($n in $all) { Time-Of $n 'state: mission result' })
    $r = @(foreach ($n in $all) { "$(Said $n 'mission result \w+')" })
    $script:ended = $t.Count -eq 2 -and [math]::Abs(($t[0] - $t[1]).TotalSeconds) -le 3 -and -not @($r | Where-Object { $_ -ne "mission result $How" }).Count
    $script:endSays = "$($script:stuck)copy 1: '$($r[0])', copy 2: '$($r[1])'; $(AP-Says)"
}
# The numbers of the page after a mission won, of one copy.
function Page-Of([int]$n) { $m = Said $n "mission results: player '(.*?)' partner '(.*?)' rank (-?\d+) basic (-?\d+) special (-?\d+) reward (-?\d+) ammo (-?\d+) \+ (-?\d+) repair (-?\d+) \+ (-?\d+) cost (-?\d+) total (-?\d+) share (-?\d+) partner's (-?\d+)"; if ($m) { , @($m.Groups | Select-Object -Skip 1 | ForEach-Object Value) } }
# Is it the same page on both, with sums that are right? (0 the players, 2 rank, 3 basic, 4 special, 5 reward, 6 and 7 ammunition, 8 and 9 repairs, 10 cost, 11 total, 12 and 13 the shares)
function Same-Page {
    $a = Page-Of 1; $b = Page-Of 2; $script:pageSays = "copy 1: '$($a -join ' ')', copy 2: '$($b -join ' ')'"
    if (-not $a -or -not $b -or ($a -join ' ') -ne ($b -join ' ')) { return $false }
    $v = @($a | Select-Object -Skip 2 | ForEach-Object { [int]$_ })   # (0 is the rank now)
    $v[1] -gt 0 -and $v[3] -eq $v[1] + $v[2] -and $v[8] -eq $v[4] + $v[5] + $v[6] + $v[7] -and $v[9] -eq $v[3] - $v[8] -and [math]::Abs($v[10] + $v[11] - $v[9]) -le 1
}
# The pilot's money: SYSTEM's page shows it (the log says it each time the page opens). From the mission menu for the story's host, from PARTNERSHIP for the others, and back.
function Money-Of([int]$n) {
    Use-Copy $n $id[$n]; $menu = (Fa-Focus) -like '02*'; $from = Fa-LogCount
    if ($menu) { if (-not (Fa-MoveTo '02C8' (Fa-Edges (Fa-Map)['MISSION']))) { throw "SYSTEM could not be highlighted ($script:FaWhy)" }; Go '' @('2328') }
    else { if ((Fa-Focus) -ne '1B71') { Nav-Keys 'backspace'; if (-not (Fa-WaitFocus @('1B71') 15)) { throw "copy ${n}: not back at ONLINE (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1 }; Go '1B5C' @('2328') 20 'w' }
    $m = $null; if (Fa-WaitLog 'state: money -?\d+' 8 $from) { Start-Sleep -Seconds 1; $m = Select-String -LiteralPath (Log-Of $n) -Pattern 'state: money (-?\d+)' | Select-Object -Last 1 }; if (-not $m) { throw "copy ${n}: SYSTEM said no money" }
    if ($script:saving) { Save-Game }
    Nav-Keys 'backspace'; if (-not (Fa-WaitFocus @('02C8', '1B5C') 15)) { throw "copy ${n}: SYSTEM did not close (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    if (-not $menu) { Go '1B71' @('1B76', '1B77') }
    [int]$m.Matches[0].Groups[1].Value
}
$script:saving = $false
# From the lobby, the rooms found or a page before them, back to SEARCH and CREATE.
function To-Partnership([int]$n) {
    Use-Copy $n $id[$n]; if ((Fa-Focus) -in '1B8A', '1B94') { Leave-Lobby $n }
    for ($i = 0; $i -lt 5 -and (Fa-Focus) -notin '1B76', '1B77'; $i++) { if ((Fa-Focus) -eq '1B71') { Go '1B71' } else { Nav-Keys 'backspace' }; $null = Fa-WaitFocus @('1B76', '1B77') 5 }
    if ((Fa-Focus) -notin '1B76', '1B77') { throw "copy ${n}: not back at PARTNERSHIP (highlight on $(Fa-Focus))" }
}
# The room's mission, the same on both; the partner's copy says it as they enter.
function Same-Mission([int]$Number) {
    $script:missionSays = @(foreach ($n in $all) { $m = Select-String -LiteralPath (Log-Of $n) -Pattern 'state: partnership mission (\d+)' | Select-Object -Last 1; if ($m) { $m.Matches[0].Groups[1].Value } else { 'none' } }) -join ' and '
    $script:missionSays -eq "$Number and $Number"
}
# SYSTEM, SAVE GAME, the second place (empty in the test save): is the save another one now?
function Save-Game {
    Go '2328' @('23F0'); Nav-Keys 'down'; Start-Sleep -Seconds 1; Go '' @('0001'); $f = Fa-LogCount; Nav-Keys 'space'
    $end = (Get-Date).AddSeconds(15); while ((Get-Date) -lt $end -and -not (Fa-WaitLog 'focus 0001' 1 $f)) { }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('23F0') 10)) { throw "$($script:who): the saves did not come up again (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1; Nav-Keys 'backspace'; if (-not (Fa-WaitFocus @('2328') 10)) { throw "$($script:who): not back in SYSTEM (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
}
# RETURN in the lobby, OK (its question starts on CANCEL): back at SEARCH and CREATE, or the list the room was found in.
function Leave-Lobby([int]$n) { Use-Copy $n $id[$n]; Go '1B94' @('0002'); Go '0001' @('1B76', '1B77', '1B71', '1BA8', '1BB8') 20 'left' }
# A on the page after the mission, until the copy shows one of these.
function Leave-Page([string[]]$Ids, [int]$Seconds = 60) {
    $back = @(); foreach ($n in $all) { Use-Copy $n $id[$n]; $end = (Get-Date).AddSeconds($Seconds); while ((Get-Date) -lt $end -and (Fa-Focus) -notin $Ids) { if (Said $n 'state: partnership report') { Start-Sleep -Seconds 1; if ((Fa-Focus) -notin $Ids) { Nav-Keys 'space' } }; $null = Fa-WaitFocus $Ids 2 }; if ((Fa-Focus) -in $Ids) { $back += $n } }
    $back
}
if (-not ('CoopNt' -as [type])) { Add-Type -Name CoopNt -Namespace Win -MemberDefinition '[DllImport("ntdll.dll")] public static extern int NtSuspendProcess(IntPtr h); [DllImport("ntdll.dll")] public static extern int NtResumeProcess(IntPtr h);' -ErrorAction SilentlyContinue }
try {
    Nav-PadsStart 2 | Out-Null
    foreach ($n in $all) {
        Remove-Item "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse -Force -ErrorAction SilentlyContinue   # (a fresh copy of the test save; the pilot's key stays)
        $p = Fa-LaunchTest -Copy $names[$n - 1] -Pad $n -Spot 'AB'[$n - 1] -KeepData -GameArgs @("--acfa_online_name=Coop$($first + $n)", '--acfa_log_net=true', "--acfa_net_ip=127.0.0.$($FaPair.Ip1 - 1 + $n)"); $id[$n] = $p.Id
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\${Kind}_boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Kind', $Kind, '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 240 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\${Kind}_boot$n.txt" | ForEach-Object { "  $_" } }
    $there = -not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count
    Result $(if ($Kind -eq 'story') { 'one copy begins a NEW GAME, the other reaches ONLINE, PARTNERSHIP' } else { 'both copies reach ONLINE, PARTNERSHIP' }) $there
    if (-not $there) { throw 'no way on' }
    $saved = @{}; foreach ($n in $all) { $saved[$n] = Save-Of $n }
    $money = @{}; if ($Kind -in 'win', 'story') { foreach ($n in $all) { $money[$n] = Money-Of $n } }
    $row, $number = @{ win = 5, 7; failure = 3, 4; lost = 0, 1; story = -1, 1 }[$Kind]
    if ($Kind -eq 'private') {
        function Wait-In([int]$n, [string]$rx, [int]$Seconds) { $end = (Get-Date).AddSeconds($Seconds); do { $m = Select-String -LiteralPath (Log-Of $n) -Pattern $rx | Select-Object -Last 1; if ($m) { return $m.Matches[0] }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end) }
        function Type-Password([string]$text) {
            $end = (Get-Date).AddSeconds(10); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^keyboard, key') { Start-Sleep -Milliseconds 100 }
            if ((Fa-Overlay) -notmatch '^keyboard, key') { throw "copy 2: nothing asks for the password ($(Fa-Overlay))" }
            Start-Sleep -Milliseconds 500
            if ((Fa-Overlay) -notmatch "text ''") { $why = Fa-OverlayKey 'DELETE'; if ($why) { throw $why }; $why = Fa-OverlayTo 'space' "text ''" 60; if ($why) { throw $why } }
            foreach ($c in $text.ToLowerInvariant().ToCharArray()) { $why = Fa-OverlayKey "$c"; if ($why) { throw $why }; if (-not (Fa-OverlayPress 'space')) { throw "A on the key $c typed nothing ($(Fa-Overlay))" } }
            $why = Fa-OverlayKey 'OK'; if ($why) { throw $why }
            [void](Fa-OverlayPress 'space')
        }
        # CREATE: up the conditions to STATUS, on PRIVATE
        Use-Copy 1 $id[1]; Go '1B77'; Fa-Form 'host' $Server
        if (-not (Fa-WaitFocus @('1BB7') 20)) { throw "copy 1: no conditions page (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; $said = ''
        # (only STATUS is changed: another regulation or area, and the partner's search does not find the room)
        if (-not (Fa-FocusTo '1B80' 'up')) { throw "copy 1: could not reach STATUS (highlight on $(Fa-Focus))" }
        for ($i = 0; $i -lt 4 -and $said -notmatch 'PRIVATE'; $i++) {
            $f = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 700
            $said = "$(@(Get-Content (Log-Of 1) | Select-Object -Skip $f) -match 'state: value ' | Select-Object -First 1)" -replace '^.*state: value \w+ ', ''; "  STATUS: '$said'"
        }
        Go '1BB7' @('1B8A', '0001') 30 'up'
        $listed = Wait-In 1 'server: room listed as (\w+) on \S+, private' 60; Result 'a room made PRIVATE is listed as a private one' ([bool]$listed) "STATUS says '$said'"
        $shown = Wait-In 1 'told the player: The password of your room is  (\S+)' 10; Result 'its host is shown a password' ([bool]$shown)
        if (-not $listed -or -not $shown) { throw 'no private room' }
        $password = $shown.Groups[1].Value; $room = $listed.Groups[1].Value
        if ((Fa-Focus) -eq '0001') { Go '0001' @('1B8A') }
        Use-Copy 2 $id[2]; Go '1B76'; Fa-Form 'connect' $Server; Start-Sleep -Seconds 4; $asked = Fa-LogCount; Go '' @('1BA8') 20
        $has = Wait-In 2 "online: PARTNERSHIP's list has (\d+) private rooms" 5; $mine = Fa-ToRoom (Fa-HostOf $Server (Log-Of 1) "$(Fa-TestFolder $names[0])\online_key.txt") $asked
        Result 'the partner''s list has it, with its host''s name' ($has -and $mine) "$($has.Value), row $($mine.Row) '$($mine.Name)'"
        Go ''; $chosen = Wait-In 2 'online: private: room (\w+) chosen' 10
        if (-not $chosen -or $chosen.Groups[1].Value -ne $room) { throw "copy 2 chose '$($chosen.Value)', not room $room" }
        Type-Password (($password.ToCharArray() | ForEach-Object { if ($_ -eq 'a') { 'b' } else { 'a' } }) -join '')
        $no = Wait-In 2 "private room ${room}: the password was answered with (\d+)" 15; Start-Sleep -Seconds 1
        Result 'a wrong password is refused' ($no -and $no.Groups[1].Value -eq '403' -and (Fa-Focus) -ne '1B8A') "$($no.Value), highlight on $(Fa-Focus)"
        if ((Fa-Focus) -eq '0001') { Go '0001' }; if ((Fa-Overlay) -notmatch '^keyboard, key') { Go '' }   # (the room again)
        Type-Password $password; $yes = Wait-In 2 "private room ${room}: the password was answered with 200" 15; $in = Fa-WaitFocus @('1B8A') 45
        Result 'with the right one the partner is in the lobby, for the same mission' ($yes -and $in -and (Same-Mission 1)) "$($yes.Value), highlight on $(Fa-Focus), missions $script:missionSays"
        Start-Sleep -Seconds 2; Take-Off; Result 'the mission begins on both, with both pilots in it' $script:off (AP-Says)
        throw 'done'
    }
    if ($Kind -eq 'story') { Host-Story } else { Host-Room $row }
    $l = Wait-List 1
    Result $(if ($Kind -eq 'story') { 'PARTNERSHIP beside the story''s mission list makes a room, and the server''s list has it with 1 of 2 players' } else { 'the room is on the server''s list with 1 of 2 players' }) ($l -and $l.players -eq 1) (Json $l)
    Join-Room; Start-Sleep -Seconds 1
    Result "the partner finds the room and enters it: mission $number on both" (Same-Mission $number) $script:missionSays
    if ($Kind -eq 'win') { $l = Wait-List 0; Result 'a full room is not offered to anyone else' (-not $l) (Json $l) }
    Take-Off $(if ($Kind -eq 'story') { @(2) } else { @(2, 1) })
    Result 'the mission begins on both, with both pilots in it' $script:off (AP-Says)
    if (-not $script:off) { throw 'no mission' }
    if ($Kind -eq 'win') {
        Fly @{ 1 = $guns; 2 = $guns } -Blade; Same-End 'success' 240 90; Result 'the mission is won on both, at the same time' $script:ended $script:endSays
        $null = Wait-Said 'state: partnership report: free, won' 60; $null = Wait-Said 'state: mission results' 10; Shot 'page'
        Result 'the same results on both, and the sums are right' ((Same-Page) -and (Wait-Said 'state: partnership report: free, won' 1)) $script:pageSays
        $back = @(Leave-Page @('1B8A')); Result 'both are back in the lobby' ($back.Count -eq 2) "back: $($back -join ', ')"
        Leave-Lobby 2
        $l = Wait-List 1; Result 'the partner leaves the lobby, and the room is offered again with 1 of 2 players' ((Fa-Focus) -in '1B76', '1B77', '1B71', '1BA8', '1BB8' -and $l -and $l.players -eq 1) "copy 2's highlight on $(Fa-Focus), $(Json $l)"
        $now = @{}; foreach ($n in $all) { To-Partnership $n; $now[$n] = Money-Of $n }
        $same = -not @($all | Where-Object { (Save-Of $_) -ne $saved[$_] -or $now[$_] -ne $money[$_] }).Count
        Result 'the free mode gives nothing: saves and money as before' ($same -and $money[1] -gt 0 -and $money[2] -gt 0) "money $($money[1]), $($money[2]) before, $($now[1]), $($now[2]) after"
    }
    if ($Kind -eq 'failure') {
        Fly @{ 1 = $guns; 2 = $guns }; Same-End 'failure' 240 60; Result 'the mission is lost on both, at the same time' $script:ended $script:endSays
        if (-not $script:ended) { throw 'the mission did not end as it should' }
        $lost = Wait-Said 'state: partnership report: free, lost' 60
        $back = @(Leave-Page @('1B8A')); Result 'both are told it is lost, and are back in the lobby' ($lost -and $back.Count -eq 2) "told: $lost, back: $($back -join ', ')"
        Take-Off; Result 'another mission begins from the same lobby' $script:off (AP-Says)
        if (-not $script:off) { throw 'no second mission' }
        Mark-Logs; Stop-Process -Id $id[2] -Force; $gone = Get-Date
        $told = (Wait-Said 'state: opened dialog' 60 @(1)); $after = [math]::Round(((Get-Date) - $gone).TotalSeconds); Start-Sleep -Seconds 1; Shot 'told'
        $back = $false; Use-Copy 1 $id[1]; for ($i = 0; $i -lt 8 -and -not $back; $i++) { if ((Fa-Focus) -eq '0001') { Nav-Keys 'space' }; $back = [bool](Fa-WaitFocus @('1B8A') 5) }
        $l = Wait-List 1
        Result 'the partner''s game is closed in the mission: the host is told, comes back to the lobby, and the room is offered again with 1 of 2 players' ($told -and $back -and $l -and $l.players -eq 1 -and (Said 1 'state: mission over')) "told: $told after $after s, highlight on $(Fa-Focus), $(Json $l)"
        Result 'nothing is saved: saves as before' (-not @($all | Where-Object { (Save-Of $_) -ne $saved[$_] }).Count)
    }
    if ($Kind -eq 'lost') {
        Mark-Logs; $frozen = Get-Process -Id $id[1]; [void][Win.CoopNt]::NtSuspendProcess($frozen.Handle); $gone = Get-Date
        try { $told = Wait-Said 'state: opened dialog' 40 @(2); $after = [math]::Round(((Get-Date) - $gone).TotalSeconds); while (((Get-Date) - $gone).TotalSeconds -lt 40) { Start-Sleep -Milliseconds 500 } } finally { if ([Win.CoopNt]::NtResumeProcess($frozen.Handle)) { throw 'the host''s game could not be set going again' } }   # (its own object kept: a handle alone was closed meanwhile, and the game stood still for good)
        Result 'the host''s game stands still for 40 s: the partner is told the connection is lost' $told "after $after s"
        $told = Wait-Said 'state: opened dialog' 60 @(1); Start-Sleep -Seconds 1; Shot 'told'; $on = @()
        foreach ($n in 2, 1) { Use-Copy $n $id[$n]; for ($i = 0; $i -lt 8 -and (Fa-Focus) -ne '1B8A'; $i++) { if ((Fa-Focus) -eq '0001') { Nav-Keys 'space' }; $null = Fa-WaitFocus @('1B8A') 5 }; $on += "copy ${n}: $(Fa-Focus)" }
        Result 'the host is told too, and both come back to the lobby' ($told -and -not @($on | Where-Object { $_ -notmatch '1B8A$' }).Count) "told: $told, $($on -join ', ')"
        # (each is in a room of their own now: the host's, and the one the partner was left with. Both leave it, back to SEARCH and CREATE)
        foreach ($n in 2, 1) { To-Partnership $n }
        Host-Room $row; Join-Room; Take-Off
        Result 'they play together again: a new room, and its mission begins on both' $script:off (AP-Says)
    }
    if ($Kind -eq 'story') {
        Fly @{ 1 = 'A|X'; 2 = $guns } 15 -Bridges; Same-End 'success' 700 300; Result 'the mission is won on both, at the same time' $script:ended $script:endSays
        if (-not $script:ended) { throw 'the mission did not end as it should' }
        $null = Wait-Said 'state: partnership report: story, won' 60; $null = Wait-Said 'state: mission results' 10; Shot 'page'
        Result 'the same results on both, and the sums are right' ((Same-Page) -and (Wait-Said 'state: partnership report: story, won' 1)) $script:pageSays
        $v = Page-Of 1; $share = @{ 1 = [int]$v[12]; 2 = [int]$v[13] }
        # (the host is asked "Accept mission results?": OK; the partner waits for it)
        Use-Copy 1 $id[1]; for ($i = 0; $i -lt 6 -and (Fa-Focus) -notin '0001', '02BC'; $i++) { if ((Fa-Focus) -in '02FD', '0000') { Nav-Keys 'space' }; $null = Fa-WaitFocus @('02FD', '0001', '02BC') 5; Start-Sleep -Seconds 1 }
        for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '02BC'; $i++) { if ((Fa-Focus) -eq '0001') { Nav-Keys 'space' }; $null = Fa-WaitFocus @('02BC') 4 }
        Use-Copy 2 $id[2]; $null = Fa-WaitFocus @('1B76') 30; Start-Sleep -Seconds 2
        # both save in SYSTEM, where their money is shown: the host's from the mission menu, the partner's from ONLINE
        $script:saving = $true; $now = @{}; foreach ($n in $all) { $now[$n] = Money-Of $n }; $script:saving = $false
        Result 'each pilot has their share of the money' ($share[2] -gt 0 -and -not @($all | Where-Object { $now[$_] -ne $money[$_] + $share[$_] }).Count) "money $($money[1]), $($money[2]) before, shares $($share[1]), $($share[2]), $($now[1]), $($now[2]) after"
        $same = @($all | Where-Object { (Save-Of $_) -eq $saved[$_] }); Result 'both save their game' (-not $same.Count) "not saved: copy $($same -join ', ')"
        # the host's story went on: the first mission of the list is the next one, and a partner's room can be made for it
        Host-Story; $m = Select-String -LiteralPath (Log-Of 1) -Pattern 'state: partnership mission (\d+)' | Select-Object -Last 1; $m = $m.Matches[0].Groups[1].Value
        Result 'the host''s story went on: the next room is for the next mission' ($m -eq '2') "mission $m"
    }
} catch { if ("$_" -ne 'done') { "stopped: $_"; Shot 'stuck' } } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\${Kind}_copy$n.log" -ErrorAction SilentlyContinue; Copy-Item "$script:PadsDir\duel$n.log" "$work\${Kind}_pilot$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
