# Armored Core: For Answer: the frame rate test, on its own (the menu suite
# does not measure frame rates, and this runs none of the suite).
#
#   tools\fa_fps.ps1 [-Rates 60,90] [-NoMission] [-Seconds 8] [-GameArgs ...] [-KeepRunning]
#   (from another shell: powershell -Command "& tools\fa_fps.ps1 -Rates 60,90"; with -File the list is not taken)
#
# For each rate: starts the game with that FRAME RATE (acfa_frame_rate, given
# on the command line: the settings file is left alone), measures the mission
# menu, then goes into the first mission and measures there with the AC
# standing still. The game reports its own frame rate once a second
# (--acfa_log_fps=true); the first two seconds of a measurement are left out.
#
# Expected: the mission menu at 60 whatever the rate (menus and videos are
# left at the game's 60), the mission at the chosen rate. A rate the PC cannot
# reach in that scene fails here, which is the PC's limit and not the game's:
# on the PC this was written on, the first mission reaches about 105.
# Prints one line per measurement, "ok" or "FAIL" (within 3 percent), then the
# number failed. Needs a save in slot 1. Uses the pad only (no mouse), but the
# game's window has to stay in front: the game stops while another window is.
param([int[]]$Rates = @(60, 90), [switch]$NoMission, [int]$Seconds = 8, [string[]]$GameArgs = @(), [switch]$KeepRunning)
. "$PSScriptRoot\fa_nav.ps1"
$script:bad = 0
function Measure-Fps([int]$For, [string]$Where) {
    Nav-Focus | Out-Null
    $n = Fa-LogCount
    Start-Sleep -Seconds ($For + 2)
    $l = @(Get-Content $script:FaLog)
    $v = @($l[$n..($l.Count - 1)] | Select-String ('fps: ([0-9.]+) \(' + $Where + '\)') | ForEach-Object { [double]$_.Matches[0].Groups[1].Value } | Select-Object -Skip 2)
    $step = @($l[$n..($l.Count - 1)] | Select-String 'step ([0-9.]+)' | ForEach-Object { [double]$_.Matches[0].Groups[1].Value } | Select-Object -Skip 2)
    if ($v.Count -eq 0) { return $null }
    $m = $v | Measure-Object -Average -Minimum -Maximum
    $s = if ($step.Count) { [math]::Round(($step | Measure-Object -Average).Average * 1000, 2) } else { 0 }
    [pscustomobject]@{ Average = [math]::Round($m.Average, 1); Lowest = $m.Minimum; Highest = $m.Maximum; Samples = $v.Count; StepMs = $s }
}
function Report([string]$What, $r, [double]$Expect) {
    if (-not $r) { "FAIL  $What : no frame rate was reported"; $script:bad++; return }
    $ok = [math]::Abs($r.Average - $Expect) -le 0.03 * $Expect
    if (-not $ok) { $script:bad++ }
    "{0} {1} : {2} frames a second (lowest {3}, highest {4}, over {5} s; the game's time step {6} ms), expected {7}" -f $(if ($ok) { 'ok   ' } else { 'FAIL ' }), $What, $r.Average, $r.Lowest, $r.Highest, $r.Samples, $r.StepMs, $Expect
}
foreach ($rate in $Rates) {
    $launch = @('--acfa_log_fps=true', "--acfa_frame_rate=$rate") + $GameArgs
    Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep -Seconds 1
    $r = & "$PSScriptRoot\fa_goto.ps1" -To menu -GameArgs $launch
    if ("$r" -notmatch 'at the mission menu') { "FAIL  FRAME RATE $rate : $r"; $script:bad++; continue }
    Report "FRAME RATE $rate, the mission menu" (Measure-Fps ([math]::Min($Seconds, 5)) 'menu') 60
    if ($NoMission) { continue }
    $r = & "$PSScriptRoot\fa_mission.ps1" -FromMenu
    if ("$r" -notmatch 'in the mission') { "FAIL  FRAME RATE $rate : $r"; $script:bad++; continue }
    Report "FRAME RATE $rate, in the mission" (Measure-Fps $Seconds 'mission') $rate
    Nav-Shot "fps_$rate" | Out-Null
}
if (-not $KeepRunning) { Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force }
"$script:bad failed"
