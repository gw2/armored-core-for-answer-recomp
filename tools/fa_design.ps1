# Armored Core: For Answer: ACSIS > DESIGN opens without the "No AC schematic
# data found" question. A test on its own (none of the menu suite), pad only;
# the game's window has to stay in front.
#
#   tools\fa_design.ps1 [-GameArgs ...]
#
# With no schematic data yet the game makes it (ASSMBLY0000 in the player's
# save folder: that is the feature, the game keeps the player's schematics
# there); with schematic data it reads it. Either way DESIGN's list has to be
# up, and no question. Screenshot: work\design_list.png.
param([string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
$script:pass = 0; $script:fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Got = '') {
    if ($Ok) { $script:pass++; "PASS  $Name" } else { $script:fail++; "FAIL  $Name  $Got" }
}
$data = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABE\465307DA\00000001\ASSMBLY0000"
$had = Test-Path $data
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
$r = & "$PSScriptRoot\fa_goto.ps1" -To acsis -GameArgs (@('--acfa_log_users=true') + $GameArgs)
if ("$r" -notmatch 'ACSIS') { "did not reach ACSIS: $r"; return }
Nav-Focus | Out-Null
Check 'the highlight goes to DESIGN' ([bool](Fa-FocusTo '0389' 's' 10))
$n = Fa-LogCount
Nav-Keys 'space'; Start-Sleep 8
Nav-Shot design_list | Out-Null
$log = @(Get-Content $script:FaLog | Select-Object -Skip $n)
Check "DESIGN's list is up, no question" ((Fa-Focus) -eq '1388') "(highlight on $(Fa-Focus))"
if ($had) {
    Check 'the schematic data was read' ([bool]($log -match "ContentOpen\(user 0, 'ASSMBLY0000', flags 3\) -> 0 "))
} else {
    Check 'the schematic data was made without asking' ([bool]($log -match 'design: no schematic data yet; creating it without asking'))
    Check 'ASSMBLY0000 is in the save folder' (Test-Path $data)
}
Nav-PadDisconnect
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
"$($script:pass) passed, $($script:fail) failed; schematic data was $(if ($had) { 'there before' } else { 'not there before' })"
