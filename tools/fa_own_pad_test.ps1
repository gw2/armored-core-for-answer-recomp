# Armored Core: For Answer: a test copy listens to its own virtual pad and to no other. Two pads of tools\pads.ps1
# are connected; one copy is started tied to pad 1 (Fa-LaunchTest) and booted to the mission menu with it. Then pad 2
# presses START, A, B, the D-pad, LB and RB: the copy must not move (no new highlight in its log). Then pad 1 presses
# the D-pad's right: the highlight must go to ACSIS (02C6).
#
#   powershell -File tools\fa_own_pad_test.ps1 [-KeepRunning]
# Prints each check and "n checks, n failed" (work\fa_own_pad_test.txt); the exit code is the number of failures.
param([switch]$KeepRunning)
$env:NAV_PADS_DIR = "$(Split-Path $PSScriptRoot -Parent)\work\pads_ownpad"   # (pads of its own: another test run may be using work\pads)
. "$PSScriptRoot\fa_nav.ps1"
$out = "$script:Root\work\fa_own_pad_test.txt"
$res = @(); $fails = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
try {
    $slots = Nav-PadsStart 2
    Check "two pads connected (slots $($slots -join ', '))" ($slots.Count -eq 2 -and $slots[0] -ge 0 -and $slots[1] -ge 0)
    Fa-LaunchTest -Copy 'ownpad' -Pad 1 | Out-Null
    $r = Fa-PadBoot
    Check 'pad 1 boots its copy to the mission menu' ($r -eq 'at the mission menu') $r
    if ($r -eq 'at the mission menu') {
        Start-Sleep -Seconds 3   # (the mission menu takes no input for a moment: a press of pad 2 then would prove nothing)
        $n = Fa-LogCount
        $env:NAV_PAD = '2'
        foreach ($k in 'right', 'down', 'up', 'lb', 'rb', 'a', 'b', 'start') { Nav-Keys (Fa-KeyOf $k); Start-Sleep -Milliseconds 300 }
        Start-Sleep -Seconds 1
        $moved = @(Get-Content $script:FaLog | Select-Object -Skip $n | Where-Object { $_ -match 'state: dialog [0-9A-F]+ focus|opened dialog' })
        Check "pad 2's presses do nothing in the copy tied to pad 1" ($moved.Count -eq 0 -and (Fa-Focus) -eq '02BC') "highlight $(Fa-Focus); $($moved.Count) new highlight lines"
        $env:NAV_PAD = '1'
        Check "pad 1's right moves it to ACSIS" (Fa-Step 'right' '02C6') "highlight $(Fa-Focus)"
    }
} catch { Check 'the test ran' $false "$_" }
$res + "$($res.Count) checks, $fails failed" | Set-Content $out
"$($res.Count) checks, $fails failed"
if (-not $KeepRunning) { Fa-StopTests 'ownpad'; Nav-PadsStop }
exit $fails
