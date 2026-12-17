# The status window of tools\run_tests.ps1 (the same script in both games' repositories). It shows how far the run is:
#   - the test running, "test N of M", and a bar for the whole run
#   - inside the menu suite: the group, "case n of m" and the case's name, and a bar for the suite, read live from the suite's
#     own output (work\run_tests\menus.txt: "ok / FAIL / skip" lines, "[group]" lines) against the number of its cases
#     (the suite's -List, read once)
#   - passes and failures so far (tests, and the suite's cases)
#   - the time so far and about how long is left: the suite from its pace so far, the other tests from their times in earlier
#     runs (work\run_tests\times.txt, written by run_tests.ps1)
#   - every test's state and time
# It reads the files every second, opens on a screen other than the main one when there is one (the game windows are on the
# main one), and is never made the active window (also not when it is clicked). After the run it stays up 60 s,
# counting down, and then closes itself.
#
#   run_tests_status.ps1 -StatusFile <work\run_tests\status.txt> [-Title <text>] [-Suite <the menu suite .ps1>] [-SuiteArgs "-Short" | "-Only<TAB><regex>"] [-Game ac4|acfa] [-Row 0|1]
# With -Game it is placed once under the place that game's test window goes (see Get-Place), and never moved after.
#   ... -Once      no window: print what it would show, once (for the self-tests)
#   ... -RunPid n  the run's process: if it ends without "done" (the run was stopped), the window closes 60 s after that, counting down
param([Parameter(Mandatory)][string]$StatusFile, [string]$Title = 'Tests', [string]$Suite = '', [string]$SuiteArgs = '', [string]$Game = '', [int]$Row = 0, [switch]$Once, [int]$RunPid = 0)
$dir = Split-Path $StatusFile -Parent

# The number of cases of the menu suite: the indented lines of its -List (both games' suites list "[group]" and "    case").
$script:caseTotal = 0
function Count-Cases {
    if (-not $Suite -or -not (Test-Path $Suite)) { return 0 }
    $l = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $Suite -List @($SuiteArgs -split "`t" | Where-Object { $_ }) 2>$null)   # (SuiteArgs: the suite's own switches, separated by tabs: -Short, or -Only <regex>, -CasesFile <file>)
    return @($l | Where-Object { $_ -match '^\s{4}\S' }).Count
}
# What the suite's output says so far: the group, the cases done, ok / FAIL / skip, the last case, and each group's own ok / FAIL / skip
# (Groups, in the order they began; a group's second try starts its counts again). With two copies (menu_suite -Copies 2) every line
# ends in "(copy n)": each copy's lines belong to the group that copy is on.
function Read-Suite([string]$file) {
    $r = @{ Group = ''; Done = 0; Ok = 0; Fail = 0; Skip = 0; Last = ''; Groups = [Collections.Generic.List[object]]::new() }
    $byName = @{}; $cur = @{}
    foreach ($l in @(Get-Content $file -ErrorAction SilentlyContinue)) {
        $copy = '1'; if ($l -match '\s+\(copy (\d)\)\s*$') { $copy = $Matches[1]; $l = $l -replace '\s+\(copy \d\)\s*$', '' }
        if ($l -match '^\[(.+?)\](\s+\(second try\))?\s*$') {                                                   # (Armored Core 4: "[group]")
            $name = $Matches[1]; $r.Group = $name
            if (-not $byName.ContainsKey($name)) { $g = @{ Name = $name; Ok = 0; Fail = 0; Skip = 0; Copy = $copy }; $byName[$name] = $g; $r.Groups.Add($g) }
            elseif ($Matches[2]) { $g = $byName[$name]; $g.Ok = 0; $g.Fail = 0; $g.Skip = 0 }
            $cur[$copy] = $byName[$name]; continue
        }
        if ($l -match '^\s*(ok|FAIL|skip)\s+(?:\[([^\]]+)\]\s+)?(.*?)\s*$' -and $l -notmatch '^\s*FAIL\s+\[Boot\]|^ok\s+\[Boot\]') {
            $kind = $Matches[1]; $last = $Matches[3]
            if ($Matches[2]) {                                                                                     # (For Answer: "ok    [group] case")
                $name = $Matches[2]; $r.Group = $name
                if (-not $byName.ContainsKey($name)) { $byName[$name] = @{ Name = $name; Ok = 0; Fail = 0; Skip = 0; Copy = $copy }; $r.Groups.Add($byName[$name]) }
                $cur[$copy] = $byName[$name]
            }
            $r.Done++; $r.Last = ($last -replace '\s+:\s.*$', ''); if ($r.Last.Length -gt 72) { $r.Last = $r.Last.Substring(0, 72) + '...' }
            switch ($kind) { 'ok' { $r.Ok++ } 'FAIL' { $r.Fail++ } 'skip' { $r.Skip++ } }
            if ($cur[$copy]) { switch ($kind) { 'ok' { $cur[$copy].Ok++ } 'FAIL' { $cur[$copy].Fail++ } 'skip' { $cur[$copy].Skip++ } } }
        }
    }
    return $r
}
# A test's own counts, from its output (work\run_tests\<test>.txt and .txt.err): "n checks, m failed"; Python's "Ran n tests" with
# "FAILED (failures=a, errors=b)"; or its "ok" / "PASS" and "FAIL" lines. @(passed, failed, total), or $null when it gives none.
function Read-Counts([string]$name) {
    $t = (@(Get-Content "$dir\$name.txt" -ErrorAction SilentlyContinue) + @(Get-Content "$dir\$name.txt.err" -ErrorAction SilentlyContinue)) -join "`n"
    if (-not $t) { return $null }
    $c = [regex]::Matches($t, '(\d+) checks, (\d+) failed')
    if ($c.Count) { $n = [int]$c[$c.Count - 1].Groups[1].Value; $f = [int]$c[$c.Count - 1].Groups[2].Value; return @(($n - $f), $f, $n) }
    if ($t -match 'Ran (\d+) tests?') {
        $n = [int]$Matches[1]; $f = 0
        foreach ($m in [regex]::Matches($t, '(?:failures|errors)=(\d+)')) { $f += [int]$m.Groups[1].Value }
        return @(($n - $f), $f, $n)
    }
    $p = [regex]::Matches($t, '(?m)^\s*(ok|PASS)\b').Count; $f = [regex]::Matches($t, '(?m)^\s*FAIL\b').Count
    if ($p + $f) { return @($p, $f, ($p + $f)) }
    return $null
}
function Read-Times { $t = @{}; foreach ($l in @(Get-Content "$dir\times.txt" -ErrorAction SilentlyContinue)) { $p = $l -split '\s+'; if ($p.Count -ge 2) { $t[$p[0]] = [double]$p[1] } }; $t }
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
    $running = @($rows | Where-Object { $_.State -eq 'running' }) | Select-Object -First 1
    $times = Read-Times
    $lines = @(); $part = -1; $frac = 0.0; $left = 0.0; $known = $true
    $n = if ($running) { [array]::IndexOf(@($rows | ForEach-Object Name), $running.Name) + 1 } else { $finished }
    if ($st[1] -eq 'done') { $lines += "${Title}: finished, $m tests" }
    elseif ($running) { $lines += "${Title}: test $n of ${m}: $($running.Name)" } else { $lines += "${Title}: $($st[1])" }
    if ($running -and $running.Name -eq 'menus') {
        if (-not $script:caseTotal) { $script:caseTotal = Count-Cases }
        $s = Read-Suite "$dir\menus.txt"
        $tot = [math]::Max($script:caseTotal, $s.Done)
        $part = if ($tot) { [int](1000 * $s.Done / $tot) } else { 0 }
        $frac = if ($tot) { $s.Done / $tot } else { 0 }
        $lines += "  group: $($s.Group)"
        $lines += "  case $($s.Done) of $(if ($tot) { $tot } else { '?' }) : $($s.Last)"
        $lines += "  cases ok $($s.Ok)   FAIL $($s.Fail)   skip $($s.Skip)"
        $since = if ($st[1] -match '\((\d+(?:\.\d+)?) min\)') { [double]$Matches[1] } else { 0 }
        if ($s.Done -gt 3 -and $tot) { $left += $since / $s.Done * ($tot - $s.Done) } elseif ($times['menus']) { $left += [math]::Max(0, $times['menus'] - $since) } else { $known = $false }
    } elseif ($running) {
        $lines += "  $($st[1] -replace '^running \S+ ', '')"
        $since = if ($st[1] -match '\((\d+(?:\.\d+)?) min\)') { [double]$Matches[1] } else { 0 }
        if ($times[$running.Name]) { $frac = [math]::Min(0.99, $since / $times[$running.Name]); $part = [int](1000 * $frac); $left += [math]::Max(0, $times[$running.Name] - $since) } else { $known = $false; $part = -2 }
    }
    foreach ($r in $rows | Where-Object { $_.State -eq 'waiting' }) { if ($times[$r.Name]) { $left += $times[$r.Name] } else { $known = $false } }
    $p = @($rows | Where-Object State -eq 'PASS').Count; $f = @($rows | Where-Object State -eq 'FAIL').Count; $k = @($rows | Where-Object State -eq 'SKIP').Count
    $lines += "tests: passed $p   failed $f   skipped $k   of $m"
    $lines += "time: $(Fmt $elapsed) so far$(if ($st[1] -ne 'done') { ", about $(Fmt $left)$(if (-not $known) { '+' }) left" })"
    $lines += ''
    # The list's PASSED / FAILED / TOTAL: the menu suite its cases (live), a test that counts its own checks those (live too), any
    # other test 1 / 0 / 1 or 0 / 1 / 1 once it has finished; a test not begun yet "-".
    $ms = $null
    foreach ($r in $rows) {
        if ($r.State -eq 'waiting') { $r.Done = '-'; continue }
        if ($r.Name -eq 'menus') {
            if (-not $script:caseTotal) { $script:caseTotal = Count-Cases }
            $ms = Read-Suite "$dir\menus.txt"; $r.Done = "$($ms.Ok) / $($ms.Fail) / $([math]::Max($script:caseTotal, $ms.Done))"
            continue
        }
        $cnt = Read-Counts $r.Name
        $r.Done = if ($cnt) { "$($cnt[0]) / $($cnt[1]) / $($cnt[2])" } elseif ($r.State -eq 'PASS') { '1 / 0 / 1' } elseif ($r.State -eq 'FAIL') { '0 / 1 / 1' } else { '0 / 0 / 1' }
    }
    $lines += $script:TableHead
    foreach ($r in $rows) { $lines += $script:TableRow -f $r.Name, $r.State, $r.Done, $r.Time, $r.Why }
    $whole = if ($m) { [int](1000 * [math]::Min(1.0, ($finished + $frac) / $m)) } else { 0 }
    if ($st[1] -eq 'done') { $whole = 1000 }
    # The two bars' labels.
    $leftText = if ($st[1] -eq 'done') { 'finished' } else { "about $(Fmt $left)$(if (-not $known) { '+' }) left" }
    $allLabel = "ALL TESTS: test $n of $m - $([int]($whole / 10))% - $leftText"
    $curLabel = if (-not $running) { 'CURRENT: none' }
        elseif ($running.Name -eq 'menus') { "CURRENT: Menu suite - group '$($s.Group)' - case $($s.Done) of $(if ($tot) { $tot } else { '?' }) - $([int]($part / 10))% - $(if ($s.Done -gt 3 -and $tot) { "about $(Fmt ($since / $s.Done * ($tot - $s.Done))) left" } else { 'time left not known yet' })" }
        elseif ($part -ge 0) { "CURRENT: $($running.Name) - $([int]($part / 10))% - about $(Fmt ([math]::Max(0, $times[$running.Name] - $since))) left" }
        else { "CURRENT: $($running.Name) - $(Fmt $since) so far (no earlier time to measure it by)" }
    $lines += "bar: $allLabel"; $lines += "bar: $curLabel"
    return @{ Lines = $lines; Whole = $whole; Part = $part; AllLabel = $allLabel; CurLabel = $curLabel; Rows = $rows; Head = $lines[0]
              Pass = $p; Fail = $f; Skip = $k; Count = $m; Time = "time: $(Fmt $elapsed) so far"; Cases = $(if ($s) { $s } else { $null }); Running = $running }
}



Add-Type -AssemblyName System.Windows.Forms, System.Drawing
if (-not ('QuietForm' -as [type])) {
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @"
public class QuietForm : System.Windows.Forms.Form {
    protected override bool ShowWithoutActivation { get { return true; } }
    protected override System.Windows.Forms.CreateParams CreateParams {
        get { var p = base.CreateParams; p.ExStyle |= 0x08000000; return p; }   // WS_EX_NOACTIVATE: clicks do not take the focus either
    }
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
                Add-Text "last case: $($v.Cases.Last)`n" $cWait
            }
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
$timer.Start()
$anim = New-Object Windows.Forms.Timer; $anim.Interval = 80; $anim.Add_Tick({ if ($curBar.Value -lt 0) { $curBar.Tick() } }); $anim.Start()
[Windows.Forms.Application]::Run($f)
