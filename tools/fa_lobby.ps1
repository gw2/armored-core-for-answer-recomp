# Armored Core: For Answer: one copy into a SYSTEM LINK lobby with the mouse
# alone, then the lobby's RULES and MEMBERS with the mouse.
#
#   tools\fa_lobby.ps1
#
# The copy is given 127.0.0.4 (For Answer's test address, apart from Armored Core 4's), so Windows Firewall is not asked anything (a
# match made on the PC's own address raises its question). Prints "ok" or
# "FAIL" per check, told by the highlight and the dialog the game reports;
# screenshots go to work\lobby_*.png. The game is left running in the lobby.
. "$PSScriptRoot\fa_nav.ps1"
$script:bad = 0
function Check([string]$What, [bool]$Ok) { if ($Ok) { "ok    $What" } else { "FAIL  $What"; $script:bad++ } }
function Top { $m = Get-Content "$script:Root\acfa\run.log" | Select-String 'state: dialog ([0-9A-F]{8}) focus' | Select-Object -Last 1; if ($m) { $m.Matches[0].Groups[1].Value } else { '' } }

if (-not (Fa-MouseTitle @('--acfa_net_ip=127.0.0.4', '--acfa_net_peers=127.0.0.4,127.0.0.5'))) { "the title menu did not come up"; return }
Fa-Click 640 508; Start-Sleep -Seconds 6      # MULTIPLAYER
Fa-Click 745 473; Start-Sleep -Seconds 6      # NO on "Load P1 data?"
Fa-Click 218 186; Start-Sleep -Seconds 6      # SYSTEM LINK
Fa-Click 218 187; Start-Sleep -Seconds 6      # CREATE MATCH
Fa-Click 175 607; Start-Sleep -Seconds 12     # OK
Fa-MouseTo 218 268; Start-Sleep -Seconds 1
Check "the lobby came up and the pointer highlights RULES" ((Fa-Focus) -eq '1B95')
$lobby = Top

Fa-Click 218 268; Start-Sleep -Seconds 4      # RULES
Check "a click on RULES opens SELECT RULES (highlight on TYPE)" ((Fa-Focus) -eq '1B81' -and (Top) -ne $lobby)
Fa-MouseTo 420 322; Start-Sleep -Seconds 1
Check "SELECT RULES: the pointer highlights BULLETS" ((Fa-Focus) -eq '1B7E')
Fa-MouseTo 420 406; Start-Sleep -Seconds 1
Check "SELECT RULES: the pointer highlights TIME" ((Fa-Focus) -eq '1B86')
Fa-MouseTo 420 280; Start-Sleep -Seconds 1
Check "SELECT RULES: TARGET, greyed out, is passed over" ((Fa-Focus) -eq '1B86')
Nav-Shot lobby_rules | Out-Null
Fa-RightClick; Start-Sleep -Seconds 3
Check "a right click leaves SELECT RULES for the lobby" ((Top) -eq $lobby -and (Fa-Focus) -eq '1B95')

Fa-Click 218 313; Start-Sleep -Seconds 4      # MEMBERS
Check "a click on MEMBERS opens its list (highlight on KICK OUT)" ((Fa-Focus) -eq '1B8F' -and (Top) -ne $lobby)
Fa-MouseTo 257 156; Start-Sleep -Seconds 1
Check "MEMBERS: TRADE, greyed out, is passed over" ((Fa-Focus) -eq '1B8F')
$n = Fa-LogCount
Fa-Click 257 244; Start-Sleep -Seconds 3      # KICK OUT: goes to the list of players
Check "MEMBERS: a click on KICK OUT is taken" (Fa-WaitLog 'mouse menu: press 1B8F' 2 $n)
Nav-Shot lobby_members | Out-Null
Fa-RightClick; Start-Sleep -Seconds 3         # back from the list of players
Fa-RightClick; Start-Sleep -Seconds 3         # and from MEMBERS
Check "two right clicks leave MEMBERS for the lobby" ((Top) -eq $lobby -and (Fa-Focus) -eq '1B96')
Nav-Shot lobby_end | Out-Null
"$(10) checks, $script:bad failed"
