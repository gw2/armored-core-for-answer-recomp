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
# --- matches of more than two, with sides (tests\fa_link_types_test.ps1) ---
# One copy's match, from its log's text (from the match's beginning on): the rules it was played by, and everything by place, which is the same on every copy
# (the slots, in which the game's own lines are, are not: each copy has its own pilot first). $null: no rules or no result in it.
#   Type, Target, Death, Bullets   as the lobby's RULES say them          Sides     of each place: '0' (none), '1', '2', with an L for that side's leader
#   Place                 of this copy's own pilot               Outcomes  of each place: win, loss, draw
#   Outcome, Ap, Kills, Deaths, Seconds   this copy's own result           Falls, Returns   of each place: how often it was destroyed, and flew again
#   Last                  the last AP of each place
function Fa-ReadSides([string]$Text) {
    $rules = [regex]::Matches($Text, 'state: match rules (BATTLE ROYALE|TEAM MATCH), (ALL ENEMIES|LEADER), (SURVIVAL|RESPAWNING), (LIMITED|UNLIMITED) BULLETS, sides((?: \dL?)+), slots((?: \d)+), own place (\d)')
    $own = [regex]::Match($Text, 'match over.*: pilot (\d+) of (\d+): (win|loss|draw), AP (\d+), kills (\d+), deaths (\d+), (\d+) s'); $seen = [regex]::Match($Text, 'match over: the others: ((?:win|loss|draw) \d+(?:, (?:win|loss|draw) \d+)*)')
    if (-not $rules.Count -or -not $own.Success -or -not $seen.Success) { return $null }
    $r = $rules[$rules.Count - 1].Groups; $slots = @($r[6].Value.Trim() -split ' ' | ForEach-Object { [int]$_ }); $n = $slots.Count; $me = [int]$own.Groups[1].Value - 1
    $by = New-Object 'string[]' $n; $k = 0; foreach ($o in ($seen.Groups[1].Value -split ', ')) { if ($k -eq $me) { $k++ }; if ($k -lt $n) { $by[$k] = ($o -split ' ')[0] }; $k++ }; if ($me -lt $n) { $by[$me] = $own.Groups[3].Value }
    $ap = @([regex]::Matches($Text, 'state: match AP((?: -?\d+)+)') | ForEach-Object { , @($_.Groups[1].Value.Trim() -split ' ' | ForEach-Object { [int]$_ }) } | Where-Object { $_.Count -eq $n })
    $falls = @(0) * $n; $back = @(0) * $n; $last = @(0) * $n
    for ($p = 0; $p -lt $n; $p++) {
        $s = $slots[$p]; $was = $null
        foreach ($a in $ap) { if ($null -ne $was) { if ($was -gt 0 -and $a[$s] -le 0) { $falls[$p]++ } elseif ($was -le 0 -and $a[$s] -gt 0) { $back[$p]++ } }; $was = $a[$s] }
        $last[$p] = $was
    }
    [pscustomobject]@{ Type = $r[1].Value; Target = $r[2].Value; Death = $r[3].Value; Bullets = $r[4].Value; Sides = @($r[5].Value.Trim() -split ' '); Place = [int]$r[7].Value; Changed = $rules.Count - 1; Pilots = [int]$own.Groups[2].Value
        Outcomes = @($slots | ForEach-Object { $by[$_] }); Outcome = $own.Groups[3].Value; Ap = [int]$own.Groups[4].Value; Kills = [int]$own.Groups[5].Value; Deaths = [int]$own.Groups[6].Value; Seconds = [int]$own.Groups[7].Value
        Falls = $falls; Returns = $back; Last = $last }
}
# What is wrong with a match, by what every copy says of it ($M: Fa-ReadSides of each). $Minutes: the time limit. The game's own rules (its judge, sub_826CADD0):
#   SURVIVAL      ends when one side has nobody flying (LEADER: when a leader is destroyed; BATTLE ROYALE: when one is left). Time over is no fight here
#   RESPAWNING    goes on until the time is over. Then the side with fewer deaths wins (LEADER: its leader's deaths alone), and with the same number the one
#                 with more AP left (LEADER: its leader's); in BATTLE ROYALE the pilot with the fewest, then the most AP. The same of both: a draw
function Fa-JudgeSides($M, [string]$Type, [string]$Target, [string]$Death, [string]$Bullets, [int]$Minutes) {
    $M = @($M); $all = @($M | Where-Object { $_ }); if ($all.Count -ne $M.Count) { "$($M.Count - $all.Count) of $($M.Count) copies have no match with rules and a result"; return }
    foreach ($c in $all) {
        if ("$($c.Type), $($c.Target), $($c.Death), $($c.Bullets)" -ne "$Type, $Target, $Death, $Bullets") { "the pilot at $($c.Place) played $($c.Type), $($c.Target), $($c.Death), $($c.Bullets) BULLETS, not $Type, $Target, $Death, $Bullets" }
        if ($c.Pilots -ne $all.Count -or $c.Sides.Count -ne $all.Count) { "the pilot at $($c.Place) played with $($c.Pilots) pilots, not $($all.Count)" }
    }
    if (@($all.Place | Sort-Object -Unique).Count -ne $all.Count) { "two copies have the same place: $($all.Place -join ', ')"; return }
    if (@($all | ForEach-Object { $_.Sides -join ' ' } | Sort-Object -Unique).Count -ne 1) { "the copies do not agree on the sides: $(@($all | ForEach-Object { $_.Sides -join ' ' }) -join ' | ')" }
    if (@($all | ForEach-Object { $_.Outcomes -join ' ' } | Sort-Object -Unique).Count -ne 1) { "the copies do not agree on who won: $(@($all | ForEach-Object { $_.Outcomes -join ' ' }) -join ' | ')" }
    $t = $all.Seconds | Measure-Object -Minimum -Maximum; if ($t.Maximum - $t.Minimum -gt 2) { "the match times differ: $($all.Seconds -join ', ') s" }
    $limit = 60 * $Minutes; $lead = $Target -eq 'LEADER'; $sides = $all[0].Sides
    # (each side: its pilots, or in BATTLE ROYALE each pilot alone; who counts of it: all, or its leader)
    $groups = @(if ($Type -eq 'TEAM MATCH') { foreach ($s in '1', '2') { , @($all | Where-Object { $sides[$_.Place] -like "$s*" }) } } else { foreach ($c in $all) { , @($c) } })
    if (@($groups | Where-Object { -not @($_).Count }).Count) { "a side has nobody in it: $($sides -join ' ')"; return }
    $is = @(foreach ($g in $groups) {
        $who = @($g | Where-Object { -not $lead -or $sides[$_.Place] -like '*L' }); $o = @($g.Outcome | Sort-Object -Unique)
        if ($lead -and $who.Count -ne 1) { "a side has $($who.Count) leaders: $($sides -join ' ')" }
        if ($o.Count -ne 1) { "partners have different results: $($g.Outcome -join ', ')" }
        [pscustomobject]@{ Places = $g.Place -join '+'; Outcome = $o[0]; Deaths = ($who.Deaths | Measure-Object -Sum).Sum; Ap = ($who.Ap | Measure-Object -Sum).Sum; Down = -not @($who | Where-Object { $_.Deaths -lt 1 }).Count }
    })
    $is | Where-Object { $_ -is [string] }; $is = @($is | Where-Object { $_ -isnot [string] })
    $says = @($is | ForEach-Object { "$($_.Places): $($_.Outcome), deaths $($_.Deaths), AP $($_.Ap)" }) -join '; '
    $won = @($is | Where-Object Outcome -eq 'win')
    if ($Death -eq 'SURVIVAL') {
        if ($t.Minimum -lt 10 -or $t.Maximum -ge $limit - 2) { "the match took $($t.Minimum) s: shots did not decide it" }
        if ($won.Count -ne 1) { "$($won.Count) sides won, not one ($says)" } elseif ($won[0].Down) { "the side that won was destroyed ($says)" }
        foreach ($l in @($is | Where-Object { $_.Outcome -ne 'win' -and -not $_.Down })) { "the side of $($l.Places) lost without being destroyed ($says)" }
        if (@($all | Where-Object { ($_.Returns | Measure-Object -Sum).Sum }).Count) { 'a destroyed pilot flew again in SURVIVAL' }
    } else {
        if ($t.Minimum -lt $limit - 2 -or $t.Maximum -gt $limit + 3) { "the match took $($all.Seconds -join ', ') s, not its $limit s" }
        if (-not ($all.Deaths | Measure-Object -Sum).Sum) { 'nobody was destroyed' }
        foreach ($c in $all) { if (-not ($c.Returns | Measure-Object -Sum).Sum) { "the pilot at $($c.Place) saw nobody fly again" } }
        $best = @($is | Sort-Object Deaths, @{ Expression = 'Ap'; Descending = $true })[0]; $top = @($is | Where-Object { $_.Deaths -eq $best.Deaths -and $_.Ap -eq $best.Ap })
        if ($top.Count -eq 1 -and -not ($won.Count -eq 1 -and $won[0].Places -eq $best.Places)) { "the side of $($best.Places) should have won ($says)" }
        elseif ($top.Count -gt 1 -and $won.Count) { "it should have been a draw ($says)" }
    }
}
