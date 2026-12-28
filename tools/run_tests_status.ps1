# The status window of tools\run_tests.ps1 (the same script in both games' repositories). It shows how far the run is:
#   - the test running, "test N of M", and a bar for the whole run
#   - inside the menu suite: the group, "case n of m" and the case's name, and a bar for the suite, read live from the suite's
#     own output (work\run_tests\menus.txt: "ok / FAIL / skip" lines, "[group]" lines) against the number of its cases
#     (the suite's -List, read once)
#   - passes and failures so far (tests, and the suite's cases)
#   - the time so far and about how long is left, as the test queue works it out (left.txt beside the status file: X360 decomp\tools\test_queue.ps1,
#     Get-TimeLeft): from the times of earlier runs, with what runs side by side and the other game's tests. "At least" when some tests have no
#     time yet, "not known yet" when none has
#   - every test's state and time
#   - what each game copy of this game is doing (up to four at once), a line for each
# It reads the files every second, opens on a screen other than the main one when there is one (the game windows are on the
# main one), and never takes the focus by itself: it opens without it, and comes to the front only when it is clicked. After the run it stays up 60 s,
# counting down, and then closes itself.
#
#   run_tests_status.ps1 -StatusFile <work\run_tests\status.txt> [-Title <text>] [-Suite <the menu suite .ps1>] [-SuiteArgs "-Short" | "-Only<TAB><regex>"] [-Game ac4|acfa] [-Row 0|1]
# With -Game it is placed once under the place that game's test window goes (see Get-Place), and never moved after.
#   ... -Once      no window: print what it would show, once (for the self-tests)
#   ... -RunPid n  the run's process: if it ends without "done" (the run was stopped), the window closes 60 s after that, counting down
param([Parameter(Mandatory)][string]$StatusFile, [string]$Title = 'Tests', [string]$Suite = '', [string]$SuiteArgs = '', [string]$Game = '', [int]$Row = 0, [switch]$Once, [int]$RunPid = 0)
$dir = Split-Path $StatusFile -Parent

# The number of cases of the menu suite: the indented lines of its -List (both games' suites list "[group]" and "    case").
. "$PSScriptRoot\test_counts.ps1"   # (Read-Totals, Read-Suite, Get-Counts: the same counting as tools\run_tests.ps1)
# What left.txt says, counted on from when it was written; $null when there is none (the run is only starting, or the queue does not tell).
function Read-Left {
    try { $l = Get-Content "$dir\left.txt" -Raw -ErrorAction Stop | ConvertFrom-Json; $ago = [math]::Max(0.0, ((Get-Date) - [datetime]::Parse($l.Time, [Globalization.CultureInfo]::InvariantCulture)).TotalMinutes) } catch { return $null }
    $tests = @{}; if ($l.Tests) { foreach ($x in $l.Tests.PSObject.Properties) { $tests[$x.Name] = if ($x.Value -lt 0) { -1 } else { [math]::Max(0.0, $x.Value - $ago) } } }
    @{ Minutes = $(if ($l.Minutes -lt 0) { -1 } else { [math]::Max(0.0, $l.Minutes - $ago) }); Unknown = @($l.Unknown | Where-Object { $_ }).Count; Tests = $tests }
}
function Say-Left($l) {
    if (-not $l -or $l.Minutes -lt 0) { return 'time left not known yet' }
    if ($l.Unknown) { return "at least $(Fmt $l.Minutes) left ($($l.Unknown) test$(if ($l.Unknown -ne 1) { 's' }) not timed yet)" }
    "about $(Fmt $l.Minutes) left"
}
$script:TableRow = '{0,-16} {1,-8} {2,-23} {3,-8}  {4}'
$script:TableHead = $script:TableRow -f 'TEST', 'STATUS', 'PASSED / FAILED / TOTAL', 'TIME', 'NOTE'
function Fmt([double]$min) { if ($min -lt 0) { return '?' }; $s = [int]($min * 60); '{0}:{1:00}' -f [math]::Floor($s / 60), ($s % 60) }

# Everything the window shows, from the files: returns @{ Lines; Whole (0..1000): the whole run; Part: the test running (0..1000,
# -2 running with no measure of its own: the bar moves without a value, -1 nothing running) }.
function Get-View {
    $st = @(Get-Content $StatusFile -ErrorAction SilentlyContinue)
    if ($st.Count -lt 4) { return @{ Lines = @('waiting for the run to start ...'); Whole = 0; Part = -1 } }
    $rows = @(); foreach ($l in $st[4..($st.Count - 1)]) { if ($l -match '^(\S+)\s+(\S+)\s*(\d+(?:\.\d+)? min)?\s*(.*)$') { $rows += @{ Name = $Matches[1]; State = $Matches[2]; Time = $Matches[3]; Why = $Matches[4] } } }
    $elapsed = 0.0; if ($st[2] -match 'elapsed (\d+):(\d+)') { $elapsed = [int]$Matches[1] + [int]$Matches[2] / 60 }
    $m = $rows.Count; $finished = @($rows | Where-Object { $_.State -in 'PASS', 'FAIL', 'SKIP' }).Count
    # (several tests may run at once, on up to four copies: the bar of the running test is the menu suite's when it is one of them, else the first's)
    $now = @($rows | Where-Object { $_.State -eq 'running' })
    $running = @(@($now | Where-Object { $_.Name -eq 'menus' }) + $now) | Select-Object -First 1
    # (what each copy is doing, copies.txt: "<spot><TAB><test><TAB><text>", from tools\run_tests.ps1; a match's two copies on one line)
    $copies = [ordered]@{}
    if ($now.Count) { foreach ($l in @(Get-Content "$dir\copies.txt" -Encoding UTF8 -ErrorAction SilentlyContinue)) { $p = $l -split "`t", 3; if ($p.Count -lt 3) { continue }; $k = if ($p[1] -eq 'menus') { $p[0] } else { $p[1] }; if ($copies.Contains($k)) { $copies[$k].At += " and $($p[0])" } else { $copies[$k] = @{ At = $p[0]; Test = $p[1]; Text = $p[2] } } } }
    $copies = @($copies.Values | ForEach-Object { "copy $($_.At): $($_.Test) $($_.Text)" })
    $left = Read-Left; $leftText = if ($st[1] -eq 'done') { 'finished' } else { Say-Left $left }
    $totals = Read-Totals $dir   # (counted before the run began: never changed during it)
    $lines = @(); $part = -1
    $n = $finished + $now.Count
    if ($st[1] -eq 'done') { $lines += "${Title}: finished, $m tests" }
    elseif ($running) { $lines += "${Title}: test $n of ${m}: $(@($now | ForEach-Object Name) -join ', ')" } else { $lines += "${Title}: $($st[1])" }
    if ($running -and $running.Name -eq 'menus') {
        $s = Read-Suite "$dir\menus.txt"
        $tot = if ($totals['menus']) { $totals['menus'].Total } else { 0 }
        $part = if ($tot) { [int](1000 * $s.Done / $tot) } else { 0 }
        $lines += "  group: $($s.Group)"
        $lines += "  case $($s.Done) of $(if ($tot) { $tot } else { '?' }) : $($s.Last)"
        $lines += "  cases ok $($s.Ok)   FAIL $($s.Fail)   skip $($s.Skip)"
    } elseif ($running) {
        $lines += "  $($st[1] -replace '^running \S+ ', '')"
    }
    $since = if ($st[1] -match '\((\d+(?:\.\d+)?) min\)') { [double]$Matches[1] } else { 0 }
    $p = @($rows | Where-Object State -eq 'PASS').Count; $f = @($rows | Where-Object State -eq 'FAIL').Count; $k = @($rows | Where-Object State -eq 'SKIP').Count
    $lines += "tests: passed $p   failed $f   skipped $k   of $m"
    $lines += "time: $(Fmt $elapsed) so far$(if ($st[1] -ne 'done') { ", $leftText" })"
    foreach ($c in $copies) { $lines += "  $c" }
    $lines += ''
    # The list's PASSED / FAILED / TOTAL: TOTAL as counted before the run (totals.txt, from each test itself; "?" if it was not), from
    # the start of the run to its end; PASSED and FAILED read from the test's output by its rule (tools\test_counts.ps1).
    foreach ($r in $rows) {
        $tt = $totals[$r.Name]
        if (-not $tt) { $r.Done = '0 / 0 / ?'; continue }
        if ($r.State -eq 'waiting') { $r.Done = "0 / 0 / $($tt.Total)"; continue }
        $c = Get-Counts $dir $r.Name $tt.Rule $r.State
        $r.Done = "$($c.Passed) / $($c.Failed) / $($tt.Total)"
    }
    # The bars: checks done of the checks counted before the run, never a guess from earlier runs' times (a test whose earlier run
    # took seconds showed 99% at once: 2026-12-17). A finished test counts as all of its total, a skipped one not at all; the test
    # running counts the results it has so far. The current bar is the running test's results of its own total (the menu suite's
    # above, the same way).
    $sumT = 0; $sumD = 0
    foreach ($r in $rows) {
        $tt = $totals[$r.Name]
        if (-not $tt -or $r.State -eq 'SKIP') { continue }
        $T = [int]$tt.Total; $sumT += $T
        if ($r.State -in 'PASS', 'FAIL') { $sumD += $T }
        elseif ($r.State -eq 'running' -and $r.Done -match '^(\d+) / (\d+) / ') {
            $d = [math]::Min($T, [int]$Matches[1] + [int]$Matches[2]); $sumD += $d
            if ($r.Name -ne 'menus') { $part = if ($T) { [int](1000 * $d / $T) } else { 0 } }
        }
    }
    # The rows shown: the tests together by their row (totals.txt: Core, Menus, Network code, Server, Multiplayer), in the run's order.
    # A row's TOTAL is its tests' totals added up (all counted before the run); its PASSED and FAILED theirs added up; its state:
    # running while any of its tests runs or some are still to come, FAIL once one failed and none is left, PASS when all passed (a
    # skipped one aside), SKIP when all were skipped, waiting before the first; its time their times added up; its note the failed
    # ones' notes, or the running one's.
    $shown = [Collections.Generic.List[object]]::new(); $byRow = @{}
    foreach ($r in $rows) {
        $rn = if ($totals[$r.Name]) { $totals[$r.Name].Row } else { $r.Name }
        if (-not $byRow.ContainsKey($rn)) { $byRow[$rn] = [Collections.Generic.List[object]]::new(); $shown.Add(@{ Name = $rn }) }
        $byRow[$rn].Add($r)
    }
    foreach ($g in $shown) {
        $mem = $byRow[$g.Name]; $states = @($mem | ForEach-Object State)
        $tp = 0; $tf = 0; $tt = 0; $known = $true
        foreach ($r in $mem) { if ($r.Done -match '^(\d+) / (\d+) / (\d+)$') { $tp += [int]$Matches[1]; $tf += [int]$Matches[2]; $tt += [int]$Matches[3] } else { $known = $false } }
        $g.Done = if ($known) { "$tp / $tf / $tt" } else { "$tp / $tf / ?" }
        $g.State = if ($states -contains 'running') { 'running' }
            elseif (@($states | Where-Object { $_ -eq 'waiting' }).Count -eq $states.Count) { 'waiting' }
            elseif ($states -contains 'waiting') { 'running' }
            elseif ($states -contains 'FAIL') { 'FAIL' }
            elseif (@($states | Where-Object { $_ -eq 'SKIP' }).Count -eq $states.Count) { 'SKIP' }
            else { 'PASS' }
        $mins = 0.0; foreach ($r in $mem) { if ($r.Time -match '^([\d.]+) min$') { $mins += [double]$Matches[1] } }
        $g.Time = if ($mins -gt 0) { "$([math]::Round($mins, 1)) min" } else { '' }
        $notes = @($mem | Where-Object { $_.State -eq 'FAIL' -and $_.Why } | ForEach-Object { "$($_.Name): $($_.Why)" })
        if (-not $notes.Count) { $notes = @($mem | Where-Object { $_.State -in 'running', 'SKIP' -and $_.Why } | ForEach-Object { "$($_.Name): $($_.Why)" }) }
        $g.Why = $notes -join '; '
    }
    $lines += $script:TableHead
    foreach ($r in $shown) { $lines += $script:TableRow -f $r.Name, $r.State, $r.Done, $r.Time, $r.Why }
    $whole = if ($sumT) { [int](1000 * [math]::Min(1.0, $sumD / $sumT)) } else { 0 }
    if ($st[1] -eq 'done') { $whole = 1000 }
    # The two bars' labels.
    $one = if ($running -and $left -and $left.Tests.ContainsKey($running.Name)) { $left.Tests[$running.Name] } else { -1 }
    $oneText = if ($one -ge 0) { "about $(Fmt $one) left" } elseif ($running.Name -eq 'menus') { 'time left not known yet' } else { "$(Fmt $since) so far, time left not known yet" }
    $allLabel = "ALL TESTS: test $n of $m - $([int]($whole / 10))% - $leftText"
    $curLabel = if (-not $running) { 'CURRENT: none' }
        elseif ($running.Name -eq 'menus') { "CURRENT: Menu suite - group '$($s.Group)' - case $($s.Done) of $(if ($tot) { $tot } else { '?' }) - $([int]($part / 10))% - $oneText" }
        elseif ($part -ge 0) { "CURRENT: $($running.Name) - $([int]($part / 10))% of its checks - $oneText" }
        else { "CURRENT: $($running.Name) - $(Fmt $since) so far (no total counted for it)" }
    $lines += "bar: $allLabel"; $lines += "bar: $curLabel"
    return @{ Lines = $lines; Whole = $whole; Part = $part; AllLabel = $allLabel; Copies = $copies; CurLabel = $curLabel; Rows = $shown; Head = $lines[0]
              Pass = $p; Fail = $f; Skip = $k; Count = $m; Time = "time: $(Fmt $elapsed) so far"; Cases = $(if ($s) { $s } else { $null }); Running = $running }
}



Add-Type -AssemblyName System.Windows.Forms, System.Drawing
if (-not ('QuietForm' -as [type])) {
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
public class QuietForm : System.Windows.Forms.Form {
    protected override bool ShowWithoutActivation { get { return true; } }   // (it opens without taking the focus; a click brings it to the front)
}
// A bar drawn by hand, so that it has its own colour and its percent written on it. Value -1: moving, with no value.
public class StatusBar : System.Windows.Forms.Panel {
    public int Value; public System.Drawing.Color Fill = System.Drawing.Color.DodgerBlue; int step;
    public StatusBar() { DoubleBuffered = true; }
    public void Tick() { step = (step + 12) % 1000; Invalidate(); }
    protected override void OnPaint(System.Windows.Forms.PaintEventArgs e) {
        var g = e.Graphics; int w = Width, h = Height;
        g.Clear(System.Drawing.Color.FromArgb(40, 40, 40));
        using (var b = new System.Drawing.SolidBrush(Fill)) {
            if (Value >= 0) g.FillRectangle(b, 0, 0, (int)((long)w * System.Math.Min(1000, Value) / 1000), h);
            else g.FillRectangle(b, (int)((long)w * step / 1000) - w / 6, 0, w / 6, h);
        }
        g.DrawRectangle(System.Drawing.Pens.Gray, 0, 0, w - 1, h - 1);
        string t = Value >= 0 ? (Value / 10) + "%" : "running";
        using (var f = new System.Drawing.Font("Segoe UI", 9, System.Drawing.FontStyle.Bold)) {
            var sz = g.MeasureString(t, f);
            g.DrawString(t, f, System.Drawing.Brushes.White, (w - sz.Width) / 2, (h - sz.Height) / 2);
        }
    }
}
"@
}
$f = New-Object QuietForm
$f.Text = $Title
$f.StartPosition = 'Manual'
$f.Size = New-Object Drawing.Size(780, 420)
# (the main screen only, never another screen. Row: Armored Core 4's window in the corner, For Answer's above it)
$area = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$f.Location = New-Object Drawing.Point(($area.Right - 780), ($area.Bottom - 420 * (1 + $Row)))
if (-not ('StatusWin' -as [type])) { Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class StatusWin { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; } [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r); }' }
# Where the window goes, once, when it opens, and never again (it does not follow anything): right of the test copies' row (two 1152x648
# copies, visible 0..1154 and 1154..2308, one copy in B's place), its visible left edge at 2308: Armored Core 4's row at the very top of the
# main screen, For Answer's right under it, from y 680 (tools\fa_nav.ps1, Fa-PlaceTest). The form's invisible left border, 7 px, is left of
# that, so the visible edges meet (the top has none). Without -Game: the main screen's bottom right corner (never another screen).
function Get-Place {
    $fallback = @(($area.Right - 780), ($area.Bottom - 420 * (1 + $Row)), 780, 420)
    if (-not $Game) { return $fallback }
    $main = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
    if ($Game -ne 'acfa') { return @(($main.X + 2308 - 7), $main.Y, 780, 420) }
    return @(($main.X + 2308 - 7), ($main.Y + 680), 780, 420)
}
if ($Once) { $v = Get-View; $v.Lines; "whole $($v.Whole)"; "part $($v.Part)"; "place $((Get-Place) -join ',')"; return }

# --- the look: light text on black; labels bold; the whole run's bar blue, the current test's teal; passes green, failures red
# (bold), skipped grey, the test running amber ---
$cBg = [Drawing.Color]::Black; $cText = [Drawing.Color]::White; $cPass = [Drawing.Color]::FromArgb(80, 220, 100); $cFail = [Drawing.Color]::FromArgb(255, 80, 80)
$cSkip = [Drawing.Color]::FromArgb(150, 150, 150); $cRun = [Drawing.Color]::FromArgb(255, 200, 40); $cWait = [Drawing.Color]::FromArgb(200, 200, 200)
$bold = New-Object Drawing.Font('Segoe UI', 10, [Drawing.FontStyle]::Bold); $mono = New-Object Drawing.Font('Consolas', 10); $monoBold = New-Object Drawing.Font('Consolas', 10, [Drawing.FontStyle]::Bold)
$f.BackColor = $cBg
function New-Label([int]$h, $font) { $x = New-Object Windows.Forms.Label; $x.Dock = 'Top'; $x.Height = $h; $x.ForeColor = $cText; $x.BackColor = $cBg; $x.Font = $font; $x.AutoEllipsis = $true; $x }
$head = New-Label 26 (New-Object Drawing.Font('Segoe UI', 12, [Drawing.FontStyle]::Bold))
$allLbl = New-Label 22 $bold
$allBar = New-Object StatusBar; $allBar.Dock = 'Top'; $allBar.Height = 22; $allBar.Fill = [Drawing.Color]::FromArgb(40, 110, 230)
$gap = New-Label 6 $bold
$curLbl = New-Label 22 $bold
$curBar = New-Object StatusBar; $curBar.Dock = 'Top'; $curBar.Height = 22; $curBar.Fill = [Drawing.Color]::FromArgb(0, 170, 170)
$box = New-Object Windows.Forms.RichTextBox
$box.Dock = 'Fill'; $box.ReadOnly = $true; $box.BorderStyle = 'None'; $box.BackColor = $cBg; $box.ForeColor = $cText; $box.Font = $mono; $box.TabStop = $false
$f.Controls.Add($box)
foreach ($c in @($curBar, $curLbl, $gap, $allBar, $allLbl, $head)) { $f.Controls.Add($c) }   # (docked to the top: the last added is the topmost)
function Add-Text([string]$t, $color, $font = $mono) { $box.SelectionStart = $box.TextLength; $box.SelectionColor = $color; $box.SelectionFont = $font; $box.AppendText($t) }
$script:last = ''
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 1000
$timer.Add_Tick({
    try {
        $v = Get-View
        # (after the run: 60 s from when the status file said "done", counting down, then the window closes itself)
        $stl = @(Get-Content $StatusFile -ErrorAction SilentlyContinue)
        if ($stl.Count -ge 2 -and $stl[1] -eq 'done') {
            $left = [math]::Ceiling(60 - ((Get-Date) - (Get-Item $StatusFile).LastWriteTime).TotalSeconds)
            if ($left -le 0) { $timer.Stop(); $f.Close(); return }
            $v.Head = "$($v.Head)   (this window closes in $left s)"
        } elseif ($RunPid -and -not (Get-Process -Id $RunPid -ErrorAction SilentlyContinue)) {
            # (the run was stopped: it never wrote "done". 60 s from when this window saw it gone, then it closes itself)
            if (-not $script:goneAt) { $script:goneAt = Get-Date }
            $left = [math]::Ceiling(60 - ((Get-Date) - $script:goneAt).TotalSeconds)
            if ($left -le 0) { $timer.Stop(); $f.Close(); return }
            $v.Head = "$($v.Head)   (the run was stopped; this window closes in $left s)"
        }
        $head.Text = $v.Head; $head.ForeColor = if ($v.Fail) { $cFail } elseif ($v.Head -match 'finished') { $cPass } else { $cText }
        $allLbl.Text = $v.AllLabel; $allBar.Value = $v.Whole; $allBar.Invalidate()
        $curLbl.Text = $v.CurLabel; $curLbl.ForeColor = if ($v.Running) { $cRun } else { $cText }
        $curBar.Visible = ($v.Part -ne -1); if ($v.Part -eq -2) { $curBar.Value = -1; $curBar.Tick() } else { $curBar.Value = [math]::Max(0, $v.Part); $curBar.Invalidate() }
        $key = ($v.Lines -join "`n")
        if ($key -ne $script:last) {
            $script:last = $key
            $box.Clear()
            Add-Text 'tests: ' $cText $monoBold; Add-Text "passed $($v.Pass)" $cPass $monoBold; Add-Text '   ' $cText
            Add-Text "failed $($v.Fail)" $(if ($v.Fail) { $cFail } else { $cText }) $monoBold; Add-Text '   ' $cText
            Add-Text "skipped $($v.Skip)" $cSkip $monoBold; Add-Text "   of $($v.Count)`n" $cText $monoBold
            if ($v.Cases) {
                Add-Text 'menu suite cases: ' $cText; Add-Text "ok $($v.Cases.Ok)" $cPass; Add-Text '   '  $cText
                Add-Text "FAIL $($v.Cases.Fail)" $(if ($v.Cases.Fail) { $cFail } else { $cText }) $(if ($v.Cases.Fail) { $monoBold } else { $mono }); Add-Text '   ' $cText
                Add-Text "skip $($v.Cases.Skip)`n" $cSkip
                if (-not $v.Copies.Count) { Add-Text "last case: $($v.Cases.Last)`n" $cWait }
            }
            foreach ($c in $v.Copies) { Add-Text "$(if ($c.Length -gt 96) { $c.Substring(0, 96) + '...' } else { $c })`n" $cRun }   # (one line for each copy, never wrapped)
            Add-Text "$($v.Time)`n`n" $cText
            Add-Text ($script:TableHead + "`n") $cText $monoBold
            foreach ($r in $v.Rows) {
                $c = switch ($r.State) { 'PASS' { $cPass } 'FAIL' { $cFail } 'SKIP' { $cSkip } 'running' { $cRun } default { $cWait } }
                $fn = if ($r.State -in 'FAIL', 'running') { $monoBold } else { $mono }
                # (PASSED / FAILED / TOTAL each in a colour of its own: passed green, failed red, total white; TIME and NOTE white; only the
                # name and the status in the state's colour)
                Add-Text ('{0,-16} {1,-8} ' -f $r.Name, $r.State) $c $fn
                $nums = "$($r.Done)" -split ' / '
                if ($nums.Count -eq 3) {
                    Add-Text $nums[0] $cPass $fn; Add-Text ' / ' $cText $mono; Add-Text $nums[1] $(if ([int]$nums[1]) { $cFail } else { $cText }) $fn; Add-Text ' / ' $cText $mono; Add-Text $nums[2] $cText $fn
                    Add-Text (' ' * [math]::Max(1, 24 - "$($r.Done)".Length)) $cText $mono
                } else { Add-Text ('{0,-23} ' -f $r.Done) $cText $mono }
                Add-Text (('{0,-8}  {1}' -f $r.Time, $r.Why) + "`n") $cText $mono   # (TIME and NOTE always white)
            }
        }
    } catch {}
})
$pl = Get-Place; $f.SetBounds($pl[0], $pl[1], $pl[2], $pl[3])   # (placed once, before it is shown)
# (in front of the other windows as it opens, without taking the focus: above all, then back among the ordinary windows)
if (-not ('StatusFront' -as [type])) { Add-Type -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);' -Name StatusFront -Namespace SF }
$f.Add_Shown({ [SF.StatusFront]::SetWindowPos($f.Handle, [IntPtr](-1), 0, 0, 0, 0, 0x13) | Out-Null; [SF.StatusFront]::SetWindowPos($f.Handle, [IntPtr](-2), 0, 0, 0, 0, 0x13) | Out-Null })
$timer.Start()
$anim = New-Object Windows.Forms.Timer; $anim.Interval = 80; $anim.Add_Tick({ if ($curBar.Value -lt 0) { $curBar.Tick() } }); $anim.Start()
[Windows.Forms.Application]::Run($f)
