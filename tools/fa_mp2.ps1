# Armored Core: For Answer: two copies of the game on one PC for SYSTEM LINK
# tests. Copy A (127.0.0.2) runs on the real player folder, copy B (127.0.0.3)
# on a copy of it in C:\Users\GW2\acfa_prof_b with the next profile ID.
#
#   tools\fa_mp2.ps1            launch both and bring each to the MULTI menu with the mouse
#   tools\fa_mp2.ps1 -NoDrive   launch only
#
# Logs: A acfa\run.log, B C:\Users\GW2\acfa_prof_b\b.log. The windows are
# 1280x720 and share the mouse, so do not touch it meanwhile. To drive one copy
# afterwards: $env:NAV_PID / $env:NAV_LOG (printed at the end), then dot-source
# tools\fa_nav.ps1.
param([switch]$NoDrive, [switch]$Create, [string[]]$GameArgs = @())
$root = Split-Path $PSScriptRoot -Parent
$exe = "$root\acfa\out\build\win-amd64-relwithdebinfo\acfa.exe"
$dir = Split-Path $exe
$profB = 'C:\Users\GW2\acfa_prof_b'
$saved = "$env:USERPROFILE\Saved Games\Armored Core For Answer"
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 1
# B's player data: A's save and regulation file under the next profile ID.
if (-not (Test-Path "$profB\B13EBABEBABEBABF")) {
    New-Item -ItemType Directory -Force $profB | Out-Null
    Copy-Item "$saved\B13EBABEBABEBABE" "$profB\B13EBABEBABEBABF" -Recurse
}
Remove-Item "$root\acfa\run.log", "$profB\b.log" -ErrorAction SilentlyContinue
$common = @('--fullscreen=false', '--window_width=1280', '--window_height=720', '--acfa_log_net=true', '--acfa_log_state=true',
            '--acfa_log_mouse_menu=true', '--acfa_net_peers=127.0.0.2,127.0.0.3') + $GameArgs
$a = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru -ArgumentList ($common + '--acfa_net_ip=127.0.0.2')
Start-Sleep -Seconds 12
# (--user_data_root skips the settings file, so B gets what it needs here.)
$b = Start-Process -FilePath $exe -WorkingDirectory $dir -PassThru -ArgumentList ($common + @(
    "--user_data_root=$profB", '--log_file=C:/Users/GW2/acfa_prof_b/b.log', '--log_level=debug', '--gpu_plugin=xenos',
    '--input_backend=xinput', '--video_mode_width=1280', '--video_mode_height=720', '--render_target_path_d3d12=rov',
    '--readback_resolve=fast', '--acfa_net_ip=127.0.0.3', '--acfa_xuid_offset=1'))
"A pid $($a.Id) log $root\acfa\run.log"
"B pid $($b.Id) log $profB\b.log"
if ($NoDrive) { return }
foreach ($copy in @(@($a.Id, "$root\acfa\run.log", 'A'), @($b.Id, "$profB\b.log", 'B'))) {
    $env:NAV_PID = "$($copy[0])"; $env:NAV_LOG = $copy[1]
    . "$PSScriptRoot\fa_nav.ps1"
    if (-not (Fa-MouseTitle -NoLaunch)) { "$($copy[2]): the title menu did not come up"; continue }
    Fa-Click 640 508                       # MULTIPLAYER
    Start-Sleep -Seconds 6
    Fa-Click 745 473                       # NO on "Load game progress?" (the preset AC is used)
    Start-Sleep -Seconds 3
    "$($copy[2]): at MULTI (highlight $(Fa-Focus))"
}
if ($Create) {
    $env:NAV_PID = "$($a.Id)"; $env:NAV_LOG = "$root\acfa\run.log"
    . "$PSScriptRoot\fa_nav.ps1"
    Fa-Click 218 186; Start-Sleep -Seconds 8      # SYSTEM LINK
    Fa-Click 218 187; Start-Sleep -Seconds 6      # CREATE MATCH
    Fa-Click 175 607; Start-Sleep -Seconds 8      # OK
    Fa-MouseTo 640 690
    "A: CREATE MATCH pressed (highlight $(Fa-Focus))"
}
