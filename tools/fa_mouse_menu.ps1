# Armored Core: For Answer: gets from a cold start to a menu with the mouse
# alone (no pad, no keys): click through the opening movie and PRESS START,
# LOAD GAME, save slot 1, OK, OK. Needs a save in slot 1.
#
#   tools\fa_mouse_menu.ps1 [-To menu|acsis|assemble|system] [-GameArgs ...]
#   ... -NoLaunch   the copy is already started (NAV_PID / NAV_LOG: Fa-LaunchTest, with its own mouse): only the clicks
#
# Prints "at ..." when it got there (told by the highlight the game reports),
# else what went wrong. The game is left running.
param([ValidateSet('menu', 'acsis', 'assemble', 'system')][string]$To = 'menu', [string[]]$GameArgs = @(), [switch]$NoLaunch)
. "$PSScriptRoot\fa_nav.ps1"
function Wait-Focus([string]$Id, [int]$Seconds = 25) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) { if ((Fa-Focus) -eq $Id) { return $true }; Start-Sleep -Milliseconds 300 }
    return $false
}
if (-not (Fa-MouseTitle $GameArgs -NoLaunch:$NoLaunch)) { "the title menu did not come up"; return }
$n = Fa-LogCount
Fa-Click 640 473                                   # LOAD GAME
if (-not (Fa-WaitLog 'focus 23F0' 15 $n)) { "LOAD GAME did not open (highlight on $(Fa-Focus))"; return }
Start-Sleep -Seconds 2
$n = Fa-LogCount
Fa-Click 640 200                                   # slot 1
if (-not (Fa-WaitLog 'click on list 23F0 row 0' 5 $n)) { "the click on slot 1 was not taken"; return }
Start-Sleep -Seconds 2
Fa-Click 534 383                                   # OK on "Load game progress."
Start-Sleep -Seconds 5
Fa-Click 640 383                                   # OK on "Game progress loaded."
if (-not (Wait-Focus '02BC')) { "the mission menu did not come up (highlight on $(Fa-Focus))"; return }
Start-Sleep -Seconds 4
if ($To -eq 'menu') { "at the mission menu"; return }
if ($To -eq 'system') {
    Fa-Click 1050 177
    if (-not (Wait-Focus '2328' 20)) { "the SYSTEM menu did not come up (highlight on $(Fa-Focus))"; return }
    Start-Sleep -Seconds 1
    "at the SYSTEM menu"; return
}
Fa-Click 1050 132                                  # ACSIS
if (-not (Wait-Focus '0384')) { "the ACSIS menu did not come up (highlight on $(Fa-Focus))"; return }
Start-Sleep -Seconds 2
if ($To -eq 'acsis') { "at the ACSIS menu"; return }
$n = Fa-LogCount
Fa-Click 200 133                                   # ASSEMBLE
if (-not (Fa-WaitLog 'class 82068938' 20 $n)) { "ASSEMBLE did not open"; return }
Start-Sleep -Seconds 3
"at ASSEMBLE"
