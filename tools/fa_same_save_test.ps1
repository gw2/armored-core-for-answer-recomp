# Two identical pilots: both copies on the same save (fa_mp2.ps1 -Load -SameId: copies of the player's saves, the same pilot), through
# the real menus with a virtual pad each, into the lobby, READY, a fight to the end of the match, then MATCH RESULTS. Part of the
# standard multiplayer tests.
#   tools\fa_same_save_test.ps1 -Lan                       SYSTEM LINK over the test LAN adapter (tools\test_lan.ps1, AC4 repository)
#   tools\fa_same_save_test.ps1 -Server acmp.duckdns.org   ONLINE through that matchmaking server; the leaderboard is read after
# It waits for both copies' results (at most -MatchMinutes) and judges them (tools\fa_match_check.ps1: one win and one loss, a draw
# fails); ONLINE, the server must have counted the match. Screenshots, to look at only: work\fa_same_end_<a|b>.png. It ends with PASS
# or FAIL lines.
param([switch]$Lan, [string]$Server = '', [int]$MatchMinutes = 6)
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
if (-not $Lan -and -not $Server) { throw 'give -Lan or -Server' }
$mp = @('-Load', '-SameId', '-Join', '-Ready', '-Fight') + $(if ($Lan) { @('-Lan') } else { @('-Online', '-Server', $Server, '-PilotNames') })
# ONLINE: both are known to the server by the pilot's name (Heero), with registrations of their own: each copy's online_key.txt is
# swapped for online_key.same.txt while the test runs (PilotA's and PilotB's registrations stay as they are).
$profs = @($FaPair.ProfA, $FaPair.ProfB)
function Swap-Keys([string]$from, [string]$to) {
    foreach ($p in $profs) {
        if (Test-Path "$p\online_key.txt") { Move-Item "$p\online_key.txt" "$p\online_key.$to.txt" -Force }
        if (Test-Path "$p\online_key.$from.txt") { Move-Item "$p\online_key.$from.txt" "$p\online_key.txt" -Force }
    }
}
if ($Server) { Swap-Keys 'same' 'named' }
# (the two pilots' record on the server, "Heero" and, as a name is only given once, "Heero" with a number: PLAYER MATCH is unranked: the same after the match, which the server counts for the statistics only)
function Heero-Record { $h = @(Invoke-RestMethod -Uri "https://$Server/v1/leaderboard?limit=50&game=acfa" -TimeoutSec 15 | ForEach-Object { $_ } | Where-Object { $_.name -match '^Heero( \d+)?$' }); @{ Wins = [int]($h | Measure-Object wins -Sum).Sum; Losses = [int]($h | Measure-Object losses -Sum).Sum; Rows = $h } }
$was = if ($Server) { try { Heero-Record } catch { $null } }
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\fa_mp2.ps1" @mp 2>&1
$out | ForEach-Object { "  $_" }
$fail = @()
if (-not ($out -match 'A: in the lobby')) { $fail += 'A did not reach the lobby' }
if (-not ($out -match 'B: in the lobby')) { $fail += 'B did not reach the lobby' }
if (-not ($out -match 'both ready')) { $fail += 'the match was not started' }
$ids = Get-Content $FaPair.Pids
$logs = @($FaPair.LogA, $FaPair.LogB)
. "$PSScriptRoot\fa_nav.ps1"
if (-not $fail) {
    . "$PSScriptRoot\fa_match_check.ps1"
    $fail += @(Fa-MatchResult $logs[0] $logs[1] -Minutes $MatchMinutes -Pids ([int[]]$ids) -OneSided)   # (one shot of this pilot's gun destroys an AC: A fires over SYSTEM LINK, B over ONLINE)
}
$env:NAV_PID = $ids[0]; Nav-Shot "fa_same_end_a$($FaPair.Tag)" | Out-Null
$env:NAV_PID = $ids[1]; Nav-Shot "fa_same_end_b$($FaPair.Tag)" | Out-Null
foreach ($l in $logs) { Select-String -Path $l -Pattern 'match over|online: result' -ErrorAction SilentlyContinue | Select-Object -Last 2 | ForEach-Object { "  $(Split-Path $l -Leaf): $($_.Line.Substring($_.Line.IndexOf('[acfa]')))" } }
if ($Server) {
    try {
        # (the server counts a match once both copies have reported it: up to 30 s)
        $end = (Get-Date).AddSeconds(30)
        do { $now = Heero-Record; $told = @($logs | ForEach-Object { "$(Select-String -LiteralPath $_ -Pattern 'server: \w+ reported for room .*' -ErrorAction SilentlyContinue | Select-Object -Last 1 | ForEach-Object { $_.Matches[0].Value })" }); $counted = @($told -match '"counted"').Count -eq 1; if (-not $counted) { Start-Sleep -Seconds 2 } } while (-not $counted -and (Get-Date) -lt $end)
        $now.Rows | ForEach-Object { "  leaderboard: rank $($_.rank) $($_.name) rating $($_.rating) wins $($_.wins) losses $($_.losses)" }
        if (-not $was) { $fail += 'the leaderboard could not be read before the match' }
        elseif (-not $fail -and -not $counted) { $fail += "the server did not count the match: $($told -join ' | ')" }
        elseif ($now.Wins -ne $was.Wins -or $now.Losses -ne $was.Losses) { $fail += "the leaderboard counted an unranked match: wins $($was.Wins) -> $($now.Wins), losses $($was.Losses) -> $($now.Losses)" }
    } catch { $fail += "the leaderboard could not be read: $_" }
}
Stop-Process -Id $ids -Force -ErrorAction SilentlyContinue
Nav-PadsStop   # (fa_mp2.ps1's pads, held for the match until now: let go, so they hold no controller slot after the test)
if ($Server) { Start-Sleep -Seconds 1; Swap-Keys 'named' 'same' }
if ($fail) { $fail | ForEach-Object { "FAIL: $_" } } else { "PASS: both copies on the same save reached the lobby and played the match to its end, with one winner$(if ($Server) { ', counted by the server' })" }
