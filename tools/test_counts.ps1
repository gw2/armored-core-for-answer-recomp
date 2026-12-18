# The tests' counts, the same file in both games (dot-sourced by tools\run_tests.ps1 and tools\run_tests_status.ps1):
#   - each test's TOTAL is counted before the run starts, from the test itself (its count mode, or the menu suite's list), and written
#     to <run folder>\totals.txt; it never changes during the run;
#   - its PASSED and FAILED are read from its output as it runs, by the rule written beside its total;
#   - a test whose results do not come to exactly its total fails (tools\run_tests.ps1), so a total that is wrong can not pass unseen.
# totals.txt, one test a line: "<name><TAB><total><TAB><rule><TAB><row>" (row: the status window's row that shows it with others:
# Core, Menus, Network code, Server, Multiplayer; its total is the sum of its tests'); rules:
#   suite     the menu suite's cases (menus.txt: Read-Suite below)
#   lines     one result a line: "ok" / "PASS" passed, "FAIL" / "FAILED" failed (from <name>.txt and <name>.txt.err)
#   unittest  Python's "Ran n tests" and "FAILED (failures=a, errors=b)" at its end
#   state     one result: the test's own PASS or FAIL
function Read-Totals([string]$folder) {
    $t = @{}
    foreach ($l in @(Get-Content "$folder\totals.txt" -ErrorAction SilentlyContinue)) { $p = $l -split "`t"; if ($p.Count -ge 3) { $t[$p[0]] = @{ Total = [int]$p[1]; Rule = $p[2]; Row = $(if ($p.Count -ge 4 -and $p[3]) { $p[3] } else { $p[0] }) } } }
    return $t
}
function Write-Totals([string]$folder, $totals) {
    $lines = foreach ($k in $totals.Keys) { "$k`t$($totals[$k].Total)`t$($totals[$k].Rule)`t$($totals[$k].Row)" }
    Set-Content "$folder\totals.txt" $lines -Encoding UTF8
}

# What the suite's output says so far: the group, the cases done, ok / FAIL / skip, the last case. Both games' suites write it (the same
# file in both games):
#   - Armored Core 4 "[group]" lines then "    ok  case"; For Answer "ok    [group] case". With two copies (menu_suite -Copies 2) a
#     line ends in "(copy n)": each copy's lines belong to the group that copy is on.
#   - A group played a second time (Armored Core 4 "[group]  (second try)") counts once, its last try.
#   - Lines that are not cases of the list: Armored Core 4's "(could not enter the screen)"; For Answer's "(enter)", "(leave)",
#     "(input rule)", "(group)" and a case's "(afterwards)". A failure of one counts as a failure, never as a case done; a case whose
#     "(afterwards)" failed is a failed case. So the cases done never outgrow the list's total.
function Read-Suite([string]$file) {
    $r = @{ Group = ''; Done = 0; Ok = 0; Fail = 0; Skip = 0; Last = ''; Groups = [Collections.Generic.List[object]]::new() }
    $byName = @{}; $cur = @{}; $lastOk = @{}
    $new = { param($name, $copy) @{ Name = $name; Ok = 0; Fail = 0; Skip = 0; Other = 0; Copy = $copy } }
    foreach ($l in @(Get-Content $file -ErrorAction SilentlyContinue)) {
        $copy = '1'; if ($l -match '\s+\(copy (\d)\)\s*$') { $copy = $Matches[1]; $l = $l -replace '\s+\(copy \d\)\s*$', '' }
        if ($l -match '^\[(.+?)\](\s+\(second try\))?\s*$') {                                                   # (Armored Core 4: "[group]")
            $name = $Matches[1]; $r.Group = $name
            if (-not $byName.ContainsKey($name)) { $byName[$name] = & $new $name $copy; $r.Groups.Add($byName[$name]) }
            elseif ($Matches[2]) { $g = $byName[$name]; $g.Ok = 0; $g.Fail = 0; $g.Skip = 0; $g.Other = 0 }
            $cur[$copy] = $byName[$name]; $lastOk[$copy] = $false; continue
        }
        # (KNOWN: a case that fails with a bug that is written down in the cases; the suite does not count it against the run, but it
        # did not pass: it is one of the FAILED, and one of the cases done)
        if ($l -match '^\s*(ok|FAIL|skip|KNOWN)\s+(?:\[([^\]]+)\]\s+)?(.*?)\s*$' -and $l -notmatch '^\s*FAIL\s+\[Boot\]|^ok\s+\[Boot\]') {
            $kind = $Matches[1]; $last = $Matches[3]
            if ($Matches[2]) {                                                                                     # (For Answer: "ok    [group] case")
                $name = $Matches[2]; $r.Group = $name
                if (-not $byName.ContainsKey($name)) { $byName[$name] = & $new $name $copy; $r.Groups.Add($byName[$name]) }
                $cur[$copy] = $byName[$name]
            }
            if (-not $cur[$copy]) { $byName[''] = & $new '' $copy; $r.Groups.Add($byName['']); $cur[$copy] = $byName[''] }
            $g = $cur[$copy]
            $what = $last -replace '\s+:\s.*$', ''
            if ($what -match '^\(could not enter the screen\)' -or $what -match '\((enter|leave|input rule|group|afterwards)\)$') {   # (not a case)
                if ($kind -eq 'FAIL') {
                    if ($what -match '\(afterwards\)$') { if ($lastOk[$copy]) { $g.Ok--; $g.Fail++ } }
                    else { $g.Other++ }
                }
                $lastOk[$copy] = $false; continue
            }
            $lastOk[$copy] = ($kind -eq 'ok')
            $r.Last = $what; if ($r.Last.Length -gt 72) { $r.Last = $r.Last.Substring(0, 72) + '...' }
            switch ($kind) { 'ok' { $g.Ok++ } 'FAIL' { $g.Fail++ } 'KNOWN' { $g.Fail++ } 'skip' { $g.Skip++ } }
        }
    }
    foreach ($g in $r.Groups) { $r.Ok += $g.Ok; $r.Fail += $g.Fail + $g.Other; $r.Skip += $g.Skip; $r.Done += $g.Ok + $g.Fail + $g.Skip }
    return $r
}
# A test's own counts, from its output (work\run_tests\<test>.txt and .txt.err): "n checks, m failed"; Python's "Ran n tests" with
# "FAILED (failures=a, errors=b)"; or its "ok" / "PASS" and "FAIL" lines. @(passed, failed, total), or $null when it gives none.
# A test's PASSED and FAILED so far, by its rule: @{ Passed; Failed; Done } (Done: the results so far, never more than its total
# when the total is right). $state: the test's row state (PASS / FAIL / ...), for the "state" rule.
function Get-Counts([string]$folder, [string]$name, [string]$rule, [string]$state) {
    $out = @{ Passed = 0; Failed = 0; Done = 0 }
    if ($rule -eq 'suite') { $s = Read-Suite "$folder\menus.txt"; $out.Passed = $s.Ok; $out.Failed = $s.Fail; $out.Done = $s.Done; return $out }
    if ($rule -eq 'state') { if ($state -eq 'PASS') { $out.Passed = 1 } elseif ($state -eq 'FAIL') { $out.Failed = 1 }; $out.Done = $out.Passed + $out.Failed; return $out }
    $t = (@(Get-Content "$folder\$name.txt" -ErrorAction SilentlyContinue) + @(Get-Content "$folder\$name.txt.err" -ErrorAction SilentlyContinue)) -join "`n"
    if ($rule -eq 'unittest') {
        if ($t -match 'Ran (\d+) tests?') { $n = [int]$Matches[1]; $f = 0; foreach ($m in [regex]::Matches($t, '(?:failures|errors)=(\d+)')) { $f += [int]$m.Groups[1].Value }; $out.Passed = $n - $f; $out.Failed = $f }
    } else {
        $out.Passed = [regex]::Matches($t, '(?m)^\s*(ok|PASS)\b').Count
        $out.Failed = [regex]::Matches($t, '(?m)^\s*(FAIL|FAILED)\b').Count
    }
    $out.Done = $out.Passed + $out.Failed
    return $out
}
