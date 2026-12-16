# Short or Full: which menu suite a run plays (dot-sourced by tools\run_tests.ps1 and by the menu suite; the same file in
# both games' repositories; tested with no game by the self-tests).
#
# The menu suite has two sizes:
#   Short   only the cases marked Short in the cases file (and the groups marked Short or ShortOpen): every screen opens
#           and closes, its first and last rows, one of each kind of control, the main paths. The default of -Menus.
#   Full    every case.
# tools\run_tests.ps1 plays Full when any of these holds, and says which (status window, output and results.txt):
#   - it is asked for (-Full)
#   - the mouse or keyboard groups are asked for (-Mouse, -Keyboard): they have no short set
#   - this branch changes menu code or menu test files compared with main (the paths are each game's $menuPaths in
#     tools\run_tests.ps1); uncommitted and new files count too
#   - it cannot tell what this branch changes (no main to compare with)
#   - no Full run has passed in the last 7 days (each Full run's date and result: work\run_tests\full_runs.txt)
# Otherwise Short.

# Is a repository path (forward or back slashes) one of the patterns (wildcards, forward slashes)?
function Test-MenuPath([string]$Path, [string[]]$Patterns) {
    $p = ($Path -replace '\\', '/').Trim()
    foreach ($x in $Patterns) { if ($x -and $p -like $x) { return $true } }
    return $false
}

# What this branch changes compared with main: files changed since the branch left main (committed or not) and new files
# git does not ignore. @{ Files; Error } (Error: why it could not tell).
function Get-BranchChanges([string]$Root, [string]$Main = 'main') {
    $base = ''
    foreach ($m in @($Main, "origin/$Main")) {
        $b = & git -C $Root merge-base $m HEAD 2>$null
        if ($LASTEXITCODE -eq 0 -and $b) { $base = "$b".Trim(); break }
    }
    if (-not $base) { return @{ Files = @(); Error = "no branch $Main to compare with" } }
    $changed = @(& git -C $Root diff --name-only $base 2>$null)
    if ($LASTEXITCODE -ne 0) { return @{ Files = @(); Error = 'git diff failed' } }
    $new = @(& git -C $Root ls-files --others --exclude-standard 2>$null)
    return @{ Files = @(@($changed) + @($new) | Where-Object { $_ } | Sort-Object -Unique); Error = '' }
}

# The Full runs recorded so far: one line each, "<yyyy-MM-dd HH:mm:ss><TAB><PASS|FAIL><TAB><commit><TAB><note>".
function Read-FullRuns([string]$File) {
    foreach ($l in @(Get-Content $File -ErrorAction SilentlyContinue)) {
        $q = $l -split "`t"
        if ($q.Count -lt 2) { continue }
        $when = [datetime]::MinValue
        if (-not [datetime]::TryParseExact($q[0], 'yyyy-MM-dd HH:mm:ss', [Globalization.CultureInfo]::InvariantCulture, 'None', [ref]$when)) { continue }
        [pscustomobject]@{ When = $when; Result = $q[1]; Commit = $(if ($q.Count -gt 2) { $q[2] }); Note = $(if ($q.Count -gt 3) { $q[3] }) }
    }
}
function Add-FullRun([string]$File, [string]$Result, [string]$Commit = '', [string]$Note = '', [datetime]$When = (Get-Date)) {
    Add-Content $File ("{0}`t{1}`t{2}`t{3}" -f $When.ToString('yyyy-MM-dd HH:mm:ss', [Globalization.CultureInfo]::InvariantCulture), $Result, $Commit, ($Note -replace '[\t\r\n]', ' '))
}

# Short or Full, and why: @{ Scope = 'Short' | 'Full'; Why = '...' }. Every reason for Full that holds is named.
#   -FullAsked      -Full was given          -OtherInputs   'mouse', 'keyboard' or 'mouse and keyboard' when those groups are asked for
#   -Changed        the branch's changed files (Get-BranchChanges)   -ChangeError  why they are not known
#   -Patterns       the menu paths            -Runs  Read-FullRuns    -Now, -Days  the time and the 7 days
function Get-MenuScope([switch]$FullAsked, [string]$OtherInputs = '', [string[]]$Changed = @(), [string]$ChangeError = '',
                       [string[]]$Patterns = @(), $Runs = @(), [datetime]$Now = (Get-Date), [int]$Days = 7) {
    $why = @()
    if ($FullAsked) { $why += 'asked for with -Full' }
    if ($OtherInputs) { $why += "the $OtherInputs groups are asked for (they have no short set)" }
    if ($ChangeError) { $why += "could not tell what this branch changes ($ChangeError)" }
    else {
        $menu = @($Changed | Where-Object { Test-MenuPath $_ $Patterns })
        if ($menu.Count) { $why += "this branch changes menu files vs main: $((@($menu | Select-Object -First 4)) -join ', ')$(if ($menu.Count -gt 4) { " and $($menu.Count - 4) more" })" }
    }
    $passed = @($Runs | Where-Object { $_.Result -eq 'PASS' } | Sort-Object When)
    $last = if ($passed.Count) { $passed[-1] } else { $null }
    $fresh = $last -and ($Now - $last.When).TotalDays -le $Days
    if (-not $last) { $why += 'no Full run has passed yet' }
    elseif (-not $fresh) { $why += "the last Full run that passed was $([math]::Floor(($Now - $last.When).TotalDays)) days ago ($($last.When.ToString('yyyy-MM-dd')))" }
    if ($why.Count) { return @{ Scope = 'Full'; Why = ($why -join '; ') } }
    return @{ Scope = 'Short'; Why = "no menu file changed vs main, and a Full run passed on $($last.When.ToString('yyyy-MM-dd HH:mm'))" }
}

# The short suite out of the groups: a group marked Short whole; a group marked ShortOpen with its Short cases, or with one
# case "(opens and closes)" (it enters and leaves, and nothing else) when none is marked; any other group with its Short cases
# only. A group with none is left out. Nothing in the cases file is changed.
function Select-ShortGroups($Groups) {
    foreach ($g in @($Groups)) {
        if (-not $g) { continue }
        if ($g.Short) { $g; continue }
        $c = @($g.Cases | Where-Object { $_.Short })
        if (-not $c.Count -and $g.ShortOpen) { $c = @(@{ Name = '(opens and closes)'; Steps = 'wait 100'; Short = $true }) }
        if ($c.Count) { $h = $g.Clone(); $h.Cases = $c; $h }
    }
}
