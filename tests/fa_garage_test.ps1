# Armored Core: For Answer: the garage (ACSIS) with four copies, each with graphics settings of its own (run_tests.ps1 -GameArgs, a set for each
# copy with | between; none: the game's own). Every copy loads the test save and goes to ACSIS by pad; the picture is kept in work\garage.
#   powershell -File tools\run_tests.ps1 -Garage [-GameArgs '<set 1>|<set 2>|<set 3>|<set 4>']        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = 4
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_team$n\run.log" }
if ($Worker) {   # --- one copy's way to ACSIS, all copies at the same time, each in a PowerShell of its own
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker; $script:FaLog = $env:NAV_LOG; Nav-PadConnect
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { $r; exit 1 }
    if (-not (Fa-Goto 'ACSIS')) { "ACSIS not reached: $script:FaWhy"; exit 1 }
    Start-Sleep -Seconds 4; Nav-Shot "garage\copy$Worker" -Full | Out-Null
    'at ACSIS'; exit 0
}
. "$root\tools\fa_nav.ps1"
$all = 1..4; $id = @{}; $fails = 0; $work = "$root\work\garage"; New-Item -ItemType Directory -Force $work | Out-Null
Remove-Item "$work\copy*.png" -ErrorAction SilentlyContinue
try {
    Nav-PadsStart 4 | Out-Null
    foreach ($n in $all) {
        $p = Fa-LaunchTest -Copy "team$n" -Pad $n -GameArgs (@(Nav-GameArgs $n)); $id[$n] = $p.Id
        $at = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ }); if ($at.Count -ge $n) { $keep = $env:TEST_PLACES; $env:TEST_PLACES = $at[$n - 1]; Fa-PlaceTest $p.Id 'B'; $env:TEST_PLACES = $keep }
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) {
        $ok = $run[$n - 1].HasExited -and $run[$n - 1].ExitCode -eq 0
        if ($ok) { "PASS  copy $n reaches ACSIS ($(@(Nav-GameArgs $n) -join ' '))" } else { $fails++; "FAIL  copy $n reaches ACSIS ($(@(Nav-GameArgs $n) -join ' ')) : $(Get-Content "$work\boot$n.txt" -ErrorAction SilentlyContinue | Select-Object -Last 1)" }
    }
} finally { foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\copy$n.log" -ErrorAction SilentlyContinue }; Fa-StopTests @($all | ForEach-Object { "team$_" }); Nav-PadsStop }
exit $fails
