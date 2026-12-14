# Armored Core: For Answer: two copies of the game on one PC for SYSTEM LINK
# tests. Copy A (127.0.0.2) runs on the real player folder, copy B (127.0.0.3)
# on a copy of it in %USERPROFILE%\acfa_prof_b with the next profile ID.
#
#   tools\fa_mp2.ps1            launch both and bring each to the MULTI menu with the mouse
#   tools\fa_mp2.ps1 -NoDrive   launch only
#   tools\fa_mp2.ps1 -Create    then A: SYSTEM LINK, CREATE MATCH, OK
#   tools\fa_mp2.ps1 -Join      -Create, then B: SYSTEM LINK, ENTER MATCH (both end in the LOBBY)
#   tools\fa_mp2.ps1 -Join -TypeAddress
#                               B is started without the list of addresses to search; it sets A's address on the
#                               System menu's NETWORK page (typed on the keyboard) before ENTER MATCH
#   tools\fa_mp2.ps1 -Online [-Create | -Join] [-Quick] [-Server http://127.0.0.1:8080]
#                               the same through ONLINE, PLAYER MATCH (B by CUSTOM MATCH, or QUICK MATCH with -Quick), without the
#                               connect form: B searches at A's port on 127.0.0.1, or at the rooms -Server lists
#
# Logs: A acfa\run.log, B %USERPROFILE%\acfa_prof_b\b.log. The windows are
# 1280x720 and share the mouse, so do not touch it meanwhile. To drive one copy
# afterwards: $env:NAV_PID / $env:NAV_LOG (printed at the end), then dot-source
# tools\fa_nav.ps1.
param([switch]$NoDrive, [switch]$Create, [switch]$Join, [switch]$TypeAddress, [switch]$Online, [switch]$Quick, [string]$Server = '', [switch]$Load, [switch]$SameId, [switch]$Ask, [int]$JoinPort = 5003, [string[]]$GameArgs = @())
if ($Join) { $Create = $true }
$root = Split-Path $PSScriptRoot -Parent
$exe = "$root\acfa\out\build\win-amd64-relwithdebinfo\acfa.exe"
$dir = Split-Path $exe
$profB = "$env:USERPROFILE\acfa_prof_b"
$saved = "$env:USERPROFILE\Saved Games\Armored Core For Answer"
# Only the copies this script started last time are stopped, never a game the player has open.
Get-Content "$root\work\mp2_pids.txt" -ErrorAction SilentlyContinue | ForEach-Object {
    Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force
}
Start-Sleep -Seconds 1
# B's player data: A's save and regulation file under the next profile ID.
if (-not (Test-Path "$profB\B13EBABEBABEBABF")) {
    New-Item -ItemType Directory -Force $profB | Out-Null
    Copy-Item "$saved\B13EBABEBABEBABE" "$profB\B13EBABEBABEBABF" -Recurse
}
Remove-Item "$root\acfa\run.log", "$profB\b.log", "$profB\acfa.toml" -ErrorAction SilentlyContinue
$common = @('--fullscreen=false', '--window_width=1280', '--window_height=720', '--acfa_log_net=true', '--acfa_log_state=true',
            '--acfa_log_mouse_menu=true', '--acfa_skip_intro=true') + $GameArgs
$peers = @('--acfa_net_peers=127.0.0.2,127.0.0.3')
$onlineA = @(); $onlineB = @()
if ($Online) {
    $peers = @()
    $dirA = "$env:USERPROFILE\acfa_prof_a"     # (A plays on a copy too: nothing of the player's own is touched)
    if (-not (Test-Path "$dirA\B13EBABEBABEBABE")) {
        New-Item -ItemType Directory -Force $dirA | Out-Null
        Copy-Item "$saved\B13EBABEBABEBABE" "$dirA\B13EBABEBABEBABE" -Recurse
    }
    Remove-Item "$dirA\online.txt", "$profB\online.txt" -ErrorAction SilentlyContinue
    "mode=$(if ($Server) { 2 } else { 0 })`naddress=127.0.0.1`nport=5003`nserver=$Server`nlist=$(if ($Server) { 1 } else { 0 })" |
        Set-Content "$dirA\online.txt", "$profB\online.txt" -Encoding ascii
    # -JoinPort: B searches by address at another port (tests\tunnel\fuzz_proxy.py in between)
    if ($JoinPort -ne 5003) { "mode=0`naddress=127.0.0.1`nport=$JoinPort`nserver=`nlist=0" | Set-Content "$profB\online.txt" -Encoding ascii }
    $both = @("--acfa_online_ask=$(if ($Ask) { 'true' } else { 'false' })", '--acfa_online_bind=127.0.0.1', '--acfa_online_mm_host=127.0.0.1')
    $onlineA = $both + '--acfa_online_name=PilotA'
    $onlineB = $both + '--acfa_online_name=PilotB'
}
# (--user_data_root skips the settings file, so a copy with a folder of its own gets what it needs here.)
$alone = @('--log_level=debug', '--gpu_plugin=xenos', '--input_backend=xinput', '--video_mode_width=1280', '--video_mode_height=720',
           '--render_target_path_d3d12=rov', '--readback_resolve=fast')
if ($Online) { $onlineA += $alone + "--user_data_root=$dirA" + "--log_file=`"$($root -replace '\\','/')/acfa/run.log`"" }
$a = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru -ArgumentList ($common + $peers + $onlineA + '--acfa_net_ip=127.0.0.2')
Start-Sleep -Seconds 12
$argsB = $common + $alone + @("--user_data_root=$profB", "--log_file=$($profB -replace '\\','/')/b.log", '--acfa_net_ip=127.0.0.3')
if ($SameId) {   # (two players' PCs: both profiles have the SDK's one ID)
    if (-not (Test-Path "$profB\B13EBABEBABEBABE")) { Copy-Item "$profB\B13EBABEBABEBABF" "$profB\B13EBABEBABEBABE" -Recurse }
} else { $argsB += '--acfa_xuid_offset=1' }
if (-not $TypeAddress) { $argsB += $peers }
$argsB += $onlineB
$b = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru -ArgumentList $argsB
"A pid $($a.Id) log $root\acfa\run.log"
"B pid $($b.Id) log $profB\b.log"
Set-Content "$root\work\mp2_pids.txt" $a.Id, $b.Id -ErrorAction SilentlyContinue
. "$PSScriptRoot\nav.ps1"
Nav-SideBySide $a.Id, $b.Id   # (A on the left, B on the right)
if ($NoDrive) { return }
function Use-Copy([string]$which) {
    if ($which -eq 'A') { $env:NAV_PID = "$($a.Id)"; $env:NAV_LOG = "$root\acfa\run.log" }
    else { $env:NAV_PID = "$($b.Id)"; $env:NAV_LOG = "$profB\b.log" }
}
foreach ($which in 'A', 'B') {
    Use-Copy $which
    . "$PSScriptRoot\fa_nav.ps1"
    if (-not (Fa-MouseTitle -NoLaunch)) { "${which}: the title menu did not come up"; return }
    Fa-Click 640 508                       # MULTIPLAYER
    Start-Sleep -Seconds 6
    if ($Load) { Nav-Shot "fa_mp2_load_$which" | Out-Null; "${which}: at the question"; continue }   # (-Load: answer it yourself)
    Fa-Click 745 473                       # NO on "Load game progress?" (the preset AC is used)
    Start-Sleep -Seconds 3
    "${which}: at MULTI (highlight $(Fa-Focus))"
}
if ($Online -and $Create) {
    Use-Copy 'A'
    . "$PSScriptRoot\fa_nav.ps1"
    Fa-Click 218 133; Start-Sleep -Seconds 8      # ONLINE
    Nav-Shot 'fa_mp2_online' | Out-Null
    Fa-Click 218 186; Start-Sleep -Seconds 4      # PLAYER MATCH
    Fa-Click 218 239; Start-Sleep -Seconds 5      # CREATE MATCH
    Nav-Shot 'fa_mp2_a_form' | Out-Null
    Fa-Click 175 607; Start-Sleep -Seconds 8      # OK
    Nav-Shot 'fa_mp2_a' | Out-Null
    "A: ONLINE, CREATE MATCH pressed (highlight $(Fa-Focus); 1B8A is the lobby's READY)"
    if ($Join) {
        Use-Copy 'B'
        . "$PSScriptRoot\fa_nav.ps1"
        Fa-Click 218 133; Start-Sleep -Seconds 8  # ONLINE
        Fa-Click 218 186; Start-Sleep -Seconds 4  # PLAYER MATCH
        if ($Quick) {
            Fa-Click 218 133; Start-Sleep -Seconds 12   # QUICK MATCH
        } else {
            Fa-Click 218 186; Start-Sleep -Seconds 5    # CUSTOM MATCH
            Nav-Shot 'fa_mp2_b_conditions' | Out-Null
            Fa-Click 175 607; Start-Sleep -Seconds 8    # OK: the list of rooms
            Nav-Shot 'fa_mp2_b_rooms' | Out-Null
            Fa-Click 612 145; Start-Sleep -Seconds 10   # the first one
        }
        Nav-Shot 'fa_mp2_b' | Out-Null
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
        Nav-Shot 'fa_mp2_network' | Out-Null
        Fa-Click 175 607; Start-Sleep -Seconds 3      # OK
        Fa-RightClick; Start-Sleep -Seconds 5         # back to the SYSTEM LINK menu
        "B: NETWORK set (highlight $(Fa-Focus))"
    }
    Fa-Click 218 133; Start-Sleep -Seconds 10     # ENTER MATCH
    Fa-MouseTo 640 690
    Nav-Shot 'fa_mp2_b' | Out-Null
    "B: ENTER MATCH pressed (highlight $(Fa-Focus); 1B8A is the lobby's READY)"
}
