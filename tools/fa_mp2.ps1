# Armored Core: For Answer: two copies of the game on one PC for SYSTEM LINK
# tests. Both play on copies of the real player folder, so nothing of the
# player's own is touched: A (127.0.0.4) in %USERPROFILE%\acfa_prof_a, B
# (127.0.0.5) in %USERPROFILE%\acfa_prof_b with the next profile ID. For Answer's test addresses and ports are its own, apart from Armored
# Core 4's (127.0.0.1/.2, 10.250.0.1/.2, ONLINE port 5003), so both games' tests can run at the same time: 127.0.0.4/.5, 10.250.0.3/.4, 5013.
# A second test of two copies that runs beside the first (TEST_PAIR=2, from the test master) has folders, logs, addresses, a port and pilots of
# its own: tools\fa_pair.ps1.
#
#   tools\fa_mp2.ps1            launch both and bring each to the MULTI menu, with a virtual controller for each copy
#   tools\fa_mp2.ps1 -NoDrive   launch only
#   tools\fa_mp2.ps1 -Lan -Join as two PCs on one LAN: A 10.250.0.3, B 10.250.0.4 on the test LAN adapter (the AC Test LAN adapter of
#                               tools\test_lan.ps1 in the Armored Core 4 repository, with these two addresses added), B finds A by the game's own broadcast (no list of addresses), same ID
#   tools\fa_mp2.ps1 -Create    then A: SYSTEM LINK, CREATE MATCH, OK
#   tools\fa_mp2.ps1 -Join      -Create, then B: SYSTEM LINK, ENTER MATCH (both end in the LOBBY)
#   tools\fa_mp2.ps1 -Mouse -Join -TypeAddress
#                               B is started without the list of addresses to search; it sets A's address on the
#                               System menu's NETWORK page (typed on the keyboard) before ENTER MATCH
#   tools\fa_mp2.ps1 -Online -Server acmp.duckdns.org [-Create | -Join] [-Quick]
#                               (-Trust: a server with a certificate of its own, without its fingerprint: each copy answers the question)
#                               the same through ONLINE and the matchmaking server, the only way ONLINE connects (B by CUSTOM MATCH,
#                               or QUICK MATCH with -Quick), each through the connect form: A's room is listed, B searches the rooms listed
#                               (-Type: the first time ONLINE, no server kept: the form has the one for everybody, and each copy types -Server on the on-screen keys if that is another)
#   ... -Load                   with the first saved game instead of none (-LoadOnly A or B: that copy only, so the two pilots have different names); -Coop: PARTNERSHIP instead (needs -Load)
#   ... -ViaB 127.0.0.5:<port> B's UDP for the server through tests\tunnel\path_proxy.py (with --acfa_online_direct=false in -GameArgs)
#   ... -Ready                  then READY on both: the match, or the mission, starts (-Fight: the two fight, tools\pad_duel.ps1, on DESERT with unlimited bullets)
#                               -Result (with -Fight): waits for both results, then for both copies back in the lobby, and says MATCH OK, or MATCH BAD and why (tools\fa_match_check.ps1)
#                               -Again (with -Result): then a second match in the same room, until both have fired: their shots must count from 0 again
#   ... -Exe <acfa.exe> [-GameArgsA <options>] [-GameArgsB <options>]   another build of the game for both copies, and options for one alone (the damaged-data and cheat tests)
#   ... -Shooter A|B            (with -Fight) only this one flies and fires; the other stands there (-Late <seconds>: and
#                                flies too, and fires once that long has passed in range; the first one stops then)
#   fa_mp2.ps1 -Next -Online -Ready -Fight    another match of the two copies that are up, in the room they are in (the results are behind them)
#   ... -Mouse                  the old way, with the mouse, for tests of the mouse: do not touch it meanwhile
#
# Logs: A acfa\run.log, B %USERPROFILE%\acfa_prof_b\b.log (the second pair's: acfa_prof_a2\a.log, acfa_prof_b2\b.log). The windows are
# 1152x648 (game area), A and B in the test layout's For Answer row (Fa-PlaceTest), and need not be in front. To drive one copy
# afterwards: $env:NAV_PID / $env:NAV_LOG (printed at the end), then dot-source
# tools\fa_nav.ps1.
param([switch]$Next, [double]$Late = 0, [switch]$Invite, [switch]$NoDrive, [switch]$Lan, [switch]$PilotNames, [switch]$Create, [switch]$Join, [switch]$TypeAddress, [switch]$Online, [switch]$Quick, [string]$Server = '', [switch]$Load, [string]$LoadOnly = '', [switch]$SameId, [switch]$Type, [int]$JoinPort = 5003, [string[]]$GameArgs = @(), [switch]$Mouse, [switch]$Coop, [switch]$Ready, [switch]$Trust, [switch]$Fight, [switch]$Result, [switch]$Again, [int]$JoinWait = 30, [string]$ViaB = '', [string]$Exe = '', [string[]]$GameArgsB = @(), [string[]]$GameArgsA = @(), [string]$Shooter = '', [string]$Phase = '', [string]$Copy = '', [int]$CopyPid = 0)
if ($Join) { $Create = $true }
if ($Lan) { $SameId = $true }   # (two PCs: both profiles have the SDK's one ID)
$root = Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot\fa_pair.ps1"; $profB = $FaPair.ProfB; $dirA = $FaPair.ProfA; $logA = $FaPair.LogA; $logB = $FaPair.LogB; $tag = $FaPair.Tag   # (this pair's own folders and logs)
if (-not $Exe) { $Exe = "$root\acfa\out\build\win-amd64-relwithdebinfo\acfa.exe" }   # (-Exe: another build of the game, the damaged-data test's, tools\fuzz_build.ps1; -GameArgsB: options for copy B only. $exe is the same variable: PowerShell does not tell capitals apart)
# What both copies do alike runs for both at the same time, each copy in a PowerShell of its own (-Phase, called by this script).
if ($Phase) {
    $a = [pscustomobject]@{ Id = $(if ($Copy -eq 'A') { $CopyPid } else { 0 }) }; $b = [pscustomobject]@{ Id = $(if ($Copy -eq 'B') { $CopyPid } else { 0 }) }
    function Use-Copy([string]$which) {
        if ($which -eq 'A') { $env:NAV_PID = "$($a.Id)"; $env:NAV_LOG = $logA }
        else { $env:NAV_PID = "$($b.Id)"; $env:NAV_LOG = $logB }
    }
    function Use-Pad([string]$which) {
        Use-Copy $which
        $env:NAV_PAD = if ($which -eq 'A') { 1 } else { 2 }
        . "$PSScriptRoot\fa_nav.ps1"
        Nav-PadConnect
    }
    # Moves the highlight to a button, presses A, and waits for the highlight to be on one of $Then. Says what went wrong and ends the script.
    function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
        if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "${which}: could not reach $Id (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'
        # (a page that has just come up does not listen yet: press again if the highlight stays where it was)
        if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "${which}: A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
        if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { Nav-Shot "fa_mp2_stuck_$which$tag" | Out-Null; throw "${which}: after $Id the highlight is on $(Fa-Focus), not on $Then (work\fa_mp2_stuck_$which$tag.png)" }
        Start-Sleep -Milliseconds 700
    }
    # -Trust: the server has a certificate of its own and -Server names no fingerprint. Looks at the question, and answers TRUST.
    function Answer-Trust {
        if (-not (Fa-WaitLog 'has a certificate of its own: asking' 20 0)) { throw "${which}: the question about the server did not come up" }
        Start-Sleep -Seconds 1
        Nav-Shot "fa_mp2_trust_$which$tag" | Out-Null
        Nav-Keys 'left'; Start-Sleep -Milliseconds 500; Nav-Keys 'space'    # (it starts on CANCEL)
        "${which}: TRUST pressed"
    }
    $which = $Copy
    . Use-Pad $which
    try {
        if ($Phase -eq 'boot') {
            $why = Fa-PassTitle { Nav-Keys 'enter' }   # (past the logos, the opening movie and PRESS START)
            if ($why) { throw "${which}: $why" }
            # The title menu: the test build puts its highlight in the state line (01F4 NEW GAME, 01F5 LOAD GAME, 01F6 MULTIPLAYER). Wait for it,
            # then down to MULTIPLAYER by the highlight: nothing is pressed blind.
            for ($i = 0; $i -lt 80 -and (Fa-Focus) -notin @('01F4', '01F5', '01F6'); $i++) { Start-Sleep -Milliseconds 250 }
            if (-not (Fa-FocusTo '01F6')) { throw "${which}: MULTIPLAYER could not be highlighted on the title menu (highlight $(Fa-Focus))" }
            Nav-Keys 'space'
            Start-Sleep -Seconds 6                                             # "Load game progress?"
            if ($Load) {
                Nav-Keys 'space'
                if (-not (Fa-WaitFocus @('23F0') 15)) { throw "${which}: the list of saves did not come up (highlight on $(Fa-Focus))" }
                Start-Sleep -Seconds 1
                # The list starts on the newest save (and all its rows have one id); the first one is wanted.
                $prof = if ($which -eq 'A') { $dirA } else { $profB }
                $id = if ($which -eq 'A' -or $SameId) { 'B13EBABEBABEBABE' } else { 'B13EBABEBABEBABF' }
                $newest = Get-ChildItem "$prof\$id\465307DA\00000001\GAMEDAT*\APGD.DAT" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
                $row = if ($newest) { [int]($newest.Directory.Name -replace 'GAMEDAT', '') } else { 0 }
                for ($i = 0; $i -lt $row; $i++) { Nav-Keys 'up'; Start-Sleep -Milliseconds 500 }
                Nav-Keys 'space'; Start-Sleep -Seconds 3; Nav-Keys 'space'; Start-Sleep -Seconds 4                      # OK on "Load game progress."
                for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '1B58'; $i++) { Nav-Keys 'space'; Start-Sleep -Seconds 2 }     # and on "loaded"
            } else { Nav-Keys 'right'; Start-Sleep -Milliseconds 400; Nav-Keys 'space' }
            if (-not (Fa-WaitFocus @('1B58') 10)) { throw "${which}: MULTI did not come up (highlight on $(Fa-Focus))" }
            Start-Sleep -Seconds 1
            "${which}: at MULTI"
        if ($Create) {   # the page both go to
                $page = if ($Coop) { '1B71' } else { '1B6D' }
                if ($Online) { Go '1B58' @('1B6C', '1B6D', '1B71'); Go $page @('1B7A', '1B76', '1B77') } else { Go '1B59' @('1B78', '1B79') }
            }
        } elseif ($Phase -eq 'ready') { Go '1B8A' }
        elseif ($Phase -eq 'lobby') {   # (A on MATCH RESULTS' OK, until the highlight is on the lobby's buttons again: a line of the log after "match over")
            $l = @(Get-Content $script:FaLog); $over = 0; for ($i = 0; $i -lt $l.Count; $i++) { if ($l[$i] -match 'match over') { $over = $i } }
            $lobby = 'state: dialog \w+ focus (1B8A|1B95|1B94)\b'
            for ($i = 0; $i -lt 30 -and -not (Fa-WaitLog $lobby 2 $over); $i++) { Nav-Keys 'space' }
            if (-not (Fa-WaitLog $lobby 1 $over)) { throw "${which}: not back in the lobby after MATCH RESULTS (highlight on $(Fa-Focus))" }
            "${which}: back in the lobby after MATCH RESULTS"
        }
        exit 0
    } catch { "$_"; exit 1 }
}
if (-not $Next) {   # --- the two copies are started
. "$PSScriptRoot\test_build.ps1"; $built = Split-Path $exe; $runA = Test-Build $built; $runB = Test-Build $built -Copy 2   # (tests run it from fixed folders, each copy from its own: tools\test_build.ps1)
# Only the copies this script started last time are stopped, never a game the player has open.
Get-Content $FaPair.Pids -ErrorAction SilentlyContinue | ForEach-Object {
    Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force
}
Start-Sleep -Seconds 1
New-FaPairSaves   # (both players' data, the first time)
. "$PSScriptRoot\keep_logs.ps1"; Clear-OldLog $logA, $logB
Remove-Item "$profB\acfa.toml", "$dirA\acfa.toml" -ErrorAction SilentlyContinue
$common = @('--fullscreen=false', '--window_width=1152', '--window_height=648', '--acfa_log_net=true', '--acfa_log_state=true',
            '--acfa_log_mouse_menu=true', '--acfa_log_pad=true') + $GameArgs
$peers = if ($Lan) { @() } else { @("--acfa_net_peers=$($FaPair.IpA),$($FaPair.IpB)") }
$ipA = if ($Lan) { '10.250.0.3' } else { $FaPair.IpA }; $ipB = if ($Lan) { '10.250.0.4' } else { $FaPair.IpB }
if ($Lan -and -not (Get-NetIPAddress -IPAddress 10.250.0.4 -ErrorAction SilentlyContinue)) { throw 'the test LAN adapter has no 10.250.0.3/.4 (For Answer''s addresses on it)' }
$onlineA = @(); $onlineB = @()
if ($Online) {
    $peers = @()
    Remove-Item "$dirA\online.txt", "$profB\online.txt" -ErrorAction SilentlyContinue
    if (-not $Server) { throw 'ONLINE goes through a matchmaking server: give -Server' }
    # (-Type: a player's first time ONLINE, the form has the server for everybody; else the game's own note of the last time)
    "port=$($FaPair.Port)$(if (-not $Type) { "`nserver=$Server" })" | Set-Content "$dirA\online.txt", "$profB\online.txt" -Encoding ascii
    $both = @()
    # (-PilotNames: no name given, so each copy is known to the server by its pilot's name, as a player is)
    $onlineA = $both; $onlineB = $both
    if (-not $PilotNames) { $onlineA += "--acfa_online_name=$($FaPair.NameA)"; $onlineB += "--acfa_online_name=$($FaPair.NameB)" }
}
# (what a copy with a folder of its own needs; the graphics settings For Answer needs the game writes to its settings file itself)
$alone = @('--log_level=debug', '--gpu_plugin=xenos', '--input_backend=xinput', '--video_mode_width=1280', '--video_mode_height=720')
# (No option twice: the game then takes none of them, and starts on the player's own folder.)
$onlineA += $alone + "--user_data_root=$dirA" + "--log_file=`"$($logA -replace '\\','/')`""
$onlineA += $GameArgsA
# Each copy has a virtual pad of its own and listens to no other controller, -Mouse too (2026-12-15: every test does so).
. "$PSScriptRoot\nav.ps1"
$slots = Nav-PadsStart 2   # (also with -Mouse: every copy a test starts listens to its own pad only)
# (each copy its own mouse and keyboard too, --acfa_test_input: it ignores the real ones; tools\nav.ps1 Nav-Input)
foreach ($c in 'a', 'b') { New-Item -ItemType Directory -Force "$root\work\input_mp2$c$tag" | Out-Null }
Start-Turn   # (never two in the same moment: tools\test_build.ps1)
$a = Start-Process -FilePath "$runA\acfa.exe" -WorkingDirectory $runA -PassThru -ArgumentList ($common + $peers + $onlineA + "--acfa_net_ip=$ipA" + "--acfa_test_pad=$($slots[0])" + "--acfa_test_input=`"$("$root\work\input_mp2a$tag" -replace '\\', '/')`"")
$argsB = $common + $alone + @("--user_data_root=$profB", "--log_file=$($logB -replace '\\','/')", "--acfa_net_ip=$ipB")
if ($SameId) {   # (two players' PCs: both profiles have the SDK's one ID)
    if (-not (Test-Path "$profB\B13EBABEBABEBABE")) { Copy-Item "$profB\B13EBABEBABEBABF" "$profB\B13EBABEBABEBABE" -Recurse }
} else { $argsB += '--acfa_xuid_offset=1' }
if (-not $TypeAddress) { $argsB += $peers }
$argsB += $onlineB
$argsB += $GameArgsB
$argsB += "--acfa_test_pad=$($slots[1])", "--acfa_test_input=`"$("$root\work\input_mp2b$tag" -replace '\\', '/')`""
# -ViaB a.b.c.d:port: B's UDP for the matchmaking server goes there instead (tests\tunnel\path_proxy.py: somebody on the way;
# the test setting AC_TEST_SERVER_VIA, read by tunnel.cpp, for B only)
if ($ViaB) { $env:AC_TEST_SERVER_VIA = $ViaB }
Start-Turn   # (never two in the same moment: tools\test_build.ps1)
$b = Start-Process -FilePath "$runB\acfa.exe" -WorkingDirectory $runB -PassThru -ArgumentList $argsB
Remove-Item Env:AC_TEST_SERVER_VIA -ErrorAction SilentlyContinue
. "$PSScriptRoot\keep_logs.ps1"; Keep-Log $logA 'A' $a.Id; Keep-Log $logB 'B' $b.Id   # (a failed test's logs are kept)
for ($i = 0; $i -lt 60 -and -not (Select-String -LiteralPath $logA -SimpleMatch "player data folder: $dirA" -Quiet -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 500 }
if (-not (Select-String -LiteralPath $logA -SimpleMatch "player data folder: $dirA" -Quiet -ErrorAction SilentlyContinue)) {
    Stop-Process -Id $a.Id, $b.Id -Force
    "A: did not start on $dirA and both were stopped (did it refuse an option?)"; return
}
"A pid $($a.Id) log $logA"
"B pid $($b.Id) log $logB"
Set-Content $FaPair.Pids $a.Id, $b.Id -ErrorAction SilentlyContinue
. "$PSScriptRoot\fa_nav.ps1"; Fa-PlaceTest $a.Id 'A'; Fa-PlaceTest $b.Id 'B'   # (A on the left, B right of it: the test layout's For Answer row)
Nav-Mute $a.Id, $b.Id
if ($NoDrive) { return }
} else {   # (-Next: they are up already)
    . "$PSScriptRoot\fa_nav.ps1"
    $a, $b = @(Get-Content $FaPair.Pids | ForEach-Object { Get-Process -Id ([int]$_) -ErrorAction SilentlyContinue })
    if (-not $a -or -not $b) { throw 'the two copies are not both running' }
}
function Use-Copy([string]$which) {
    if ($which -eq 'A') { $env:NAV_PID = "$($a.Id)"; $env:NAV_LOG = $logA; $env:NAV_PAD = 1 }
    else { $env:NAV_PID = "$($b.Id)"; $env:NAV_LOG = $logB; $env:NAV_PAD = 2 }
}
if (-not $Mouse) {   # --- with the pads -------------------------------------------------------------------------------------------
    function Use-Pad([string]$which) {
        Use-Copy $which
        $env:NAV_PAD = if ($which -eq 'A') { 1 } else { 2 }
        . "$PSScriptRoot\fa_nav.ps1"
        Nav-PadConnect
    }
    # Moves the highlight to a button, presses A, and waits for the highlight to be on one of $Then. Says what went wrong and ends the script.
    function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
        if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "${which}: could not reach $Id (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'
        # (a page that has just come up does not listen yet: press again if the highlight stays where it was)
        if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "${which}: A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
        if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { Nav-Shot "fa_mp2_stuck_$which$tag" | Out-Null; throw "${which}: after $Id the highlight is on $(Fa-Focus), not on $Then (work\fa_mp2_stuck_$which$tag.png)" }
        Start-Sleep -Milliseconds 700
    }
    # -Trust: the server has a certificate of its own and -Server names no fingerprint. Looks at the question, and answers TRUST.
    function Answer-Trust {
        if (-not (Fa-WaitLog 'has a certificate of its own: asking' 20 0)) { throw "${which}: the question about the server did not come up" }
        Start-Sleep -Seconds 1
        Nav-Shot "fa_mp2_trust_$which$tag" | Out-Null
        Nav-Keys 'left'; Start-Sleep -Milliseconds 500; Nav-Keys 'space'    # (it starts on CANCEL)
        "${which}: TRUST pressed"
    }
    # Buttons: MULTI 1B58 ONLINE, 1B59 SYSTEM LINK. ONLINE 1B6D PLAYER MATCH, 1B71 PARTNERSHIP. Their pages 1B7A QUICK MATCH, 1B76 CUSTOM MATCH or
    # SEARCH PARTNERSHIP, 1B77 CREATE, 1BB2 (1BB7, 1BB8) the form's OK, 1BA8 the rooms found. SYSTEM LINK 1B78 ENTER MATCH,
    # 1B79 CREATE MATCH. Lobby 1B8A READY, and START once ready.
    # Runs a phase in both copies at once, and says how it went; false if either failed.
    function Both([string]$Name) {
        $run = foreach ($c in @(@('A', $a.Id), @('B', $b.Id))) {
            Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$root\work\fa_mp2_$($c[0])$tag.txt" -ArgumentList (
                @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Phase', $Name, '-Copy', $c[0], '-CopyPid', $c[1]) +
                $(if ($Online) { '-Online' }) + $(if ($Create) { '-Create' }) + $(if ($Coop) { '-Coop' }) + $(if ($Load -or $LoadOnly -eq $c[0]) { '-Load' }) + $(if ($SameId) { '-SameId' }))
        }
        $run | Wait-Process
        foreach ($c in 'A', 'B') { Get-Content "$root\work\fa_mp2_$c$tag.txt" -ErrorAction SilentlyContinue | Write-Host }
        return -not ($run | Where-Object { $_.ExitCode -ne 0 })
    }
    # The connect form comes up over the page, as every player gets it: with the server of the last time, or the one for everybody (-Type). If -Server is another
    # it is typed on the on-screen keys; START accepts it (Fa-Form, tools\fa_nav.ps1).
    function Accept-Form([string]$name) { try { "${which}:"; Fa-Form $(if ($name -eq 'host') { 'host' } else { 'connect' }) $Server } catch { Nav-Shot "fa_mp2_form_$name$tag" | Out-Null; throw "${which}: $_ (work\fa_mp2_form_$name$tag.png)" } }
    if (-not $Next) {   # --- from the title menu to the lobby
    if (-not (Both 'boot')) { return }
    if (-not $Create) { return }
    $which = 'A'; . Use-Pad 'A'
    if ($Coop) { Go '1B77'; Accept-Form 'host'; if (-not (Fa-WaitFocus @('1BB7') 20)) { throw 'A: no conditions page after the form' }; Go '1BB7' @('1B8A') 30 }   # (its page starts on OK)
    elseif ($Online) {
        Go '1B77'; Accept-Form 'host'; if ($Trust) { Answer-Trust }
        if (-not (Fa-WaitFocus @('1B80', '1BB2') 20)) { throw 'A: no conditions page after the form' }
        Go '1BB2' @('1B8A') 30 'up'
    }
    else { Go '1B79' @('1B88') 15; Nav-Keys 'up'; Start-Sleep -Milliseconds 500; Go '' @('1B8A') 30 }   # (SYSTEM LINK's form: up from its first row is OK)
    "A: in the lobby"
    # (the server takes only so many new rooms a minute from one address, and both games' tests share this one: the game says 429 and lists the room 20 s later)
    if ($Online -and -not $Trust -and -not (Fa-WaitLog 'server: room listed as' 60 0)) { throw 'A: the room was not listed on the server in 60 s' }
    }
    if ($Join -or $Next) {
        if (-not $Next) {   # --- B joins, and the rules
        $which = 'B'; . Use-Pad 'B'
        if (-not $Online) { Start-Sleep -Seconds 2; Go '1B78' @('1B8A') 45 }   # ENTER MATCH
        elseif ($Quick -and -not $Coop) { Go '1B7A'; Accept-Form 'search' }
        else {
            $widest = if ($Coop) { try { Fa-WidestRoom $Server 'partnership' } catch { "B: the widest name's room: $_" | Write-Host } }   # (above A's in the list; the game asks for the list on the form's OK)
            Go '1B76'
            Accept-Form 'search'
            if ($Trust) { Answer-Trust }
            Start-Sleep -Seconds 5                           # the conditions
            if (-not $Coop) { Nav-Keys 'up'; Start-Sleep -Milliseconds 500 }   # (PARTNERSHIP's start on OK, CUSTOM MATCH's on the first row)
            Nav-Shot "fa_mp2_b_conditions$tag" | Out-Null
            $from = Fa-LogCount
            Go '' @('1BA8') 20                               # the list of rooms
            # (A's room is found by its host's name: rooms of others, of another test or a player, may be on the list too. Its row shows the ping
            # A measured to the server. LIST OK, or LIST BAD and why. -Trust: a server of the test's own, with this room only: the first row)
            if ($Trust) { Go '' }
            else {
                $row = Fa-ToRoom (Fa-HostOf $Server $logA "$dirA\online_key.txt") $from
                $of = @(Select-String -LiteralPath $logA -Pattern "server: this host's ping to it is (\d+) ms" | ForEach-Object { "$($_.Matches[0].Groups[1].Value) ms" })
                $why = if ($Coop) { Fa-WidestDrawn $env:NAV_LOG $widest }
                if ($why) { "LIST BAD: the widest name: $why" }
                elseif ($of -contains $row.Ping) { "LIST OK: A's room is shown with the ping A measured (row $($row.Row), $($row.Name), $($row.Ping))" }
                else { "LIST BAD: A's row shows '$($row.Ping)', A measured '$($of -join "', '")'" }
                Nav-Shot "fa_mp2_b_rooms$tag" | Out-Null
                Go ''
            }
            Fa-EndRoom $widest
        }
        if (-not (Fa-WaitFocus @('1B8A') $JoinWait)) { Nav-Shot "fa_mp2_stuck_B$tag" | Out-Null; "B: not in the lobby (highlight on $(Fa-Focus), work\fa_mp2_stuck_B$tag.png)"; return }
        "B: in the lobby"
        Start-Sleep -Seconds 3
        if ($Invite) {   # (-Invite: MEMBERS, INVITE on both, and what the game says; who joined may not be offered it: then it is passed over)
            foreach ($c in 'B', 'A') {
                $which = $c; . Use-Pad $c; $from = Fa-LogCount
                Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15
                if (-not (Fa-FocusTo '1B93')) { "${c}: INVITE is not offered (highlight on $(Fa-Focus))"; continue }
                Nav-Keys 'space'; [void](Fa-WaitLog 'told the player: ' 10 $from); Start-Sleep -Milliseconds 500
                $l = @(Get-Content $env:NAV_LOG | Select-Object -Skip $from); $k = 0; while ($k -lt $l.Count -and $l[$k] -notmatch 'told the player: ') { $k++ }
                $t = if ($k -lt $l.Count) { $l[$k] -replace '^.*told the player: ', '' }; for ($k++; $k -lt $l.Count -and $l[$k] -notmatch '^\[\d'; $k++) { $t += " / $($l[$k])" }
                "${c}: INVITE says: $t"
            }
            return
        }
        Nav-Shot "fa_mp2_lobby_b$tag" | Out-Null; $env:NAV_PID = "$($a.Id)"; Nav-Shot "fa_mp2_lobby_a$tag" | Out-Null; . Use-Pad 'B'   # (both lobbies, with the names)
        if ($Ready -and $Fight) {   # (an open map, DESERT, and unlimited bullets: the host picks them in the lobby's RULES)
            $which = 'A'; . Use-Pad 'A'
            Go '1B95' @('1B81') 15
            if (-not (Fa-FocusTo '1B7E')) { throw "A: BULLETS could not be reached in RULES (highlight on $(Fa-Focus))" }
            $n = Fa-LogCount; Nav-Keys 'right'
            if (-not (Fa-WaitLog 'state: value 1B7E UNLIMITED' 3 $n)) { throw 'A: BULLETS did not go to UNLIMITED in RULES' }
            if (-not (Fa-FocusTo '1B85')) { throw "A: MAP could not be reached in RULES (highlight on $(Fa-Focus))" }
            $n = Fa-LogCount
            for ($i = 0; $i -lt 18 -and -not (Fa-WaitLog 'state: value 1B85 DESERT' 0.3 $n); $i++) { Nav-Keys 'right'; Start-Sleep -Milliseconds 500 }
            if (-not (Fa-WaitLog 'state: value 1B85 DESERT' 1 $n)) { throw 'A: the map DESERT did not come up in RULES' }
            if (-not (Fa-FocusTo '1BB4')) { throw "A: RULES' OK could not be reached (highlight on $(Fa-Focus))" }
            Nav-Keys 'space'
            foreach ($which in 'A', 'B') {   # ("the rules have been changed": OK on both)
                . Use-Pad $which
                if (-not (Fa-WaitFocus @('0001') 15)) { throw "${which}: no message about the new rules (highlight on $(Fa-Focus))" }
                Start-Sleep -Milliseconds 700
                Go '0001' @('1B8A', '1B95') 15
            }
            "map: DESERT"
        }
        } else { foreach ($which in 'A', 'B') { . Use-Pad $which; if ((Fa-Focus) -notin '1B8A', '1B94', '1B95') { throw "${which}: not in the lobby (highlight on $(Fa-Focus))" }; "${which}: in the lobby" } }
        if ($Ready) {
            $behind = @($logA, $logB | ForEach-Object { (Get-Item -LiteralPath $_).Length })   # (another match in these logs is told apart by it)
            if (-not (Both 'ready')) { return }
            $which = 'A'; . Use-Pad 'A'; Start-Sleep -Seconds 3; "both ready (A focus $(Fa-Focus))"
            if ($Fight) {   # (from now tools\pad_duel.ps1 flies each copy: it turns to the other pilot, goes near and fires, until the match is over)
                # (the buttons that fire: the standard KEY TYPE's A and X, the left shoulder weapon chosen first (the left hand is empty). Both are
                # hit, then A wins: -Finish. The test save's pilot, -Load, has REGULAR-B, with a heavy gun on each shoulder button, and one shot of
                # it destroys a whole AC: there only one fires, A over SYSTEM LINK and B over ONLINE, so that each way is seen; the other stands)
                foreach ($n in $(if ($Shooter -and $Late) { 1, 2 } elseif ($Shooter) { 'AB'.IndexOf($Shooter) + 1 } elseif (-not $Load) { 1, 2 } elseif ($Online) { 2 } else { 1 })) {
                    $argv = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"",
                              '-Log', "`"$(if ($n -eq 1) { $logA } else { $logB })`"") +
                            $(if ($Load) { '-Fire', 'RightShoulder', '-Every', '2.5', '-Boost', '-Alone', '-Near', '22', '-Far', '45' } else { '-Fire', 'A,X', '-First', 'LeftShoulder' }) + $(if ($Shooter -and -not $Load) { '-Alone' }) + @('-Behind', "$($behind[$n - 1])") + $(if ($Late) { $(if ($Shooter -eq 'AB'[$n - 1]) { '-Stop' } else { '-Wait' }), "$Late" }) + $(if ($n -eq 1) { '-Finish' })
                    Start-Process powershell -WindowStyle Hidden -ArgumentList $argv | Out-Null
                }
                "both pilots fight"
            }
            if ($Result) {   # (the match to its end: both must have played it, with one winner; tools\fa_match_check.ps1)
                . "$PSScriptRoot\fa_match_check.ps1"
                $bad = @(Fa-MatchResult $logA $logB -Minutes 6 -Pids $a.Id, $b.Id -OneSided:$Load)
                if (-not $bad.Count -and -not (Both 'lobby')) { $bad = @('not both copies came back to the lobby') }
                if ($Again -and -not $bad.Count) {   # (another match in the same room, until each has fired: the shots are counted from 0 again)
                    $logs = @{ 1 = $logA; 2 = $logB }; $from = @{}; foreach ($n in 1, 2) { $from[$n] = @(Get-Content $logs[$n]).Count }
                    function New-Lines([int]$n, [string]$rx) { @(Get-Content $logs[$n] | Select-Object -Skip $from[$n]) -match $rx }
                    if (-not (Both 'ready')) { $bad += 'READY for the second match failed' }
                    $end = (Get-Date).AddSeconds(60); while ((Get-Date) -lt $end -and -not ((New-Lines 1 'state: match AP') -and (New-Lines 2 'state: match AP'))) { Start-Sleep -Milliseconds 300 }
                    $end = (Get-Date).AddSeconds(45); $k = 0
                    while ((Get-Date) -lt $end -and -not ((New-Lines 1 'state: shot \d+ ') -and (New-Lines 2 'state: shot \d+ '))) {
                        foreach ($hold in '0 0 0 0 0 0 A,X', '0 0 0 0 0 0') { foreach ($n in 1, 2) { try { Set-Content "$script:PadsDir\$n.hold" $hold -ErrorAction Stop } catch {} }; Start-Sleep -Milliseconds 300 }
                        if (-not ($k++)) { foreach ($n in 1, 2) { try { Set-Content "$script:PadsDir\$n.hold" '0 0 0 0 0 0 LeftShoulder' -ErrorAction Stop } catch {} }; Start-Sleep -Milliseconds 200 }
                    }
                    foreach ($n in 1, 2) {
                        $c = 'AB'[$n - 1]; Nav-PadHold $n '0 0 0 0 0 0'
                        $shot = [regex]::Match("$(New-Lines $n 'state: shot \d+ ' | Select-Object -First 1)", 'shot (\d+) \(weapon \d+: (\d+) left, before (\d+)'); "${c}: the second match's first count: $($shot.Value)"
                        if (-not (New-Lines $n 'state: match AP')) { $bad += "${c}: no second match" } elseif (-not $shot.Success) { $bad += "${c}: no shot in the second match" }
                        elseif ([int]$shot.Groups[1].Value -ne [int]$shot.Groups[3].Value - [int]$shot.Groups[2].Value) { $bad += "${c}: the second match's shots are not counted from 0 ($($shot.Value))" }
                    }
                }
                if ($bad.Count) { "MATCH BAD: $($bad -join '; ')" } else { 'MATCH OK: played to its end, one winner, and back to the lobby' }
            }
        }
    }
    Nav-Shot "fa_mp2_a$tag" | Out-Null
    return
}
foreach ($which in 'A', 'B') {
    Use-Copy $which
    . "$PSScriptRoot\fa_nav.ps1"
    if (-not (Fa-MouseTitle -NoLaunch)) { "${which}: the title menu did not come up"; return }
    Fa-Click 640 508                       # MULTIPLAYER
    Start-Sleep -Seconds 6
    if ($Load) { Nav-Shot "fa_mp2_load_$which$tag" | Out-Null; "${which}: at the question"; continue }   # (-Load: answer it yourself)
    Fa-Click 745 473                       # NO on "Load game progress?" (the preset AC is used)
    Start-Sleep -Seconds 3
    "${which}: at MULTI (highlight $(Fa-Focus))"
}
if ($Online -and $Create) {
    Use-Copy 'A'
    . "$PSScriptRoot\fa_nav.ps1"
    Fa-Click 218 133; Start-Sleep -Seconds 8      # ONLINE
    Nav-Shot "fa_mp2_online$tag" | Out-Null
    Fa-Click 218 186; Start-Sleep -Seconds 4      # PLAYER MATCH
    Fa-Click 218 239; Fa-Form 'host' $Server; Start-Sleep -Seconds 5      # CREATE MATCH, and its form
    Nav-Shot "fa_mp2_a_form$tag" | Out-Null
    Fa-Click 175 607; Start-Sleep -Seconds 8      # OK
    Nav-Shot "fa_mp2_a$tag" | Out-Null
    "A: ONLINE, CREATE MATCH pressed (highlight $(Fa-Focus); 1B8A is the lobby's READY)"
    if ($Join) {
        Use-Copy 'B'
        . "$PSScriptRoot\fa_nav.ps1"
        Fa-Click 218 133; Start-Sleep -Seconds 8  # ONLINE
        Fa-Click 218 186; Start-Sleep -Seconds 4  # PLAYER MATCH
        if ($Quick) {
            Fa-Click 218 133; Fa-Form 'connect' $Server; Start-Sleep -Seconds 12   # QUICK MATCH
        } else {
            Fa-Click 218 186; Fa-Form 'connect' $Server; Start-Sleep -Seconds 5    # CUSTOM MATCH
            Nav-Shot "fa_mp2_b_conditions$tag" | Out-Null
            Fa-Click 175 607; Start-Sleep -Seconds 8    # OK: the list of rooms
            Nav-Shot "fa_mp2_b_rooms$tag" | Out-Null
            Fa-Click 612 145; Start-Sleep -Seconds 10   # the first one
        }
        Nav-Shot "fa_mp2_b$tag" | Out-Null
        "B: $(if ($Quick) { 'QUICK' } else { 'CUSTOM' }) MATCH pressed (highlight $(Fa-Focus))"
    }
    return
}
if ($Create) {
    Use-Copy 'A'
    . "$PSScriptRoot\fa_nav.ps1"
    Fa-Click 218 186; Start-Sleep -Seconds 8      # SYSTEM LINK
    Fa-Click 218 187; Start-Sleep -Seconds 6      # CREATE MATCH
    Fa-Click 175 607; Start-Sleep -Seconds 8      # OK
    Fa-MouseTo 640 690
    "A: CREATE MATCH pressed (highlight $(Fa-Focus); 1B8A is the lobby's READY)"
}
if ($Join) {
    Use-Copy 'B'
    . "$PSScriptRoot\fa_nav.ps1"
    Fa-Click 218 186; Start-Sleep -Seconds 8      # SYSTEM LINK
    if ($TypeAddress) {
        $script:Vk['period'] = 0xBE
        Fa-Click 218 295; Start-Sleep -Seconds 5      # SYSTEM
        Fa-Click 250 462; Start-Sleep -Seconds 3      # NETWORK
        Fa-Click 1058 129; Start-Sleep -Seconds 1     # FIND MATCHES: BY ADDRESS
        Fa-Click 200 170; Start-Sleep -Seconds 1      # HOST ADDRESS: type it
        Fa-MouseTo 640 690
        Nav-Strokes '1,2,7,period,0,period,0,period,2,enter'
        Start-Sleep -Seconds 1
        Nav-Shot "fa_mp2_network$tag" | Out-Null
        Fa-Click 175 607; Start-Sleep -Seconds 3      # OK
        Fa-RightClick; Start-Sleep -Seconds 5         # back to the SYSTEM LINK menu
        "B: NETWORK set (highlight $(Fa-Focus))"
    }
    Fa-Click 218 133; Start-Sleep -Seconds 10     # ENTER MATCH
    Fa-MouseTo 640 690
    Nav-Shot "fa_mp2_b$tag" | Out-Null
    "B: ENTER MATCH pressed (highlight $(Fa-Focus); 1B8A is the lobby's READY)"
}
