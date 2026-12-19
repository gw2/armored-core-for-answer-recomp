# The result of a multiplayer match, from both copies' logs (dot-sourced by the multiplayer tests). A match counts as played only when
# both copies show gameplay, both reach MATCH RESULTS, and the results fit each other: two pilots, one win and one loss (a draw fails:
# on 2026-12-15 a match ended at once as a 0:00 draw, and a test that only waited for "match over" passed it), the winner with more AP
# than the loser, and the same match time on both, of at least -MinSeconds.
#
#   Fa-MatchResult $logA $logB [-Minutes 6] [-Pids a, b]   waits for both results; returns what is wrong (nothing: a real match)
#   Fa-ReadResult $log     one copy's result: @{ Outcome; Ap; Kills; Deaths; Seconds; Pilots }, or $null
#   Fa-JudgeResults $a $b  what is wrong with two results (no game: tests\fa_suite_selftest.ps1 tries it)
# The game's line (acfa\src\acfa_online.cpp): "match over...: pilot 1 of 2: win, AP 31692, kills 0, deaths 0, 142 s", ONLINE always,
# SYSTEM LINK with acfa_log_state.
function Fa-ReadResult([string]$Log) {
    $m = Select-String -LiteralPath $Log -Pattern 'match over.*: pilot (\d+) of (\d+): (win|loss|draw), AP (\d+), kills (\d+), deaths (\d+), (\d+) s' -ErrorAction SilentlyContinue | Select-Object -Last 1
    if (-not $m) { return $null }
    $g = $m.Matches[0].Groups
    return @{ Pilots = [int]$g[2].Value; Outcome = $g[3].Value; Ap = [int64]$g[4].Value; Kills = [int]$g[5].Value; Deaths = [int]$g[6].Value; Seconds = [int]$g[7].Value }
}
function Fa-JudgeResults($A, $B, [int]$MinSeconds = 5) {
    if (-not $A) { 'A has no match result' }
    if (-not $B) { 'B has no match result' }
    if (-not $A -or -not $B) { return }
    if ($A.Pilots -ne 2 -or $B.Pilots -ne 2) { "the match had $($A.Pilots) pilots for A and $($B.Pilots) for B, not 2" }
    if (((@($A.Outcome, $B.Outcome) | Sort-Object) -join ' ') -ne 'loss win') { "the results are $($A.Outcome) (A) and $($B.Outcome) (B), not one win and one loss" }
    else {
        $w, $l = if ($A.Outcome -eq 'win') { $A, $B } else { $B, $A }
        if ($w.Ap -le $l.Ap) { "the winner has AP $($w.Ap), the loser $($l.Ap)" }
    }
    if ($A.Seconds -lt $MinSeconds -or $B.Seconds -lt $MinSeconds) { "the match took $($A.Seconds) s (A) and $($B.Seconds) s (B): no real match" }
    if ([math]::Abs($A.Seconds - $B.Seconds) -gt 2) { "the match time is $($A.Seconds) s on A and $($B.Seconds) s on B" }
}
function Fa-MatchResult([string]$LogA, [string]$LogB, [int]$Minutes = 6, [int[]]$Pids = @()) {
    $has = { param($log, $what) [bool](Select-String -LiteralPath $log -SimpleMatch $what -Quiet -ErrorAction SilentlyContinue) }
    $end = (Get-Date).AddMinutes($Minutes); $gone = $false
    # (ends as soon as both have a result, or a copy is gone)
    while ((Get-Date) -lt $end -and -not $gone -and -not ((& $has $LogA 'match over') -and (& $has $LogB 'match over'))) {
        if ($Pids.Count) { $gone = @($Pids | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue }).Count -lt $Pids.Count }
        Start-Sleep -Seconds 1
    }
    if ($gone) { 'a copy closed during the match' }
    foreach ($c in @(@('A', $LogA), @('B', $LogB))) { if (-not (& $has $c[1] 'picture: gameplay')) { "$($c[0]) never showed the match" } }
    $a = Fa-ReadResult $LogA; $b = Fa-ReadResult $LogB
    foreach ($r in @(@('A', $a), @('B', $b))) { if ($r[1]) { Write-Host "  $($r[0])'s result: $($r[1].Outcome), AP $($r[1].Ap), deaths $($r[1].Deaths), $($r[1].Seconds) s" } }
    Fa-JudgeResults $a $b
}
