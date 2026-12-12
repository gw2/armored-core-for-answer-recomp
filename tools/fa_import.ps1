# Armored Core: For Answer: SYSTEM > IMPORT DATA with Armored Core 4's saves.
# None of the menu suite; pad only (the game's window must stay in front).
#
#   tools\fa_import.ps1             bring a copy of the player's data to IMPORT DATA (screenshot work\import_menu.png)
#   tools\fa_import.ps1 -Check      compare that copy's schematics and paint data with Armored Core 4's afterwards
#
# The rest by mouse (OK on both questions, IMPORT DESIGN DATA, OK, a click on
# "Import complete.", then IMPORT PAINT DATA and a click on its message):
#   tools\fa_probe.ps1 'click 250,274 3000; click 540,455 2500; click 640,408 4000; click 280,164 1500; click 530,422 14000; click 640,380 2000; click 280,218 2500; click 640,380 2000'
#
# The game runs on a copy of the player folder (acfa_prof_import in the user folder,
# made again each time), so the player's own schematics are not touched. Armored
# Core 4's saves are only read.
param([switch]$Check, [string[]]$GameArgs = @())
$root = Split-Path $PSScriptRoot -Parent
$prof = "$env:USERPROFILE\acfa_prof_import"
$saved = "$env:USERPROFILE\Saved Games\Armored Core For Answer"
$ac4 = "$env:USERPROFILE\Saved Games\Armored Core 4\B13EBABEBABEBABE\465307D6\00000001"
$fa = "$prof\B13EBABEBABEBABE\465307DA\00000001"
if ($Check) { python "$PSScriptRoot\fa_import_check.py" $ac4 $fa; return }

. "$PSScriptRoot\fa_nav.ps1"
Nav-Stop
Start-Sleep -Seconds 1
if (-not (Test-Path "$prof\cache")) {
    New-Item -ItemType Directory -Force $prof | Out-Null
    foreach ($d in 'cache', 'regulations') { if (Test-Path "$saved\$d") { Copy-Item "$saved\$d" "$prof\$d" -Recurse } }
}
Remove-Item "$prof\B13EBABEBABEBABE" -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item "$saved\B13EBABEBABEBABE" "$prof\B13EBABEBABEBABE" -Recurse
# (--user_data_root skips the settings file, so the copy gets what it needs here.)
$run = @("--user_data_root=$($prof -replace '\\', '/')", "--cache_root=$("$prof\cache" -replace '\\', '/')", '--gpu_plugin=xenos',
    '--fullscreen=false', '--window_width=1280', '--window_height=720', '--video_mode_width=1280', '--video_mode_height=720',
    '--render_target_path_d3d12=rov', '--readback_resolve=fast', '--acfa_log_users=true',
    '--log_level=debug', '--input_backend=xinput', ('"--log_file=' + ("$root/acfa/run.log" -replace '\\', '/') + '"')) + $GameArgs
& "$PSScriptRoot\fa_goto.ps1" -To system -GameArgs $run
if ((Fa-Focus) -ne '2328') { return }
if (-not (Fa-FocusTo '2350')) { "FAIL: no IMPORT DATA row (highlight on $(Fa-Focus))"; Nav-Shot 'import_menu' | Out-Null; return }
Nav-Shot 'import_menu' | Out-Null
"at SYSTEM > IMPORT DATA"
