# Armored Core: For Answer, ONLINE's RANKED MATCH and PRIVATE rooms: two or four copies on this PC through the real menus and the matchmaking
# server, each with its own controller, folder, pilot (Team1 to 4, kept from run to run; marked on the
# server as test pilots, server/README.md of Armored Core 4: their matches count from one address) and window spot. Everything is judged by the copies'
# logs and by what the server says when it is asked.
#   -Kind duel      both choose RANKED MATCH, 1 VS 1; the server puts them together, one hosts, the other enters by itself; they fight; the
#                   result counts for the 1 VS 1 leaderboard and not for the other, and for the pilots' statistics (shots, parts, schematic);
#                   then LEADERBOARDS shows it in the game
#   -Kind points    one of the matches of tests\fa_ranked_points_test.ps1, which starts this file for each: 1 VS 1 between Rival1 to 4, the two of -Pair
#   -Kind address   the same match between two pilots who are not marked as test pilots (House1 and 2, kept too), as two players in one house: the server
#                   counts it in their statistics, says that it is not rated, and neither leaderboard changes
#   -Kind four      the same with four copies and 4 PILOTS, for the other leaderboard
#   -Kind private   the first makes a PRIVATE room and is shown its password; the second finds it marked PRIVATE on the list, is refused with a
#                   wrong password, and enters with the right one, typed with the pad. The host's port (5013 or 5014) is taken by this test all along:
#                   (the list shows the ping of the room's host to the server, and "-" for a second room, whose host sends none;
#                   that one has the widest name there can be, 24 times W, and it ends before the ping)
#                   the room has to be on a free one, by itself, and the other has to come in all the same
#   -Kind messages  what ONLINE tells the players about finding a room: the first makes a room while this address has all the listings the server
#                   gives it (three PRIVATE ones, made here and taken away again), and is told it is not on the list; once there is space it is
#                   told that it is; then INVITE, as the host, and as the player who has the room after the host left. Not a word about an address
#
#   powershell -File tools\run_tests.ps1 -Ranked        (this file is run by it, once for each kind; -Messages for the kind messages)
#   ... -Count   prints how many results it gives, and runs nothing
param([ValidateSet('duel', 'four', 'private', 'messages', 'address', 'points')][string]$Kind = 'duel', [string]$Pair = '1,2,3,4', [string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = @{ duel = 13; four = 11; private = 12; messages = 8; address = 10; points = 11 }[$Kind]
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$Players = if ($Kind -eq 'four') { 4 } else { 2 }
$match = if ($Kind -eq 'four') { '4 PILOTS' } else { '1 VS 1' }
$board = if ($Kind -eq 'four') { 'multi' } else { 'duel' }; $other = if ($Kind -eq 'four') { 'duel' } else { 'multi' }
# (the pilots and the copies' folders: Team1 to 4 and Rival1 to 4 are marked on the server as test pilots; House1 and 2 are not, so the server treats them as any two players)
$crew = @{ address = 'house'; points = 'rival' }[$Kind]; if (-not $crew) { $crew = 'team' }; $numbers = @($Pair -split ',' | ForEach-Object { [int]$_ })
function Name-Of([int]$n) { "$((Get-Culture).TextInfo.ToTitleCase($crew))$($numbers[$n - 1])" }
function Kept-Of([int]$n) { "$env:USERPROFILE\ac4_team_online\$(if ($crew -ne 'team') { $crew })$($numbers[$n - 1])" }   # (where a pilot's key is kept, for both games)
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_$crew$n\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
if ($Worker) {   # --- one copy's way to ONLINE's menu, all copies at the same time, each in a PowerShell of its own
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
        Go '1B58' @('1B6C', '1B6D', '1B71')
        if ($Kind -in 'private', 'messages') { Go '1B6D' @('1B7A', '1B76', '1B77') }
        "copy ${Worker}: at ONLINE"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
. "$root\tools\fa_match_check.ps1"
$all = 1..$Players; $id = @{}; $names = @($all | ForEach-Object { "$crew$_" })
$work = "$root\work\ranked"; New-Item -ItemType Directory -Force $work | Out-Null
function Last-In([int]$n, [string]$rx) { Select-String -LiteralPath (Log-Of $n) -Pattern $rx | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
function Wait-In([int]$n, [string]$rx, [int]$Seconds) { $end = (Get-Date).AddSeconds($Seconds); do { $m = Last-In $n $rx; if ($m) { return $m }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end); $null }
# Takes a UDP port, as another program on this PC would, before a copy hosts on it: with a server set the game has to host on a free one by itself.
# (one that is taken already, by another test's copy, does as well)
function Take-Port([int]$port) {
    $s = New-Object Net.Sockets.Socket ([Net.Sockets.AddressFamily]::InterNetwork), ([Net.Sockets.SocketType]::Dgram), ([Net.Sockets.ProtocolType]::Udp)
    $s.ExclusiveAddressUse = $true
    try { $s.Bind((New-Object Net.IPEndPoint ([Net.IPAddress]::Any), $port)); "  port $port is taken by this test" | Write-Host } catch { "  port $port is taken already: $_" | Write-Host }
    $s
}
function Key-Of([int]$n) { [regex]::Match((Get-Content "$(Fa-TestFolder "$crew$n")\online_key.txt" -Raw), '[A-Za-z0-9_-]{32}').Value }
function Ask([string]$path) { try { Invoke-RestMethod -Uri "https://$Server$path" -Headers @{ 'X-Key' = (Key-Of 2) } -TimeoutSec 15 | ForEach-Object { $_ } } catch { "  asking for ${path}: $_" | Write-Host; $null } }
# One pilot's row of a leaderboard, and the pilot's statistics, as the server has them now.
function Row-Of([string]$which, [int]$n) { $r = Ask "/v1/leaderboard?game=acfa&limit=100&board=$which" | Where-Object { $_.name -eq (Name-Of $n) } | Select-Object -First 1; [pscustomobject]@{ Wins = [int]$r.wins; Losses = [int]$r.losses; Draws = [int]$r.draws } }
function Sums([string]$which) { $s = @($all | ForEach-Object { $r = Row-Of $which $_; $r.Wins + $r.Losses + $r.Draws }); ,$s }
# The same pilots' points and results on both leaderboards, in one line; nothing if the server did not answer.
function Points { $s = @(foreach ($which in $board, $other) { $rows = @(Ask "/v1/leaderboard?game=acfa&limit=100&board=$which"); if (-not $rows.Count) { return '' }; foreach ($n in $all) { $r = $rows | Where-Object { $_.name -eq (Name-Of $n) } | Select-Object -First 1; "$which $(Name-Of $n): $(if ($r) { "$($r.rating) points, $($r.wins)/$($r.losses)/$($r.draws)" } else { 'not on it' })" } }); $s -join ', ' }
# "...": OK on a copy that shows a message (0001).
function Clear-Note([int]$n, [int]$Seconds) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('0001') $Seconds) { Start-Sleep -Milliseconds 700; Nav-Keys 'space'; Start-Sleep -Milliseconds 900 } }
# The ranked form: MATCH is its second row; right on it goes to the next kind.
function Ranked-Form {
    $end = (Get-Date).AddSeconds(15); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^ranked form, row') { Start-Sleep -Milliseconds 100 }
    if ((Fa-Overlay) -notmatch '^ranked form, row') { throw "$($script:who): RANKED MATCH's form did not come up ($(Fa-Overlay))" }
    Start-Sleep -Milliseconds 500
    if ((Fa-FormServer) -cne $Server) { throw "$($script:who): the form does not say $Server ($(Fa-Overlay))" }
    $why = Fa-OverlayTo 'w' 'row 0 '; if ($why) { throw $why }
    $why = Fa-OverlayTo 's' 'row 1 '; if ($why) { throw $why }
    $why = Fa-OverlayTo 'd' "match '$match'"; if ($why) { throw $why }
}
try {
    Nav-PadsStart $Players | Out-Null
    foreach ($n in $all) {
        $k = "$(Fa-TestFolder "$crew$n")\online_key.txt"; $kept = "$(Kept-Of $n)\online_key.txt"
        if (($Kind -eq 'points' -or -not (Test-Path $k)) -and (Test-Path $kept)) { New-Item -ItemType Directory -Force (Split-Path $k) | Out-Null; Copy-Item $kept $k }
        $p = Fa-LaunchTest -Copy "$crew$n" -Pad $n -KeepData -GameArgs "--acfa_online_name=$(Name-Of $n)", '--acfa_log_net=true', "--acfa_net_ip=127.0.0.$($FaPair.Ip1 - 1 + $n)"
        $id[$n] = $p.Id
        $at = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ }); if ($at.Count -ge $n) { $keep = $env:TEST_PLACES; $env:TEST_PLACES = $at[$n - 1]; Fa-PlaceTest $p.Id 'B'; $env:TEST_PLACES = $keep }
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Kind', $Kind, '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\boot$n.txt" | ForEach-Object { "  $_" } }
    Result "all $Players copies reach ONLINE" (-not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count)

    if ($Kind -eq 'private') {
        # --- the host: CREATE MATCH, STATUS on PRIVATE (the first row), OK ---
        Use-Copy 1 $id[1]
        $port = [int](@(Get-Content "$(Fa-TestFolder 'team1')\online.txt") -match '^port=\d+$' -replace '^port=', '')[0]; $taken = Take-Port $port
        Go '1B77'; Fa-Form 'host' $Server
        if (-not (Fa-WaitFocus @('1B80', '1BB2') 20)) { throw "no conditions page after the form (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; $said = ''
        for ($i = 0; $i -lt 4 -and $said -notmatch 'PRIVATE'; $i++) {
            $from = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 700
            $said = "$(@(Get-Content (Log-Of 1) | Select-Object -Skip $from) -match 'state: value ' | Select-Object -First 1)" -replace '^.*state: value \w+ ', ''; "  row $(Fa-Focus): '$said'"
        }
        Go '1BB2' @('1B8A', '0001') 30 'up'
        $listed = Wait-In 1 'server: room listed as (\w+) on \S+, private' 60
        Result 'a room made PRIVATE is listed as a private one' ([bool]$listed) "STATUS says '$said'"
        $free = Last-In 1 "\[tunnel\] port $port is taken: hosting on the free port (\d+)"; $on = Last-In 1 'online: hosting on port (\d+)'
        Result 'its port is taken, and the game takes a free one' ($free -and $on -and [int]$on.Groups[1].Value -ne $port -and $on.Groups[1].Value -eq $free.Groups[1].Value) "$($free.Value) / $($on.Value)"
        $shown = Wait-In 1 'told the player: The password of your room is  (\S+)' 10
        Result 'its host is shown a password' ([bool]$shown)
        if (-not $listed -or -not $shown) { throw 'no private room' }
        $password = $shown.Groups[1].Value; $room = $listed.Groups[1].Value
        Clear-Note 1 5
        # (a second room, as an older game lists it: without its host's ping, and with the widest name)
        $script:older = try { Fa-WidestRoom $Server } catch { "  the second room: $_" | Write-Host }
        # --- the other: CUSTOM MATCH, the room, a wrong password, the right one ---
        Use-Copy 2 $id[2]
        Go '1B76'; Fa-Form 'connect' $Server; Start-Sleep -Seconds 5
        Nav-Keys 'up'; Start-Sleep -Milliseconds 500; $asked = Fa-LogCount; Go '' @('1BA8') 20
        $rooms = Last-In 2 'online: the list has (\d+) rooms, (\d+) of them private'
        Result 'the other copy''s list has it, as a private one' ($rooms -and [int]$rooms.Groups[2].Value -ge 1) "$($rooms.Value)"
        # (the rows by their hosts' names: rooms of others may be on the list too)
        $called = Fa-HostOf $Server (Log-Of 1) "$(Fa-TestFolder 'team1')\online_key.txt"; $end = (Get-Date).AddSeconds(8)
        do { Start-Sleep -Milliseconds 300; $rows = @((Fa-RoomRows @(Get-Content (Log-Of 2) | Select-Object -Skip $asked)).Values | Sort-Object Row); $mine = $rows | Where-Object { $_.Name -ceq $called } | Select-Object -Last 1; $second = $rows | Where-Object { $script:older -and $_.Name -ceq $script:older.Name } | Select-Object -Last 1 } while (-not ($mine -and $second) -and (Get-Date) -lt $end)
        $of = @(Select-String -LiteralPath (Log-Of 1) -Pattern "server: this host's ping to it is (\d+) ms" | ForEach-Object { "$($_.Matches[0].Groups[1].Value) ms" })
        $says = @($rows | ForEach-Object { "row $($_.Row) '$($_.Name)' '$($_.Ping)'" }) -join ', '
        Result 'its row shows the ping its host measured to the server' ($mine -and $of -contains $mine.Ping) "$says; the host measured $($of -join ', ')"
        Result 'a room whose host sends no ping is shown with -' ($second -and $second.Ping -ceq '-') $says
        $why = Fa-WidestDrawn (Log-Of 2) $script:older
        Result 'the widest name is drawn whole and ends before the ping' (-not $why) $why
        Nav-Shot 'ranked\private_list' | Out-Null
        function Type-Password([string]$text) {
            $end = (Get-Date).AddSeconds(10); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^keyboard, key') { Start-Sleep -Milliseconds 100 }
            if ((Fa-Overlay) -notmatch '^keyboard, key') { throw "copy 2: nothing asks for the password ($(Fa-Overlay))" }
            Start-Sleep -Milliseconds 500
            foreach ($c in $text.ToLowerInvariant().ToCharArray()) { $why = Fa-OverlayKey "$c"; if ($why) { throw $why }; if (-not (Fa-OverlayPress 'space')) { throw "A on the key $c typed nothing ($(Fa-Overlay))" } }
            $why = Fa-OverlayKey 'OK'; if ($why) { throw $why }
            [void](Fa-OverlayPress 'space')
        }
        $null = Fa-ToRoom $called $asked; Go ''
        $chosen = Wait-In 2 'online: private: room (\w+) chosen' 10
        if (-not $chosen -or $chosen.Groups[1].Value -ne $room) { throw "copy 2 chose $($chosen.Value), not room $room" }
        $wrong = ($password.ToCharArray() | ForEach-Object { if ($_ -eq 'a') { 'b' } else { 'a' } }) -join ''
        Type-Password $wrong
        $no = Wait-In 2 "private room ${room}: the password was answered with (\d+)" 15
        Start-Sleep -Seconds 1
        Result 'a wrong password is refused' ($no -and $no.Groups[1].Value -eq '403' -and (Fa-Focus) -ne '1B8A') "$($no.Value), highlight on $(Fa-Focus)"
        if ((Fa-Focus) -eq '0001') { Go '0001' }
        if ((Fa-Overlay) -notmatch '^keyboard, key') { Go '' }   # (the room again)
        $end = (Get-Date).AddSeconds(5)
        while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^keyboard, key') { Start-Sleep -Milliseconds 100 }
        if ((Fa-Overlay) -notmatch "text ''") { $why = Fa-OverlayKey 'DELETE'; if ($why) { throw $why }; $why = Fa-OverlayTo 'space' "text ''" 60; if ($why) { throw $why } }
        Type-Password $password
        $yes = Wait-In 2 "private room ${room}: the password was answered with 200" 15
        Result 'the right one is taken' ([bool]$yes)
        Result 'and the copy is in the lobby' (Fa-WaitFocus @('1B8A') 45) "highlight on $(Fa-Focus)"
        $last = @((Fa-RoomRows @(Get-Content (Log-Of 2) | Select-Object -Skip $asked)).Values | Where-Object { $_.Name -ceq $called }) | Select-Object -Last 1
        Result 'its ping stayed in the list until then' ($last -and $of -contains $last.Ping) "row $($last.Row) '$($last.Name)' '$($last.Ping)'"
    } elseif ($Kind -eq 'messages') {
        # What a copy told its player, the lines of each message joined with " / " (the log has a message over several lines).
        function Told([int]$n) {
            $lines = @(Get-Content (Log-Of $n)); $m = $null
            foreach ($l in $lines) { if ($l -match 'told the player: (.*)$') { if ($m) { $m }; $m = $Matches[1] } elseif ($m -and $l -notmatch '^\[\d') { $m += " / $l" } elseif ($m) { $m; $m = $null } }
            if ($m) { $m }
        }
        function Wait-Told([int]$n, [string]$text, [int]$Seconds) { $end = (Get-Date).AddSeconds($Seconds); do { if (@(Told $n) -ccontains $text) { return $true }; Start-Sleep -Milliseconds 300 } while ((Get-Date) -lt $end); $false }
        # The lobby's MEMBERS, then INVITE.
        function Press-Invite { Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15; Go '1B93' }
        # --- this address' listings are all taken; then the host's room ---
        $held = @(); $headers = @{ 'X-Key' = (Key-Of 2) }
        try {
            for ($i = 0; $i -lt 3; $i++) {
                try { $held += (Invoke-RestMethod -Method Post -Uri "https://$Server/v1/matches" -Headers $headers -ContentType 'application/json' -TimeoutSec 15 -Body "{`"port`": $($FaPair.Port), `"version`": `"6`", `"game`": `"acfa`", `"private`": true, `"sealed`": 2, `"max_players`": 2}").id } catch { "  listing $($i + 1): $_" }
            }
            "  listings held by this test: $($held.Count)"
            Use-Copy 1 $id[1]
            Go '1B77'; Fa-Form 'host' $Server
            if (-not (Fa-WaitFocus @('1B80', '1BB2') 20)) { throw "no conditions page after the form (highlight on $(Fa-Focus))" }
            # (a room for four: in a full one the game takes INVITE away. PLAYERS is the third row)
            Start-Sleep -Seconds 1; $said = ''
            for ($i = 0; $i -lt 8 -and (Fa-Focus) -in '1BB2', '1B80', '1B83'; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
            for ($i = 0; $i -lt 8 -and $said -notmatch '^4 PLAYERS'; $i++) {
                $from = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 700
                $said = "$(@(Get-Content (Log-Of 1) | Select-Object -Skip $from) -match 'state: value ' | Select-Object -First 1)" -replace '^.*state: value \w+ ', ''; "  row $(Fa-Focus): '$said'"
                if ($said -and $said -notmatch 'PLAYERS') { break }
            }
            if ($said -notmatch '^4 PLAYERS') { throw "PLAYERS did not go to 4 ('$said')" }
            Go '1BB2' @('1B8A', '0001') 30 'up'
            $why = Wait-In 1 'server: room not listed: (.+)$' 30
            $not = "Your room is not on the server's list. / $("$($why.Groups[1].Value)".Trim()). / Nobody new can join until it is. Trying again every 20 seconds."
            Result 'a host whose room is not listed is told so, and why' ($why -and (Wait-Told 1 $not 5)) "told: $(@(Told 1) -join ' | ')"
        } finally {
            foreach ($h in $held) { try { $null = Invoke-RestMethod -Method Delete -Uri "https://$Server/v1/matches/$h" -Headers $headers -TimeoutSec 15 } catch { "  listing $h was not taken away: $_" } }
        }
        Clear-Note 1 5
        $listed = Wait-In 1 'server: room listed as (\w+) on' 45
        Result 'with space for it the room is listed, and the host is told' ($listed -and (Wait-Told 1 "Your room is on the server's list now." 5)) "told: $(@(Told 1) -join ' | ')"
        if (-not $listed) { throw 'no room' }
        Clear-Note 1 5
        # --- INVITE, as the host ---
        Use-Copy 1 $id[1]; Press-Invite
        Result 'INVITE tells the host: CUSTOM MATCH, and the server' (Wait-Told 1 "Friends find this room with CUSTOM MATCH on / $Server." 10) "told: $(@(Told 1) -join ' | ')"
        Nav-Shot 'ranked\invite_host' | Out-Null
        # --- the other joins as INVITE says, and presses INVITE too ---
        Use-Copy 2 $id[2]
        Go '1B76'; Fa-Form 'connect' $Server; Start-Sleep -Seconds 5
        Nav-Keys 'up'; Start-Sleep -Milliseconds 500; $asked = Fa-LogCount; Go '' @('1BA8') 20; $null = Fa-ToRoom (Fa-HostOf $Server (Log-Of 1) "$(Fa-TestFolder 'team1')\online_key.txt") $asked; Go ''
        $in = Fa-WaitFocus @('1B8A') 45
        Result 'the other finds the room that way and is in the lobby' $in "highlight on $(Fa-Focus)"
        if (-not $in) { throw 'copy 2 is not in the lobby' }
        # (the game offers INVITE to a match's host only. The host leaves with RETURN: the other has the room now, and INVITE with it)
        Start-Sleep -Seconds 2; Use-Copy 1 $id[1]
        for ($i = 0; $i -lt 6 -and (Fa-Focus) -notin '1B8A', '1B95', '1B96', '1B94'; $i++) { Nav-Keys 'backspace'; Start-Sleep -Milliseconds 900 }
        Go '1B94'; $end = (Get-Date).AddSeconds(20)
        while ((Get-Date) -lt $end -and (Fa-Focus) -notin '1B7A', '1B76', '1B77') { $f = Fa-Focus; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' }; Start-Sleep -Milliseconds 700 }
        Result 'the host leaves, and the other is told that it is the host now' (Wait-Told 2 'The host left. / You are the host now.' 40) "copy 1 on $(Fa-Focus), told: $(@(Told 2) -join ' | ')"
        Use-Copy 2 $id[2]; Clear-Note 2 5; Press-Invite
        Result 'INVITE then tells the new host how friends find the room' (Wait-Told 2 "Friends find this room with CUSTOM MATCH on / $Server." 10) "told: $(@(Told 2) -join ' | ')"
        Nav-Shot 'ranked\invite_taken_over' | Out-Null
        $said = @(foreach ($n in $all) { Told $n }); $said | ForEach-Object { "  told: $_" }
        Result 'no message speaks of an address' ($said.Count -ge 4 -and -not @($said -replace 'too many listings from this address' -match '(?i)address|\bIP\b').Count) ($said -join ' | ')
    } else {
        $points = Points; $before = @{ $board = (Sums $board); $other = (Sums $other) }; "  results on the server before: $board $($before[$board] -join ' '), $other $($before[$other] -join ' ')"
        # --- all choose RANKED MATCH; the last START of all is pressed with the others waiting ---
        foreach ($n in $all) { Use-Copy $n $id[$n]; Go '1B6C' @() 20 'w'; Ranked-Form; "  copy ${n}: $(Fa-Overlay)" }
        foreach ($n in $all) { Use-Copy $n $id[$n]; Nav-Keys 'enter'; if ($n -lt $Players) { $null = Wait-In $n 'server: waiting for a ranked match of' 20 } }
        $waiting = @($all | Where-Object { Wait-In $_ "server: waiting for a ranked match of $Players on" 20 })
        Result "every copy waits on the server for a match of $Players" ($waiting.Count -eq $Players) "waiting: $($waiting -join ', ')"
        $till = (Get-Date).AddSeconds(30); $roles = @(foreach ($n in $all) { $m = Wait-In $n 'server: opponents found: this copy (hosts|joins)' ([math]::Max(1, ($till - (Get-Date)).TotalSeconds)); if ($m) { $m.Groups[1].Value } else { '-' } })
        Result 'the server puts them together: one hosts, the others join' (@($roles -eq 'hosts').Count -eq 1 -and @($roles -eq 'joins').Count -eq $Players - 1) ($roles -join ', ')
        $hostCopy = [array]::IndexOf($roles, 'hosts') + 1; if (-not $hostCopy -or $roles -contains '-') { throw 'the copies were not put together' }
        $till = (Get-Date).AddSeconds(60); $in = @(foreach ($n in $all) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('1B8A') ([math]::Max(1, ($till - (Get-Date)).TotalSeconds))) { $n } })
        Result 'all are in the lobby, without choosing anything' ($in.Count -eq $Players) "in: $($in -join ', ')"
        $room = (Wait-In $hostCopy 'server: room listed as (\w+) on' 5).Groups[1].Value
        $public = @(Ask '/v1/matches?version=6&game=acfa' | Where-Object { $_.id -eq $room })
        Result 'the room is on nobody else''s list' ($room -and -not $public.Count) "room '$room'"
        if ($in.Count -ne $Players) { throw 'not everybody is in the lobby' }
        # --- RULES: DESERT and unlimited bullets, as in the other fights; READY; the host's START ---
        Use-Copy $hostCopy $id[$hostCopy]
        Go '1B95' @('1B81') 15
        foreach ($r in @(@('1B7E', 'UNLIMITED', 3), @('1B85', 'DESERT', 20))) {
            if (-not (Fa-FocusTo $r[0])) { throw "RULES: $($r[0]) could not be reached (highlight on $(Fa-Focus))" }
            $from = Fa-LogCount; for ($i = 0; $i -lt $r[2] -and -not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 0.3 $from); $i++) { Nav-Keys 'right'; Start-Sleep -Milliseconds 500 }
            if (-not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 1 $from)) { throw "RULES: $($r[1]) did not come up" }
        }
        Go '1BB4'; foreach ($n in $all) { Clear-Note $n 15 }
        foreach ($n in @($all | Where-Object { $_ -ne $hostCopy }) + $hostCopy) { Use-Copy $n $id[$n]; Go '1B8A'; Start-Sleep -Milliseconds 500 }
        Use-Copy $hostCopy $id[$hostCopy]; $end = (Get-Date).AddSeconds(12)
        while ((Get-Date) -lt $end -and -not (Fa-WaitLog 'state: match AP' 1 0)) { $f = Fa-Focus; "  the host: highlight on $f"; if ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' } elseif ($f -in '0001', '0006', '1B9F') { Nav-Keys 'space' } }
        foreach ($n in $all) {
            $how = if ($Players -eq 2) { if ($n -eq 1) { '-Finish' } else { '' } } else { '-Alone' }
            Start-Process powershell -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$root\tools\pad_duel.ps1`" -Pad $n -PadsDir `"$script:PadsDir`" -Log `"$(Log-Of $n)`" -Fire A,X -First LeftShoulder $how" | Out-Null
        }
        # --- to the end ---
        $over = 'online: match over: pilot (\d+) of (\d+): (win|loss|draw), AP (-?\d+), kills (\d+), deaths (\d+), (\d+) s'; $end = (Get-Date).AddMinutes(7)
        while ((Get-Date) -lt $end -and @($all | Where-Object { -not (Last-In $_ $over) }).Count -and @($all | Where-Object { Get-Process -Id $id[$_] -ErrorAction SilentlyContinue }).Count -eq $Players) { Start-Sleep -Seconds 1 }
        $res = @(foreach ($n in $all) { $m = Last-In $n $over; "  copy ${n}: $($m.Value)" | Write-Host; if ($m) { $m.Groups[3].Value } })
        Result 'the match is played to its end on every copy, with results that fit' ($res.Count -eq $Players -and ((@($res -eq 'win').Count -eq 1 -and @($res -eq 'loss').Count -eq $Players - 1) -or @($res -eq 'draw').Count -eq $Players)) ($res -join ', ')
        $knows = @($all | ForEach-Object { Last-In $_ "server: it knows the $Players pilots of match \d+: 200" }).Count; $saw = @($all | Where-Object { (Last-In $_ 'match over: the others: (.*)$').Value -match "^match over: the others: (win|loss|draw) \d+(, (win|loss|draw) \d+){$($Players - 2)}\s*$" })
        Result 'the host tells the server who plays, and every copy says what it saw of the others' ($knows -eq 1 -and $saw.Count -eq $Players) "copies that told the server: $knows; copies that saw all the others: $($saw -join ', ')"
        $told = @(foreach ($n in $all) { "$((Wait-In $n 'server: \w+ reported for room .*$' 40).Value)" })
        $watch = @(foreach ($n in $all) { Fa-JudgeWatch (Log-Of $n) "copy $n" })   # (the cheat detection, on honest pilots)
        $counts = if ($Kind -eq 'address') { '"counted, but not rated: pilots on one address"' } else { '"counted"' }
        Result "every copy reports it, and the server counts it once$(if ($Kind -eq 'address') { ', but does not rate it: the pilots are on one address' })" (@($told -match ' 200 ').Count -eq $Players -and @($told -match $counts).Count -eq 1 -and -not $watch.Count) (($told + $watch) -join ' | ')
        $after = @{ $board = (Sums $board); $other = (Sums $other) }; "  results on the server after: $board $($after[$board] -join ' '), $other $($after[$other] -join ' ')"
        if ($Kind -eq 'address') {
            $now = Points; "  points before: $points"; "  points after:  $now"
            Result 'neither leaderboard has a result or a point more' ($now -and $now -ceq $points) "before $points; after $now"
        } else {
        $one = @($all | Where-Object { $after[$board][$_ - 1] -eq $before[$board][$_ - 1] + 1 })
        Result "each pilot has one result more on the $match leaderboard" ($one.Count -eq $Players) "before $($before[$board] -join ' '), after $($after[$board] -join ' ')"
        Result 'and none on the other' (-not (Compare-Object $before[$other] $after[$other] -SyncWindow 0)) "before $($before[$other] -join ' '), after $($after[$other] -join ' ')"
        }
        # --- the statistics: the shots each copy says it counted, and what it flew ---
        $bad = @(foreach ($n in $all) {
            $f = Last-In $n "match over: flown '([^']*)', (\d+) shots, (\d+) parts: (.*)$"
            $said = @(Select-String -LiteralPath (Log-Of $n) -Pattern 'state: shot (\d+) ').Count
            "  copy ${n}: $($f.Value)" | Write-Host
            $s = Ask "/v1/pilots/$(Name-Of $n)/statistics?game=acfa"
            if (-not $f) { "copy ${n}: nothing flown" } elseif ([int]$f.Groups[2].Value -lt 1 -or -not $said) { "copy ${n}: $($f.Groups[2].Value) shots" }
            elseif ([int]$f.Groups[3].Value -lt 11) { "copy ${n}: $($f.Groups[3].Value) parts" }
            elseif (-not $s -or $s.shots -lt [int]$f.Groups[2].Value -or -not @($s.parts).Count -or @($s.schematics | ForEach-Object { $_.name }) -cnotcontains $f.Groups[1].Value) { "copy ${n}: the server has $($s | ConvertTo-Json -Compress -Depth 4)" }
        })
        Result 'the pilots'' statistics have the shots, the parts and the schematic of the match' (-not $bad.Count) ($bad -join ' | ')
        if ($Kind -eq 'duel') {
            # --- the notice, out of the lobby, LEADERBOARDS, 1 VS 1 ---
            $note = @($all | Where-Object { Wait-In $_ 'told the player: This ranked match is over' 5 })
            Result 'both are told that the match is over' ($note.Count -eq 2) "told: $($note -join ', ')"
            Use-Copy 1 $id[1]; $end = (Get-Date).AddSeconds(90)
            while ((Fa-Focus) -notin '1B6C', '1B6D', '1B71', '1B6F' -and (Get-Date) -lt $end) {   # (MATCH RESULTS, the lobby, its question, and up to ONLINE's menu)
                $f = Fa-Focus; "  copy 1 goes back: highlight on $f"
                if ($f -in '1B8A', '1B8F', '1B95', '1B9F') { [void](Fa-FocusTo '1B94'); Nav-Keys 'space' } elseif ($f -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' }
                elseif ($f -in '1B58', '1B59') { [void](Fa-FocusTo '1B58' 'w'); Nav-Keys 'space' } elseif ($f -in '1B7A', '1B76', '1B77') { Nav-Keys 'backspace' } else { Nav-Keys 'space' }
                Start-Sleep -Milliseconds 1200
            }
            Go '1B6F'
            $end = (Get-Date).AddSeconds(10); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^LEADERBOARDS, row 0') { Start-Sleep -Milliseconds 100 }
            Start-Sleep -Milliseconds 500; $two = Fa-Overlay; Nav-Keys 'space'
            $rows = Wait-In 1 'ranking: ([1-9]\d*) rows given to the game' 20
            $listed_rows = @(Ask '/v1/leaderboard?game=acfa&limit=100&board=duel').Count
            Result 'LEADERBOARDS asks which, and 1 VS 1 shows the server''s rows' ($two -match '^LEADERBOARDS, row 0' -and $rows -and [int]$rows.Groups[1].Value -eq $listed_rows) "'$two'; $($rows.Value), the server has $listed_rows"
            Nav-Shot 'ranked\board' | Out-Null
        }
    }
} catch { "stopped: $_"; foreach ($n in $all) { if ($id[$n]) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "ranked\${Kind}_stuck$n" | Out-Null } } } finally {
    if ($taken) { $taken.Close() }
    Fa-EndRoom $script:older
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\${Kind}_copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
    # (a pilot signed up by this run: its key is kept, for Armored Core 4's test of the same name too)
    if ($Kind -eq 'address') { foreach ($n in $all) { $k = "$(Fa-TestFolder "$crew$n")\online_key.txt"; if ((Test-Path $k) -and -not (Test-Path "$(Kept-Of $n)\online_key.txt")) { New-Item -ItemType Directory -Force (Kept-Of $n) | Out-Null; Copy-Item $k (Kept-Of $n) } } }
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
