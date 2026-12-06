# Armored Core: For Answer: from a cold start into the first mission (Attack on
# Line Ark), for tests that need gameplay. The pad walks to the mission menu
# (tools\fa_goto.ps1), opens the mission, skips the briefing with START and
# the mouse clicks OK on "Accept this mission?". Needs a save in slot 1.
#
#   tools\fa_mission.ps1 [-GameArgs ...]
#
# Prints "in the mission" when the HUD is up (the game logs it), else what
# went wrong. The game is left running.
param([string[]]$GameArgs = @())
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Seconds 1
Remove-Item "$PSScriptRoot\..\acfa\run.log" -ErrorAction SilentlyContinue
$r = & "$PSScriptRoot\fa_goto.ps1" -To menu -GameArgs (@('--acfa_log_mouse_menu=true') + $GameArgs)
if ("$r" -notmatch 'at the mission menu') { "$r"; return }
. "$PSScriptRoot\fa_nav.ps1"
Fa-MousePark
$n = Fa-LogCount
Nav-Keys 'space,wait:5'                              # the first mission: its briefing starts
# START skips the briefing's parts; the question is up when the highlight is on its OK (0001).
$asked = $false
for ($i = 0; $i -lt 14 -and -not $asked; $i++) {
    Nav-Keys 'enter,wait:2.5'
    $asked = Fa-WaitLog 'class 82045530, 26 controls' 1 $n
}
Nav-PadDisconnect
if (-not $asked) { "the mission's question did not come up"; return }
Start-Sleep -Seconds 2
$n = Fa-LogCount
Fa-Click 535 383                                     # OK on "Accept this mission?"
if (-not (Fa-WaitLog 'press 0001' 5 $n)) { "the click on OK was not taken"; return }
if (-not (Fa-WaitLog 'state: dialog 00000000' 40 $n)) { "the mission did not start"; return }
Start-Sleep -Seconds 12
Fa-MousePark
"in the mission"
