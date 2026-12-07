# Armored Core: For Answer: ACSIS > PAINT opens without the "No paint data
# found" question. A test on its own (none of the menu suite), pad only; the
# game's window has to stay in front.
#
#   tools\fa_paint.ps1 [-GameArgs ...]
#
# With no paint data yet the game makes it (PAINT0000 in the player's save
# folder: that is the feature, the game keeps the player's colours there);
# with paint data it reads it. Either way PAINT's own menu has to be up, with
# the highlight on COLORING, and no question. It then opens COLORING, goes
# back, and leaves PAINT. Screenshots: work\paint_menu.png, paint_coloring.png.
param([string[]]$GameArgs = @())
. "$PSScriptRoot\fa_nav.ps1"
$script:pass = 0; $script:fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Got = '') {
    if ($Ok) { $script:pass++; "PASS  $Name" } else { $script:fail++; "FAIL  $Name  $Got" }
}
$paint = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABE\465307DA\00000001\PAINT0000"
$had = Test-Path $paint
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 1
$r = & "$PSScriptRoot\fa_goto.ps1" -To acsis -GameArgs (@('--acfa_log_users=true') + $GameArgs)
if ("$r" -notmatch 'ACSIS') { "did not reach ACSIS: $r"; return }
Nav-Focus | Out-Null
Check 'the highlight goes to PAINT' ([bool](Fa-FocusTo '0387' 's' 10))
$n = Fa-LogCount
Nav-Keys 'space'; Start-Sleep 7
Nav-Shot paint_menu | Out-Null
$log = @(Get-Content $script:FaLog | Select-Object -Skip $n)
Check "PAINT's menu is up, highlight on COLORING, no question" ((Fa-Focus) -eq '1F40') "(highlight on $(Fa-Focus))"
if ($had) {
    Check 'the paint data was read' ([bool]($log -match "ContentOpen\(user 0, 'PAINT0000', flags 3\) -> 0 "))
} else {
    Check 'the paint data was made without asking' ([bool]($log -match 'paint: no paint data yet; creating it without asking'))
    Check 'PAINT0000 is in the save folder' (Test-Path $paint)
}
Nav-Keys 'space'; Start-Sleep 3
Nav-Shot paint_coloring | Out-Null
Check 'COLORING opens' ((Fa-Focus) -eq '1FB8') "(highlight on $(Fa-Focus))"
Nav-PadDisconnect
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
"$($script:pass) passed, $($script:fail) failed; paint data was $(if ($had) { 'there before' } else { 'not there before' })"
