# Armored Core: For Answer: without acfa_skip_intro (the default), the opening movie still plays. The other half of the
# skip-intro test (tools\run_tests.ps1 -SkipIntro: the run's game copy, started WITH the option, must reach the title with no
# movie before it). One copy is started as a player starts the game, tied to a virtual pad of its own (Fa-LaunchTest:
# windowed, muted, its own folder and log, the right half of the screen); nobody touches anything. Its log must open the opening
# movie (opening.wmv) and must not say the option skipped anything. Then its pad presses START, as a player does: past the movie and
# PRESS START to the title menu, with NEW GAME, LOAD GAME and MULTIPLAYER.
#
#   powershell -File tools\fa_skip_intro_off_test.ps1 [-Seconds 90] [-KeepRunning]
#
# A picture of the movie goes to work\fa_skip_intro_off\movie.png. Prints each check and "n checks, n failed"
# (work\fa_skip_intro_off_test.txt); the exit code is the number of failures.
#   ... -Count   prints how many checks it makes (5), and runs nothing (tools\run_tests.ps1 counts every total before a run)
param([int]$Seconds = 90, [switch]$KeepRunning, [switch]$Count)
$Declared = 5
if ($Count) { $Declared; exit 0 }
$env:NAV_PADS_DIR = "$(Split-Path $PSScriptRoot -Parent)\work\pads_skipintro_off"   # (a pad of its own: another test run may be using work\pads)
. "$PSScriptRoot\fa_nav.ps1"
$out = "$script:Root\work\fa_skip_intro_off_test.txt"
New-Item -ItemType Directory -Force "$script:Root\work\fa_skip_intro_off" | Out-Null
$res = @(); $fails = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
try {
    $slots = Nav-PadsStart 1
    Check "a pad of its own connected (slot $($slots -join ', '))" ($slots.Count -ge 1 -and $slots[0] -ge 0)
    $p = Fa-LaunchTest -Copy 'introoff' -Pad 1
    $t0 = Get-Date
    $movie = Fa-WaitLog "movie open: .*\\opening\.wmv" $Seconds 0
    $after = ((Get-Date) - $t0).TotalSeconds
    if ($movie) { Start-Sleep -Seconds 4; Nav-Shot 'fa_skip_intro_off\movie' | Out-Null }   # (the movie, for a person to look at)
    Check 'OFF (default): the opening movie still plays' $movie $(if ($movie) { '' } else { "not opened within $Seconds s" })
    if ($movie) { "      (opened after $([math]::Round($after, 1)) s)" }
    $l = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue)
    $skipped = @($l | Where-Object { $_ -match 'intro: opening movie skipped' })
    Check 'OFF (default): nothing skipped by the option' ($skipped.Count -eq 0) "$($skipped.Count) 'opening movie skipped' lines"
    $title = $l | Select-String 'movie open: .*title_nosound' | Select-Object -First 1
    $open = $l | Select-String 'movie open: .*\\opening\.wmv' | Select-Object -First 1
    Check 'OFF (default): the opening movie comes before the title' ($open -and (-not $title -or $open.LineNumber -lt $title.LineNumber)) $(if (-not $open) { 'no opening movie' } else { 'the title came first' })
    $why = Fa-PassTitle { Nav-Keys 'enter' }
    Check 'START goes past the movie and PRESS START, to the title menu' (-not $why -and (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) "$why (highlight on $(Fa-Focus))"
} catch { Check 'the test ran' $false "$_" }
$res + "$($res.Count) checks, $fails failed" | Set-Content $out
"$($res.Count) checks, $fails failed"
if (-not $KeepRunning) { Fa-StopTests 'introoff'; Nav-PadsStop }
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
