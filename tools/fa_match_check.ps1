# The result of a multiplayer match, from both copies' logs (dot-sourced by the multiplayer tests). A match counts as played only when
# both copies show gameplay, both reach MATCH RESULTS, and the results fit each other: two pilots, one win and one loss (a draw fails:
# on 2026-12-15 a match ended at once as a 0:00 draw, and a test that only waited for "match over" passed it), the winner with more AP
# than the loser, and the same match time on both, of at least -MinSeconds.
#
#   Fa-MatchResult $logA $logB [-Minutes 6] [-Pids a, b] [-OneSided]   waits for both results; returns what is wrong (nothing: a real match)
#   Fa-ReadResult $log     one copy's result: @{ Outcome; Ap; Kills; Deaths; Seconds; Pilots }, or $null
#   Fa-JudgeResults $a $b  what is wrong with two results (no game: tests\fa_suite_selftest.ps1 tries it)
#   Fa-JudgeWatch $log 'A' what is wrong with the cheat detection's word about the other pilots, who are honest
#   Fa-ReadAp $log         the armour points of a copy's match ("state: match AP <own> <other>"): @{ Own; Other }, lists, the first to the last
#   Fa-JudgeFight $a $b $resA $resB [-OneSided]   what is wrong with the fight: shots must have decided it, on both copies. Both pilots hit
#                          (-OneSided: only the one who lost, for a gun whose one shot destroys an AC), the winner has the kill (a pilot who
#                          leaves the battlefield is lost without one; every match until 2026-12-19 ended so), and both logs tell the same.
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
function Fa-ReadAp([string]$Log) {
    $ap = @(Select-String -LiteralPath $Log -Pattern 'state: match AP (-?\d+) (-?\d+)\s*$' -ErrorAction SilentlyContinue | ForEach-Object { , @([int]$_.Matches[0].Groups[1].Value, [int]$_.Matches[0].Groups[2].Value) })
    return @{ Own = @($ap | ForEach-Object { $_[0] }); Other = @($ap | ForEach-Object { $_[1] }) }
}
function Fa-JudgeFight($A, $B, $ResA, $ResB, [switch]$OneSided) {
    if (@($A.Own).Count -lt 2 -or @($B.Own).Count -lt 2) { "no armour points were lost during the match (A's log has $(@($A.Own).Count) lines of them, B's $(@($B.Own).Count))"; return }
    $hit = { param($list) @($list | Where-Object { $_ -lt $list[0] }).Count -gt 0 }
    $loser = if ($A.Own[-1] -le $B.Own[-1]) { 'A' } else { 'B' }
    foreach ($p in @(@('A', $A.Own, $B.Other), @('B', $B.Own, $A.Other))) {   # (each pilot by their own log and by the other's)
        if ($OneSided -and $p[0] -ne $loser) { continue }
        if (-not (& $hit $p[1])) { "pilot $($p[0]) was never hit, by their own log" }
        if (-not (& $hit $p[2])) { "pilot $($p[0]) was never hit, by the other copy's log" }
    }
    foreach ($p in @(@('A', $A.Own[-1], $B.Other[-1]), @('B', $B.Own[-1], $A.Other[-1]))) {
        if ([math]::Abs($p[1] - $p[2]) -gt 0.03 * $A.Own[0]) { "pilot $($p[0]) ended with AP $($p[1]) by their own log and $($p[2]) by the other copy's" }
    }
    $w = @($ResA, $ResB | Where-Object { $_ -and $_.Outcome -eq 'win' })
    if ($w.Count -eq 1 -and $w[0].Kills -lt 1) { 'the winner has no kill: the other pilot was not shot down (left the battlefield?)' }
}
function Fa-JudgeWatch([string]$Log, [string]$Copy) {   # (the cheat detection, on honest pilots: it must have watched, and seen nothing wrong)
    $w = @(Select-String -LiteralPath $Log -Pattern 'watch: the pilot at \d+: .*' -ErrorAction SilentlyContinue | ForEach-Object { $_.Matches[0].Value })
    if (-not $w.Count) { "$Copy did not watch the other pilot for cheating" }
    foreach ($l in @($w | Where-Object { $_ -match 'CHEATING' })) { "$Copy says an honest pilot cheats: $l" }
    # (an honest blade hit is made close by, measured 18 to 28 m: far off, the distance was not taken to the pilot who was hit, 2026-12-25)
    foreach ($l in @($w | Where-Object { $_ -match 'blade from (\d+) m' -and [int]$Matches[1] -gt 200 })) { "$Copy measured an honest blade hit from too far away: $l" }
}
function Fa-MatchResult([string]$LogA, [string]$LogB, [int]$Minutes = 6, [int[]]$Pids = @(), [switch]$OneSided) {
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
    foreach ($r in @(@('A', $a), @('B', $b))) { if ($r[1]) { Write-Host "  $($r[0])'s result: $($r[1].Outcome), AP $($r[1].Ap), kills $($r[1].Kills), deaths $($r[1].Deaths), $($r[1].Seconds) s" } }
    Fa-JudgeResults $a $b
    if ($a -and $b) { Fa-JudgeFight (Fa-ReadAp $LogA) (Fa-ReadAp $LogB) $a $b -OneSided:$OneSided }
    Fa-JudgeWatch $LogA 'A'; Fa-JudgeWatch $LogB 'B'
}
