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
    foreach ($r in $rows) { $lines += '{0,-16} {1,-8} {2,8}  {3}' -f $r.Name, $r.State, $r.Time, $r.Why }
    $whole = if ($m) { [int](1000 * [math]::Min(1.0, ($finished + $frac) / $m)) } else { 0 }
    if ($st[1] -eq 'done') { $whole = 1000 }
    return @{ Lines = $lines; Whole = $whole; Part = $part }
}

if ($Once) { $v = Get-View; $v.Lines; "whole $($v.Whole)"; "part $($v.Part)"; return }

Add-Type -AssemblyName System.Windows.Forms, System.Drawing
if (-not ('QuietForm' -as [type])) {
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing -TypeDefinition @'
public class QuietForm : System.Windows.Forms.Form {
    protected override bool ShowWithoutActivation { get { return true; } }
    protected override System.Windows.Forms.CreateParams CreateParams {
        get { var p = base.CreateParams; p.ExStyle |= 0x08000000; return p; }   // WS_EX_NOACTIVATE: clicks do not take the focus either
    }
}
'@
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
# Where the window goes: under the lowest of the game's test windows (on the screen it is on), at its own size, when there
# is room for at least 200 pixels; else the place of -Row on the other screen. @(x, y, width, height).
$script:testPids = @{}
function Get-Place {
    $fallback = if ($other.Count) { @($area.X, ($area.Y + $Row * 430), 780, 420) } else { @(($area.Right - 780), ($area.Bottom - 420 * (1 + $Row)), 780, 420) }
    if (-not $Game) { return $fallback }
    $wins = @()
    foreach ($p in @(Get-Process $Game -ErrorAction SilentlyContinue)) {
        if (-not $script:testPids.ContainsKey($p.Id)) { $script:testPids[$p.Id] = ((Get-CimInstance Win32_Process -Filter "ProcessId=$($p.Id)").CommandLine -match '_test_pad=\d') }
        if ($script:testPids[$p.Id] -and $p.MainWindowHandle -ne [IntPtr]::Zero) {
            $r = New-Object StatusWin+RECT; [void][StatusWin]::GetWindowRect($p.MainWindowHandle, [ref]$r); $wins += , $r
        }
    }
    if (-not $wins.Count) { return $fallback }
    $low = $wins | Sort-Object { $_.B } | Select-Object -Last 1
    $scr = [Windows.Forms.Screen]::FromPoint((New-Object Drawing.Point ([int](($low.L + $low.R) / 2)), ([int](($low.T + $low.B) / 2)))).WorkingArea
    $room = $scr.Bottom - $low.B
    if ($room -lt 200) { return $fallback }
    return @([math]::Max($scr.X, $low.L), $low.B, [math]::Min(780, $scr.Right - [math]::Max($scr.X, $low.L)), [math]::Min(420, $room))
}$f.BackColor = 'Black'
$whole = New-Object Windows.Forms.ProgressBar; $whole.Dock = 'Top'; $whole.Height = 18; $whole.Maximum = 1000
$part = New-Object Windows.Forms.ProgressBar; $part.Dock = 'Top'; $part.Height = 14; $part.Maximum = 1000; $part.MarqueeAnimationSpeed = 40
$cap = New-Object Windows.Forms.Label; $cap.Dock = 'Top'; $cap.Height = 16; $cap.ForeColor = 'Gray'; $cap.Font = New-Object Drawing.Font('Consolas', 8); $cap.Text = 'top bar: the whole run    lower bar: the test running'
$box = New-Object Windows.Forms.Label
$box.Dock = 'Fill'; $box.Font = New-Object Drawing.Font('Consolas', 10); $box.BackColor = 'Black'; $box.ForeColor = 'Gainsboro'
$f.Controls.Add($box); $f.Controls.Add($part); $f.Controls.Add($whole); $f.Controls.Add($cap)
$timer = New-Object Windows.Forms.Timer
$timer.Interval = 1000
$timer.Add_Tick({
    try {
        $v = Get-View
        $pl = Get-Place; if ($f.Left -ne $pl[0] -or $f.Top -ne $pl[1] -or $f.Width -ne $pl[2] -or $f.Height -ne $pl[3]) { $f.SetBounds($pl[0], $pl[1], $pl[2], $pl[3]) }   # (moved, never activated)
        $box.Text = ($v.Lines -join "`r`n")
        $whole.Value = [math]::Max(0, [math]::Min(1000, $v.Whole))
        $part.Visible = ($v.Part -ne -1)
        if ($v.Part -eq -2) { $part.Style = 'Marquee' } elseif ($v.Part -ge 0) { $part.Style = 'Continuous'; $part.Value = [math]::Max(0, [math]::Min(1000, $v.Part)) }
        $box.ForeColor = if (($v.Lines -join "`n") -match '\bFAIL\b') { 'LightSalmon' } elseif ($v.Lines[0] -match 'finished') { 'LightGreen' } else { 'Gainsboro' }
    } catch {}
})
$timer.Start()
[Windows.Forms.Application]::Run($f)
