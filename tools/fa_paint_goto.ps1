# Armored Core: For Answer: from a cold start to PAINT or one of its screens,
# with the mouse alone. For trying things there (tools\fa_probe.ps1).
#
#   tools\fa_paint_goto.ps1 [-To paint|coloring|editcolor|emblem|decal|editimage] [-GameArgs ...]
#
# Prints "at ..." with the highlight the game reports. The game is left running.
param([ValidateSet('paint', 'coloring', 'editcolor', 'emblem', 'decal', 'editimage')][string]$To = 'paint', [string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
$r = & "$PSScriptRoot\fa_mouse_menu.ps1" -To acsis -GameArgs $GameArgs | Select-Object -Last 1
if ("$r" -notmatch 'ACSIS') { "did not reach ACSIS: $r"; return }
Fa-Click 200 274; Start-Sleep -Seconds 8
if ((Fa-Focus) -ne '1F40') { "PAINT did not open (highlight on $(Fa-Focus))"; return }
$y = @{ paint = 0; coloring = 133; editcolor = 187; emblem = 241; decal = 295; editimage = 349 }[$To]
if ($y) { Fa-Click 200 $y; Start-Sleep -Seconds 5 }
"at $To (highlight on $(Fa-Focus))"
