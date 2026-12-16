# The reading pass (tools\run_tests.ps1 -Menus -MenuRead): it checks nothing, it measures. On every screen of
# tests\fa_menu_map.ps1: the D-pad goes up and down from the first row until the highlight comes back round (COCKPIT and
# CONTROL OPTIONS have a control there the map does not have), each value row goes left to its lowest value and right to its
# highest, and LB goes to the first page and RB to the last. Each "sweep" presses only until the game's log stops changing (or
# comes back to a value it had: it goes round) and says what it read ("read: right x7: ... (stops)"); the map and the
# extremes of tests\fa_menu_cases.ps1 are written from that. Pad only.
# SELL is left out: RB then LB there crashes the game (BUGS.md).
$map = @(& "$PSScriptRoot\fa_menu_map.ps1")
$focusRx = 'state: dialog [0-9A-F]+ focus'
foreach ($s in $map) {
    $cases = @()
    $ids = @($s.Rows | ForEach-Object { ($_ -split '\s+', 2)[0] })
    if ($ids.Count -gt 1) {
        $cases += @{ Name = 'read rows up'; Steps = "focus $($ids[0]); sweep up $($ids.Count + 4) $focusRx" }
        $cases += @{ Name = 'read rows down'; Steps = "focus $($ids[0]); sweep down $($ids.Count + 4) $focusRx" }
    }
    foreach ($v in @($s.ValueRows)) {
        if (-not $v) { continue }
        $p = $v -split '\s+', 2
        $cases += @{ Name = "read $($p[0]) lowest"; Steps = "focus $($p[0]); sweep left 60 $($p[1])" }
        $cases += @{ Name = "read $($p[0]) highest"; Steps = "sweep right 120 $($p[1])" }
        $cases += @{ Name = "read $($p[0]) back to its lowest"; Steps = "sweep left 120 $($p[1])" }
    }
    if ($s.Pages -and $s.Name -ne 'SELL') {
        $cases += @{ Name = 'read pages first'; Steps = "sweep lb 20 $($s.Pages)" }
        $cases += @{ Name = 'read pages last'; Steps = "sweep rb 40 $($s.Pages)" }
        $cases += @{ Name = 'read pages back to the first'; Steps = "sweep lb 40 $($s.Pages)" }
    }
    if (-not $cases.Count) { continue }
    @{ Input = 'Pad'; Name = "read: $($s.Name)"; Enter = "goto $($s.Name)"; Cases = $cases }
}

# The ways through that the player's-path cases are written from (it checks nothing; the log says what came up): ASSEMBLE's
# first slot opened with A, the next part taken, and B (the apply question); the first mission started from the mission menu
# and paused. The mission group is last: it leaves the game in the mission.
@{ Input = 'Pad'; Name = 'read path: a part changed and applied'; Enter = 'goto ASSEMBLE'; Leave = 'at ACSIS'   # (B there goes straight back to ACSIS)
  
   Cases = @(@{ Name = 'A on the first slot'; Steps = 'wait 1500; step a; wait 2000' }
             @{ Name = 'down to the next part'; Steps = 'step down; wait 1500' }
             @{ Name = 'A takes it'; Steps = 'step a; wait 2000' }
             @{ Name = 'B (the apply question?)'; Steps = 'step b; wait 2500' }) }
@{ Input = 'Pad'; Name = 'read path: a mission started'; Enter = 'goto MISSION'
   Cases = @(@{ Name = 'A on the first mission'; Steps = 'focus 02BC; step a; wait 2500' }
             @{ Name = 'A again'; Steps = 'step a; wait 4000' }
             @{ Name = 'A again (a briefing or a sortie screen)'; Steps = 'step a; wait 4000' }
             @{ Name = 'A once more'; Steps = 'step a; wait 6000' }
             @{ Name = 'START pauses'; Steps = 'step start; wait 3000' }) }
