# Armored Core: For Answer, ONLINE's rooms: two copies on this PC through the real menus and the matchmaking server, each with its own controller,
# folder and pilot. What happened comes from both copies' logs (acfa_log_state, acfa_log_net), their saves and the server's list.
#
#   -Kind rooms    CREATE MATCH's conditions: CUSTOM MATCH with other ones does not find the room, with the same ones it does; PARTNERSHIP's search
#                  does not show a versus room and CUSTOM MATCH no partnership room; a full room leaves the list
#   -Kind lobby    the lobby's RULES, every row, told to the other player; MEMBERS: a schematic TRADED, saved on both; KICK OUT
#   -Kind coop     PARTNERSHIP and a pilot who has only begun: copy 2 starts a NEW GAME and saves; before its first finished mission
#                  the game lets it neither search for a partner nor make a room, and says why
#
#   -Kind unfinished   PARTNERSHIP and a pilot who has finished the first mission alone (a NEW GAME, flown and won): a room for a later mission is on the
#                  list, but the game does not let them in, and says why; the room for the mission they have finished lets them in
#   -Kind regulation   PARTNERSHIP and two pilots with different regulations: copy 1 has the console's regulation save (as tests\fa_regulation_test.ps1),
#                  copy 2 has not. A room with a regulation copy 2 lacks does not let it in, and the game says why; nor does one with a regulation both have, since the game compares the files
#
#   powershell -File tools\run_tests.ps1 -Rooms        (this file is run by it, once for each)
#   ... -Count   prints how many results it gives, and runs nothing
param([ValidateSet('rooms', 'lobby', 'coop', 'unfinished', 'regulation')][string]$Kind = 'rooms', [string]$Server = 'acmp.duckdns.org', [switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = @{ rooms = 8; lobby = 8; coop = 5; unfinished = 6; regulation = 7 }[$Kind]
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$called = @{ rooms = 'Rooms'; lobby = 'Lobby'; coop = 'Asked'; unfinished = 'Early'; regulation = 'Reg' }[$Kind]   # (the pilots' names, with their number)
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_$Kind$n\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $($Then -join ' or ')" }
    Start-Sleep -Milliseconds 700
}
if ($Worker) {   # --- one copy's way to the ONLINE menu, both at the same time, each in a PowerShell of its own
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; . "$root\tools\fa_new_pilot.ps1"; Use-Copy $Worker $CopyPid; Nav-PadConnect
    try {
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }   # (past the logos, the opening movie and PRESS START)
        if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        if ($Kind -in 'coop', 'unfinished' -and $Worker -eq 2) {   # (a pilot of its own, saved over the copied save's place below it, then back to the title)
            New-Game; if ($Kind -eq 'unfinished') { Win-First $Worker }; Save-Pilot 'down'
            Nav-Keys 'backspace'; if (-not (Fa-WaitFocus @('2328') 10)) { throw "not back in SYSTEM (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
            Go '232E' @('0002') 20 'w'; Nav-Keys 'left'; if (-not (Fa-WaitFocus @('0001') 5)) { throw 'OK was not reached' }; Nav-Keys 'space'; Start-Sleep -Seconds 9
            for ($i = 0; $i -lt 6 -and (Fa-Focus) -notin '01F4', '01F5', '01F6'; $i++) { Nav-Keys 'enter'; $null = Fa-WaitFocus @('01F4', '01F5', '01F6') 4 }
            if ((Fa-Focus) -notin '01F4', '01F5', '01F6') { throw "no title menu again (highlight on $(Fa-Focus))" }
        }
        if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; Start-Sleep -Seconds 6; Nav-Keys 'space'                                  # "Load game progress?" YES
        if (-not (Fa-WaitFocus @('23F0') 15)) { throw "the saves did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; Nav-Keys 'space'; Start-Sleep -Seconds 3; Nav-Keys 'space'; Start-Sleep -Seconds 4
        for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '1B58'; $i++) { Nav-Keys 'space'; Start-Sleep -Seconds 2 }
        if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; Go '1B58' @('1B6C', '1B6D', '1B71')
        "copy ${Worker}: at ONLINE"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
$all = 1, 2; $id = @{}; $names = "${Kind}1", "${Kind}2"
$work = "$root\work\rooms"; New-Item -ItemType Directory -Force $work | Out-Null
function Shot([string]$name) { foreach ($n in $all) { if ($id[$n] -and (Get-Process -Id $id[$n] -ErrorAction SilentlyContinue)) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "rooms\${Kind}_${name}_$n" | Out-Null } } }
function New-Lines([int]$from) { @(Get-Content $script:FaLog | Select-Object -Skip $from) }
# The room copy 1 hosts, as the server's list has it now, for anybody who asks (with copy 2's key), or nothing.
function On-List { $m = Select-String -LiteralPath (Log-Of 1) -Pattern 'server: room listed as (\w+) on' | Select-Object -Last 1; if (-not $m) { return }
    # (copy 2 has a key once it has been online: until its first time, copy 1's)
    $file = @("$(Fa-TestFolder $names[1])\online_key.txt", "$(Fa-TestFolder $names[0])\online_key.txt") | Where-Object { Test-Path $_ } | Select-Object -First 1
    $key = [regex]::Match((Get-Content $file -Raw), '[A-Za-z0-9_-]{32}').Value
    Invoke-RestMethod -Uri "https://$Server/v1/matches?version=6&game=acfa" -Headers @{ 'X-Key' = $key } -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.id -eq $m.Matches[0].Groups[1].Value } }
function Wait-List([int]$want) { $end = (Get-Date).AddSeconds(15); do { $o = On-List; if ($(if ($want) { $o -and $o.players -eq $want } else { -not $o })) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end); $o }
$gives = @{ 1 = 'FROM ONE'; 2 = 'FROM TWO' }
function Doc-Of([int]$n) { "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE\465307DA\00000001\ASSMBLY0000\DESDOC.DAT" }
# The names of the schematics in a copy's save: their number at 4, then 0x5ED8 bytes each from 0x148 on, the name first.
function Schematics-Of([int]$n) { $b = [IO.File]::ReadAllBytes((Doc-Of $n)); for ($i = 0; $i -lt (256 * $b[4] + $b[5]); $i++) { [Text.Encoding]::BigEndianUnicode.GetString($b, 0x148 + 0x5ED8 * $i, 48).Split([char]0)[0] } }
function Json($o) { "the list has: $($o | ConvertTo-Json -Compress)" }
# Right on the row the highlight is on: what the row says now ('' if it said nothing).
function Turn-Row { $f = Fa-LogCount; Nav-Keys 'right'; if (Fa-WaitLog 'state: value ' 1.2 $f) { "$(@(New-Lines $f) -match 'state: value ' | Select-Object -Last 1)" -replace '^.*state: value \w+ ', '' } else { '' } }
# RETURN in the lobby, OK (its question starts on CANCEL).
function Leave-Room([int]$n) { Use-Copy $n $id[$n]; Go '1B94' @('0002'); Go '0001' @('1B76', '1B77', '1B7A', '1B6D', '1B71', '1BA8', '1BB2', '1BB8', '1B80') 20 'left' }
# From the ONLINE menu, or a page below it, to PLAYER MATCH's or PARTNERSHIP's page.
function To-Page([int]$n, [string]$Button) {
    Use-Copy $n $id[$n]; $pages = '1B6C', '1B6D', '1B6E', '1B6F', '1B71'
    for ($i = 0; $i -lt 8 -and (Fa-Focus) -notin $pages; $i++) { if ((Fa-Focus) -in '0001', '0006') { Nav-Keys 'space' } else { Nav-Keys 'backspace' }; $null = Fa-WaitFocus $pages 3 }
    if ((Fa-Focus) -notin $pages) { throw "copy ${n}: not back at ONLINE (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 800; if (-not (Fa-FocusTo $Button) -and -not (Fa-FocusTo $Button 'w')) { throw "copy ${n}: could not reach $Button (highlight on $(Fa-Focus))" }
    Go '' @('1B7A', '1B76', '1B77')
}
# CREATE MATCH: the form, then the conditions page.
function Open-Create { Go '1B77'; Fa-Form 'host' $Server | Out-Host; if (-not (Fa-WaitFocus @('1B80', '1BB2', '1BB7') 20)) { throw "copy 1: no conditions page (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1 }
# OK on the conditions page of a search: 'list' (the rooms, and which hosts), or the message that there is none.
function Search-Now([string]$Ok) {
    $f = Fa-LogCount; if ((Fa-Focus) -ne $Ok -and -not (Fa-FocusTo $Ok 'up')) { throw "copy 2: OK could not be reached (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; $null = Fa-WaitFocus @('1BA8', '0001', '0006') 30; Start-Sleep -Milliseconds 1500
    $hosts = @(New-Lines $f | Select-String "online: list of rooms, row \d+: '(.*?)' '" | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -Unique)
    [pscustomobject]@{ Focus = Fa-Focus; Hosts = $hosts; Says = "highlight on $(Fa-Focus), rooms of: $($hosts -join ', ')" }
}
# Right on REGULATION until it says this; '' : every value it has, once round.
function Turn-To([string]$Value) {
    if (-not (Fa-FocusTo '1B87' 'up')) { throw "$($script:who): REGULATION could not be reached (highlight on $(Fa-Focus))" }
    $all = @(); for ($i = 0; $i -lt 12; $i++) { $say = "$(Turn-Row)".Trim(); if ($Value -and $say -eq $Value) { return $say }; if ($say -in $all) { break }; $all += $say }
    if ($Value) { throw "$($script:who): REGULATION never says $Value, only $($all -join ', ')" }; $all
}
# CREATE PARTNERSHIP: the mission $Row rows down MISSION SELECT's list, with this regulation, OK.
function Host-Mission([int]$Row, [string]$Regulation = '') {
    Go '1B77'; Fa-Form 'host' $Server | Out-Host; if (-not (Fa-WaitFocus @('1BB7') 20)) { throw "copy 1: no conditions page (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    if ($Row) { Go '1B7B' @('0BBA') 10 'up'; for ($i = 1; $i -le $Row; $i++) { $f = Fa-LogCount; Nav-Keys 'down'; if (-not (Fa-WaitLog "state: grid 0BBA selected 0,$i\s*$" 3 $f)) { throw "MISSION SELECT: row $i did not come up" }; Start-Sleep -Milliseconds 250 }; Go '' @('1BB7') }
    if ($Regulation) { $null = Turn-To $Regulation }
    $f = Fa-LogCount; Go '1BB7' @('1B8A') 30; $null = Fa-WaitLog 'server: room listed as' 60 $f
}
# SEARCH PARTNERSHIP, with this regulation (none: as the page has it): what Search-Now says.
function Find-Partner([string]$Regulation = '') {
    To-Page 2 '1B71'; Go '1B76'; Fa-Form 'connect' $Server | Out-Host; if (-not (Fa-WaitFocus @('1BB8') 20)) { throw "copy 2: no conditions page (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    if ($Regulation) { $null = Turn-To $Regulation }; Search-Now '1BB8'
}
# A on copy 1's room in the list copy 2 has: what the game says about it, and where copy 2 is then.
function Choose-Room($Search) {
    for ($i = 0; $i -lt [array]::IndexOf(@($Search.Hosts), $me); $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
    $f = Fa-LogCount; Nav-Keys 'space'; $end = (Get-Date).AddSeconds(45); while ((Get-Date) -lt $end -and (Fa-Focus) -ne '1B8A' -and -not (@(New-Lines $f) -match "message: (?!50013\b)\d+ '")) { Start-Sleep -Milliseconds 300 }
    Start-Sleep -Seconds 2; Shot 'chosen'; $said = @(New-Lines $f | Select-String "message: (\d+) '(.*)" | ForEach-Object { $_.Matches[0].Groups[1].Value })
    $at = Fa-Focus; if ($at -in '0001', '0006') { Nav-Keys 'space'; Start-Sleep -Seconds 3 }
    [pscustomobject]@{ Said = $said; In = $at -eq '1B8A'; Now = Fa-Focus; Says = "messages: $($said -join ', '); highlight on $at, then on $(Fa-Focus)" }
}
try {
    Nav-PadsStart 2 | Out-Null
    foreach ($n in $all) {
        Remove-Item "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse -Force -ErrorAction SilentlyContinue   # (a fresh copy of the test save; the pilot's key stays)
        # (each pilot under a name of their own, at 0x7B0C of the save, two bytes a letter: the list of rooms shows the host's)
        New-Item -ItemType Directory -Force (Fa-TestFolder $names[$n - 1]) | Out-Null; Copy-Item "$script:FaSeed\B13EBABEBABEBABE" "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse
        foreach ($save in Get-ChildItem "$(Fa-TestFolder $names[$n - 1])\B13EBABEBABEBABE" -Recurse -Filter 'APGD.DAT') { $bytes = [IO.File]::ReadAllBytes($save.FullName); $letters = [Text.Encoding]::BigEndianUnicode.GetBytes("$called$n$([char]0)"); [Array]::Copy($letters, 0, $bytes, 0x7B0C, $letters.Length); [IO.File]::WriteAllBytes($save.FullName, $bytes) }
        if ($Kind -eq 'lobby') {   # (the test save's schematic under a name of the copy's own, 24 letters at 0x148: one the other pilot has already would not show)
            $file = Doc-Of $n; $bytes = [IO.File]::ReadAllBytes($file); [Array]::Clear($bytes, 0x148, 48); $letters = [Text.Encoding]::BigEndianUnicode.GetBytes($gives[$n]); [Array]::Copy($letters, 0, $bytes, 0x148, $letters.Length); [IO.File]::WriteAllBytes($file, $bytes)
        }
        if ($Kind -eq 'regulation' -and $n -eq 1) { "  $(& python -I "$root\tools\fa_regulation.py" "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_reg\REGULAT0000" (Fa-TestFolder $names[0]) 2>&1)" }
        $bare = $Kind -eq 'regulation' -and $n -eq 2   # (a player whose download did not work)
        $p = Fa-LaunchTest -Copy $names[$n - 1] -Pad $n -Spot 'AB'[$n - 1] -KeepData -NoRegulations:$bare -GameArgs (@("--acfa_online_name=$called$n", '--acfa_log_net=true', "--acfa_net_ip=127.0.0.$($FaPair.Ip1 - 1 + $n)") + @(if ($bare) { '--acfa_auto_regulations=false' })); $id[$n] = $p.Id
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\${Kind}_boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Kind', $Kind, '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout $(if ($Kind -eq 'unfinished') { 1200 } else { 420 }) -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\${Kind}_boot$n.txt" | ForEach-Object { "  $_" } }
    $there = -not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count
    Result 'both copies reach the ONLINE menu' $there; if (-not $there) { throw 'no way on' }
    $me = "${called}1"
    if ($Kind -eq 'rooms') {
        # --- a versus room with one condition of its own: the third row below STATUS and AREA is PLAYERS; the rows after it are walked and said
        To-Page 1 '1B6D'; Open-Create; $rows = @(); $seen = @()
        for ($i = 0; $i -lt 14; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 500; $at = Fa-Focus; if ($at -in $seen) { break }; $seen += $at; if ($at -ne '1BB2') { $say = Turn-Row; "  CREATE MATCH, row ${at}: '$say'"; $rows += , @($at, $say); if ($say) { Nav-Keys 'left'; Start-Sleep -Milliseconds 500 } } }
        Shot 'create'
        # PLAYERS 4
        $said = ''; if (-not (Fa-FocusTo '1B80' 'up')) { throw "copy 1: STATUS could not be reached" }; Nav-Keys 'down'; Start-Sleep -Milliseconds 600; Nav-Keys 'down'; Start-Sleep -Milliseconds 600; $players = Fa-Focus
        for ($i = 0; $i -lt 6 -and $said -notmatch '^4 PLAYERS'; $i++) { $said = Turn-Row; "  PLAYERS, row ${players}: '$said'" }
        Go '1BB2' @('1B8A') 30 'up'; $null = Fa-WaitLog 'server: room listed as' 60 0; $l = Wait-List 1
        Result 'a room for 4 PLAYERS is made and listed' ($said -match '^4 PLAYERS' -and $l -and $l.max_players -eq 4) "PLAYERS says '$said'; $(Json $l)"
        # --- PARTNERSHIP's search does not show it
        To-Page 2 '1B71'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB8', '1BB7') 20; Start-Sleep -Seconds 1
        $s = Search-Now (Fa-Focus); Shot 'coop_search'
        Result 'PARTNERSHIP''s search does not show the versus room' ($me -notin $s.Hosts -and $s.Focus -in '1BA8', '0001', '0006') $s.Says
        # --- CUSTOM MATCH with another number of players, then with the same
        To-Page 2 '1B6D'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB2', '1BB7', '1BB8', '1B80', '1B83') 20; Start-Sleep -Seconds 1; "  CUSTOM MATCH opens on $(Fa-Focus)"
        $seen = @(); for ($i = 0; $i -lt 14; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 500; $at = Fa-Focus; if ($at -in $seen) { break }; $seen += $at; if ($at -ne '1BB3') { $say = Turn-Row; "  CUSTOM MATCH, row ${at}: '$say'"; if ($say) { Nav-Keys 'left'; Start-Sleep -Milliseconds 500 } } }
        Shot 'custom'
        if (-not (Fa-FocusTo $players)) { throw "copy 2: PLAYERS could not be reached (highlight on $(Fa-Focus))" }
        $said = ''; for ($i = 0; $i -lt 6 -and $said -notmatch '^8 PLAYERS'; $i++) { $said = Turn-Row }
        $s = Search-Now '1BB3'; Shot 'other'
        Result 'CUSTOM MATCH for 8 PLAYERS does not find it' ($said -match '^8 PLAYERS' -and $s.Focus -in '1BA8', '0001', '0006' -and $me -notin $s.Hosts) "PLAYERS says '$said'; $($s.Says)"
        # (from the list, or the message that there is none, the way leads back to PLAYER MATCH: the conditions are opened again)
        To-Page 2 '1B6D'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB3', '1B80', '1B83') 20; Start-Sleep -Seconds 1
        if (-not (Fa-FocusTo $players)) { throw "copy 2: PLAYERS could not be reached again (highlight on $(Fa-Focus))" }
        $said = ''; for ($i = 0; $i -lt 6 -and $said -notmatch '^4 PLAYERS'; $i++) { $said = Turn-Row }
        $s = Search-Now '1BB3'
        Result 'for 4 PLAYERS it does' ($said -match '^4 PLAYERS' -and $me -in $s.Hosts) "PLAYERS says '$said'; $($s.Says)"
        # --- the host leaves; a room for 2, which is full with the other one in it
        Leave-Room 1; To-Page 1 '1B6D'; Open-Create; $l = $null; $f = Fa-LogCount; Go '1BB2' @('1B8A') 30 'up'; $null = Fa-WaitLog 'server: room listed as' 60 $f; $l = Wait-List 1; $two = $l -and $l.max_players -eq 2
        To-Page 2 '1B6D'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB3', '1B80', '1B83') 20; Start-Sleep -Seconds 1; $s = Search-Now '1BB3'
        if ($s.Focus -ne '1BA8') { throw "copy 2: no list of rooms ($($s.Says))" }
        for ($i = 0; $i -lt [array]::IndexOf($s.Hosts, $me); $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
        Go '' @('1B8A') 45; $l = Wait-List 0
        Result 'a room for 2 leaves the list when the other player is in it' ($two -and -not $l) "for two: $two; $(Json $l)"
        # --- a partnership room, which CUSTOM MATCH does not show
        Leave-Room 2; Leave-Room 1
        To-Page 1 '1B71'; Go '1B77'; Fa-Form 'host' $Server; $null = Fa-WaitFocus @('1BB7') 20; Start-Sleep -Seconds 1; $f = Fa-LogCount; Go '1BB7' @('1B8A') 30; $null = Fa-WaitLog 'server: room listed as' 60 $f; $l = Wait-List 1
        To-Page 2 '1B6D'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB3', '1B80', '1B83') 20; Start-Sleep -Seconds 1; $s = Search-Now '1BB3'
        Result 'CUSTOM MATCH does not show a partnership room' ($l -and $me -notin $s.Hosts) "$(Json $l); $($s.Says)"
    }
    if ($Kind -eq 'lobby') {
        function Lines-After([int]$n, [int]$from) { @(Get-Content (Log-Of $n) | Select-Object -Skip $from) }
        function Clear-Note([int]$n, [int]$Seconds) { Use-Copy $n $id[$n]; if (Fa-WaitFocus @('0001', '0006') $Seconds) { Start-Sleep -Milliseconds 700; Nav-Keys 'space'; $null = Fa-WaitFocus @('1B8A', '1B94', '1B95', '1B96', '1B8D', '1B8E', '1B8F', '1B93') 10; return $true }; $false }
        # (each pilot's first schematic under a name of its own, so that it can be told apart in the other's save)
        To-Page 1 '1B6D'; Open-Create; Go '1BB2' @('1B8A') 30 'up'; $null = Fa-WaitLog 'server: room listed as' 60 0; $null = Wait-List 1
        To-Page 2 '1B6D'; Go '1B76'; Fa-Form 'connect' $Server; $null = Fa-WaitFocus @('1BB3', '1B80', '1B83') 20; Start-Sleep -Seconds 1; $s = Search-Now '1BB3'
        if ($s.Focus -ne '1BA8' -or $me -notin $s.Hosts) { throw "copy 2: the room was not found ($($s.Says))" }
        for ($i = 0; $i -lt [array]::IndexOf($s.Hosts, $me); $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
        Go '' @('1B8A') 45; $null = Wait-List 0; Start-Sleep -Seconds 2
        # --- RULES: every row of it, and every match type
        Use-Copy 1 $id[1]; Go '1B95' @('1B81') 15; $seen = @(); $types = @(); $changed = @()
        for ($i = 0; $i -lt 10; $i++) { $say = Turn-Row; if ($say -in $types -or -not $say) { break }; $types += $say }
        Result 'RULES: TYPE goes through the match types' ($types.Count -ge 2) "types: $($types -join ', ')"; "  TYPE goes through: $($types -join ', ')"
        for ($i = 0; $i -lt 12; $i++) { $at = Fa-Focus; if ($at -in $seen) { break }; $seen += $at; if ($at -notin '1B81', '1BB4') { $say = Turn-Row; "  RULES, row ${at}: '$say'"; if ($say) { $changed += "$at $say" } }; Nav-Keys 'down'; Start-Sleep -Milliseconds 500 }
        Shot 'rules'
        $from2 = @(Get-Content (Log-Of 2)).Count; Go '1BB4'
        $told = (Clear-Note 1 15) -and (Clear-Note 2 15)
        Result 'every other row takes a change, and both players are told of the new rules' ($told -and $changed.Count -ge 3) "changed: $($changed -join '; '); told: $told"
        "  copy 2 says since then:"; Lines-After 2 $from2 | Where-Object { $_ -match 'message: |state: value' } | Select-Object -First 14 | ForEach-Object { "    $_" }
        # --- MEMBERS, TRADE: copy 1 chooses the other pilot, who is asked and says YES
        $f2 = @(Get-Content (Log-Of 2)).Count; $lobby = '1B8A', '1B94', '1B95', '1B96', '1B8D', '1B8E', '1B8F', '1B93'
        Use-Copy 1 $id[1]; if ((Fa-Focus) -ne '1B8D') { Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15 }; Go '1B8D'; Start-Sleep -Seconds 1; Nav-Keys 'down'; Start-Sleep -Milliseconds 800; "  copy 1 after TRADE and down (to the other pilot): highlight on $(Fa-Focus)"; Shot 'trade_choose'
        Nav-Keys 'space'; Use-Copy 2 $id[2]; $asked = Fa-WaitLog "message: 50064 '" 20 $f2; $null = Fa-WaitFocus @('0001', '0002', '0006', '0007') 10
        Start-Sleep -Milliseconds 700; "  copy 2 is asked: $asked, highlight on $(Fa-Focus)"; Shot 'trade_asked'; if ((Fa-Focus) -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 500 }; Nav-Keys 'space'
        $met = $true; foreach ($n in $all) { Use-Copy $n $id[$n]; if (-not (Fa-WaitFocus @('1BF2') 30)) { $met = $false }; "  copy ${n}: highlight on $(Fa-Focus)" }; Shot 'trade_met'
        Result 'TRADE asks the player chosen in MEMBERS, and YES brings both to the trade screen' ($asked -and $met) "asked: $asked, both there: $met"; if (-not $met) { throw 'no trade to go on with' }
        foreach ($n in $all) {
            Use-Copy $n $id[$n]; Start-Sleep -Seconds 2; Go '1BF2' @('1BF9') 10; Go '1BF9'; Start-Sleep -Seconds 2; "  copy $n in the list: highlight on $(Fa-Focus)"; Shot "trade_list$n"
            Nav-Keys 'space'; $null = Fa-WaitFocus @('1BF2', '1BF3', '1BF6') 8; Start-Sleep -Seconds 1; "  copy $n has offered: highlight on $(Fa-Focus)"
        }
        Shot 'trade_offers'; $f = @{}
        foreach ($n in $all) { Use-Copy $n $id[$n]; $f[$n] = Fa-LogCount; Go '1BF6'; $null = Fa-WaitFocus @('0001', '0002', '0006', '0007') 5; Start-Sleep -Milliseconds 700; "  copy $n after OK: highlight on $(Fa-Focus)"; if ((Fa-Focus) -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 500 }; Nav-Keys 'space' }
        $done = $true; foreach ($n in $all) { Use-Copy $n $id[$n]; if (-not (Fa-WaitLog "message: 50071 '" 30 $f[$n])) { $done = $false } }; Shot 'trade_done'
        # ("Trade completed successfully." stands over the new lobby, whose button the log names already: A closes it)
        if ($done) { Start-Sleep -Milliseconds 1500; foreach ($n in $all) { Use-Copy $n $id[$n]; Nav-Keys 'space'; Start-Sleep -Milliseconds 800 } }
        # (back to the lobby: A on each message, B out of the trade screen, whose "Cancel trade?" is answered with YES)
        foreach ($n in $all) { Use-Copy $n $id[$n]; for ($i = 0; $i -lt 14 -and (Fa-Focus) -notin $lobby; $i++) { switch -Regex (Fa-Focus) { '^000[16]$' { Nav-Keys 'space' } '^000[27]$' { Nav-Keys 'left' } '^1BF' { Nav-Keys 'backspace' } }; Start-Sleep -Milliseconds 1500 }; "  copy ${n}: highlight on $(Fa-Focus)" }
        $has = @{}; foreach ($n in $all) { $has[$n] = @(Schematics-Of $n) }
        Result 'after the trade each pilot has the other''s schematic beside its own, in its save' ($done -and -not @($all | Where-Object { $gives[3 - $_] -cnotin $has[$_] -or $gives[$_] -cnotin $has[$_] }).Count) "completed on both: $done; copy 1 has $($has[1] -join ', '); copy 2 has $($has[2] -join ', ')"
        $l = Wait-List 0; $in = @($all | Where-Object { Use-Copy $_ $id[$_]; (Fa-Focus) -in $lobby }); Result 'and both are in the lobby again' ($in.Count -eq 2) "in it: $($in -join ', ')"
        # --- KICK OUT
        $f2 = @(Get-Content (Log-Of 2)).Count; $f1 = @(Get-Content (Log-Of 1)).Count
        Use-Copy 1 $id[1]; if ((Fa-Focus) -notin '1B8D', '1B8E', '1B8F', '1B93') { Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15 }; Go '1B8F'; Start-Sleep -Seconds 1; Nav-Keys 'down'; Start-Sleep -Milliseconds 800; Shot 'kick_choose'
        Nav-Keys 'space'; if (Fa-WaitFocus @('0001', '0002', '0006', '0007') 5) { Start-Sleep -Milliseconds 700; if ((Fa-Focus) -in '0002', '0007') { Nav-Keys 'left'; Start-Sleep -Milliseconds 500 }; Nav-Keys 'space' }
        Use-Copy 2 $id[2]; $out = Fa-WaitLog "message: 50024 '" 25 $f2; Shot 'kicked'; $l = Wait-List 1
        "  copy 1 says:"; Lines-After 1 $f1 | Where-Object { $_ -match 'message: |state: dialog' } | Select-Object -Last 8 | ForEach-Object { "    $_" }
        Result 'KICK OUT: the player is told and is out of the room, which is offered again with one player' ($out -and $l -and $l.players -eq 1) "told: $out; $(Json $l)"
    }
    if ($Kind -eq 'coop') {
        # (the rule is the game's own: message 50200, "Unable to play in cooperative missions. Please complete at least one mission in scenario mode.")
        function Told([string]$Row, [string]$Form) {
            Use-Copy 2 $id[2]; $f = Fa-LogCount; Go $Row; Fa-Form $Form $Server | Out-Host
            $said = Fa-WaitLog "message: 50200 'Unable to play in cooperative missions" 25 $f; Start-Sleep -Milliseconds 1500; Shot "told_$Row"; $at = Fa-Focus
            if ($at -in '0001', '0002') { Nav-Keys 'space'; $null = Fa-WaitFocus @($Row) 8 }
            [pscustomobject]@{ Ok = $said -and $at -eq '0001' -and (Fa-Focus) -eq $Row; Says = "told: $said, highlight on $at, then on $(Fa-Focus)" }
        }
        To-Page 1 '1B71'; Host-Mission 0; $l = Wait-List 1; if (-not $l) { throw 'the room for the first mission is not listed' }
        To-Page 2 '1B71'; $t = Told '1B76' 'connect'; Result 'SEARCH PARTNERSHIP tells the new pilot to finish a mission first' $t.Ok $t.Says
        $t = Told '1B77' 'host'; Result 'and so does CREATE PARTNERSHIP' $t.Ok $t.Says
        $l = On-List; Result 'the room there still has its one player' ($l -and $l.players -eq 1) (Json $l)
    }
    if ($Kind -eq 'unfinished') {
        # (the rule is the game's own: message 50201, "Unable to join: You have not cleared this mission in scenario mode yet.")
        To-Page 1 '1B71'; Host-Mission 3; $l = Wait-List 1; $s = Find-Partner
        Result 'a room for a later mission is on the list of a pilot who has finished only the first' ($l -and $me -in $s.Hosts) "$(Json $l); $($s.Says)"; if ($me -notin $s.Hosts) { throw 'no room to choose' }
        $c = Choose-Room $s; Result 'the game does not let them in, and says that the mission has to be finished alone first' ('50201' -in $c.Said -and -not $c.In -and $c.Now -ne '1B8A') $c.Says
        $l = On-List; Result 'the room there still has its one player' ($l -and $l.players -eq 1) (Json $l)
        Leave-Room 1; To-Page 1 '1B71'; Host-Mission 0; $null = Wait-List 1; $s = Find-Partner; if ($me -notin $s.Hosts) { throw "the first mission's room is not on the list ($($s.Says))" }
        $c = Choose-Room $s; Result 'the room for the mission they have finished lets them in' $c.In $c.Says
    }
    if ($Kind -eq 'regulation') {
        # (message 50090, "You cannot enter this room because you have a different version of the regulations file.")
        # (the regulations each has: copy 1's on CREATE's page. The search's page only comes while the server lists a room, so copy 1 makes one first)
        To-Page 1 '1B71'; Go '1B77'; Fa-Form 'host' $Server | Out-Host; $null = Fa-WaitFocus @('1BB7') 20; Start-Sleep -Seconds 1; $one = @(Turn-To ''); "  copy 1's REGULATION: $($one -join ', ')"
        $f = Fa-LogCount; Go '1BB7' @('1B8A') 30 'down'; $null = Fa-WaitLog 'server: room listed as' 60 $f; $null = Wait-List 1
        To-Page 2 '1B71'; Go '1B76'; Fa-Form 'connect' $Server | Out-Host; $null = Fa-WaitFocus @('1BB8') 20; Start-Sleep -Seconds 1; $two = @(Turn-To ''); "  copy 2's REGULATION: $($two -join ', ')"
        Leave-Room 1
        $only = @($one | Where-Object { $_ -match '^\d' -and $_ -notin $two } | Sort-Object | Select-Object -Last 1)[0]; $both = @($one | Where-Object { $_ -match '^\d' -and $_ -in $two } | Sort-Object | Select-Object -Last 1)[0]
        if (-not $only -or -not $both) { throw 'the two do not have different regulations' }
        To-Page 1 '1B71'; Host-Mission 0 $only; $l = Wait-List 1; $s = Find-Partner $both
        Result "a room with regulation $only is not found by a search for $both" ($l -and $me -notin $s.Hosts -and $s.Focus -in '1BA8', '0001', '0006') "$(Json $l); $($s.Says)"
        $s = Find-Partner 'ANY'; Result 'a search for ANY shows it' ($me -in $s.Hosts) $s.Says; if ($me -notin $s.Hosts) { throw 'no room to choose' }
        $c = Choose-Room $s; Result "the game does not let the pilot without regulation $only in, and says that the regulations differ" ('50090' -in $c.Said -and -not $c.In -and $c.Now -ne '1B8A') $c.Says
        $l = Wait-List 1; Result 'the room has its one player again' ($l -and $l.players -eq 1) (Json $l)
        Leave-Room 1; To-Page 1 '1B71'; Host-Mission 0 $both; $null = Wait-List 1; $s = Find-Partner $both; if ($me -notin $s.Hosts) { throw "the room with $both is not on the list ($($s.Says))" }
        # (the game compares the version of the two regulations files, not the room's regulation: sub_82363DA8, the partner's number (sub_821D5618) against
        # the host's in the room. So the copy without the file is kept out here too, with the same message)
        $c = Choose-Room $s; Result "a room with regulation $both, which both have, does not let it in either: the game compares the regulations files" ('50090' -in $c.Said -and -not $c.In -and $c.Now -ne '1B8A') $c.Says
    }
    Result 'neither copy closed or crashed' (-not @($all | Where-Object { -not (Get-Process -Id $id[$_] -ErrorAction SilentlyContinue) -or (Select-String -LiteralPath (Log-Of $_) -Pattern '\[acfa\] crash:' -Quiet) }).Count)
} catch { "stopped: $_"; Shot 'stuck' } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\${Kind}_copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
