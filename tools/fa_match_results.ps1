# Armored Core: For Answer: MATCH RESULTS takes the mouse. A test on its own
# (none of the menu suite: it costs a whole match): a SPLIT-SCREEN match with
# two virtual pads, left alone until its five minutes are up, then the pointer
# on OK and a click on it. About seven minutes; the game's window has to stay
# in front.
#
#   tools\fa_match_results.ps1 [-GameArgs ...]
#
# Screenshots: work\match_results.png (the results), work\match_results_ok.png
# (after OK). The pads go away when the script ends, so the game is closed then.
param([string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
. "$PSScriptRoot\fa_pad2.ps1"
$script:pass = 0; $script:fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Got = '') {
    if ($Ok) { $script:pass++; "PASS  $Name" } else { $script:fail++; "FAIL  $Name  $Got" }
}
function Since([int]$n) { @(Get-Content $script:FaLog | Select-Object -Skip $n) }
function Done { Pad2-Off; Nav-PadDisconnect; Nav-Stop; "$($script:pass) passed, $($script:fail) failed" }
if (-not (Fa-MouseTitle $GameArgs)) { "the title menu did not come up"; Done; return }
Fa-Click 640 508; Start-Sleep -Seconds 6           # MULTIPLAYER
Fa-Click 745 473; Start-Sleep -Seconds 3           # NO on "Load game progress?"
Fa-Click 218 239; Start-Sleep -Seconds 6           # SPLIT-SCREEN
Pad2-Keys 'wait:1,enter,wait:3'                    # the second pad's START: it is P2
Fa-Click 745 383; Start-Sleep -Seconds 3           # NO on "Load P1 data?"
Fa-Click 745 383; Start-Sleep -Seconds 3           # NO on "Load P2 data?"
$n = Fa-LogCount
Fa-Click 218 133; Start-Sleep -Seconds 3           # START
Fa-Click 534 383                                   # YES on "Begin match?"
if (-not (Fa-WaitLog 'state: dialog 00000000' 30 $n)) { "the match did not start (highlight on $(Fa-Focus))"; Done; return }
Fa-MousePark
$n = Fa-LogCount
# The match: nothing is touched. No dialog may count as open meanwhile (that would free the pointer in a match).
Start-Sleep -Seconds 240
Check 'no menu is taken for open during the match' (-not ((Since $n) -match 'state: dialog [0-9A-F]*[1-9A-F][0-9A-F]* focus')) "$(((Since $n) -match 'state: dialog') | Select-Object -First 1)"
# The results: the port finds their dialog (its highlight is reported), within two more minutes.
$up = Fa-WaitLog 'state: dialog [0-9A-F]*[1-9A-F][0-9A-F]* focus [0-9A-F]*[1-9A-F]' 150 $n
Start-Sleep -Seconds 3
Nav-Shot match_results | Out-Null
$ok = Fa-Focus
Check 'MATCH RESULTS: the port finds its dialog' ([bool]$up) "(highlight on $ok)"
$n2 = Fa-LogCount
Fa-MouseTo 640 400; Start-Sleep -Milliseconds 600
Fa-MouseTo 1105 645; Start-Sleep -Milliseconds 800
Check 'the pointer on OK is on a button' ([bool]((Since $n2) -match 'mouse menu: highlight to') -or (Fa-Focus) -eq $ok) "(highlight on $(Fa-Focus))"
$n3 = Fa-LogCount
Fa-Click 1105 645; Start-Sleep -Seconds 8
$log = Since $n3
Nav-Shot match_results_ok | Out-Null
Check 'a click on OK presses it' ([bool]($log -match "mouse menu: press $ok")) "$(($log -match 'mouse menu') | Select-Object -Last 2)"
Check 'and the results are left' ((Fa-Focus) -ne $ok) "(highlight still on $(Fa-Focus))"
"after OK the highlight is on $(Fa-Focus)"
# A second match in the same session: the results' dialog of the first must not count as open in it.
$n4 = Fa-LogCount
Fa-Click 218 133; Start-Sleep -Seconds 3           # START
Fa-Click 534 383                                   # YES on "Begin match?"
if (Fa-WaitLog 'state: dialog 00000000' 30 $n4) {
    Fa-MousePark
    Start-Sleep -Seconds 25
    $n5 = Fa-LogCount
    Start-Sleep -Seconds 45
    Nav-Shot match_results_second | Out-Null
    Check 'no menu is taken for open during a second match' (-not ((Since $n5) -match 'state: dialog [0-9A-F]*[1-9A-F][0-9A-F]* focus')) "$(((Since $n5) -match 'state: dialog') | Select-Object -First 1)"
} else { Check 'a second match starts' $false "(highlight on $(Fa-Focus))" }
Done
