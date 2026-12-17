# Two identical pilots: both copies on the same save (fa_mp2.ps1 -Load -SameId: copies of the player's saves, the same pilot), through
# the real menus with a virtual pad each, into the lobby, READY, a fight to the end of the match, then MATCH RESULTS. Part of the
# standard multiplayer tests.
#   tools\fa_same_save_test.ps1 -Lan                       SYSTEM LINK over the test LAN adapter (tools\test_lan.ps1, AC4 repository)
#   tools\fa_same_save_test.ps1 -Server acmp.duckdns.org   ONLINE through that matchmaking server; the leaderboard is read after
# It waits for "match over" in both copies' logs (at most -MatchMinutes). Screenshots:
# work\fa_same_end_<a|b>.png (and fa_mp2_a from the lobby). It ends with PASS or FAIL lines; look at the screenshots too.
param([switch]$Lan, [string]$Server = '', [int]$MatchMinutes = 6)
$root = Split-Path $PSScriptRoot -Parent
if (-not $Lan -and -not $Server) { throw 'give -Lan or -Server' }
$mp = @('-Load', '-SameId', '-Join', '-Ready', '-Fight') + $(if ($Lan) { @('-Lan') } else { @('-Online', '-Server', $Server, '-Ask', '-PilotNames') })
# ONLINE: both are known to the server by the pilot's name (Heero), with registrations of their own: each copy's online_key.txt is
# swapped for online_key.same.txt while the test runs (PilotA's and PilotB's registrations stay as they are).
$profs = @("$env:USERPROFILE\acfa_prof_a", "$env:USERPROFILE\acfa_prof_b")
function Swap-Keys([string]$from, [string]$to) {
    foreach ($p in $profs) {
        if (Test-Path "$p\online_key.txt") { Move-Item "$p\online_key.txt" "$p\online_key.$to.txt" -Force }
        if (Test-Path "$p\online_key.$from.txt") { Move-Item "$p\online_key.$from.txt" "$p\online_key.txt" -Force }
    }
}
if ($Server) { Swap-Keys 'same' 'named' }
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\fa_mp2.ps1" @mp 2>&1
$out | ForEach-Object { "  $_" }
$fail = @()
if (-not ($out -match 'A: in the lobby')) { $fail += 'A did not reach the lobby' }
if (-not ($out -match 'B: in the lobby')) { $fail += 'B did not reach the lobby' }
if (-not ($out -match 'both ready')) { $fail += 'the match was not started' }
$ids = Get-Content "$root\work\mp2_pids.txt"
$logs = @("$root\acfa\run.log", "$env:USERPROFILE\acfa_prof_b\b.log")
. "$PSScriptRoot\fa_nav.ps1"
if (-not $fail) {
    $deadline = (Get-Date).AddMinutes($MatchMinutes)
    $done = $false
    while (-not $done -and (Get-Date) -lt $deadline) {
        Start-Sleep -Seconds 5
        $done = @($logs | Where-Object { Select-String -Path $_ -Pattern 'match over' -Quiet -ErrorAction SilentlyContinue }).Count -eq 2
    }
    if (-not $done) { $fail += "no result on both copies within $MatchMinutes minutes" }
    Start-Sleep -Seconds 8
}
$env:NAV_PID = $ids[0]; Nav-Shot 'fa_same_end_a' | Out-Null
$env:NAV_PID = $ids[1]; Nav-Shot 'fa_same_end_b' | Out-Null
foreach ($l in $logs) { Select-String -Path $l -Pattern 'match over|online: result' -ErrorAction SilentlyContinue | Select-Object -Last 2 | ForEach-Object { "  $(Split-Path $l -Leaf): $($_.Line.Substring($_.Line.IndexOf('[acfa]')))" } }
if ($Server) {
    try {
        $board = Invoke-RestMethod -Uri "https://$Server/v1/leaderboard?limit=50&game=acfa" -TimeoutSec 15
        $board | Where-Object { $_.name -eq 'Heero' } | ForEach-Object { "  leaderboard: rank $($_.rank) $($_.name) rating $($_.rating) wins $($_.wins) losses $($_.losses)" }
    } catch { $fail += "the leaderboard could not be read: $_" }
}
Stop-Process -Id $ids -Force -ErrorAction SilentlyContinue
Nav-PadsStop   # (fa_mp2.ps1's pads, held for the match until now: let go, so they hold no controller slot after the test)
if ($Server) { Start-Sleep -Seconds 1; Swap-Keys 'named' 'same' }
if ($fail) { $fail | ForEach-Object { "FAIL: $_" } } else { 'PASS: both copies on the same save reached the lobby and played the match (check the end screenshots)' }
