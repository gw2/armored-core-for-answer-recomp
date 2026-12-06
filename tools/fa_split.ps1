# Armored Core: For Answer: from a cold start into a SPLIT-SCREEN match with
# two virtual pads. Everything happens in this one run, because the pads go
# away when the script ends (the game then pauses with "Terminate battle?";
# OK there goes back to the SPLIT SCREEN setup, not to MATCH RESULTS).
#
#   tools\fa_split.ps1 [-Hold <seconds>] [-GameArgs ...]
#
# Prints what it reached. -Hold keeps the pads plugged in that long at the end
# (for looking at the match with other tools from another prompt).
param([int]$Hold = 0, [string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
. "$PSScriptRoot\fa_pad2.ps1"
if (-not (Fa-MouseTitle $GameArgs)) { "the title menu did not come up"; return }
Fa-Click 640 508; Start-Sleep -Seconds 6           # MULTIPLAYER
Fa-Click 745 473; Start-Sleep -Seconds 3           # NO on "Load game progress?"
Fa-Click 218 239; Start-Sleep -Seconds 6           # SPLIT-SCREEN
Pad2-Keys 'wait:1,enter,wait:3'                    # the second pad's START: it is P2
Fa-Click 745 383; Start-Sleep -Seconds 3           # NO on "Load P1 data?"
Fa-Click 745 383; Start-Sleep -Seconds 3           # NO on "Load P2 data?"
$n = Fa-LogCount
Fa-Click 218 133; Start-Sleep -Seconds 3           # START
Fa-Click 534 383                                   # YES on "Begin match?"
if (-not (Fa-WaitLog 'state: dialog 00000000' 30 $n)) { "the match did not start (highlight on $(Fa-Focus))"; Pad2-Off; Nav-PadDisconnect; return }
Start-Sleep -Seconds 20
Fa-MousePark
Nav-Shot 'fa_split' | Out-Null
"in the split-screen match (work\fa_split.png)"
if ($Hold -gt 0) { Start-Sleep -Seconds $Hold }
Pad2-Off; Nav-PadDisconnect
