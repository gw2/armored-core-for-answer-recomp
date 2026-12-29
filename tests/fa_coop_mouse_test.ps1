# Armored Core: For Answer, ONLINE's co-op (PARTNERSHIP) with the mouse alone (only the mission itself is flown with the pads): two copies on this PC
# through the real menus and the matchmaking server. Both load their game, the first makes a room (its conditions, MISSION SELECT, OK), the second searches
# and clicks on it in the list, READY on both, a mission of the free mode is won, its report is closed with a click, and both leave the lobby. A click
# goes to the middle of a button, where the game's own log has it, and what it did comes from the log and the server's list too.
#
#   powershell -File tools\run_tests.ps1 -Coop        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = 13
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"; $first = 2 * $FaPair.Number - 2   # (the co-op tests' own pilots and folders: coop1 and coop2, the second pair's coop3 and coop4)
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_coop$($first + $n)\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
if ($Worker) {   # --- one copy's way to PARTNERSHIP, both at the same time, each in a PowerShell of its own
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; . "$root\tools\fa_mouse_player.ps1"; Use-Copy $Worker $CopyPid
    try {
        if (-not (Fa-MouseTitle -NoLaunch) -or -not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        Click-For 640 508 (On '0006') 20 'MULTIPLAYER'; Answer '0006' (On '23F0'); Start-Sleep -Seconds 1
        Click-For 640 220 (On '0001') 10 'the first save'; $f = Fa-LogCount; Answer '0001'
        if (-not (Fa-WaitLog 'help 0001 Game progress loaded' 15 $f)) { throw 'the save was not loaded' }
        Answer '0001' (On '1B58') -Alone; Press '1B58' (On '1B6C|1B6D|1B71') 40; Start-Sleep -Seconds 1; Press '1B71' (On '1B76|1B77')
        "copy ${Worker}: at PARTNERSHIP"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"; . "$root\tools\fa_mouse_player.ps1"
$all = 1, 2; $id = @{}; $names = "coop$($first + 1)", "coop$($first + 2)"; $mark = @{ 1 = 0; 2 = 0 }
$work = "$root\work\coop"; New-Item -ItemType Directory -Force $work | Out-Null
# (from here on, what both copies say is new)
function Mark-Logs { foreach ($n in $all) { $script:mark[$n] = @(Get-Content (Log-Of $n)).Count } }
function Said([int]$n, [string]$pattern) { Get-Content (Log-Of $n) | Select-Object -Skip $script:mark[$n] | Select-String -Pattern $pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
function Wait-Said([string]$pattern, [double]$Seconds) { $end = (Get-Date).AddSeconds($Seconds); do { if (-not @($all | Where-Object { -not (Said $_ $pattern) }).Count) { return $true }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $false }
# The room as the server's list has it now (asked with copy 1's key).
function On-List { $m = Select-String -LiteralPath (Log-Of 1) -Pattern 'server: room listed as (\w+) on' | Select-Object -Last 1; if (-not $m) { return }
    $key = [regex]::Match((Get-Content "$(Fa-TestFolder $names[0])\online_key.txt" -Raw), '[A-Za-z0-9_-]{32}').Value
    Invoke-RestMethod -Uri "https://$Server/v1/matches?version=6&game=acfa" -Headers @{ 'X-Key' = $key } -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.id -eq $m.Matches[0].Groups[1].Value } }
function Wait-List([int]$want) { $end = (Get-Date).AddSeconds(20); do { $o = On-List; if ($(if ($want) { $o -and $o.players -eq $want } else { -not $o })) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $o }
# MISSION SELECT's list: a row is under the pointer where the list selects it. The last one shown only scrolls with the arrow below the list.
function Point-Mission([int]$Row) {
    for ($page = 0; $page -lt 4; $page++) {
        for ($y = 146; $y -le 370; $y += 43) { Fa-MouseTo 400 $y; Start-Sleep -Milliseconds 400; $at = Select-String -LiteralPath $script:FaLog -Pattern 'state: grid 0BBA selected 0,(\d+)' | Select-Object -Last 1; if ([int]$at.Matches[0].Groups[1].Value -eq $Row) { return $y } }
        Fa-Click 478 383; Start-Sleep -Milliseconds 600
    }
    throw "MISSION SELECT: the pointer did not find row $Row"
}
function Form-Sent([string]$Kind, [double]$Y) {   # (the form comes with the server the pilot was on last: this test's)
    if (-not (Fa-WaitLog "overlay: $Kind form, row" 10 $script:from)) { throw "$($script:who): no $Kind form ($(Fa-Overlay))" }
    if ((Fa-FormServer) -cne $Server) { throw "$($script:who): the $Kind form has the server '$(Fa-FormServer)', not $Server" }
    Start-Sleep -Milliseconds 600; Click-For 344 $Y 'overlay: closed \(accepted\)' 5 "the $Kind form's button"
}
try {
    Nav-PadsStart 2 | Out-Null
    foreach ($n in $all) {
        Remove-Item "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse -Force -ErrorAction SilentlyContinue   # (a fresh copy of the test save; the pilot's key stays)
        $p = Fa-LaunchTest -Copy $names[$n - 1] -Pad $n -Spot 'AB'[$n - 1] -KeepData -GameArgs @("--acfa_online_name=Coop$($first + $n)", '--acfa_log_net=true', "--acfa_net_ip=127.0.0.$($FaPair.Ip1 - 1 + $n)"); $id[$n] = $p.Id
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\mouse_boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 240 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\mouse_boot$n.txt" | ForEach-Object { "  $_" } }
    $there = -not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count
    Result 'both copies load their game and reach ONLINE, PARTNERSHIP with clicks' $there; if (-not $there) { throw 'no way on' }
    # --- the room ---
    Use-Copy 1 $id[1]; $not = Not-Pointed '1B77', '1B76'
    Result 'PARTNERSHIP''s two buttons take the pointer' (-not $not.Count) "not under the pointer: $($not -join ', ')"
    Press '1B77' 'press 1B77'; Form-Sent 'host' 397; if (-not (Fa-WaitFocus @('1BB7') 20)) { throw "copy 1: no conditions (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    $not = Not-Pointed '1B80', '1B83', '1B87', '1BBB', '1B7B', '1B7C', '1BB7'
    Result 'CREATE: every row of the conditions takes the pointer' (-not $not.Count) "not under the pointer: $($not -join ', ')"
    $p = Middle '1B80'; $said = @(foreach ($x in 793, 475) { $f = Fa-LogCount; Fa-Click $x $p[1]; $null = Fa-WaitLog 'state: value 1B80 ' 3 $f; Start-Sleep -Milliseconds 500; "$(Get-Content $script:FaLog | Select-Object -Skip $f | Select-String 'state: value 1B80 (.*\S)' | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Groups[1].Value })" })
    Result 'STATUS''s right arrow changes it, and its left one changes it back' ($said[0] -and $said[1] -and $said[0] -cne $said[1]) "'$($said -join "', then '")'"
    Press '1B7B' (On '0BBA'); Start-Sleep -Seconds 1; $y = Point-Mission 5; Click-For 400 $y (On '1BB7') 10 'the sixth mission'
    $f = Fa-LogCount; Press '1BB7' (On '1B8A') 30; $listed = Fa-WaitLog 'server: room listed as' 60 $f; $l = Wait-List 1
    Result 'MISSION SELECT: a click chooses a mission, and OK makes a room for it, which is on the server''s list' ([bool]$listed -and $l -and $l.players -eq 1 -and [bool](Said 1 'state: partnership mission 7\b')) "$(Said 1 'state: partnership mission.*'), the list has: $($l | ConvertTo-Json -Compress)"
    # --- the partner ---
    Use-Copy 2 $id[2]; Press '1B76' 'press 1B76'; Form-Sent 'connect' 333; if (-not (Fa-WaitFocus @('1BB8') 20)) { throw "copy 2: no conditions (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    $not = Not-Pointed '1B7D', '1B83', '1B87', '1BBB', '1B7B', '1BB8'
    Result 'SEARCH: every row of its conditions takes the pointer' (-not $not.Count) "not under the pointer: $($not -join ', ')"
    $asked = Fa-LogCount; Press '1BB8' (On '1BA8') 25; $mine = Fa-RoomOf (Log-Of 1); $r = $null
    $end = (Get-Date).AddSeconds(8); while (-not $r -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 300; $r = @((Fa-RoomRows @(Get-Content $script:FaLog | Select-Object -Skip $asked)).Values | Where-Object { $_.Room -eq $mine }) | Select-Object -First 1 }
    if (-not $r -or $r.Row -gt 5) { throw "room $mine is not among the first rows of the list" }
    Click-For 612 (145 + 43 * $r.Row) (On '1B8A') 45 'the room'; Start-Sleep -Seconds 2
    $m = @(foreach ($n in $all) { "$(Said $n 'state: partnership mission \d+')" })
    Result 'a click on the room in the list goes into its lobby, for the same mission' ($m[0] -and $m[0] -eq $m[1]) ($m -join ' and ')
    # --- the lobby and the mission ---
    Use-Copy 1 $id[1]; $not = Not-Pointed '1B95', '1B96', '1B94', '1B8A'
    Result 'the lobby''s buttons take the pointer' (-not $not.Count) "not under the pointer: $($not -join ', ')"
    Mark-Logs; foreach ($n in 2, 1) { Use-Copy $n $id[$n]; Press '1B8A' 'press 1B8A' }
    $off = (Wait-Said 'state: mission begins' 60) -and (Wait-Said 'state: mission AP [1-9]\d* [1-9]\d* ' 30)
    Result 'READY with a click on both: the mission begins, with both pilots in it' $off "copy 1: '$(Said 1 'mission AP .*')', copy 2: '$(Said 2 'mission AP .*')'"; if (-not $off) { throw 'no mission' }
    foreach ($n in $all) { Use-Copy $n $id[$n]; Fa-MousePark
        # (as tests\fa_coop_test.ps1 -Kind win: the test save's blades)
        Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$(Log-Of $n)`"", '-Fire', '"RightShoulder|LeftShoulder"', '-Boost', '-Alone', '-Seconds', '700', '-Blade', '-Every', '0.8', '-Near', '5', '-Far', '45' }
    $end = (Get-Date).AddSeconds(240); $last = ''; $since = Get-Date
    while ((Get-Date) -lt $end -and -not (Wait-Said 'state: mission result \w+' 1)) { $ap = "$(Said 1 'mission AP .*') $(Said 2 'mission AP .*') $(Said 1 'mission enemy AP -?\d+')"; if ($ap -ne $last) { $last = $ap; $since = Get-Date }; if (((Get-Date) - $since).TotalSeconds -gt 90) { break } }
    $won = @($all | Where-Object { "$(Said $_ 'mission result \w+')" -eq 'mission result success' }); Result 'the mission is won on both' ($won.Count -eq 2) "won on: $($won -join ', '); $last"
    # --- its report, and out again ---
    if (-not (Wait-Said 'state: partnership report: ' 60) -or -not (Wait-Said 'state: mission results' 10)) { throw 'no report on both' }
    Start-Sleep -Seconds 3; $taken = @(); foreach ($n in $all) { Use-Copy $n $id[$n]; $f = Fa-LogCount; Fa-Click 640 600; if (Fa-WaitLog 'click on a message without buttons' 3 $f) { $taken += $n } }
    $back = @(foreach ($n in $all) { Use-Copy $n $id[$n]; for ($i = 0; $i -lt 8 -and -not (Fa-WaitFocus @('1B8A') 4); $i++) { if ((Fa-Focus) -eq '0000') { Fa-Click 640 600 } }; if ((Fa-Focus) -eq '1B8A') { $n } })
    Result 'its report takes the click on both, and both are back in the lobby' ($taken.Count -eq 2 -and $back.Count -eq 2) "click taken: $($taken -join ', '), back: $($back -join ', ')"; if ($back.Count -ne 2) { throw 'no lobby' }
    Start-Sleep -Seconds 2; $out = @(foreach ($n in 2, 1) { Use-Copy $n $id[$n]; Press '1B94' (On '0002'); Answer '0001'; if (Fa-WaitFocus @('1B76', '1B77', '1B71', '1BA8', '1BB8') 20) { $n } })
    $l = Wait-List 0; Result 'RETURN and OK with clicks: both leave the lobby, and the room is off the list' ($out.Count -eq 2 -and -not $l) "out: $($out -join ', '), the list has: $($l | ConvertTo-Json -Compress)"
    Result 'neither copy closed or crashed' (-not @($all | Where-Object { -not (Get-Process -Id $id[$_] -ErrorAction SilentlyContinue) -or (Select-String -LiteralPath (Log-Of $_) -Pattern '\[acfa\] crash:' -Quiet) }).Count)
} catch { "stopped: $_"; foreach ($n in $all) { if ($id[$n] -and (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue)) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "coop\mouse_stuck_$n" | Out-Null } } } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\mouse_copy$n.log" -ErrorAction SilentlyContinue; Copy-Item "$script:PadsDir\duel$n.log" "$work\mouse_pilot$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
