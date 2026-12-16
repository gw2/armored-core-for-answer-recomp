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
# main one), and is never made the active window (also not when it is clicked). It stays up after the run, until it is closed.
#
#   run_tests_status.ps1 -StatusFile <work\run_tests\status.txt> [-Title <text>] [-Suite <the menu suite .ps1>] [-Game ac4|acfa] [-Row 0|1]
# With -Game it sits right under that game's test windows (those started with their own pad), at its own size, and follows
# them as they come and go; where there is no room under them, or no such window, on the other screen (-Row: which place there).
#   ... -Once      no window: print what it would show, once (for the self-tests)
param([Parameter(Mandatory)][string]$StatusFile, [string]$Title = 'Tests', [string]$Suite = '', [string]$Game = '', [int]$Row = 0, [switch]$Once)
$dir = Split-Path $StatusFile -Parent

# The number of cases of the menu suite: the indented lines of its -List (both games' suites list "[group]" and "    case").
$script:caseTotal = 0
function Count-Cases {
    if (-not $Suite -or -not (Test-Path $Suite)) { return 0 }
    $l = @(& powershell -NoProfile -ExecutionPolicy Bypass -File $Suite -List 2>$null)
    return @($l | Where-Object { $_ -match '^\s{4}\S' }).Count
}
# What the suite's output says so far: the group, the cases done, ok / FAIL / skip, the last case.
function Read-Suite([string]$file) {
    $r = @{ Group = ''; Done = 0; Ok = 0; Fail = 0; Skip = 0; Last = '' }
    foreach ($l in @(Get-Content $file -ErrorAction SilentlyContinue)) {
        if ($l -match '^\[(.+)\]\s*$') { $r.Group = $Matches[1]; continue }                                       # (Armored Core 4: "[group]")
        if ($l -match '^\s*(ok|FAIL|skip)\s+(?:\[([^\]]+)\]\s+)?(.*?)\s*$' -and $l -notmatch '^\s*FAIL\s+\[Boot\]|^ok\s+\[Boot\]') {
            if ($Matches[2]) { $r.Group = $Matches[2] }                                                           # (For Answer: "ok    [group] case")
            $r.Done++; $r.Last = ($Matches[3] -replace '\s+:\s.*$', ''); if ($r.Last.Length -gt 72) { $r.Last = $r.Last.Substring(0, 72) + '...' }
            switch ($Matches[1]) { 'ok' { $r.Ok++ } 'FAIL' { $r.Fail++ } 'skip' { $r.Skip++ } }
        }
    }
    return $r
}
function Read-Times { $t = @{}; foreach ($l in @(Get-Content "$dir\times.txt" -ErrorAction SilentlyContinue)) { $p = $l -split '\s+'; if ($p.Count -ge 2) { $t[$p[0]] = [double]$p[1] } }; $t }
$script:TableRow = '{0,-16} {1,-8} {2,-13} {3,8}  {4}'
$script:TableHead = $script:TableRow -f 'TEST', 'STATUS', 'DONE / TOTAL', 'TIME', 'NOTE'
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
    # The list's DONE / TOTAL: the menu suite its cases (live), any other test 0 / 1 until it has finished, then 1 / 1.
    foreach ($r in $rows) {
        if ($r.Name -eq 'menus' -and $r.State -ne 'waiting') {
            if (-not $script:caseTotal) { $script:caseTotal = Count-Cases }
            $ms = Read-Suite "$dir\menus.txt"; $r.Done = "$($ms.Done) / $([math]::Max($script:caseTotal, $ms.Done))"
        } else { $r.Done = if ($r.State -in 'PASS', 'FAIL') { '1 / 1' } else { '0 / 1' } }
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

if ($Once) { $v = Get-View; $v.Lines; "whole $($v.Whole)"; "part $($v.Part)"; return }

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
$other = @([Windows.Forms.Screen]::AllScreens | Where-Object { -not $_.Primary })
$area = if ($other.Count) { $other[0].WorkingArea } else { [Windows.Forms.Screen]::PrimaryScreen.WorkingArea }
# (Row: Armored Core 4's window in the corner, For Answer's under it)
$f.Location = if ($other.Count) { New-Object Drawing.Point($area.X, ($area.Y + $Row * 430)) } else { New-Object Drawing.Point(($area.Right - 780), ($area.Bottom - 420 * (1 + $Row))) }
if (-not ('StatusWin' -as [type])) { Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class StatusWin { [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; } [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r); }' }
# Where the window goes: right under the lowest of the game's test windows, 780 wide, down to the bottom of that screen's
# usable area (no scroll bar). With no game window open (between tests) it stays where the game window was last seen, or,
# before any was seen, where that game's test window goes: Armored Core 4's in the left half of the main screen, For Answer's
# in the right half. Only if that screen has no room left (under 200 pixels) does it go to the other screen. @(x, y, w, h).
$script:testPids = @{}
$script:lastUnder = $null
$placeFile = "$dir\status_place_$Game.txt"
if (Test-Path $placeFile) { $q = (Get-Content $placeFile -ErrorAction SilentlyContinue) -split ','; if ($q.Count -eq 2) { $script:lastUnder = @([int]$q[0], [int]$q[1]) } }
function Get-Place {
    $fallback = if ($other.Count) { @($area.X, ($area.Y + $Row * 430), 780, 420) } else { @(($area.Right - 780), ($area.Bottom - 420 * (1 + $Row)), 780, 420) }
    if (-not $Game) { return $fallback }
    $wins = @()
    foreach ($p in @(Get-Process $Game -ErrorAction SilentlyContinue)) {
        if (-not $script:testPids.ContainsKey($p.Id)) { $script:testPids[$p.Id] = ((Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)").CommandLine -match '_test_pad=\d') }
        if ($script:testPids[$p.Id] -and $p.MainWindowHandle -ne [IntPtr]::Zero) {
            $r = New-Object StatusWin+RECT; [void][StatusWin]::GetWindowRect($p.MainWindowHandle, [ref]$r); if ($r.R -gt $r.L) { $wins += , $r }
        }
    }
    if ($wins.Count) {
        $low = $wins | Sort-Object { $_.B } | Select-Object -Last 1
        $under = @([int]$low.L, [int]$low.B)
        if (-not $script:lastUnder -or $script:lastUnder[0] -ne $under[0] -or $script:lastUnder[1] -ne $under[1]) { $script:lastUnder = $under; try { Set-Content $placeFile ($under -join ',') } catch {} }
    } elseif ($script:lastUnder) { $under = $script:lastUnder }
    else {
        $main = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
        $under = if ($Game -eq 'acfa') { @(($main.X + [int]($main.Width / 2)), ($main.Y + 687)) } else { @($main.X, ($main.Y + 759)) }
    }
    $scr = [Windows.Forms.Screen]::FromPoint((New-Object Drawing.Point ($under[0] + 20), ($under[1] - 20))).WorkingArea
    $room = $scr.Bottom - $under[1]
    if ($room -lt 200) { return $fallback }
    $x = [math]::Max($scr.X, $under[0])
    return @($x, $under[1], [math]::Min(780, $scr.Right - $x), $room)
}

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
        $pl = Get-Place; if ($f.Left -ne $pl[0] -or $f.Top -ne $pl[1] -or $f.Width -ne $pl[2] -or $f.Height -ne $pl[3]) { $f.SetBounds($pl[0], $pl[1], $pl[2], $pl[3]) }   # (moved, never activated)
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
                Add-Text (($script:TableRow -f $r.Name, $r.State, $r.Done, $r.Time, $r.Why) + "`n") $c $fn
            }
        }
    } catch {}
})
$timer.Start()
$anim = New-Object Windows.Forms.Timer; $anim.Interval = 80; $anim.Add_Tick({ if ($curBar.Value -lt 0) { $curBar.Tick() } }); $anim.Start()
[Windows.Forms.Application]::Run($f)