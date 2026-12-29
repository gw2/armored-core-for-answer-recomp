# Tests of the menu suite itself, with no game: the input rule (tools\fa_suite_rules.ps1), the menu map
# (tests\fa_menu_map.ps1), "goto" (tools\fa_nav.ps1) walked over a pretend game made from the map, and the
# launchers' refusal to start a copy without a pad of its own. Starts no game, connects no pad, presses nothing.
#
#   powershell -File tests\fa_suite_selftest.ps1        prints each check; the exit code is the number of failures
#   ... -Count   prints how many checks it makes, and runs none (tools\run_tests.ps1 counts every test's total before a run)
# $Declared is that number: a run that makes another number of checks says so and fails, so it is kept right.
param([switch]$Count)
$Declared = 387
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
. "$root\tools\fa_suite_rules.ps1"
$fails = 0; $checks = 0
function Check([string]$name, [bool]$ok, [string]$why = '') {
    $script:checks++
    if ($ok) { "ok    $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" }
}

# --- the input rule ---
Check 'a click is a mouse step' ((Get-StepInput 'click 200,133 500') -eq 'Mouse')
Check 'a wheel is a mouse step' ((Get-StepInput 'wheel -1 700') -eq 'Mouse')
Check 'kb: is a keyboard step' ((Get-StepInput 'kb:enter') -eq 'Keyboard')
Check 'a real key inside a pad step is a keyboard step' ((Get-StepInput 'pad:space,kb:f') -eq 'Keyboard')
Check 'pad: is a pad step' ((Get-StepInput 'pad:space,wait:1,down') -eq 'Pad')
Check 'goto is a pad step' ((Get-StepInput 'goto VIDEO OPTIONS') -eq 'Pad')
Check 'wait is any input' ((Get-StepInput 'wait 500') -eq 'Any')
Check 'an unknown step is not known' ((Get-StepInput 'teleport 1') -eq '')
Check 'a Pad group refuses a click' ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'goto ACSIS; click 1,1' }) }))
Check 'a Pad group refuses a hover in its Enter' ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Enter = 'hover 1,1'; Cases = @() }))
Check 'a Pad group refuses a mouse step in an After' ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'step down'; After = 'right 300' }) }))
Check 'a Pad group refuses a real key' ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'kb:enter' }) }))
Check 'a Pad group refuses a real key inside pad:' ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'pad:space,kb:f' }) }))
Check 'a Mouse group refuses a real key' ([bool](Test-InputRule @{ Input = 'Mouse'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'click 1,1; kb:a' }) }))
Check 'a Keyboard group refuses a click' ([bool](Test-InputRule @{ Input = 'Keyboard'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'kb:a; click 1,1' }) }))
# --- the match results (tools\fa_match_check.ps1), with made-up results ---
. "$root\tools\fa_match_check.ps1"
function MatchRes([string]$o, [int]$ap, [int]$s, [int]$n = 2) { @{ Outcome = $o; Ap = $ap; Kills = 0; Deaths = 0; Seconds = $s; Pilots = $n } }
Check 'a match with a winner is one' (-not @(Fa-JudgeResults (MatchRes 'win' 31692 142) (MatchRes 'loss' 0 142)).Count)
Check 'B may be the winner, and the clocks a second apart' (-not @(Fa-JudgeResults (MatchRes 'loss' 0 35) (MatchRes 'win' 39016 36)).Count)
Check 'a 0:00 draw fails' (@(Fa-JudgeResults (MatchRes 'draw' 0 0) (MatchRes 'draw' 0 0)).Count -ge 2)
Check 'any draw fails' (@(Fa-JudgeResults (MatchRes 'draw' 100 90) (MatchRes 'draw' 100 90)).Count -eq 1)
Check 'two winners fail' (@(Fa-JudgeResults (MatchRes 'win' 100 90) (MatchRes 'win' 100 90)).Count -eq 1)
Check 'a winner with less AP than the loser fails' (@(Fa-JudgeResults (MatchRes 'win' 10 90) (MatchRes 'loss' 20 90)).Count -eq 1)
Check 'a win in no time fails' (@(Fa-JudgeResults (MatchRes 'win' 100 0) (MatchRes 'loss' 0 0)).Count -eq 1)
Check 'two different match times fail' (@(Fa-JudgeResults (MatchRes 'win' 100 90) (MatchRes 'loss' 0 40)).Count -eq 1)
Check 'one copy without a result fails' (@(Fa-JudgeResults (MatchRes 'win' 100 90) $null).Count -eq 1)
$mlog = "$env:TEMP\fa_match_selftest.log"; Set-Content $mlog '[x] [acfa] online: match over: pilot 1 of 2: win, AP 31692, kills 0, deaths 0, 142 s'
$mr = Fa-ReadResult $mlog; Remove-Item $mlog
function Won([int]$kills) { $r = MatchRes 'win' 38317 36; $r.Kills = $kills; $r }
$apA = @{ Own = 39016, 39016, 38317, 38317; Other = 39016, 30000, 12000, 0 }; $apB = @{ Own = 39016, 30000, 12000, 0; Other = 39016, 39016, 38317, 38317 }
Check 'a fight where both are hit and one is shot down counts' (-not @(Fa-JudgeFight $apA $apB (Won 1) (MatchRes 'loss' 0 36)).Count)
Check 'a winner without a kill (the other left the battlefield) fails' (@(Fa-JudgeFight $apA $apB (Won 0) (MatchRes 'loss' 0 36)).Count -eq 1)
$un = @{ Own = 39016, 39016; Other = 39016, 0 }; $lost = @{ Own = 39016, 0; Other = 39016, 39016 }
Check 'a winner nobody hit fails, by both logs' (@(Fa-JudgeFight $un $lost (Won 1) (MatchRes 'loss' 0 36)).Count -eq 2)
Check 'and counts with -OneSided' (-not @(Fa-JudgeFight $un $lost (Won 1) (MatchRes 'loss' 0 36) -OneSided).Count)
Check 'a hit only one copy saw fails' (@(Fa-JudgeFight $apA @{ Own = $apB.Own; Other = 39016, 39016, 39016, 39016 } (Won 1) (MatchRes 'loss' 0 36)).Count -ge 1)
Check 'two logs that end differently fail' (@(Fa-JudgeFight $apA @{ Own = $apB.Own; Other = 39016, 39016, 20000, 20000 } (Won 1) (MatchRes 'loss' 0 36)).Count -eq 1)
Check 'a match without one lost point fails' (@(Fa-JudgeFight @{ Own = @(39016); Other = @(39016) } @{ Own = @(39016); Other = @(39016) } (Won 1) (MatchRes 'loss' 0 36)).Count -eq 1)
. "$root\tools\pad_duel.ps1" -Library
Check 'the duel turns to the side the other pilot is on, and not when straight ahead' ((Duel-Turn 40) -gt 0 -and (Duel-Turn -40) -lt 0 -and (Duel-Turn 1) -eq 0)
Check 'and no further than the stick goes' ((Duel-Turn 180) -eq 32767 -and (Duel-Turn -180) -eq -32767)
# --- a match of four with sides (Fa-ReadSides, Fa-JudgeSides), with made-up logs: one text for each copy, its own pilot first, as the game writes them ---
# $r: the result of each place: outcome, AP, kills, deaths. $ap: the AP of each place, over the match.
function Side-Logs([string]$rules, [string]$sides, $r, $ap, [int]$sec) {
    foreach ($me in 0..3) {
        $order = @($me) + @(0..3 | Where-Object { $_ -ne $me }); $slots = @(0..3 | ForEach-Object { [array]::IndexOf($order, $_) }) -join ' '
        $t = @("[acfa] state: match rules $rules, sides $sides, slots $slots, own place $me") + @($ap | ForEach-Object { $a = $_; "[acfa] state: match AP $(@($order | ForEach-Object { $a[$_] }) -join ' ')" })
        $t += "[acfa] match over: the others: $(@($order | Select-Object -Skip 1 | ForEach-Object { "$($r[$_][0]) $($r[$_][1])" }) -join ', ')"
        ($t + "[acfa] match over (SYSTEM LINK or split screen: nothing reported): pilot 1 of 4: $($r[$me][0]), AP $($r[$me][1]), kills $($r[$me][2]), deaths $($r[$me][3]), $sec s") -join "`n"
    }
}
function Side-Match { @(Side-Logs @args | ForEach-Object { , (Fa-ReadSides $_) }) }
$full = 100, 100, 100, 100; $w = { param($ap, $k, $d) , @('win', $ap, $k, $d) }; $l = { param($ap, $k, $d) , @('loss', $ap, $k, $d) }
$ts = 'TEAM MATCH, ALL ENEMIES, SURVIVAL, UNLIMITED BULLETS'; $tr = $ts -replace 'SURVIVAL', 'RESPAWNING'; $ls = 'TEAM MATCH, LEADER, SURVIVAL, UNLIMITED BULLETS'; $lr = $ls -replace 'SURVIVAL', 'RESPAWNING'; $bs = 'BATTLE ROYALE, ALL ENEMIES, SURVIVAL, LIMITED BULLETS'
$won = @((& $w 50 2 0), (& $w 0 0 1), (& $l 0 1 1), (& $l 0 0 1)); $apWon = @(@($full), @(50, 0, 60, 100), @(50, 0, 0, 0))
$m = @(Side-Match $ts '1 1 2 2' $won $apWon 60)
Check 'a team match is read by place, the same from every copy' ($m.Count -eq 4 -and -not @($m | Where-Object { "$($_.Outcomes)" -ne 'win win loss loss' -or "$($_.Falls)" -ne '0 1 1 1' -or "$($_.Last)" -ne '50 0 0 0' }).Count -and "$($m.Place)" -eq '0 1 2 3') (@($m | ForEach-Object { "$($_.Outcomes) / $($_.Falls) / $($_.Last)" }) -join '; ')
Check 'a team that destroyed the other one has won, a partner lost on the way' (-not @(Fa-JudgeSides $m 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count) (@(Fa-JudgeSides $m 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5) -join '; ')
Check 'other rules than those chosen fail' (@(Fa-JudgeSides $m 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'LIMITED' 5).Count -eq 4 -and @(Fa-JudgeSides $m 'BATTLE ROYALE' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count -ge 4)
Check 'a copy without a result fails' (@(Fa-JudgeSides @($m[0], $null, $m[2], $m[3]) 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count -eq 1)
Check 'partners with different results fail' (@(Fa-JudgeSides @(Side-Match $ts '1 2 1 2' $won $apWon 60) 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count -ge 1)
Check 'a losing side with a pilot still flying fails, and so does a match the clock ended' (@(Fa-JudgeSides @(Side-Match $ts '1 1 2 2' @((& $w 50 1 0), (& $w 0 0 1), (& $l 0 1 1), (& $l 70 0 0)) $apWon 60) 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count -eq 1 -and @(Fa-JudgeSides @(Side-Match $ts '1 1 2 2' $won $apWon 300) 'TEAM MATCH' 'ALL ENEMIES' 'SURVIVAL' 'UNLIMITED' 5).Count -eq 1)
$apLead = @(@($full), @(50, 0, 0, 100)); $led = @((& $w 50 1 0), (& $w 0 0 1), (& $l 0 1 1), (& $l 100 0 0))
Check 'with leaders a side is beaten with its leader, whoever else flies' (-not @(Fa-JudgeSides @(Side-Match $ls '1L 1 2L 2' $led $apLead 40) 'TEAM MATCH' 'LEADER' 'SURVIVAL' 'UNLIMITED' 5).Count -and @(Fa-JudgeSides @(Side-Match $ls '1L 1 2 2L' $led $apLead 40) 'TEAM MATCH' 'LEADER' 'SURVIVAL' 'UNLIMITED' 5).Count -eq 1)
$apBack = @(@($full), @(0, 100, 0, 100), @(100, 100, 100, 100), @(100, 0, 90, 80), @(100, 100, 90, 80)); $re = @((& $w 100 2 1), (& $w 100 1 1), (& $l 90 1 1), (& $l 80 1 2))
$m = @(Side-Match $tr '1 1 2 2' $re $apBack 180)
Check 'destroyed pilots who fly again are counted' ("$($m[2].Falls)" -eq '1 1 1 0' -and "$($m[2].Returns)" -eq '1 1 1 0') "$($m[2].Falls) / $($m[2].Returns)"
Check 'with RESPAWNING the side with fewer deaths wins, at the end of the time' (-not @(Fa-JudgeSides $m 'TEAM MATCH' 'ALL ENEMIES' 'RESPAWNING' 'UNLIMITED' 3).Count -and @(Fa-JudgeSides @(Side-Match $tr '1 1 2 2' $re $apBack 100) 'TEAM MATCH' 'ALL ENEMIES' 'RESPAWNING' 'UNLIMITED' 3).Count -eq 1) (@(Fa-JudgeSides $m 'TEAM MATCH' 'ALL ENEMIES' 'RESPAWNING' 'UNLIMITED' 3) -join '; ')
Check 'the side with more deaths as the winner fails' (@(Fa-JudgeSides @(Side-Match $tr '1 1 2 2' @((& $w 100 2 3), (& $w 100 1 1), (& $l 90 1 1), (& $l 80 1 2)) $apBack 180) 'TEAM MATCH' 'ALL ENEMIES' 'RESPAWNING' 'UNLIMITED' 3).Count -eq 1)
Check 'with leaders only the leaders'' deaths count, then their AP' (-not @(Fa-JudgeSides @(Side-Match $lr '1L 1 2L 2' @((& $w 100 2 1), (& $w 100 1 5), (& $l 90 1 1), (& $l 80 1 0)) $apBack 180) 'TEAM MATCH' 'LEADER' 'RESPAWNING' 'UNLIMITED' 3).Count)
Check 'nobody who flies again fails' (@(Fa-JudgeSides @(Side-Match $tr '1 1 2 2' $re @(@($full), @(0, 0, 0, 100)) 180) 'TEAM MATCH' 'ALL ENEMIES' 'RESPAWNING' 'UNLIMITED' 3).Count -eq 4)
$one = @((& $l 0 0 1), (& $w 30 3 0), (& $l 0 0 1), (& $l 0 0 1)); $apOne = @(@($full), @(0, 30, 0, 0))
Check 'in BATTLE ROYALE one wins and the others are destroyed; two winners fail' (-not @(Fa-JudgeSides @(Side-Match $bs '0 0 0 0' $one $apOne 60) 'BATTLE ROYALE' 'ALL ENEMIES' 'SURVIVAL' 'LIMITED' 5).Count -and @(Fa-JudgeSides @(Side-Match $bs '0 0 0 0' @((& $w 10 0 0), (& $w 30 3 0), (& $l 0 0 1), (& $l 0 0 1)) $apOne 60) 'BATTLE ROYALE' 'ALL ENEMIES' 'SURVIVAL' 'LIMITED' 5).Count -eq 1)
Check 'a partner in the line of fire is stepped away from, one behind the target or off to the side is not' ((Duel-Clear @(, @(80.0, 5.0)) 100) -eq -1 -and (Duel-Clear @(, @(80.0, -5.0)) 100) -eq 1 -and (Duel-Clear @(, @(300.0, 0.0)) 100) -eq 0 -and (Duel-Clear @(, @(80.0, 70.0)) 100) -eq 0 -and (Duel-Clear @() 100) -eq 0)
Check 'the game''s result line is read' ($mr -and $mr.Outcome -eq 'win' -and $mr.Ap -eq 31692 -and $mr.Seconds -eq 142 -and $mr.Pilots -eq 2)
Check 'a Keyboard group takes the keyboard steps and the pad''s' (-not (Test-InputRule @{ Input = 'Keyboard'; Name = 'x'; Enter = 'keyson; usekeys; goto SYSTEM'; Cases = @(@{ Name = 'c'; Steps = 'kb:s,wait:0.5; kbto:w,2402; step a=2410; usepad; restart keys' }) }))
foreach ($st in 'keyson', 'usekeys', 'kbto:s,2402', 'restart keys') { Check "a Pad group refuses '$st'" ([bool](Test-InputRule @{ Input = 'Pad'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = $st }) })) }
Check 'every pad group of a menu screen has its keyboard group, with as many cases' (& { $all = @(& "$root\tests\fa_menu_cases.ps1"); -not @((Fa-Map).Keys | Where-Object { $n = $_; $a = @($all | Where-Object Name -eq "pad: $n"); $b = @($all | Where-Object Name -eq "keys: $n"); $a.Count -ne 1 -or $b.Count -ne 1 -or $a[0].Cases.Count -ne $b[0].Cases.Count }).Count })
Check 'a Mouse group may use the pad (pause)' (-not (Test-InputRule @{ Input = 'Mouse'; Name = 'x'; Cases = @(@{ Name = 'c'; Steps = 'click 1,1; pause 2774' }) }))
Check 'a Pad group of pad steps is taken' (-not (Test-InputRule @{ Input = 'Pad'; Name = 'x'; Enter = 'goto SYSTEM'; Cases = @(@{ Name = 'c'; Steps = 'focus 2401; step a=2410; wait 100' }) }))
Check 'a group with no Input is refused' ([bool](Test-InputRule @{ Name = 'x'; Cases = @() }))
Check 'a group with another Input is refused' ([bool](Test-InputRule @{ Input = 'Touch'; Name = 'x'; Cases = @() }))
Check 'a step of another input is refused when it is run, too' ((Test-StepInput 'click 1,1' 'Pad') -ne '')

$groups = @(& "$root\tests\fa_menu_cases.ps1")
$bad = @($groups | Where-Object { Test-InputRule $_ } | ForEach-Object { "$($_.Name): $(Test-InputRule $_)" })
Check 'every group of the cases file has an input and keeps to it' ($bad.Count -eq 0) ($bad -join '; ')
$padOnly = @(Select-Groups $groups @('Pad'))
Check 'by default only Pad groups run' ($padOnly.Count -gt 0 -and -not @($padOnly | Where-Object { $_.Input -ne 'Pad' }).Count)
Check 'no Mouse group runs unless asked for' (-not @($padOnly | Where-Object { $_.Input -eq 'Mouse' }).Count)
Check '-Mouse runs the Mouse groups' (@(Select-Groups $groups @('Mouse')).Count -eq @($groups | Where-Object Input -eq 'Mouse').Count)
Check '-All runs every group' (@(Select-Groups $groups @('Pad', 'Mouse', 'Keyboard')).Count -eq $groups.Count)
Check 'the Mouse groups are all still there (51)' (@($groups | Where-Object Input -eq 'Mouse').Count -eq 51)
Check 'the suite''s own variable $inputs does not hide the known inputs (case-insensitive names): Mouse groups are left out, not refused' (& { $inputs = @('Pad'); -not (Test-InputRule @{ Input = 'Mouse'; Name = 'x'; Cases = @() }) -and @(Select-Groups @(@{ Input = 'Mouse'; Name = 'm'; Cases = @() }) $inputs).Count -eq 0 })
Check 'a group with no Input is still picked, to be reported as refused' (@(Select-Groups @(@{ Name = 'x'; Cases = @() }) @('Pad')).Count -eq 1)

# --- the map ---
$map = Fa-Map
$names = @($map.Keys)
Check 'the map has screens' ($names.Count -gt 10)
foreach ($n in $names) {
    $s = $map[$n]
    if (-not $s.Parent) { Check "$n is the map's root (the mission menu)" ($n -eq 'MISSION'); continue }
    $p = $map[$s.Parent]
    Check "${n}: its parent $($s.Parent) is in the map" ([bool]$p)
    if (-not $p) { continue }
    $there = @(Fa-RowIds $p) + @($p.Arrive) + @(if ($p.Edges) { $p.Edges.Keys })
    Check "${n}: it opens from $($s.From), a control of $($s.Parent)" ($there -contains $s.From)
    Check "${n}: it says what is highlighted once open" ([bool]$s.Arrive)
}
$pad = @($groups | Where-Object Input -eq 'Pad' | ForEach-Object Name)
foreach ($n in $names) { Check "pad group for $n" ($pad -contains "pad: $n") }

# --- goto, over a pretend game made from the map ---
# It keeps a screen and a highlight, and answers the pad as the map says the game does (PAINT asks when left).
$script:Sim = @{ Screen = 'MISSION'; Focus = '02BC'; Log = New-Object System.Collections.ArrayList; Asking = $false }
function Sim-Log([string]$l) { [void]$script:Sim.Log.Add($l) }
function Nav-Keys([string]$Keys) {
    $m = Fa-Map; $s = $m[$script:Sim.Screen]
    $k = ($Keys -replace '^pad:', '').ToLower()
    $dir = @{ up = 'up'; down = 'down'; left = 'left'; right = 'right' }[$k]
    if ($script:Sim.Asking) {   # (PAINT's "Apply new settings to craft?": YES 0006, NO 0007, CANCEL 0002)
        $q = @('0006', '0007', '0002'); $i = [array]::IndexOf($q, $script:Sim.Focus)
        if ($k -eq 'right' -and $i -lt 2) { $script:Sim.Focus = $q[$i + 1] }
        elseif ($k -eq 'left' -and $i -gt 0) { $script:Sim.Focus = $q[$i - 1] }
        elseif ($k -eq 'a' -and $script:Sim.Focus -eq '0007') { $script:Sim.Asking = $false; $script:Sim.Screen = $s.Parent; $script:Sim.Focus = $s.From }
        elseif ($k -eq 'a' -or $k -eq 'b') { $script:Sim.Asking = $false; $script:Sim.Focus = (Fa-RowIds $s)[0] }
    } elseif ($dir) {
        $e = Fa-Edges $s
        if ($e[$script:Sim.Focus] -and $e[$script:Sim.Focus][$dir]) { $script:Sim.Focus = $e[$script:Sim.Focus][$dir] }
    } elseif ($k -eq 'a') {
        $c = @($m.Values | Where-Object { $_.Parent -eq $s.Name -and $_.From -eq $script:Sim.Focus })
        if ($c.Count) {
            $script:Sim.Screen = $c[0].Name
            if ($c[0].Arrive -like 'rx:*') { Sim-Log '[acfa] state: grid 0B00 selected 0,0'; $script:Sim.Focus = '0000' } else { $script:Sim.Focus = $c[0].Arrive }
        }
    } elseif ($k -eq 'b' -and $s.Parent) {
        if ($s.Back -and $s.Back -match '0006') { $script:Sim.Asking = $true; $script:Sim.Focus = '0006' }
        else { $script:Sim.Screen = $s.Parent; $script:Sim.Focus = $s.From }
    }
    Sim-Log "[acfa] state: dialog 00000001 focus $($script:Sim.Focus)"
}
function Fa-Focus { $script:Sim.Focus }
function Fa-LogCount { $script:Sim.Log.Count }
function Fa-LastFocusLine { for ($i = $script:Sim.Log.Count - 1; $i -ge 0; $i--) { if ($script:Sim.Log[$i] -match 'focus') { return $i } }; -1 }
function Fa-WaitFocus([string[]]$Ids, [int]$Seconds = 20) { $Ids -contains $script:Sim.Focus }
function Fa-WaitLog([string]$Pattern, [int]$Seconds = 30, [int]$From = -1) {
    for ($i = [math]::Max(0, $From); $i -lt $script:Sim.Log.Count; $i++) { if ($script:Sim.Log[$i] -match $Pattern) { return $true } }
    return $false
}
function Start-Sleep { }   # (the pretend game answers at once)
$script:FaAt = 'MISSION'
$walked = 0; $wrong = @()
foreach ($a in $names) {
    foreach ($b in $names) {
        if ($a -eq $b) { continue }
        if (-not (Fa-Goto $a) -or $script:Sim.Screen -ne $a) { $wrong += "to $a : $script:FaWhy"; continue }
        $ok = Fa-Goto $b
        if (-not $ok -or $script:Sim.Screen -ne $b -or $script:FaAt -ne $b) { $wrong += "$a -> $b : $(if ($ok) { "ended on $($script:Sim.Screen)" } else { $script:FaWhy })" }
        $walked++
    }
}
Check "goto finds every screen from every other ($walked ways)" ($wrong.Count -eq 0) (($wrong | Select-Object -First 5) -join '; ')
# goto finds where the game is when it was moved by hand (the highlight tells)
$script:FaAt = ''; [void](Fa-Goto 'MISSION'); $script:Sim.Screen = 'SYSTEM'; $script:Sim.Focus = '2402'; $script:FaAt = ''
Check 'goto works out where the game is from the highlight' ((Fa-Goto 'ACSIS') -and $script:Sim.Screen -eq 'ACSIS')
$script:Sim.Screen = 'VIDEO OPTIONS'; $script:Sim.Focus = '2410'; $script:FaAt = 'VIDEO OPTIONS'
Check 'on a port page (ids shared) goto goes by the screen it was left on' ((Fa-Goto 'NETWORK') -and $script:Sim.Screen -eq 'NETWORK')
$script:Sim.Focus = 'FFFF'; $script:FaAt = ''
Check 'goto refuses when it cannot tell where the game is' (-not (Fa-Goto 'ACSIS'))
Check 'goto refuses a screen not in the map' (-not (Fa-Goto 'NO SUCH SCREEN'))
Remove-Item function:Start-Sleep

# --- no copy without a pad of its own ---
$r = ''; try { Fa-LaunchTest -Copy 'selftest' -Pad 9 | Out-Null } catch { $r = "$_" }
Check 'Fa-LaunchTest refuses a copy without a pad of its own' ($r -match 'without a pad of its own') $r
$r = ''; try { Fa-LaunchTest -Copy 'selftest' -Pad 0 | Out-Null } catch { $r = "$_" }
Check 'Fa-LaunchTest refuses pad 0 (none)' ($r -match 'without a pad of its own') $r
$r = ''; try { Nav-Launch @('--acfa_test_pad=-1') } catch { $r = "$_" }
Check 'Nav-Launch refuses a pad given in its arguments (it gives the pad itself)' ($r -match 'given by Nav-Launch') $r
$short = @(Select-String "$root\tools\*.ps1", "$root\tests\*.ps1" -Pattern 'skip_intro=true|online_ask=|acfa_online_server=' | Where-Object { $_.Line -notmatch '^\s*#' -and $_.Filename -notin 'fa_suite_selftest.ps1', 'fa_skip_intro_on_test.ps1', 'fa_own_pad_test.ps1', 'fa_test_input_check.ps1' })
Check 'no test of the game takes a way a player has not: none starts at the title, skips the connect form or is given the server by an option' (-not $short.Count) (($short | ForEach-Object { "$($_.Filename):$($_.LineNumber)" }) -join ', ')
Check 'fa_mp2 starts both copies with pads of their own, also with -Mouse' (-not (Select-String "$root\tools\fa_mp2.ps1" -Pattern '@\(-1, -1\)' -Quiet))


# --- every script parses ---
foreach ($f in @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1")) {
    $errs = $null; [void][System.Management.Automation.Language.Parser]::ParseFile($f.FullName, [ref]$null, [ref]$errs)
    if ($errs) { Check "$($f.Name) parses" $false ($errs[0].Message) }
}
Check 'every script of tools\ and tests\ parses' $true
Check "no screen of the map has a key a hashtable already has (Values, Keys, Count)" (-not @((Fa-Map).Values | Where-Object { $_.ContainsKey('Values') -or $_.ContainsKey('Keys') -or $_.ContainsKey('Count') }).Count)

# --- the master script, tools\run_tests.ps1 ---
$rt = "$root\tools\run_tests.ps1"
$env:RUN_TESTS_DIR = "$root\work\run_tests_selftest"   # (never the files of a run going on)
$env:RUN_TESTS_CHANGED = '-'   # (these checks do not depend on what this branch changes: tests\menu_scope_selftest.ps1 checks Short / Full)
$all = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests with no switch runs every test but the clean build (73)' ($all.Count -eq 73 -and -not ($all -match '^cleanbuild ')) ($all -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Menus runs the menu suite only, on copies of the shared queue''s (no -NoBoot)' ($one.Count -eq 1 -and $one[0] -match '^menus\s+powershell -File tools\\fa_menu_suite.ps1 \s*$') ($one -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Garage -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Garage runs the garage test only (2026-12-22: a switch the script did not count as one started every test)' ($one.Count -eq 1 -and $one[0] -match '^garage\s') ($one -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Documents -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Documents checks the player instructions only' ($one.Count -eq 1 -and $one[0] -match '^playing\s.*playing_test\.py$') ($one -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -DefaultServer -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -DefaultServer runs the default-server test only' ($one.Count -eq 1 -and $one[0] -match '^default-server\s') ($one -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Coop -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Coop runs the five co-op tests only' ($one.Count -eq 5 -and -not @($one | Where-Object { $_ -notmatch '^coop-(win|failure|lost|story|private)\s' }).Count) ($one -join ' | ')
$one = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -MousePlay -ConsoleSaves -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -MousePlay -ConsoleSaves runs the three paths of the mouse and the console''s saves only' ($one.Count -eq 4 -and -not @($one | Where-Object { $_ -notmatch '^(new-game-mouse|split-results|console-saves|coop-mouse)\s' }).Count) ($one -join ' | ')
$m = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -Mouse -Keyboard -Copies 2 -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Mouse -Keyboard hand those to the menu suite; -Copies is the shared queue''s' ($m[0] -match '-Mouse -Keyboard\s*$') ($m -join ' | ')
$sh = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -Short -List)
Check 'run_tests -Short plays the short suite whatever the automatic pick says' (($sh -match '^menus\s.*-Short\s*$').Count -eq 1 -and ($sh -contains 'menu suite: Short (asked for with -Short)')) ($sh -join ' | ')
$both = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -Short -Full -List 2>&1) -join ' '
Check 'run_tests -Short -Full is refused' ($both -match 'give -Short or -Full, not both') $both
$o = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Online -SameSave -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'the online tests go to acmp.duckdns.org' (@($o | Where-Object { $_ -match 'online' -and $_ -match '-Server acmp\.duckdns\.org' }).Count -eq 3) ($o -join ' | ')
$x = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -All -Only '^(tunnel|https)$' -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Only picks by name' ($x.Count -eq 2) ($x -join ' | ')
$si = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -SkipIntro -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -SkipIntro checks both ways: with the option (the run''s copy) and without it (a copy of its own)' ($si.Count -eq 2 -and $si[0] -match '^skipintro\s' -and $si[1] -match '^skipintro-off\s+powershell -File tools\\fa_skip_intro_off_test.ps1') ($si -join ' | ')
$sv = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Server -List | Where-Object { $_ -notmatch '^menu suite:' })
Check 'run_tests -Server runs the Armored Core 4 repository''s three server tests' ($sv.Count -eq 3 -and $sv[0] -match '^server\s+python -I \.\.\\ac4_gh\\server\\test_server\.py' -and $sv[1] -match 'test_relay\.py' -and $sv[2] -match 'test_https_keeper\.py') ($sv -join ' | ')
$env:RUN_TESTS_SKIP = 'fuzz'   # (the fuzz test opens games: listed as skipped, nothing of it runs)
& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Fuzz -NoWindow | Out-Null
Remove-Item Env:RUN_TESTS_SKIP
$code = $LASTEXITCODE
$res = Get-Content "$root\work\run_tests_selftest\results.txt" -ErrorAction SilentlyContinue
Check 'a run writes its table: a skipped test is SKIP, and the exit code counts failures only' ($code -eq 0 -and ($res -match '^fuzz\s+SKIP')) "exit $code; $($res -join ' | ')"
Check 'a run leaves its status for the window ("done")' ((Get-Content "$root\work\run_tests_selftest\status.txt" -ErrorAction SilentlyContinue)[1] -eq 'done')


# --- the status window's progress (run_tests_status.ps1 -Once: what it shows, from made-up files) ---
$sd = "$root\work\run_tests_selftest_status"
Remove-Item $sd -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $sd | Out-Null
@('Tests', 'running menus (2.0 min): x', 'passed 1   failed 1   of 4   elapsed 5:00', '',
  'selftest         PASS     0.5 min', 'tunnel           FAIL     1.0 min  exit code 1', 'menus            running', 'https            waiting') | Set-Content "$sd\status.txt"
# (a pretend suite with 8 cases, and its output so far: both games' ways of writing results)
@('param([switch]$List)', '"[g1]"', '1..5 | % { "    case $_" }', '"[g2]"', '1..3 | % { "    other $_" }') | Set-Content "$sd\suite.ps1"
@('[g1]', '    ok  case 1', '    FAIL  case 2', 'ok    [g2] other 1', 'skip  [g2] other 2') | Set-Content "$sd\menus.txt"
# (how long is left, as the test queue writes it: written half a minute ago, so the window counts on from there)
@{ Time = "$((Get-Date).AddSeconds(-30).ToString('o'))"; Minutes = 5.5; Unknown = @(); Tests = @{ menus = 2.5 } } | ConvertTo-Json | Set-Content "$sd\left.txt"
@('ok    one', 'FAIL  two', '10 checks, 2 failed') | Set-Content "$sd\tunnel.txt"   # (a test's results, read from its output by its rule)
# (the totals, counted before the run: the window shows these and no other)
@("selftest`t1`tstate", "tunnel`t10`tlines", "menus`t8`tsuite", "https`t3`tunittest") | Set-Content "$sd\totals.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Suite "$sd\suite.ps1" -Once)
Check 'status: the test running and "test N of M"' ($v[0] -eq 'T: test 3 of 4: menus') $v[0]
Check 'status: the suite''s group' ($v -contains '  group: g2') ($v -join ' | ')
Check 'status: "case n of m" and the case''s name' ($v -contains '  case 4 of 8 : other 2') ($v -join ' | ')
Check 'status: the suite''s ok / FAIL / skip so far' ($v -contains '  cases ok 2   FAIL 1   skip 1') ($v -join ' | ')
Check 'status: passes and failures of the tests so far' ($v -contains 'tests: passed 1   failed 1   skipped 0   of 4') ($v -join ' | ')
Check 'status: time so far and time left, counted on from when the queue worked it out' ([bool]($v -match '^time: 5:00 so far, about (5:00|4:5\d) left$')) ($v -join ' | ')
Check 'status: the bar of the whole run counts checks: 14 of the 22 counted before the run (1 + 10 finished, 3 of 8 running)' ($v -contains 'whole 636') ($v -join ' | ')
Check 'status: the bar of the test running (4 of 8 cases)' ($v -contains 'part 500') ($v -join ' | ')
Check 'status: the test list has its heading row' ($v -contains ('{0,-16} {1,-8} {2,-23} {3,-8}  {4}' -f 'TEST', 'STATUS', 'PASSED / FAILED / TOTAL', 'TIME', 'NOTE')) ($v -join ' | ')
Check 'status: PASSED / FAILED / TOTAL: every TOTAL from totals.txt (counted before the run), PASSED and FAILED by each test''s rule, a waiting test with its total from the start' ((@($v | Where-Object { $_ -match '^menus\s+running\s+2 / 1 / 8\s' }).Count -eq 1) -and (@($v | Where-Object { $_ -match '^tunnel\s+FAIL\s+1 / 1 / 10\s' }).Count -eq 1) -and (@($v | Where-Object { $_ -match '^selftest\s+PASS\s+1 / 0 / 1\s' }).Count -eq 1) -and (@($v | Where-Object { $_ -match '^https\s+waiting\s+0 / 0 / 3\s' }).Count -eq 1)) ($v -join ' | ')
$rtText4 = Get-Content $rt -Raw; $stText4 = Get-Content "$root\tools\run_tests_status.ps1" -Raw; $tb4 = [regex]::Match($rtText4, '(?s)\$tests = @\((.*?)\r?\n\)').Groups[1].Value
Check 'every total is counted before the run and never changed: run_tests writes totals.txt before the window opens, the window takes TOTAL from it alone, and a test whose results differ from its total fails' (($rtText4 -match '(?s)Write-Totals \$dir.*?run_tests_status\.ps1') -and ($stText4 -match 'Read-Totals \$dir') -and ($stText4 -notmatch 'Max\(\$script:caseTotal|Read-Counts|Count-Cases') -and ($rtText4 -match 'if \(\$c\.Done -ne \$script:totals\[\$name\]\.Total\)') -and ([regex]::Matches($tb4, '@\{ Name = ').Count -eq [regex]::Matches($tb4, 'Total = \{').Count) -and ([regex]::Matches($tb4, 'Total = \{').Count -gt 0))
# (the window's rows: the tests together by their row from totals.txt, each row adding up its tests)
$gd = "$sd\rows"; New-Item -ItemType Directory -Force $gd | Out-Null
@("selftest`t159`tlines`tCore", "ownpad`t6`tlines`tCore", "online`t1`tstate`tMultiplayer", "lan`t1`tstate`tMultiplayer") | Set-Content "$gd\totals.txt"
@('ok    a', 'FAIL  b') | Set-Content "$gd\ownpad.txt"
@('Tests', 'running ownpad (0.2 min): x', 'passed 1   failed 0   of 4   elapsed 1:00', '', 'selftest         PASS     0.3 min', 'ownpad           running', 'online           PASS     1.0 min', 'lan              FAIL     1.0 min  B did not reach the lobby') | Set-Content "$gd\status.txt"
$gv = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$gd\status.txt" -Title 'T' -Once)
Check 'status: one row per row of totals.txt, adding up its tests (Core: selftest + ownpad running; Multiplayer: online passed + lan failed)' ((@($gv | Where-Object { $_ -match '^Core\s+running\s+1 / 1 / 165\s' }).Count -eq 1) -and (@($gv | Where-Object { $_ -match '^Multiplayer\s+FAIL\s+1 / 1 / 2\s+2 min\s+lan: B did not reach the lobby' }).Count -eq 1) -and (@($gv | Where-Object { $_ -match '^(selftest|ownpad|online|lan)\s' }).Count -eq 0)) ($gv -join ' | ')
Check 'status: no list of the menu suite''s groups (the window stays short, no scroll bar)' (-not ($v -match 'MENU SUITE GROUP')) ($v -join ' | ')
Check 'status: the bar of the whole run is labelled (test N of M, percent, time left)' ([bool]($v -match '^bar: ALL TESTS: test 3 of 4 - 64% - about (5:00|4:5\d) left$')) ($v -join ' | ')
Check 'status: the bar of the test running is labelled (group, case n of m, percent, time left)' ([bool]($v -match "^bar: CURRENT: Menu suite - group 'g2' - case 4 of 8 - 50% - about (2:00|1:5\d) left$")) ($v -join ' | ')
# (a group played twice counts once, its last try: the cases done never outgrow the total)
@('[g1]', '    ok  case 1', '    FAIL  case 2', '[g1]  (second try)', '    ok  case 1', '    ok  case 2', '[g2]', '    FAIL  (could not enter the screen)  state: x', 'ok    [g3] (enter)', 'ok    [g3] other 1', 'FAIL  [g3] other 1 (afterwards) : x', 'FAIL  [g3] (leave) : y', '[g4]', '    KNOWN  case k   (a written-down bug)') | Set-Content "$sd\menus.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Suite "$sd\suite.ps1" -Once)
Check 'status: what is no case never counts as one (a second try once, AC4 "could not enter", For Answer enter / leave / afterwards; an afterwards failure fails its case; a KNOWN case is done and failed): case 4 of 8, ok 2, FAIL 4' (($v -contains '  cases ok 2   FAIL 4   skip 0') -and @($v | Where-Object { $_ -match '^  case 4 of 8 : ' }).Count -eq 1) ($v -join ' | ')
@('Tests', 'running tunnel (1.0 min): y', 'passed 0   failed 0   of 1   elapsed 1:00', '', 'tunnel           running') | Set-Content "$sd\status.txt"
@{ Time = "$(Get-Date -Format o)"; Minutes = -1; Unknown = @('tunnel'); Tests = @{ tunnel = -1 } } | ConvertTo-Json | Set-Content "$sd\left.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Once)
Check 'status: a test with no earlier time: its bar is its results of its own total (2 of 10), and the time left is said to be not known, never 0:00' (($v -contains 'part 200') -and ($v -contains 'time: 1:00 so far, time left not known yet') -and ($v -match '^bar: ALL TESTS: .* - time left not known yet$') -and ($v -match '^bar: CURRENT: tunnel .* time left not known yet$') -and -not ($v -match '0:00 left')) ($v -join ' | ')
@{ Time = "$(Get-Date -Format o)"; Minutes = 4; Unknown = @('tunnel', 'lan'); Tests = @{ tunnel = -1 } } | ConvertTo-Json | Set-Content "$sd\left.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Once)
Check 'status: some tests with no earlier time: "at least", and how many, in the line and on the bar' (($v -match '^time: 1:00 so far, at least (4:00|3:5\d) left \(2 tests not timed yet\)$') -and ($v -match '^bar: ALL TESTS: .* at least (4:00|3:5\d) left \(2 tests not timed yet\)$')) ($v -join ' | ')
Remove-Item "$sd\left.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Once)
Check 'status: nothing worked out yet (the run is only starting): not known, no error' ($v -contains 'time: 1:00 so far, time left not known yet') ($v -join ' | ')
@('Tests', 'done', 'passed 1   failed 0   of 1   elapsed 2:00', '', 'tunnel           PASS     2.0 min') | Set-Content "$sd\status.txt"
$v = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\run_tests_status.ps1" -StatusFile "$sd\status.txt" -Title 'T' -Once)
Check 'status: a finished run fills the bar' (($v -contains 'whole 1000') -and $v[0] -eq 'T: finished, 1 tests') ($v -join ' | ')
Remove-Item $sd -Recurse -Force -ErrorAction SilentlyContinue

# --- every test goes through the shared queue (its own tests: X360 decomp\tests\test_master_selftest.ps1, with pretend tests). ---
$rtq = Get-Content $rt -Raw
Check 'run_tests starts no test and closes no game or pad itself: that is the test master''s, for all of a test and nothing else' ($rtq -match 'Submit-Job' -and $rtq -match 'Wait-Jobs' -and $rtq -notmatch 'Stop-TestPads|Start-Shared|acfa\.exe''')
Check 'every test has its own pads (NAV_PADS_DIR), the menu suite''s copies by their spot' ($rtq -match 'NAV_PADS_DIR = if \(\$order\.Count\) \{ "\$root\\work\\pads_w\{n\}" \} else \{ "\$root\\work\\pads_\$\(\$name')
$sio = Get-Content "$root\tools\fa_skip_intro_on_test.ps1" -Raw
Check 'skipintro: a copy of its own with the option, its own pad, closed at its end' ($sio -match "Fa-LaunchTest -Copy 'introon' -Pad 1 -GameArgs '--acfa_skip_intro=true' \|" -and $sio -match "finally \{ Fa-StopTests 'introon'; Nav-PadsStop \}")
$no = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -SkipIntro -NoWindow) -join ' '
Check 'a self-test''s run with a game test in it, and no stand-in for the game, is refused: it opens nothing' ($LASTEXITCODE -eq 1 -and $no -match '^refused: ') $no
$env:RUN_TESTS_DIR = "$root\work\run_tests_selftest"

# --- a failed test's logs are kept (tools\keep_logs.ps1; the log of the 0:00 draw of 2026-12-15 was deleted by the next run) ---
$kd = "$root\work\run_tests_selftest_logs"; Remove-Item $kd -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force "$kd\copy" | Out-Null
$was = $env:RUN_TESTS_LOGS; $env:RUN_TESTS_LOGS = "$kd\logs\duel"
# (a game's log, still open and written to while it gets its second name; then two more starts, each deleting the last one's log)
$fs = New-Object IO.FileStream("$kd\copy\run.log", [IO.FileMode]::Create, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite); $sw1 = New-Object IO.StreamWriter($fs); $sw1.WriteLine('start 1'); $sw1.Flush()
Keep-Log "$kd\copy\run.log" 'a'; $sw1.WriteLine('player 2 is not reached'); $sw1.Dispose()
foreach ($i in 2, 3) { Remove-Item "$kd\copy\run.log"; Set-Content "$kd\copy\run.log" "start $i"; Keep-Log "$kd\copy\run.log" 'a' }
Remove-Item "$kd\copy\run.log"
$got = @(Get-ChildItem "$kd\logs\duel" | Sort-Object LastWriteTime, Name | ForEach-Object { (Get-Content $_.FullName) -join '/' })
Check 'every start''s log stays when the next start deletes it, with what was written after it was kept' ($got.Count -eq 3 -and $got -contains 'start 1/player 2 is not reached' -and $got -contains 'start 2' -and $got -contains 'start 3') ($got -join ' | ')
Set-Content "$kd\duel.txt" 'MATCH BAD: a draw'; $day = [datetime]'2026-12-24 01:02:03'
$k1 = Close-Logs $kd 'duel' "$kd\logs\duel" "$kd\duel.txt" 'FAIL' 'a draw' $day
Check 'a failed test: a dated folder with its logs, its output and why it failed' ((Split-Path $k1 -Leaf) -eq '2026-12-24_010203_duel' -and @(Get-ChildItem $k1 -Filter *.log).Count -eq 3 -and (Get-Content "$k1\duel.txt") -eq 'MATCH BAD: a draw' -and (Get-Content "$k1\why.txt")[1] -eq 'a draw') "$k1"
Set-Content "$kd\copy\run.log" 'start 4'; Keep-Log "$kd\copy" 'a' -Folder
$k2 = Close-Logs $kd 'duel' "$kd\logs\duel" "$kd\duel.txt" 'FAIL' 'again' $day
Set-Content "$kd\copy\run.log" 'written over'
Check 'failing again never touches the last one''s folder, not even in the same second, and a log written over later stays as it was' ((Get-Content (Get-ChildItem $k2 -Filter *.log).FullName) -eq 'start 4' -and $k2 -ne $k1 -and @(Get-ChildItem $k1 -Filter *.log).Count -eq 3 -and @(Get-ChildItem $k2 -Filter *.log).Count -eq 1) "$k2"
Keep-Log "$kd\copy\run.log" 'a'; $k3 = Close-Logs $kd 'duel' "$kd\logs\duel" "$kd\duel.txt" 'PASS' ''
Check 'a passed test leaves none, and the kept ones stay' (-not $k3 -and -not (Test-Path "$kd\logs\duel") -and @(Get-ChildItem "$kd\failed").Count -eq 2) "$k3"
Remove-Item Env:RUN_TESTS_LOGS; Keep-Log "$kd\copy\run.log" 'a'
Check 'a copy started outside a test keeps nothing' (-not (Test-Path "$kd\logs\duel"))
if ($was) { $env:RUN_TESTS_LOGS = $was }
# (through the runner, with a stand-in for the game: messages-partner fails, as the stand-in presses no INVITE; quick passes)
$env:RUN_TESTS_DIR = "$kd\run"; $env:RUN_TESTS_FAKE_GAME = '1'; $env:TEST_QUEUE_DIR = "$kd\queue"
$kr = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Online -Messages -Only '^(quick|messages-partner)$' -NoWindow)
Remove-Item Env:RUN_TESTS_FAKE_GAME, Env:TEST_QUEUE_DIR; $env:RUN_TESTS_DIR = "$root\work\run_tests_selftest"
$kf = @(Get-ChildItem "$kd\run\failed" -ErrorAction SilentlyContinue)
Check 'run_tests keeps the failed test''s folder, says where, and keeps none for the passed one' ($kf.Count -eq 1 -and $kf[0].Name -match '^\d{4}-\d\d-\d\d_\d{6}_messages-partner$' -and (Test-Path "$($kf[0].FullName)\messages-partner.txt") -and @($kr | Where-Object { $_.Trim() -eq $kf[0].FullName }).Count -eq 1 -and ($kr -match '^quick\s+PASS')) ($kr -join ' | ')
Remove-Item $kd -Recurse -Force -ErrorAction SilentlyContinue
# (and no start of the game is left out: each Start-Process of it, and the game's own restart, is followed by Keep-Log)
$starts = @(Select-String "$root\tools\*.ps1", "$root\tests\*.ps1" -Pattern 'Start-Process.*(-FilePath "\$(run[AB]|script:Build)\\acfa\.exe")' | Where-Object { $_.Line -notmatch '^\s*#' -and $_.Filename -ne 'fa_suite_selftest.ps1' } | ForEach-Object { $_.Filename }); $keeps = @(Select-String "$root\tools\*.ps1" -Pattern '(?<!function )\bKeep-Log ' -AllMatches | Where-Object { $_.Line -notmatch '^\s*#' } | ForEach-Object { foreach ($m in $_.Matches) { $_.Filename } })
Check 'every start of the game by a test keeps its log' ((($starts | Sort-Object) -join ',') -eq 'fa_mp2.ps1,fa_mp2.ps1,fa_nav.ps1' -and (($keeps | Sort-Object) -join ',') -eq 'fa_menu_suite.ps1,fa_mp2.ps1,fa_mp2.ps1,fa_nav.ps1') "started in $($starts -join ', '); kept in $($keeps -join ', ')"

# --- both games' tests run at the same time: For Answer's test addresses and ports are its own, never Armored Core 4's ---
# (Armored Core 4: 127.0.0.1/.2, 10.250.0.1/.2, ONLINE port 5003; For Answer: 127.0.0.4/.5, 10.250.0.3/.4, 5013; no lock between the runs)
$mp = Get-Content "$root\tools\fa_mp2.ps1" -Raw
Check 'on the test LAN For Answer''s two copies use 10.250.0.3/.4, else their pair''s addresses and port' ($mp -match "\`$ipA = if \(\`$Lan\) \{ '10\.250\.0\.3' \} else \{ \`$FaPair\.IpA \}; \`$ipB = if \(\`$Lan\) \{ '10\.250\.0\.4' \} else \{ \`$FaPair\.IpB \}" -and $mp -match 'acfa_net_peers=\$\(\$FaPair\.IpA\),\$\(\$FaPair\.IpB\)' -and $mp -match 'port=\$\(\$FaPair\.Port\)')

# --- two matches at the same time (tools\fa_pair.ps1): nothing of the one is the other's ---
$wasPair = $env:TEST_PAIR; $pairs = @{}
foreach ($n in '', '1', '2') { if ($n) { $env:TEST_PAIR = $n } else { Remove-Item Env:TEST_PAIR -ErrorAction SilentlyContinue }; $pairs[$n] = & { . "$root\tools\fa_pair.ps1"; $FaPair } }
if ($wasPair) { $env:TEST_PAIR = $wasPair } else { Remove-Item Env:TEST_PAIR -ErrorAction SilentlyContinue }
$p1 = $pairs['1']; $p2 = $pairs['2']
Check 'the first match has the folders, logs, addresses, port and pilots there always were, by hand too' ("$($pairs[''])" -eq "$p1" -and "$($p1.ProfA)|$($p1.ProfB)|$($p1.LogA)|$($p1.LogB)|$($p1.Pids)|$($p1.IpA)|$($p1.IpB)|$($p1.Port)|$($p1.NameA)|$($p1.NameB)|$($p1.Tag)" -eq "$env:USERPROFILE\acfa_prof_a|$env:USERPROFILE\acfa_prof_b|$root\acfa\run.log|$env:USERPROFILE\acfa_prof_b\b.log|$root\work\mp2_pids.txt|127.0.0.4|127.0.0.5|5013|PilotA|PilotB|") "$p1"
$both = @($p1.PSObject.Properties | Where-Object { $p2.($_.Name) -eq $_.Value } | ForEach-Object { $_.Name }); $all8 = @($p1, $p2 | ForEach-Object { $_.ProfA, $_.ProfB, $_.LogA, $_.LogB, $_.Pids, $_.IpA, $_.IpB, $_.NameA, $_.NameB })
Check 'the second match shares nothing with it' ($p2.Number -eq 2 -and -not $both.Count -and @($all8 | Sort-Object -Unique).Count -eq 18) "the same in both: $($both -join ', ')"
Check 'the second match has no address of Armored Core 4''s (127.0.0.1, .2, .8, .9), and its Ip1 is the end of its first' ($p2.IpA -eq "127.0.0.$($p2.Ip1)" -and $p2.IpB -eq "127.0.0.$($p2.Ip1 + 1)" -and $p1.IpA -eq "127.0.0.$($p1.Ip1)" -and $p2.IpA -eq '127.0.0.6' -and $p2.Port -eq 5014)
# (and no test of two copies names one of these itself. Not looked at: the tests of one copy, and of four, which run alone; and what is run by hand)
$own = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -notin 'fa_pair.ps1', 'fa_suite_selftest.ps1', 'fa_startup_test.ps1', 'fa_regulation_download_test.ps1', 'fa_default_server_test.ps1', 'fa_more_players_test.ps1', 'fa_new_host_test.ps1', 'fa_lobby.ps1', 'fa_mission.ps1' } | Select-String -Pattern 'acfa_prof_[ab]\b|acfa\\run\.log|mp2_pids|127\.0\.0\.([4-7]\b|\$\(3)|port=501[34]' | Where-Object { $_.Line -notmatch '^\s*#|"\$script:Root\\acfa\\run\.log"' })   # (fa_nav.ps1's own: a copy started by hand)
Check 'every test of two copies takes them from fa_pair.ps1' (-not $own.Count) (($own | ForEach-Object { "$($_.Filename):$($_.LineNumber)" }) -join ', ')
# (the second pair's players are made from the first's, in a stand-in for the user's folder)
$ps2 = "$root\work\selftest_pair"; Remove-Item $ps2 -Recurse -Force -ErrorAction SilentlyContinue; $sv = "$ps2\Saved Games\Armored Core For Answer\B13EBABEBABEBABE"; New-Item -ItemType Directory -Force $sv, "$ps2\acfa_prof_a\B13EBABEBABEBABE" | Out-Null; Set-Content "$sv\s.dat" 'player'; Set-Content "$ps2\acfa_prof_a\B13EBABEBABEBABE\s.dat" 'test pilot'; Set-Content "$ps2\acfa_prof_a\online_key.txt" 'key'
$wasHome = $env:USERPROFILE; $env:USERPROFILE = $ps2; try { & { . "$root\tools\fa_pair.ps1"; New-FaPairSaves; New-FaPairSaves } } finally { $env:USERPROFILE = $wasHome }
$have = @(Get-ChildItem $ps2 -Recurse -File | Where-Object { $_.FullName -notmatch 'Saved Games' } | ForEach-Object { "$($_.FullName.Substring($ps2.Length + 1))=$(Get-Content $_.FullName)" } | Sort-Object) -join '; '
Check 'the second pair''s players have the first pair''s saves, and no key of theirs' ($have -eq 'acfa_prof_a\B13EBABEBABEBABE\s.dat=test pilot; acfa_prof_a\online_key.txt=key; acfa_prof_a2\B13EBABEBABEBABE\s.dat=test pilot; acfa_prof_b\B13EBABEBABEBABF\s.dat=player; acfa_prof_b2\B13EBABEBABEBABF\s.dat=player') $have
Remove-Item $ps2 -Recurse -Force -ErrorAction SilentlyContinue
# (B finds A's room among others whose pilots have the same name: both pairs play the same pilots)
$rl = "$root\work\selftest_rooms.log"; Set-Content $rl "online: list of rooms, row 0: 'Unknown' '0 ms' room aaa1", 'asked', "online: list of rooms, row 0: 'Unknown' '3 ms' room bbb2", "online: list of rooms, row 1: 'Un'known' '0 ms' room ccc3", "online: list of rooms, row 2: 'Unknown' '-' room aaa1, but the row has no place for the ping"
$hl = "$root\work\selftest_host.log"; Set-Content $hl 'server: room listed as aaa0 on x', 'server: room listed as ccc3 on x, private'
$got = & { $script:FaLog = $rl; $script:pressed = 0; function Nav-Keys { $script:pressed++ }; $r = Fa-ToRoom (Fa-RoomOf $hl) 2 2; "$($r.Row) $($r.Name) $($r.Ping) pressed $script:pressed"; try { $null = Fa-ToRoom 'zzz9' 2 0.3 } catch { "$_" }; "$((Fa-RoomRows @(Get-Content $rl))[2].Ping)" }; Remove-Item $rl, $hl
Check 'a room is found in the list by its number on the server, not by its host''s name' (($got -join ' | ') -eq "1 Un'known 0 ms pressed 1 | room zzz9 is not on the list, which has: 0 Unknown bbb2, 1 Un'known ccc3, 2 Unknown aaa1 | -, but the row has no place for the ping") ($got -join ' | ')
# (which matches may run at once: the runner's keys, by the queue's own rule)
$rtText = Get-Content "$root\tools\run_tests.ps1" -Raw; $keyed = & { . ([scriptblock]::Create([regex]::Match($rtText, '(?s)\$script:needs = @\{.*?\r?\nfunction Match-Key[^\r\n]*').Value)); $out = @{}; foreach ($n in 'online', 'lan', 'samesave-lan', 'voice-link', 'by-address', 'ranked', 'private-room', 'messages', 'quick', 'mouse-match', 'coop-win', 'fuzz', 'cheats', 'link-teams', 'link-leaders', 'link-battle') { $out[$n] = Match-Key $n }; $out }
$beside = { param($a, $b) $busy = @{}; Hold-Keys $a $busy; Test-KeysFree $b $busy }
$queue = @("$root\..\top_twomatches\tools\test_queue.ps1", "$root\..\..\tools\test_queue.ps1" | Where-Object { (Test-Path $_) -and (Select-String -LiteralPath $_ -SimpleMatch 'function Test-KeysFree' -Quiet) }) | Select-Object -First 1
$may = if ($queue) { & { . $queue; foreach ($c in @('online', 'coop-win'), @('online', 'lan'), @('lan', 'ranked'), @('ranked', 'cheats'), @('mouse-match', 'lan'), @('lan', 'by-address'), @('voice-link', 'samesave-lan'), @('ranked', 'messages'), @('quick', 'online'), @('mouse-match', 'coop-win'), @('messages', 'private-room'), @('fuzz', 'cheats')) { & $beside $keyed[$c[0]] $keyed[$c[1]] }; & $beside $keyed['online'] 'acfa-match' } }
Check 'matches run beside each other, but not two on the test LAN, two for the ranked queue or the same build, one that enters any room, or an older branch''s' ("$may" -eq 'True True True True True False False False False False False False False') "$may ($queue)"
$ac4 = @(Select-String "$root\tools\*.ps1", "$root\tests\*.ps1" -Pattern "127\.0\.0\.[12]\b|10\.250\.0\.[12]\b|port=5003" | Where-Object { $_.Line -notmatch '^\s*#' -and $_.Path -notmatch 'fa_suite_selftest' -and $_.Filename -ne 'fa_link_types_test.ps1' -and $_.Line -notmatch '^\$noLan4 = ' })
# (the one with four copies on the test LAN needs all of its four addresses: it holds Armored Core 4's name for them too, so none of that game's runs beside it)
$four = @('link-teams', 'link-leaders', 'link-battle' | Where-Object { -not $queue -or -not $keyed[$_] -or (& { . $queue; & $beside $keyed[$_] 'ac4-lan' }) })
Check 'no test script of For Answer uses Armored Core 4''s addresses or port, but the one that keeps that game off the test LAN' ($ac4.Count -eq 0 -and -not $four.Count) ((@($four) + @($ac4 | ForEach-Object { "$($_.Filename):$($_.LineNumber)" })) -join ', ')
Check 'run_tests has no network lock (both games'' network tests may run at the same time)' (-not ((Get-Content "$root\tools\run_tests.ps1" -Raw) -match 'NetLock|ac_test_network\.lock'))
# --- pads never left holding a controller slot; only test copies of the game are ever closed ---
$kills = @(Select-String "$root\tools\*.ps1" -Pattern 'Get-Process (acfa|\$script:Game)[^|#]*\|\s*Stop-Process' | Where-Object { $_.Line -notmatch '^\s*#' })
Check 'no tool closes every copy of the game (only test copies, started with --acfa_test_pad)' ($kills.Count -eq 0) (($kills | ForEach-Object { "$($_.Filename):$($_.LineNumber)" }) -join ', ')
$nav = Get-Content "$root\tools\nav.ps1" -Raw
Check 'Nav-PadsStart gives its pads their owner (the watchdog), and refuses a pad with no slot (255)' ($nav -match "'-Owner', \`$PID" -and $nav -match '\$_ -lt \$\(if \(\$Real\) \{ 0 \} else \{ 10 \}\)')
Check 'Nav-PadConnect makes a private controller of its own, and hold_pad refuses a pad with no number' ($nav -match '(?s)function Nav-PadConnect.*?Nav-PadsStart 1 \| Out-Null' -and (Get-Content "$root\tools\hold_pad.ps1" -Raw) -match '\$slot -lt 0')
# (Windows lets any controller, a virtual one too, drive its own apps in front: found 2026-12-19, the presses moved about in Snipping Tool)
$makers = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -ne 'fa_suite_selftest.ps1' } | Select-String -Pattern 'CreateXbox360Controller|ViGEmClient' | Where-Object { $_.Line -notmatch '^\s*#' } | ForEach-Object { Split-Path $_.Path -Leaf } | Sort-Object -Unique)
$real = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -notin 'fa_suite_selftest.ps1', 'nav.ps1', 'pads.ps1', 'testpad.ps1' } | Select-String -Pattern 'Nav-PadsStart.*-Real|New-TestPad.*-Real|pads\.ps1.*-Real' | Where-Object { $_.Line -notmatch '^\s*#' } | ForEach-Object { Split-Path $_.Path -Leaf } | Sort-Object -Unique)
Check 'only the own-pad test puts a controller into Windows' (($makers -join ',') -eq 'testpad.ps1' -and ($real -join ',') -eq 'fa_own_pad_test.ps1') "made in: $($makers -join ', '); asked for by: $($real -join ', ')"
. "$root\tools\testpad.ps1"
$tp = New-TestPad; $tp2 = New-TestPad
$m = [IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting("Local\ac_test_pad_$($tp.Slot)"); $vw = $m.CreateViewAccessor(0, 64)
$tp.Button('a', $true); $tp.Button('LeftShoulder', $true); $tp.Axis('LeftThumbY', -32768); $tp.Axis('RightThumbX', 6000); $tp.Slider('RightTrigger', 255)
Check 'a private controller: two never share a number, and its memory says what is pressed (A, LB, stick down, right stick, RT)' ($tp.Slot -ge 10 -and $tp2.Slot -ge 10 -and $tp.Slot -ne $tp2.Slot -and $vw.ReadUInt16(8) -eq 0x1100 -and $vw.ReadByte(10) -eq 0 -and $vw.ReadByte(11) -eq 255 -and $vw.ReadInt16(12) -eq 0 -and $vw.ReadInt16(14) -eq -32768 -and $vw.ReadInt16(16) -eq 6000) "numbers $($tp.Slot), $($tp2.Slot); buttons $('{0:X4}' -f $vw.ReadUInt16(8))"
$tp.Disconnect(); $tp2.Disconnect()
Check 'and holds nothing once it is let go' ($vw.ReadUInt64(8) -eq 0 -and $vw.ReadUInt32(16) -eq 0)
$vw.Dispose(); $m.Dispose()
$rc = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tests\raise_clicked_check.ps1"); $rcCode = $LASTEXITCODE
Check 'a clicked window that a test window covers comes to the front, and nothing takes the focus (tests\raise_clicked_check.ps1)' ($rcCode -eq 0) (($rc | Where-Object { $_ -match '^FAIL' }) -join '; ')
$wd = "$root\work\pads_selftest_watchdog"; Remove-Item $wd -Recurse -Force -ErrorAction SilentlyContinue
$owner = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 60'
$pp = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pads.ps1`"", '-Count', '1', '-Dir', "`"$wd`"", '-Owner', "$($owner.Id)"
for ($i = 0; $i -lt 100 -and -not (Test-Path "$wd\slots.txt"); $i++) { Start-Sleep -Milliseconds 100 }
$up = Test-Path "$wd\slots.txt"
Start-Sleep -Seconds 2; $stillUp = -not $pp.HasExited
Stop-Process -Id $owner.Id -Force
$gone = $pp.WaitForExit(6000)
Check 'pads.ps1 watchdog: its pad stays while its owner runs, and quits by itself once the owner is gone (no copy listening)' ($up -and $stillUp -and $gone -and -not (Test-Path "$wd\slots.txt")) "up $up, still up $stillUp, gone $gone"
if (-not $pp.HasExited) { Stop-Process -Id $pp.Id -Force -ErrorAction SilentlyContinue }
Remove-Item $wd -Recurse -Force -ErrorAction SilentlyContinue
# (at most two virtual pads at a time for one game's tests: a stand-in that looks like two pads up in another folder, and a third asked for)
$fakeDir = "$root\work\pads_selftest_fake"; $capDir = "$root\work\pads_selftest_cap"
$base = [int](& powershell -NoProfile -ExecutionPolicy Bypass -Command ". '$root\tools\nav.ps1'; Nav-PadsInUse '$capDir'")   # (pads of this game up already, e.g. left by an earlier step)
$fake = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 30; #', "`"$root\tools\pads.ps1`"", '-Count', '2', '-Dir', "`"$fakeDir`"", '-Real'
Start-Sleep -Milliseconds 800
$env:NAV_PADS_DIR = $capDir
$said = & powershell -NoProfile -ExecutionPolicy Bypass -Command ". '$root\tools\nav.ps1'; try { Nav-PadsStart 1 -Real | Out-Null; 'started'; Nav-PadsStop } catch { 'refused: ' + `$_ }"
Remove-Item Env:NAV_PADS_DIR
Stop-Process -Id $fake.Id -Force -ErrorAction SilentlyContinue
Remove-Item $capDir -Recurse -Force -ErrorAction SilentlyContinue
Check 'a third real controller for one game is refused, private ones are not counted (two at a time: both games fit in the four controller slots)' ("$said" -match "refused: .*may use 2 virtual pads at a time: $($base + 2) are up already") "$said ($base up before the stand-in)"
# --- windows are placed once ---
$calls = @(Select-String "$root\tools\*.ps1" -Pattern '\bFa-PlaceTest\b' | Where-Object { $_.Line -notmatch '^\s*#|function Fa-PlaceTest' })
Check 'a test copy''s window is placed only when it is started: by Fa-LaunchTest, the two copies of fa_mp2 (A and B), and the menu suite''s after the game restarted itself' ($calls.Count -eq 3 -and @($calls | Where-Object { $_.Filename -eq 'fa_menu_suite.ps1' }).Count -eq 1 -and @($calls | Where-Object { $_.Filename -eq 'fa_nav.ps1' }).Count -eq 1 -and @($calls | Where-Object { $_.Filename -eq 'fa_mp2.ps1' }).Count -eq 1) (($calls | ForEach-Object { "$($_.Filename):$($_.LineNumber)" }) -join ', ')
$sb = @(Select-String "$root\tools\run_tests_status.ps1" -Pattern 'SetBounds|SetWindowPos|\.Location\s*=' | Where-Object { $_.Line -notmatch '^\s*#|Add_Shown|Add-Type' })   # (the Shown z-order step moves nothing)
Check 'the status window is placed once, before it is shown, and never moved (no placing in its timer)' ($sb.Count -eq 2 -and -not ((Get-Content "$root\tools\run_tests_status.ps1" -Raw) -match '(?s)Add_Tick\(\{[^}]*SetBounds')) (($sb | ForEach-Object { "$($_.LineNumber): $($_.Line.Trim())" }) -join ' | ')

# (every window in front from before it opens until a second after: it must never be this one. Another test's game may come to the front meanwhile)
$fronts = @()
$sw = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\run_tests_status.ps1`"", '-StatusFile', "`"$root\work\run_tests_selftest\status.txt`""
$h = [IntPtr]::Zero; for ($i = 0; $i -lt 200 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; $fronts += [Drv]::GetForegroundWindow(); $h = (Get-Process -Id $sw.Id).MainWindowHandle }
for ($i = 0; $i -lt 20; $i++) { Start-Sleep -Milliseconds 50; $fronts += [Drv]::GetForegroundWindow() }
Check 'the status window opens' ($h -ne [IntPtr]::Zero)
Check 'the status window does not take the focus' ($h -ne [IntPtr]::Zero -and $fronts -notcontains $h)
Check 'the status window can be clicked to the front (no WS_EX_NOACTIVATE)' (-not ((Get-Content "$root\tools\run_tests_status.ps1" -Raw) -match '0x08000000'))
Add-Type -AssemblyName System.Windows.Forms
$scr = [Windows.Forms.Screen]::FromHandle($h)
Check 'the status window is on the main screen, never on another' ($scr.Primary)
Stop-Process -Id $sw.Id -Force -ErrorAction SilentlyContinue

Remove-Item Env:RUN_TESTS_CHANGED -ErrorAction SilentlyContinue

# --- Short or Full, and the short suite (tests\menu_scope_selftest.ps1, the same in both games) ---
$ms = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tests\menu_scope_selftest.ps1")
$ms | Where-Object { $_ -match '^(ok|FAIL|  )' }
$script:checks += @($ms | Where-Object { $_ -match '^(ok|FAIL)' }).Count
$script:fails += @($ms | Where-Object { $_ -match '^FAIL' }).Count


# --- every test runs the game from the same fixed folders, so Windows' firewall asks about them once (tools\test_build.ps1, the same in both games) ---
$fb = "$(& { . "$root\tools\test_build.ps1"; Real-Path $root })\work\run_tests_selftest_builds"; Remove-Item $fb -Recurse -Force -ErrorAction SilentlyContinue
$wasLogs = $env:RUN_TESTS_LOGS; $wasFolders = $env:TEST_FOLDERS; Remove-Item Env:TEST_FOLDERS -ErrorAction SilentlyContinue; $env:TEST_GAMES_DIR = "$fb\games"; $env:RUN_TESTS_LOGS = "$fb\logs"
foreach ($n in 1..5) { New-Item -ItemType Directory -Force "$fb\branch$n" | Out-Null; Set-Content "$fb\branch$n\acfa.exe" "game of branch $n"; Set-Content "$fb\branch$n\rt.dll" 'the same library'; Set-Content "$fb\branch$n\acfa.pdb" 'symbols' }
# (a test of its own, in a program of its own, that uses a build until it is stopped)
$users = @{}
function Use-Build([int]$n) {
    $p = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$fb\use$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', "`". '$root\tools\test_build.ps1'; Test-Build '$fb\branch$n' 5; Start-Sleep 120`""
    $script:users[$n] = $p; $end = (Get-Date).AddSeconds(30); while (-not "$(Get-Content "$fb\use$n.txt" -ErrorAction SilentlyContinue)" -and -not $p.HasExited -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 100 }
    "$(Get-Content "$fb\use$n.txt" -ErrorAction SilentlyContinue)"
}
function End-Use([int]$n) { Stop-Process -Id $script:users[$n].Id -Force; $script:users[$n].WaitForExit() }
function In-Folder([int]$n) { "$(Get-Content "$fb\games\acfa\$n\acfa.exe" -ErrorAction SilentlyContinue)" }
$one = Use-Build 1
Check 'fixed folder: a build goes to the first one, the program and its library' ($one -eq "$fb\games\acfa\1" -and (In-Folder 1) -eq 'game of branch 1' -and ((Get-ChildItem $one | Sort-Object Name | ForEach-Object { $_.Name }) -join ' ') -eq 'acfa.exe in_use.lock rt.dll') $one
$two = Use-Build 2
Check 'fixed folder: another branch''s build at the same time gets the next one, and the first stays as it is' ($two -eq "$fb\games\acfa\2" -and (In-Folder 2) -eq 'game of branch 2' -and (In-Folder 1) -eq 'game of branch 1') $two
End-Use 1; $again = Use-Build 3
Check 'fixed folder: once the test is over, however it ended, a new build is run from the same place' ($again -eq $one -and (In-Folder 1) -eq 'game of branch 3') $again
. "$root\tools\test_build.ps1"
Check 'fixed folder: a test of the same build shares it, and one given a fixed folder keeps it' ((Test-Build "$fb\branch3") -eq $one -and (Test-Build $one) -eq $one)
$global:TestBuildsHeld[1].Lock.Dispose(); $global:TestBuildsHeld = $null
$null = Use-Build 4; $null = Use-Build 5; $new = "$fb\branch6"; New-Item -ItemType Directory -Force $new | Out-Null; Set-Content "$new\acfa.exe" 'game of branch 6'
$why = try { Test-Build $new 2 6>$null } catch { "$_" }
Check 'fixed folder: with all four in use a fifth build waits, then says so, and never runs another''s' ($why -match '^all four fixed folders .* were in use' -and ((1..4 | ForEach-Object { In-Folder $_ }) -join ',') -eq 'game of branch 3,game of branch 2,game of branch 4,game of branch 5') $why
# (the test master names the folders: 3 and 4 for the second of two matches)
foreach ($n in 2..5) { End-Use $n }
$env:TEST_FOLDERS = '3;4'; $c1 = Test-Build $new; $c2 = Test-Build $new -Copy 2; $why = try { Test-Build $new -Copy 3 } catch { "$_" }
Check 'fixed folder: the copies of the second match run from folders 3 and 4, each from its own, and there is none for a third' ($c1 -eq "$fb\games\acfa\3" -and $c2 -eq "$fb\games\acfa\4" -and (In-Folder 3) -eq 'game of branch 6' -and (In-Folder 4) -eq 'game of branch 6' -and $why -match 'asks for a folder for copy 3') "$c1, $c2, $why"
foreach ($l in @($global:TestBuildsHeld.Values)) { $l.Lock.Dispose() }; $global:TestBuildsHeld = $null; Remove-Item Env:TEST_FOLDERS; Remove-Item "$fb\games\acfa\3\acfa.exe", "$fb\games\acfa\4\acfa.exe"
# (a copy still running from a folder, whose test is gone: a harmless program under the game's name)
$ping = "$fb\ping"; New-Item -ItemType Directory -Force $ping | Out-Null; Copy-Item "$env:SystemRoot\System32\PING.EXE" "$ping\acfa.exe"
$at = Test-Build $ping; $global:TestBuildsHeld[1].Lock.Dispose(); $global:TestBuildsHeld = $null
$copy = Start-Process "$at\acfa.exe" -PassThru -WindowStyle Hidden -ArgumentList '-n', '60', '127.0.0.1'; Start-Sleep -Milliseconds 500; $up = -not $copy.HasExited
$next = Test-Build $new; Stop-Process -Id $copy.Id -Force -ErrorAction SilentlyContinue; $global:TestBuildsHeld[1].Lock.Dispose(); $global:TestBuildsHeld = $null
Check 'fixed folder: a copy still running from one keeps it from being written over' ($up -and $at -eq $one -and $next -eq $two) "running: $up, $at, $next"
Remove-Item Env:RUN_TESTS_LOGS
Check 'fixed folder: a copy started outside a test runs from where it was built' ((Test-Build $new) -eq $new)
Remove-Item Env:TEST_GAMES_DIR; if ($wasLogs) { $env:RUN_TESTS_LOGS = $wasLogs }; if ($wasFolders) { $env:TEST_FOLDERS = $wasFolders }
Remove-Item $fb -Recurse -Force -ErrorAction SilentlyContinue
# (and no test is left out: every script that starts the game, or names a build of it, asks for the fixed folder)
$notFixed = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -notin 'test_build.ps1', 'fa_suite_selftest.ps1', 'fuzz_build.ps1', 'stack_dump.ps1', 'boot_test.ps1', 'download_timing.ps1', 'stall_test.ps1' } | Where-Object {   # (the builder, a reader of symbols, and three run by hand)
    $l = @(Get-Content $_.FullName | Where-Object { $_ -notmatch '^\s*#' }); (@($l -match 'Start-Process.*(@launch|\$exe\b|\$script:Build)|out\\build\\[^"]*\\acfa\.exe').Count -and -not @($l -match '\bTest-Build ').Count) -or @(for ($i = 0; $i -lt $l.Count; $i++) { if ($l[$i] -match 'Start-Process.*"\$script:Build' -and -not (@($l[[math]::Max(0, $i - 3)..$i]) -match '\bTest-Build ')) { $i } }).Count } | ForEach-Object { $_.Name })
# (and it asks right before the start: the helpers, read in again, name the build's own folder again)
Check 'every test that starts the game runs it from the fixed folder' ($notFixed.Count -eq 0) "not in $($notFixed -join ', ')"
$branchNow = git -C $root rev-parse --abbrev-ref HEAD; $treesNow = @(git -C "$root\..\ac4_gh" worktree list --porcelain 2>$null); $atNow = [array]::IndexOf($treesNow, "branch refs/heads/$branchNow")
$otherBuild = "$(if ($atNow -ge 2) { $treesNow[$atNow - 2] -replace '^worktree ' } else { "$root\..\ac4_gh" })\tools\test_build.ps1"
Check 'test_build.ps1 is the same in both games' (-not (Test-Path $otherBuild) -or ((Get-Content $otherBuild -Raw) -replace "`r") -eq ((Get-Content "$root\tools\test_build.ps1" -Raw) -replace "`r")) $otherBuild

# --- muting: the helper of a test with two copies takes both and stays while they run (2026-12-14 to 20 it quit at once: two copies were never muted) ---
$muteFor = @(1..2 | ForEach-Object { Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-Command', 'Start-Sleep 60' })
& { . "$root\tools\nav.ps1"; Nav-Mute @($muteFor | ForEach-Object { $_.Id }) }
$muteRx = "mute\.ps1.*-Ids $($muteFor[0].Id),$($muteFor[1].Id)\b"
function Mute-Helper { @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" | Where-Object { $_.CommandLine -match $muteRx }).Count }
Start-Sleep -Seconds 4
$muteUp = Mute-Helper
$muteFor | Stop-Process -Force -ErrorAction SilentlyContinue
$muteEnd = (Get-Date).AddSeconds(10); while ((Mute-Helper) -and (Get-Date) -lt $muteEnd) { Start-Sleep -Milliseconds 300 }
Check 'the mute helper takes two copies and stays while they run' ($muteUp -eq 1) "$muteUp helpers running after 4 s"
Check 'and it ends once both are gone' ((Mute-Helper) -eq 0) 'it still runs'

# --- a leftover slots.txt is no controller (Nav-PadsAlive): pads ended by force leave it, and another test's pads get their number ---
$sp = Start-Process powershell -PassThru -Wait -WindowStyle Hidden -RedirectStandardOutput "$root\work\stale_pads.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', "`"`$env:NAV_PADS_DIR = '$root\work\pads_selftest_stale'; `$env:NAV_PAD = ''; `$env:NAV_PADS_OWNER = ''; New-Item -ItemType Directory -Force `$env:NAV_PADS_DIR | Out-Null; Set-Content `$env:NAV_PADS_DIR\slots.txt 98; . '$root\tools\nav.ps1'; `$script:Game = 'no_such_game'; `$was = Nav-PadsAlive; Nav-PadConnect; `$now = Nav-PadsAlive; `$n = Get-Content `$env:NAV_PADS_DIR\slots.txt; Nav-PadsStop; 'before ' + `$was + ', after ' + `$now + ', number ' + `$n`""
$said = "$(Get-Content "$root\work\stale_pads.txt" -ErrorAction SilentlyContinue)"; Remove-Item "$root\work\stale_pads.txt", "$root\work\pads_selftest_stale" -Recurse -Force -ErrorAction SilentlyContinue
Check 'a number left over from pads that are gone is not used: new pads are made' ($said -match 'before False, after True, number (?!98)[1-9]\d$') $said

# --- two copies never start in the same moment (Start-Turn, tools\test_build.ps1): four programs ask at once ---
$tf = "$root\work\selftest_turn"; Remove-Item $tf -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $tf | Out-Null
$ps = @(1..4 | ForEach-Object { Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$tf\$_.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-Command', "`". '$root\tools\test_build.ps1'; Start-Turn 500 '$tf\last'; [DateTime]::UtcNow.Ticks`"" })
foreach ($x in $ps) { [void]$x.WaitForExit(30000) }
$at = @(1..4 | ForEach-Object { [long]"$(Get-Content "$tf\$_.txt" -ErrorAction SilentlyContinue)" } | Sort-Object); Remove-Item $tf -Recurse -Force -ErrorAction SilentlyContinue
$gaps = @(1..3 | ForEach-Object { [int](($at[$_] - $at[$_ - 1]) / 10000) })
Check 'two copies never start in the same moment: four that ask at once get their turns half a second apart' ($at[0] -gt 0 -and -not @($gaps | Where-Object { $_ -lt 400 }).Count) "apart: $($gaps -join ', ') ms"
$noTurn = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -notmatch 'selftest' } | ForEach-Object {
    $l = @(Get-Content $_.FullName | Where-Object { $_ -notmatch '^\s*#' }); for ($i = 1; $i -lt $l.Count; $i++) { if ($l[$i] -match 'Start-Process (@launch|(-FilePath )?(\$exe\b|"\$(script:Build|run[AB])\\ac(4|fa)\.exe"))' -and $l[$i - 1] -notmatch '^\s*Start-Turn\b') { "$($_.Name): $($l[$i].Trim().Substring(0, 40))" } } })
Check 'and every start of the game by a test waits for its turn' (-not $noTurn.Count) ($noTurn -join ', ')

""
"$checks checks, $fails failed"
if ($checks -ne $Declared) { "this run made $checks checks, but the script declares $Declared (`$Declared at its top): set it right"; exit ($fails + 1000) }
exit $fails
