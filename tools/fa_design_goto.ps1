# Armored Core: For Answer: from a cold start to DESIGN's list of schematics,
# with the mouse alone. For trying things there (tools\fa_probe.ps1).
#
#   tools\fa_design_goto.ps1 [-GameArgs ...]
#
# Prints "at ..." with the highlight the game reports. The game is left running.
param([string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
$r = & "$PSScriptRoot\fa_mouse_menu.ps1" -To acsis -GameArgs $GameArgs | Select-Object -Last 1
if ("$r" -notmatch 'ACSIS') { "did not reach ACSIS: $r"; return }
Fa-Click 200 368; Start-Sleep -Seconds 8
"at DESIGN (highlight on $(Fa-Focus))"
