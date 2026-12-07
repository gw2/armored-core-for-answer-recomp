# Armored Core: For Answer: SPLIT-SCREEN with each player's own saves. A test
# on its own (none of the menu suite): two virtual pads, YES on "Load P1
# data?" and on "Load P2 data?", then DESIGN for PLAYER 02.
#
#   tools\fa_split_saves.ps1 [-GameArgs ...]
#
# Player 2's saves are the ones in Saved Games\Armored Core For Answer\
# B13EBABEBABEBABF (tools\fa_console_save.py puts a console's saves there).
# Checks, from the game's log (--acfa_log_users): player 1's list reads player
# 1's folder, player 2's list and load read player 2's, DESIGN for PLAYER 02
# reads player 2's schematics. Screenshots: work\split_saves_*.png (look at
# them: the names in the two lists and on the two panels are the proof).
# Nothing is saved. The game's window has to stay in front. The mouse is used
# up to the SPLIT SCREEN page, the pads from there.
param([string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
. "$PSScriptRoot\fa_pad2.ps1"
$p2 = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABF\465307DA\00000001"
if (-not (Test-Path "$p2\GAMEDAT0000")) { "player 2 has no game progress ($p2): nothing to test"; return }
$script:pass = 0; $script:fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Got = '') {
    if ($Ok) { $script:pass++; "PASS  $Name" } else { $script:fail++; "FAIL  $Name  $Got" }
}
function Users([int]$From) { @(Get-Content $script:FaLog | Select-Object -Skip $From | Where-Object { $_ -match 'users: ' }) }
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
if (-not (Fa-MouseTitle (@('--acfa_log_users=true') + $GameArgs))) { "the title menu did not come up"; return }
Fa-Click 640 508; Start-Sleep -Seconds 6           # MULTIPLAYER
Fa-Click 745 473; Start-Sleep -Seconds 3           # NO on "Load game progress?"
Fa-Click 218 239; Start-Sleep -Seconds 6           # SPLIT-SCREEN
Fa-MousePark
Pad2-Keys 'wait:1,enter,wait:3'                    # the second pad's START: it is P2

$n = Fa-LogCount
Nav-Keys 'space'; Start-Sleep 4                    # YES on "Load P1 data?"
Nav-Shot split_saves_p1list | Out-Null
$u = Users $n
Check "player 1's list is opened for player 1" ([bool]($u -match 'opens the load list for player 1'))
Check "player 1's list reads player 1's folder" ([bool]($u -match "ContentOpen\(user 0, 'GAMEDAT0000'.* -> 0 ")) (($u | Select-Object -Last 1))
Nav-Keys 'space,wait:3,space,wait:5,space,wait:3'  # slot 1, OK on "Load game progress.", OK on "Game progress loaded."
Nav-Shot split_saves_p1loaded | Out-Null

$n = Fa-LogCount
Nav-Keys 'space'; Start-Sleep 4                    # YES on "Load P2 data?"
Nav-Shot split_saves_p2list | Out-Null
$u = Users $n
Check "player 2's list is opened for player 2" ([bool]($u -match 'opens the load list for player 2'))
Check "player 2's list reads player 2's folder" ([bool]($u -match "ContentOpen\(user 1, 'GAMEDAT0000'.* -> 0 "))
Check "player 2's list reads nothing of player 1's" (-not [bool]($u -match "ContentOpen\(user 0, 'GAMEDAT"))
$n = Fa-LogCount
Pad2-Keys 'space,wait:3,space,wait:5'              # slot 1, OK on "Load game progress."
$u = Users $n
Check "player 2's load reads player 2's folder" ([bool]($u -match "ContentOpen\(user 1, 'GAMEDAT0000'.* -> 0 "))
Pad2-Keys 'space,wait:3'                           # OK on "Game progress loaded."
Nav-Shot split_saves_panels | Out-Null
Check 'back on the SPLIT SCREEN page' ((Fa-Focus) -eq '1C2A') "(highlight on $(Fa-Focus))"

$n = Fa-LogCount
Pad2-Keys 's,wait:1,space,wait:2'                  # DESIGN: the PLAYER 01 / PLAYER 02 question
if ((Fa-Focus) -eq '1C34') { Pad2-Keys 's,wait:1' }    # (it starts on PLAYER 01 when player 1 has data loaded)
Check 'DESIGN asks whose; the highlight goes to PLAYER 02' ((Fa-Focus) -eq '1C35') "(highlight on $(Fa-Focus))"
Pad2-Keys 'space,wait:6'
$u = Users $n
if (Test-Path "$p2\ASSMBLY0000") {
    Check "DESIGN for PLAYER 02 reads player 2's schematics" ([bool]($u -match "ContentOpen\(user 1, 'ASSMBLY0000'.* -> 0 ")) (($u | Select-Object -Last 1))
}
Check 'DESIGN is open' ((Fa-Focus) -eq '1388') "(highlight on $(Fa-Focus))"
Pad2-Keys 'e,wait:2'                               # the next tab: USER 01, the player's own schematics
Nav-Shot split_saves_design | Out-Null
Pad2-Off; Nav-PadDisconnect
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
"$($script:pass) passed, $($script:fail) failed; screenshots work\split_saves_p1list, _p1loaded, _p2list, _panels, _design"
