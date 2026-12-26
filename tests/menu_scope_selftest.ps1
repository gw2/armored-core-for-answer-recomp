# Tests of tools\menu_scope.ps1 (the same file in both games' repositories), with no game: when tools\run_tests.ps1 -Menus
# plays the Short suite and when the Full one, and why; the record of Full runs; what this branch changes vs main (on a
# git repository made for the test); the short suite picked out of the cases file; and run_tests' -List, status window and
# results saying Short or Full. Starts no game, connects no pad, presses nothing. Run by the game's own self-tests too.
#
#   powershell -File tests\menu_scope_selftest.ps1        prints each check; the exit code is the number of failures
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\menu_scope.ps1"
$fa = Test-Path "$root\tests\fa_menu_cases.ps1"   # (For Answer's repository, else Armored Core 4's)
$fails = 0; $checks = 0
function Check([string]$name, [bool]$ok, [string]$why = '') {
    $script:checks++
    if ($ok) { "ok    $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" }
}
$ci = [Globalization.CultureInfo]::InvariantCulture
function D([string]$s) { [datetime]::ParseExact($s, 'yyyy-MM-dd HH:mm:ss', $ci) }
$now = D '2026-12-16 12:00:00'
$pat = @('acfa/src/*menu*', 'ac4/src/*menu*', 'tests/menu_cases.ps1', 'tools/menu_*.ps1')
$passed3 = @([pscustomobject]@{ When = (D '2026-12-13 10:00:00'); Result = 'PASS' })

# --- menu paths ---
Check 'a menu source file is a menu path' (Test-MenuPath 'acfa/src/acfa_mouse_menu.cpp' $pat)
Check 'back slashes count as forward ones' (Test-MenuPath 'ac4\src\ac4_menu_patch.h' $pat)
Check 'a test file named in the list is a menu path' (Test-MenuPath 'tests/menu_cases.ps1' $pat)
Check 'another file is not' (-not (Test-MenuPath 'acfa/src/acfa_net.cpp' $pat))
Check 'README is not' (-not (Test-MenuPath 'README.md' $pat))

# --- Short or Full ---
$r = Get-MenuScope -Changed @('README.md') -Patterns $pat -Runs $passed3 -Now $now
Check 'no menu change and a Full pass 3 days ago: Short' ($r.Scope -eq 'Short') $r.Why
Check 'Short says why (no menu change, the date of the last Full pass)' ($r.Why -match 'no menu file changed vs main' -and $r.Why -match '2026-12-13 10:00') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs $passed3 -Now $now
Check 'nothing changed at all: Short' ($r.Scope -eq 'Short') $r.Why
$r = Get-MenuScope -FullAsked -Changed @() -Patterns $pat -Runs $passed3 -Now $now
Check '-Full: Full, "asked for with -Full"' ($r.Scope -eq 'Full' -and $r.Why -match 'asked for with -Full') $r.Why
$r = Get-MenuScope -OtherInputs 'mouse' -Changed @() -Patterns $pat -Runs $passed3 -Now $now
Check 'the mouse groups asked for: Full, and it says so' ($r.Scope -eq 'Full' -and $r.Why -match 'the mouse groups are asked for') $r.Why
$r = Get-MenuScope -Changed @('README.md', 'acfa/src/acfa_mouse_menu.cpp') -Patterns $pat -Runs $passed3 -Now $now
Check 'a menu file changed: Full, naming the file' ($r.Scope -eq 'Full' -and $r.Why -match 'changes menu files vs main: acfa/src/acfa_mouse_menu\.cpp$') $r.Why
$r = Get-MenuScope -Changed @('tools/menu_a.ps1', 'tools/menu_b.ps1', 'tools/menu_c.ps1', 'tools/menu_d.ps1', 'tools/menu_e.ps1', 'tools/menu_f.ps1') -Patterns $pat -Runs $passed3 -Now $now
Check 'many menu files: the first four named and how many more' ($r.Why -match 'menu_d\.ps1 and 2 more') $r.Why
$r = Get-MenuScope -ChangeError 'no branch main to compare with' -Patterns $pat -Runs $passed3 -Now $now
Check 'no main to compare with: Full, and it says so' ($r.Scope -eq 'Full' -and $r.Why -match 'could not tell what this branch changes') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs @() -Now $now
Check 'no Full run recorded: Full, "no Full run has passed yet"' ($r.Scope -eq 'Full' -and $r.Why -eq 'no Full run has passed yet') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs @([pscustomobject]@{ When = (D '2026-12-15 10:00:00'); Result = 'FAIL' }) -Now $now
Check 'only a failed Full run: Full' ($r.Scope -eq 'Full' -and $r.Why -eq 'no Full run has passed yet') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs @([pscustomobject]@{ When = (D '2026-12-08 11:00:00'); Result = 'PASS' }, [pscustomobject]@{ When = (D '2026-12-15 10:00:00'); Result = 'FAIL' }) -Now $now
Check 'the last pass 8 days ago (a newer failure does not count): Full, with the date' ($r.Scope -eq 'Full' -and $r.Why -match 'passed was 8 days ago \(2026-12-08\)') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs @([pscustomobject]@{ When = (D '2026-12-09 12:00:00'); Result = 'PASS' }) -Now $now
Check 'a pass exactly 7 days ago still counts: Short' ($r.Scope -eq 'Short') $r.Why
$r = Get-MenuScope -Changed @() -Patterns $pat -Runs @([pscustomobject]@{ When = (D '2026-12-09 11:59:00'); Result = 'PASS' }) -Now $now
Check 'a minute more than 7 days: Full' ($r.Scope -eq 'Full') $r.Why
$r = Get-MenuScope -FullAsked -Changed @('ac4/src/ac4_mouse_menu.cpp') -Patterns $pat -Runs @() -Now $now
Check 'every reason that holds is named' ($r.Why -match 'asked for with -Full; this branch changes menu files.*; no Full run has passed yet') $r.Why

# --- the record of Full runs ---
$tmp = Join-Path $env:TEMP "menu_scope_selftest_$PID"
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $tmp | Out-Null
$rec = "$tmp\full_runs.txt"
Check 'no file: no runs' (@(Read-FullRuns $rec).Count -eq 0)
Add-FullRun $rec 'FAIL' 'abc1234' "a note`twith a tab" (D '2026-12-14 09:00:00')
Add-FullRun $rec 'PASS' 'def5678' 'second' (D '2026-12-15 09:30:00')
Add-Content $rec 'not a run'
$runs = @(Read-FullRuns $rec)
Check 'two runs read back, a line that is not a run left out' ($runs.Count -eq 2) "$($runs.Count)"
Check 'each with its date, result, commit and note' ($runs[1].When -eq (D '2026-12-15 09:30:00') -and $runs[1].Result -eq 'PASS' -and $runs[1].Commit -eq 'def5678' -and $runs[1].Note -eq 'second' -and $runs[0].Note -eq 'a note with a tab')
Check 'the record decides: a pass the day before is Short' ((Get-MenuScope -Changed @() -Patterns $pat -Runs $runs -Now $now).Scope -eq 'Short')

# --- what this branch changes vs main (a repository made for the test) ---
$g = "$tmp\repo"; New-Item -ItemType Directory -Force "$g\tools" | Out-Null
function G { & git -C $g -c user.name=selftest -c user.email=selftest@localhost -c commit.gpgsign=false @args 2>&1 | Out-Null }
G init -q -b main
Set-Content "$g\tools\menu_suite.ps1" 'a'; Set-Content "$g\README.md" 'a'
G add -A; G commit -q -m one
G checkout -q -b work
$c = Get-BranchChanges $g
Check 'a branch with no change: nothing changed' (-not $c.Error -and $c.Files.Count -eq 0) "$($c.Error) $($c.Files -join ',')"
Set-Content "$g\README.md" 'b'; G commit -q -am two
$c = Get-BranchChanges $g
Check 'a committed change is seen' ($c.Files -contains 'README.md' -and $c.Files.Count -eq 1) ($c.Files -join ',')
Set-Content "$g\tools\menu_suite.ps1" 'b'
$c = Get-BranchChanges $g
Check 'a change not committed is seen' ($c.Files -contains 'tools/menu_suite.ps1') ($c.Files -join ',')
Set-Content "$g\tools\menu_new.ps1" 'n'
$c = Get-BranchChanges $g
Check 'a new file is seen' ($c.Files -contains 'tools/menu_new.ps1') ($c.Files -join ',')
G checkout -q main; Set-Content "$g\other.txt" 'm'; G add other.txt; G commit -q -m main2; G checkout -q work
$c = Get-BranchChanges $g
Check 'a change made on main after the branch left it is not the branch''s' (-not ($c.Files -contains 'other.txt')) ($c.Files -join ',')
G branch -q -m main trunk
$c = Get-BranchChanges $g
Check 'no main: it says it cannot tell' ([bool]$c.Error -and $c.Files.Count -eq 0) $c.Error

# --- the short suite out of groups ---
$gs = @(
    @{ Name = 'whole'; Short = $true; Cases = @(@{ Name = 'a' }, @{ Name = 'b' }) }
    @{ Name = 'some'; Cases = @(@{ Name = 'a'; Short = $true }, @{ Name = 'b' }, @{ Name = 'c'; Short = $true }) }
    @{ Name = 'none'; Cases = @(@{ Name = 'a' }) }
    @{ Name = 'open'; ShortOpen = $true; Cases = @(@{ Name = 'a' }) }
    @{ Name = 'open with one'; ShortOpen = $true; Cases = @(@{ Name = 'a' }, @{ Name = 'b'; Short = $true }) }
)
$s = @(Select-ShortGroups $gs)
Check 'a group marked Short is kept whole' (($s | Where-Object Name -eq 'whole').Cases.Count -eq 2)
Check 'a group with Short cases keeps those only' ((@(($s | Where-Object Name -eq 'some').Cases | ForEach-Object Name) -join ',') -eq 'a,c')
Check 'a group with none is left out' (-not ($s | Where-Object Name -eq 'none'))
Check 'a ShortOpen group with none only opens and closes' ((@(($s | Where-Object Name -eq 'open').Cases | ForEach-Object Name) -join ',') -eq '(opens and closes)')
Check 'a ShortOpen group with Short cases keeps those' ((@(($s | Where-Object Name -eq 'open with one').Cases | ForEach-Object Name) -join ',') -eq 'b')
Check 'nothing is taken out of the groups given (the full suite)' ($gs[1].Cases.Count -eq 3 -and $gs[3].Cases.Count -eq 1)

# --- this game's cases file ---
if ($fa) {
    $groups = @(& "$root\tests\fa_menu_cases.ps1")
    $pad = @($groups | Where-Object Input -eq 'Pad')
    $short = @(Select-ShortGroups $pad)
    $nFull = @($pad | ForEach-Object { $_.Cases }).Count; $nShort = @($short | ForEach-Object { $_.Cases }).Count
    "  For Answer pad cases: Short $nShort in $($short.Count) groups, Full $nFull in $($pad.Count) groups (and $(@($groups | Where-Object Input -ne 'Pad' | ForEach-Object { $_.Cases }).Count) mouse / keyboard cases, Full only)"
    Check 'the short suite is smaller than the full one, and not empty' ($nShort -gt 0 -and $nShort -lt $nFull)
    # (a group that leaves the mission menu, the title menu and the ONLINE forms, starts the game again afterwards: the full suite's only)
    $leaves = @($pad | Where-Object { $_.Name -match 'leaves the mission menu' })
    # (a screen's group is named "pad: ..."; VOICE CHAT on NETWORK is a second group of a screen that has one)
    $lacks = @($pad | Where-Object { $_.Name -match '^pad: ' -and $_.Name -notmatch 'leaves the mission menu' -and $_.Name -notin @($short | ForEach-Object { $_.Name }) } | ForEach-Object { $_.Name })
    Check 'every screen of the map has its group in the short suite (it opens there by goto)' (-not $lacks.Count) ($lacks -join ', ')
    Check 'the groups that leave the mission menu (title menu, ONLINE forms) are Full only' ($leaves.Count -ge 1 -and -not @($short | Where-Object { $_.Name -match 'leaves the mission menu' }).Count) "$($leaves.Count) such groups"
    $map = @(& "$root\tests\fa_menu_map.ps1")
    foreach ($m in $map) {
        $gf = $pad | Where-Object Name -eq "pad: $($m.Name)"; $gsh = $short | Where-Object Name -eq "pad: $($m.Name)"
        $sn = @($gsh.Cases | ForEach-Object Name)
        $why = @()
        if ($m.Parent -and -not ($sn -match '^B closes it')) { $why += 'no B' }
        if (@($m.Rows).Count -gt 1) {
            if (-not ($sn -match 'the first row$')) { $why += 'no first row' }
            if (-not ($sn -match '^up on the first row goes round to .*, the last$')) { $why += 'no wrap up' }
            if (-not ($sn -match '^down on the last row goes round to .*, the first$')) { $why += 'no wrap down' }
            if (@($gf.Cases | Where-Object { $_.Name -match '^(up on the first|down on the last) row goes round' }).Count -ne 2) { $why += 'the full suite lacks the wraps' }
            $last = (@($m.Rows)[-1] -split '\s+')[0]
            if (-not ($gsh.Cases | Where-Object { $_.Name -match '^up on the first' -and $_.Focus -eq $last })) { $why += 'the wrap up does not check the last row' }
        }
        if ($m.Pages -and @($sn -match $(if ($fa) { '^(right turns|left turns)' } else { '^(RB|LB) turn' })).Count -ne 2) { $why += 'no page turn' }   # (For Answer turns pages with the D-pad's right / left, Armored Core 4 with RB / LB)
        if (@($m.ValueRows | Where-Object { $_ }).Count -and @($sn -match ': (right changes its value|left changes it back)$').Count -ne 2) { $why += 'not one value row' }
        Check "short: $($m.Name) (its ends, and one of each control it has)" (-not $why.Count) ($why -join ', ')
        if ($m.Ranges) {
            foreach ($id in $m.Ranges.Keys) {
                $lo, $hi, $how = $m.Ranges[$id] -split '\|'
                $ext = @($gsh.Cases | Where-Object { $_.Name -match "(left to its lowest \($([regex]::Escape($lo))\)|right to its highest \($([regex]::Escape($hi))\)|one more (left|right) $(if ($how -eq 'round') { 'goes round' } else { 'changes nothing' }))" -and $_.Focus -eq $id })
                Check "short: $($m.Name) $id at its lowest ($lo) and highest ($hi), and one step past each ($how)" ($ext.Count -eq 4) "$($ext.Count) cases"
            }
        }
    }
    . "$root\tools\fa_suite_rules.ps1"
    Check 'sweep and until are pad steps' ((Get-StepInput 'sweep left 60 state: x') -eq 'Pad' -and (Get-StepInput 'until right 9 x') -eq 'Pad')
    Check 'the mouse groups are untouched (42) and have no short set' (@($groups | Where-Object Input -eq 'Mouse').Count -eq 42 -and -not @(Select-ShortGroups @($groups | Where-Object Input -eq 'Mouse')).Count)
    $suiteArgs = ''; $suite = 'tools\\fa_menu_suite.ps1'
} else {
    $groups = @(& "$root\tests\menu_cases.ps1")
    $short = @(Select-ShortGroups $groups)
    $mouseRx = '^(go|hover|right|middle|x1|x2|wheel|lit)\b'   # (tools\menu_suite.ps1's Steps-UseMouse)
    function UsesMouse([string]$st) { [bool]($st -and ($st -split ';' | Where-Object { $_.Trim() -match $mouseRx })) }
    $nFull = @($groups | ForEach-Object { $_.Cases }).Count; $nShort = @($short | ForEach-Object { $_.Cases }).Count
    $padFull = @($groups | Where-Object { -not ((UsesMouse $_.Enter) -or (UsesMouse $_.Leave)) } | ForEach-Object { $skip = $false; foreach ($c in $_.Cases) { if ($c.HoverAll -or (UsesMouse $c.Steps) -or (UsesMouse $c.Open)) { $skip = $true }; if (-not $skip) { $c } } }).Count
    "  Armored Core 4 cases: Short $nShort in $($short.Count) groups; Full $nFull in $($groups.Count) groups, of which $padFull run without -Mouse"
    Check 'the short suite is smaller than the full one, and not empty' ($nShort -gt 0 -and $nShort -lt $padFull)
    $mouse = @($short | ForEach-Object { $g = $_; $_.Cases | Where-Object { $_.HoverAll -or (UsesMouse $_.Steps) -or (UsesMouse $_.Open) } | ForEach-Object { "$($g.Name) / $($_.Name)" } })
    Check 'no Short case uses the mouse (the default run has none)' (-not $mouse.Count) ($mouse -join '; ')
    Check 'no Short case follows a mouse case in the full group (the suite skips those without -Mouse)' (-not @($short | Where-Object { $g = $_; $full = $groups | Where-Object Name -eq $g.Name; $first = -1; for ($i = 0; $i -lt $full.Cases.Count; $i++) { $c = $full.Cases[$i]; if ($c.HoverAll -or (UsesMouse $c.Steps) -or (UsesMouse $c.Open)) { $first = $i; break } }; $first -ge 0 -and @($full.Cases[$first..($full.Cases.Count - 1)] | Where-Object { $_.Short }).Count }).Count)
    Check 'the two groups that start the game again (SPLIT-SCREEN, Title menu) are Full only' (-not @($short | Where-Object { $_.Name -match 'starts the game over' }).Count)
    foreach ($n in @('SYSTEM: SAVE GAME', 'SYSTEM: LOAD GAME', 'SYSTEM: DELETE GAME', 'SYSTEM: CONTROLLER CONFIGURATION', 'ACSIS menu: TUTORIAL', 'ACSIS assembly: tuning', 'ACSIS assembly', 'SCHEMATICS list')) {
        Check "short: $n is in it" ([bool]($short | Where-Object Name -eq $n))
    }
    foreach ($n in @('SYSTEM menu', 'SYSTEM: CONTROL OPTIONS', 'SYSTEM: GAME OPTIONS', 'SYSTEM: VIDEO OPTIONS', 'SYSTEM: REGULATIONS')) {
        $g = $short | Where-Object Name -eq "${n}: the D-pad round the rows"
        Check "short: $n, up round to the last row and down round to the first (by the state's focus)" ($g -and @($g.Cases | Where-Object { $_.Name -match 'goes round' -and $_.State.focus }).Count -eq 2)
    }
    foreach ($n in @('SYSTEM: CONTROL OPTIONS: lowest and highest values', 'SYSTEM: REGULATIONS: lowest and highest values')) {
        $g = $short | Where-Object Name -eq $n
        $ends = @($g.Cases | Where-Object { $_.Name -match ': (left to its lowest|right to its highest|one more (left|right) (goes round|changes nothing))' })
        Check "short: $n (each row's lowest and highest, one step past each, by the game's value line)" ($g -and $ends.Count -ge 4 -and $ends.Count % 4 -eq 0 -and -not @($g.Cases | Where-Object { $_.Steps -match '(^|;)\s*(go|hover|right|wheel)\b' }).Count) "$($ends.Count) cases"
    }
    $g = $short | Where-Object Name -eq 'ACSIS assembly: the first and last page'
    Check 'short: the assembly screen''s first and last page, and one past each' ($g -and @($g.Cases | Where-Object { $_.State.ContainsKey('garage_page') }).Count -eq 4)
    Check 'short: a page change (RB / LB), a question and its CANCEL, the Y view' ((@($short.Cases | ForEach-Object Name) -match '^pad (RB|LB)').Count -eq 2 -and (@($short.Cases | ForEach-Object Name) -match 'asks').Count -ge 2 -and (@($short.Cases | ForEach-Object Name) -match '^CANCEL').Count -ge 2 -and (@($short.Cases | ForEach-Object Name) -match '^pad Y').Count -eq 2)
    $suiteArgs = ''; $suite = 'tools\\menu_suite.ps1'
}

# --- run_tests: -List, the status window, a run ---
$rt = "$root\tools\run_tests.ps1"
$keep = @{ D = $env:RUN_TESTS_DIR; C = $env:RUN_TESTS_CHANGED; N = $env:RUN_TESTS_NOW }
$env:RUN_TESTS_DIR = "$tmp\rt"; New-Item -ItemType Directory -Force $env:RUN_TESTS_DIR | Out-Null
$env:RUN_TESTS_NOW = '2026-12-16 12:00:00'
function L([string[]]$a) { @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus @a -List) }
$env:RUN_TESTS_CHANGED = '-'
$l = L @()
Check 'run_tests -Menus with no Full run recorded: Full, the suite without -Short' ($l -contains 'menu suite: Full (no Full run has passed yet)' -and $l[0] -match "$suite $suiteArgs\s*$".Replace('  ', ' ')) ($l -join ' | ')
Add-FullRun "$tmp\rt\full_runs.txt" 'PASS' 'x' 'test' (D '2026-12-15 08:00:00')
$l = L @()
Check 'run_tests -Menus after a Full pass yesterday and no menu change: Short, the suite with -Short' (($l -match '^menu suite: Short \(no menu file changed vs main, and a Full run passed on 2026-12-15 08:00\)$').Count -eq 1 -and $l[0] -match "$suite.* -Short\s*$") ($l -join ' | ')
$l = L @('-Full')
Check 'run_tests -Menus -Full: Full' ($l -contains 'menu suite: Full (asked for with -Full)' -and $l[0] -notmatch '-Short') ($l -join ' | ')
$l = L @('-Mouse')
Check 'run_tests -Menus -Mouse: Full' (($l -match '^menu suite: Full \(the mouse groups are asked for').Count -eq 1 -and $l[0] -notmatch '-Short') ($l -join ' | ')
$env:RUN_TESTS_CHANGED = $(if ($fa) { 'README.md|acfa/src/acfa_port_menu.cpp' } else { 'README.md|tests/menu_cases.ps1' })
$l = L @()
Check 'run_tests -Menus on a branch that changes a menu file: Full, naming it' (($l -match "^menu suite: Full \(this branch changes menu files vs main: $(if ($fa) { 'acfa/src/acfa_port_menu\.cpp' } else { 'tests/menu_cases\.ps1' })\)$").Count -eq 1) ($l -join ' | ')
$l = L @('-MenuRead')
$readFile = if ($fa) { 'fa_menu_read.ps1' } else { 'menu_read.ps1' }
Check 'run_tests -Menus -MenuRead: the reading pass, given to the suite as its cases file, neither Short nor Full' ($l[0] -match "-CasesFile `"[^`"]*\\tests\\$([regex]::Escape($readFile))`"\s*$" -and $l[0] -notmatch '-Short' -and $l -contains 'menu suite: Picked (the reading pass (-MenuRead))') ($l -join ' | ')
$l = L @('-MenuOnly', 'goes round|the first row$')
Check 'run_tests -Menus -MenuOnly <regex>: the suite''s -Only, quoted, neither Short nor Full' ($l[0] -match '-Only "goes round\|the first row\$"\s*$' -and $l[0] -notmatch '-Short' -and ($l -match "^menu suite: Picked \(the cases matching 'goes round\|the first row\$' \(-MenuOnly\)\)$").Count -eq 1) ($l -join ' | ')
$l = L @('-MenuRead', '-Full')
Check 'a picked run is never Full, even with -Full' (-not ($l -match '^menu suite: Full')) ($l -join ' | ')
if ($fa) { Check 'the status window is given the picked cases too, and -Mouse / -Keyboard (tab-separated switches)' ((Get-Content $rt -Raw) -match '@\(\$script:suitePick\) \+ @\(if \(\$Mouse\) \{ ''-Mouse'' \}\) \+ @\(if \(\$Keyboard\) \{ ''-Keyboard'' \}\) -join "`t"') } else { Check 'the status window is given the picked cases too (tab-separated switches)' ((Get-Content $rt -Raw) -match '\$script:suitePick -join "`t"') }
$rf = @(& "$root\tests\$readFile")
Check "the reading pass ($readFile) has groups, and none uses the mouse or a real key" ($rf.Count -gt 5 -and -not @($rf | ForEach-Object { $_.Enter; $_.Cases | ForEach-Object { $_.Steps } } | Where-Object { $_ -split ';' | Where-Object { $_.Trim() -match '^(go|hover|right|middle|x1|x2|wheel|lit|click|drag|side|kb:)\b' } }).Count)
Check 'the reading pass presses only until the game stops changing (every press is in a sweep; no fixed run of presses)' (-not @($rf | ForEach-Object { $_.Cases | ForEach-Object { $_.Steps } } | Where-Object { ($_ -split ';' | Where-Object { $_.Trim() -match '^(step |pad:)' }).Count -gt 1 }).Count)
Check 'the reading pass presses nothing with A, but in the walks of the player''s paths ("read path:")' (-not @($rf | Where-Object { $_.Name -notmatch '^read path' } | ForEach-Object { $_.Cases | ForEach-Object { $_.Steps } } | Where-Object { $_ -match 'step a\b|pad:space|sweep a\b|sweep:space' }).Count)
$env:RUN_TESTS_CHANGED = 'README.md'
$l = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Tunnel -List)
Check 'no menu suite in the run: nothing about Short or Full' (-not ($l -match '^menu suite')) ($l -join ' | ')
$own = @(Get-ChildItem "$root\tools\*.ps1", "$root\tests\*.ps1" | Where-Object { $_.Name -match 'menu|suite|nav|goto|seq' } | ForEach-Object { ($_.FullName.Substring($root.Length + 1)) -replace '\\', '/' })
$rtText = Get-Content $rt -Raw
$pathsLine = [regex]::Match($rtText, '\$menuPaths = @\(([^\r\n]*)\)').Groups[1].Value
$listed = @([regex]::Matches($pathsLine, "'([^']+)'") | ForEach-Object { $_.Groups[1].Value })
Check 'run_tests names its menu paths' ($listed.Count -ge 4) $pathsLine
Check 'the menu suite, its cases and these rules are menu paths' ((Test-MenuPath $suite.Replace('\\', '/') $listed) -and (Test-MenuPath $(if ($fa) { 'tests/fa_menu_cases.ps1' } else { 'tests/menu_cases.ps1' }) $listed) -and (Test-MenuPath 'tools/menu_scope.ps1' $listed))
Check 'the game''s menu code is a menu path' (Test-MenuPath $(if ($fa) { 'acfa/src/acfa_mouse_menu.cpp' } else { 'ac4/src/ac4_mouse_menu.cpp' }) $listed)
"  menu paths: $($listed -join ', ')"
Check 'the status window is given -Short for the short suite (its case count)' ($rtText -match [regex]::Escape("elseif (`$script:menuScope.Scope -eq 'Short') { `$script:suitePick = @('-Short')"))
# (the menu suite's total is counted before the run, by run_tests, from the suite's own list of the cases it will play: Short,
# picked, Full; tools\run_tests.ps1 -Totals prints what a run counts)
$suiteFile = "$root\$($suite.Replace('/', '\'))"
function Listed([string[]]$a) { @(& powershell -NoProfile -ExecutionPolicy Bypass -File $suiteFile -List @a | Where-Object { $_ -match '^\s{4}\S' }).Count }
function Counted([string[]]$a) { $l = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -ShowTotals @a | Where-Object { $_ -match '^menus\s+(\d+)\s*$' }); if ($l.Count) { [int]($l[0] -replace '^menus\s+', '') } else { -1 } }
$n = Listed @('-Short'); $c = Counted @('-Short')
Check 'the short suite''s total is its list''s count, counted before the run' ($c -eq $n -and $n -gt 0) "counted $c, listed $n"
$pick = $(if ($fa) { 'VIDEO' } else { '^(SCHEMATICS list|SYSTEM: GAME OPTIONS)$' })
$n = Listed @('-Only', $pick); $c = Counted @('-MenuOnly', $pick)
Check 'the picked cases'' total (a pick with spaces and |) is the list''s count, counted before the run' ($c -eq $n -and $n -gt 0) "counted $c, listed $n"
$n = Listed @(); $c = Counted @('-Full')
Check 'the full suite''s total is its list''s count, counted before the run' ($c -eq $n -and $n -gt 0) "counted $c, listed $n"
if ($fa) {   # (a mouse run's total: the suite's list WITH -Mouse, never the pad list; 2026-12-17 the window counted the pad list for a mouse run)
    $n = Listed @('-Mouse', '-Only', 'VIDEO'); $c = Counted @('-Mouse', '-MenuOnly', 'VIDEO')
    Check 'a mouse run''s total is the mouse list''s count, counted before the run' ($c -eq $n -and $n -gt 0) "counted $c, listed $n"
}
if ($fa) {
    # (a run with a stand-in for the game: the status file, the results and the record say Short or Full and why)
    $env:RUN_TESTS_FAKE_GAME = '1'
    Remove-Item "$tmp\rt\full_runs.txt" -ErrorAction SilentlyContinue
    $env:RUN_TESTS_CHANGED = 'acfa/src/acfa_port_menu.cpp'
    & powershell -NoProfile -ExecutionPolicy Bypass -File $rt -Menus -NoWindow | Out-Null
    $res = @(Get-Content "$tmp\rt\results.txt" -ErrorAction SilentlyContinue)
    Check 'a Full run: its row says Full and why' (($res -match '^menus\s+PASS.*Full suite \(this branch changes menu files vs main: acfa/src/acfa_port_menu\.cpp; no Full run has passed yet\)').Count -eq 1) ($res -join ' | ')
    Check 'a Full run: the results say which suite' (($res -match '^menu suite: Full \(').Count -eq 1) ($res -join ' | ')
    $runs = @(Read-FullRuns "$tmp\rt\full_runs.txt")
    Check 'a Full run is recorded with its date and result' ($runs.Count -eq 1 -and $runs[0].Result -eq 'PASS' -and ((Get-Date) - $runs[0].When).TotalMinutes -lt 10) "$($runs.Count) $($runs[0].Result)"
    $env:RUN_TESTS_CHANGED = '-'; Remove-Item Env:RUN_TESTS_NOW
    $job = Start-Process powershell -PassThru -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$rt`"", '-Menus', '-NoWindow'
    $st = ''; for ($i = 0; $i -lt 40 -and $st -notmatch 'Short:'; $i++) { Start-Sleep -Milliseconds 250; $st = (Get-Content "$tmp\rt\status.txt" -ErrorAction SilentlyContinue) -join "`n" }
    $job.WaitForExit(60000) | Out-Null
    Check 'the next run is Short, and its status says so while it runs' ($st -match '(?m)^menus\s+\S+.*Short: no menu file changed vs main') $st
    $res = @(Get-Content "$tmp\rt\results.txt" -ErrorAction SilentlyContinue)
    Check 'a Short run: its row and the results say Short' (($res -match '^menus\s+PASS.*Short suite \(').Count -eq 1 -and ($res -match '^menu suite: Short \(').Count -eq 1) ($res -join ' | ')
    Check 'a Short run is not recorded as a Full run' (@(Read-FullRuns "$tmp\rt\full_runs.txt").Count -eq 1)
    Remove-Item Env:RUN_TESTS_FAKE_GAME -ErrorAction SilentlyContinue
}
foreach ($k in @(@('RUN_TESTS_DIR', 'D'), @('RUN_TESTS_CHANGED', 'C'), @('RUN_TESTS_NOW', 'N'))) { if ($keep[$k[1]]) { Set-Item "Env:$($k[0])" $keep[$k[1]] } else { Remove-Item "Env:$($k[0])" -ErrorAction SilentlyContinue } }
Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue

""
"$checks checks, $fails failed"
exit $fails
