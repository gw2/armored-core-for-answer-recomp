# Armored Core: For Answer: starts the game with the given arguments, walks to
# a place (see fa_goto.ps1) and saves a half-size screenshot work\<Name>.png.
# For trying settings one after another.
#   tools\fa_try.ps1 -Name rov -To acsis -GameArgs '--render_target_path_d3d12=rov'
param([string]$Name = 'try', [string]$To = 'acsis', [string[]]$GameArgs = @())
& "$PSScriptRoot\fa_goto.ps1" -To $To -GameArgs $GameArgs | Out-Null
$env:NAV_GAME = 'acfa'
. "$PSScriptRoot\nav.ps1"
if (Nav-Game) { Nav-Shot $Name } else { "the game is not running ($Name)" }
