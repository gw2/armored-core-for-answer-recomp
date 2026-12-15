# Armored Core: For Answer: helpers for test scripts, on top of nav.ps1.
# The game must run with --acfa_log_state=true (fa_goto.ps1 starts it so): it
# then logs "[acfa] state: focus <id>" each time the highlight moves.
#
#   Fa-Focus                  the id (hex text, "2401") of the control last highlighted
#   Fa-FocusTo <id> [key]     press <key> (default down) until the highlight is on <id>; $true if it got there
#   Fa-WaitLog <regex> [sec]  wait for a log line; $true if it came
#   Fa-Press <id> [key]       Fa-FocusTo, then A
# Button ids: System menu 2328 SAVE, 2329 LOAD, 232A DELETE, 232B GAME SETTINGS, 2401 VIDEO OPTIONS,
# 2402 KEYBOARD / MOUSE, 232E QUIT TO TITLE, 2400 QUIT TO DESKTOP; settings pages: rows 2410..241A,
# 2430 OK, 2431 DEFAULT; ACSIS: 0384 ASSEMBLE .. 038C OPTION.
$env:NAV_GAME = 'acfa'
. "$PSScriptRoot\nav.ps1"
$script:FaLog = if ($env:NAV_LOG) { $env:NAV_LOG } else { "$script:Root\acfa\run.log" }   # (NAV_PID and NAV_LOG: one of two copies)

function Fa-Focus {
    $line = Select-String -Path $script:FaLog -Pattern 'state: dialog [0-9A-F]+ focus ([0-9A-F]{4})' | Select-Object -Last 1
    if ($line) { return $line.Matches[0].Groups[1].Value }
    return ''
}
function Fa-FocusTo([string]$Id, [string]$Key = 's', [int]$Max = 14) {
    $Id = $Id.ToUpper()
    for ($i = 0; $i -lt $Max; $i++) {
        if ((Fa-Focus) -eq $Id) { return $true }
        Nav-Keys $Key
        Start-Sleep -Milliseconds 350
    }
    return ((Fa-Focus) -eq $Id)
}
# Waits until the highlight is on one of $Ids.
function Fa-WaitFocus([string[]]$Ids, [int]$Seconds = 20) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) { if ($Ids -contains (Fa-Focus)) { return $true }; Start-Sleep -Milliseconds 250 }
    return $false
}
# Waits for a log line matching $Pattern: one written after this call, or with
# -From (a count from Fa-LogCount, taken before the action) after that point.
function Fa-LogCount { @(Get-Content $script:FaLog -ErrorAction SilentlyContinue).Count }
function Fa-WaitLog([string]$Pattern, [int]$Seconds = 30, [int]$From = -1) {
    $end = (Get-Date).AddSeconds($Seconds)
    $from = if ($From -ge 0) { $From } else { Fa-LogCount }
    while ((Get-Date) -lt $end) {
        $lines = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue)
        for ($i = $from; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $Pattern) { return $true } }
        Start-Sleep -Milliseconds 250
    }
    return $false
}
function Fa-Press([string]$Id, [string]$Key = 's') {
    if (-not (Fa-FocusTo $Id $Key)) { "could not reach $Id (highlight on $(Fa-Focus))"; return $false }
    Nav-Keys 'space'
    return $true
}

# --- the mouse (the real pointer: the game window is brought to the front) ---
#   Fa-MouseTo x y        move the pointer to a place in the menu's own 1280 x 720 space
#   Fa-Click [x y]        left click (after moving, if a place is given)
#   Fa-Drag x y x y       the left button held from the first place to the second
#   Fa-RightClick, Fa-Wheel <notches>  (positive = up)
#   Fa-MousePark          put the pointer in the window's bottom right corner, off every control
Add-Type -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, int d, UIntPtr e);
'@ -Name Ms -Namespace FaMs -ErrorAction SilentlyContinue
function Fa-Point([double]$x, [double]$y) {
    $r = Nav-Rect
    if (-not $r) { return @(0, 0) }
    $w = $r.R - $r.L; $h = $r.B - $r.T
    $s = [math]::Min($w / 1280.0, $h / 720.0)
    return @([int]($r.L + ($w - 1280 * $s) / 2 + $x * $s), [int]($r.T + ($h - 720 * $s) / 2 + $y * $s))
}
function Fa-MouseTo([double]$x, [double]$y) {
    if (-not (Nav-Focus)) { return }
    $p = Fa-Point $x $y
    for ($i = 1; $i -le 3; $i++) { [FaMs.Ms]::SetCursorPos($p[0] - 8 + 3 * $i, $p[1] - 8 + 3 * $i) | Out-Null; Start-Sleep -Milliseconds 20 }
    [FaMs.Ms]::SetCursorPos($p[0], $p[1]) | Out-Null
    Start-Sleep -Milliseconds 250
}
# Whether a click would land in the game: its window is there, in front, and the pointer is on it. Anything else on the
# screen is the user's, so every button press here asks first. (2026-12-12: the game had not started, and clicks went to
# whatever was under the pointer.)
Add-Type -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct P { public int X, Y; }
[DllImport("user32.dll")] public static extern bool GetCursorPos(out P p);
[DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(P p);
[DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr h, uint f);
'@ -Name At -Namespace FaMs -ErrorAction SilentlyContinue
function Fa-OnGame {
    $g = Nav-Game
    if (-not $g -or $g.MainWindowHandle -eq [IntPtr]::Zero) { Write-Warning 'no click: the game is not running'; return $false }
    $p = New-Object FaMs.At+P
    [FaMs.At]::GetCursorPos([ref]$p) | Out-Null
    $under = [FaMs.At]::GetAncestor([FaMs.At]::WindowFromPoint($p), 2)
    if ($under -ne $g.MainWindowHandle -or [Drv]::GetForegroundWindow() -ne $g.MainWindowHandle) {
        Write-Warning 'no click: the pointer is not on the game, or the game is not in front'
        return $false
    }
    return $true
}
function Fa-Click([double]$x = -1, [double]$y = -1) {
    if ($x -ge 0) { Fa-MouseTo $x $y }
    if (-not (Fa-OnGame)) { return }
    [FaMs.Ms]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 40; [FaMs.Ms]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}
# Presses the left button at one place, moves to another with it held, and lets go.
function Fa-Drag([double]$x1, [double]$y1, [double]$x2, [double]$y2) {
    Fa-MouseTo $x1 $y1
    if (-not (Fa-OnGame)) { return }
    [FaMs.Ms]::mouse_event(2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 150
    for ($i = 1; $i -le 8; $i++) {
        $p = Fa-Point ($x1 + ($x2 - $x1) * $i / 8) ($y1 + ($y2 - $y1) * $i / 8)
        [FaMs.Ms]::SetCursorPos($p[0], $p[1]) | Out-Null; Start-Sleep -Milliseconds 60
    }
    Start-Sleep -Milliseconds 150
    [FaMs.Ms]::mouse_event(4, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 300
}
function Fa-RightClick {
    if (-not (Nav-Focus) -or -not (Fa-OnGame)) { return }
    [FaMs.Ms]::mouse_event(8, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 40; [FaMs.Ms]::mouse_event(16, 0, 0, 0, [UIntPtr]::Zero)
    Start-Sleep -Milliseconds 300
}
function Fa-Wheel([int]$Notches) {
    if (-not (Nav-Focus) -or -not (Fa-OnGame)) { return }
    [FaMs.Ms]::mouse_event(0x800, 0, 0, $Notches * 120, [UIntPtr]::Zero); Start-Sleep -Milliseconds 300
}
function Fa-MousePark { Fa-MouseTo 1270 715 }

# Starts the game and gets to the title menu with the mouse alone: a click
# takes PRESS START with a click. (Started with acfa_skip_intro: no logos, no opening movie.)
function Fa-MouseTitle([string[]]$GameArgs = @(), [switch]$NoLaunch) {
    if (-not $NoLaunch) {
        Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
        Nav-Launch (@('--acfa_log_state=true', '--acfa_log_mouse_menu=true', '--acfa_skip_intro=true') + $GameArgs)
    }
    if (-not (Fa-WaitLog 'movie open: .*title_nosound' 90 0)) { return $false }
    Start-Sleep -Seconds 4
    Fa-Click 900 600
    if (-not (Fa-WaitLog 'title state 8' 15 0)) { return $false }
    Start-Sleep -Seconds 2
    return $true
}
# The log's mouse-menu and state lines after the last line matching $After.
function Fa-LogSince([string]$After, [int]$Max = 80, [string]$Pattern = 'mouse menu|\[acfa\]   |state: ') {
    $l = @(Get-Content "$script:Root\acfa\run.log")
    $m = $l | Select-String $After | Select-Object -Last 1
    $i = if ($m) { $m.LineNumber - 1 } else { 0 }
    $l[$i..($l.Count - 1)] | Where-Object { $_ -match $Pattern } | Select-Object -First $Max | ForEach-Object { $_.Substring([math]::Min(47, $_.Length)) }
}
# Has the game log the top dialog's controls again (needs --acfa_log_mouse_menu=true).
function Fa-Dump { Fa-MouseTo 300 300; Start-Sleep -Milliseconds 200; Fa-MouseTo 2 2; Start-Sleep -Milliseconds 400 }
# The mouse's other buttons: middle (the game's Y), back side button (X), forward side button (START).
function Fa-MiddleClick { if (-not (Nav-Focus) -or -not (Fa-OnGame)) { return }; [FaMs.Ms]::mouse_event(0x20, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 40; [FaMs.Ms]::mouse_event(0x40, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 300 }
function Fa-SideClick([int]$Button = 1) { if (-not (Nav-Focus) -or -not (Fa-OnGame)) { return }; [FaMs.Ms]::mouse_event(0x80, 0, 0, $Button, [UIntPtr]::Zero); Start-Sleep -Milliseconds 40; [FaMs.Ms]::mouse_event(0x100, 0, 0, $Button, [UIntPtr]::Zero); Start-Sleep -Milliseconds 300 }

# A Windows Security question (the firewall asking about acfa.exe when the game
# first listens on the network, say) is the user's to answer, never a test's.
# It sits in the middle of the screen, over the game, and takes whatever is
# sent next: a click, a key, and possibly a pad press. So while such a window
# exists the tools here send nothing at all: every mouse, key and pad helper
# stops with an error. (It was seen on 2026-12-06, after a test hosted a
# SYSTEM LINK match on the PC's own address; tests on 127.0.0.x do not raise
# it.)
function Fa-Guard {
    $open = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq 'Windows Security' })
    if ($open.Count) { throw 'A Windows Security question is open. It is the user''s to answer; no input is sent while it is there.' }
}
foreach ($name in 'Nav-Focus', 'Nav-Keys', 'Nav-Strokes', 'Nav-PadPress', 'Nav-PadConnect') {
    $original = (Get-Item "function:$name").ScriptBlock
    Set-Item "function:$name" ([scriptblock]::Create("Fa-Guard; & { $original } @args"))
}

# The player's paint data (colour sets, colours, emblems: PAINT0000 of player
# 1's saves). PAINT writes it when it is left, whatever is answered there, so
# a test that goes into PAINT keeps a copy and puts it back afterwards (with
# the game closed).
$script:FaPaintDir = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABE\465307DA"
$script:FaPaintCopy = "$script:Root\work\fa_paint_backup"
function Fa-PaintBackup {
    Remove-Item $script:FaPaintCopy -Recurse -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path "$script:FaPaintDir\00000001\PAINT0000")) { return $false }
    New-Item -ItemType Directory -Force $script:FaPaintCopy | Out-Null
    Copy-Item "$script:FaPaintDir\00000001\PAINT0000" "$script:FaPaintCopy\PAINT0000" -Recurse
    Copy-Item "$script:FaPaintDir\Headers\00000001\PAINT0000.header" $script:FaPaintCopy -ErrorAction SilentlyContinue
    return $true
}
function Fa-PaintRestore {
    if (-not (Test-Path "$script:FaPaintCopy\PAINT0000")) { return $false }
    if (Get-Process acfa -ErrorAction SilentlyContinue) { return $false }
    Remove-Item "$script:FaPaintDir\00000001\PAINT0000" -Recurse -Force -ErrorAction SilentlyContinue
    Copy-Item "$script:FaPaintCopy\PAINT0000" "$script:FaPaintDir\00000001\PAINT0000" -Recurse
    if (Test-Path "$script:FaPaintCopy\PAINT0000.header") { Copy-Item "$script:FaPaintCopy\PAINT0000.header" "$script:FaPaintDir\Headers\00000001\PAINT0000.header" -Force }
    return $true
}

# The player's schematic data (ASSMBLY0000 of player 1's saves) is the same
# case: DESIGN writes it when it is left, so a test that goes into DESIGN keeps
# a copy and puts it back afterwards (with the game closed).
$script:FaDesignCopy = "$script:Root\work\fa_design_backup"
function Fa-DesignBackup {
    Remove-Item $script:FaDesignCopy -Recurse -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path "$script:FaPaintDir\00000001\ASSMBLY0000")) { return $false }
    New-Item -ItemType Directory -Force $script:FaDesignCopy | Out-Null
    Copy-Item "$script:FaPaintDir\00000001\ASSMBLY0000" "$script:FaDesignCopy\ASSMBLY0000" -Recurse
    Copy-Item "$script:FaPaintDir\Headers\00000001\ASSMBLY0000.header" $script:FaDesignCopy -ErrorAction SilentlyContinue
    return $true
}
function Fa-DesignRestore {
    if (-not (Test-Path "$script:FaDesignCopy\ASSMBLY0000")) { return $false }
    if (Get-Process acfa -ErrorAction SilentlyContinue) { return $false }
    Remove-Item "$script:FaPaintDir\00000001\ASSMBLY0000" -Recurse -Force -ErrorAction SilentlyContinue
    Copy-Item "$script:FaDesignCopy\ASSMBLY0000" "$script:FaPaintDir\00000001\ASSMBLY0000" -Recurse
    if (Test-Path "$script:FaDesignCopy\ASSMBLY0000.header") { Copy-Item "$script:FaDesignCopy\ASSMBLY0000.header" "$script:FaPaintDir\Headers\00000001\ASSMBLY0000.header" -Force }
    return $true
}

# The virtual pad's sticks and triggers, held for a time (for the screens that are worked with them):
#   Fa-PadStick L|R x y ms    a stick pushed (x, y from -1 to 1; up is +y)
#   Fa-PadTrigger L|R ms      a trigger held
function Fa-PadStick([string]$Which, [double]$x, [double]$y, [int]$Ms = 300) {
    if (-not (Nav-Focus)) { return }
    Nav-PadConnect
    if ($script:Pad -eq 'server') { "the pad server has no sticks"; return }
    $ax = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Axis]
    $ax_x = if ($Which -eq 'R') { $ax::RightThumbX } else { $ax::LeftThumbX }
    $ax_y = if ($Which -eq 'R') { $ax::RightThumbY } else { $ax::LeftThumbY }
    $script:Pad.SetAxisValue($ax_x, [int16]([math]::Round($x * 32767))); $script:Pad.SetAxisValue($ax_y, [int16]([math]::Round($y * 32767)))
    Start-Sleep -Milliseconds $Ms
    $script:Pad.SetAxisValue($ax_x, [int16]0); $script:Pad.SetAxisValue($ax_y, [int16]0)
    Start-Sleep -Milliseconds 150
}
function Fa-PadTrigger([string]$Which, [int]$Ms = 300) {
    if (-not (Nav-Focus)) { return }
    Nav-PadConnect
    if ($script:Pad -eq 'server') { "the pad server has no triggers"; return }
    $sl = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Slider]
    $t = if ($Which -eq 'R') { $sl::RightTrigger } else { $sl::LeftTrigger }
    $script:Pad.SetSliderValue($t, [byte]255); Start-Sleep -Milliseconds $Ms
    $script:Pad.SetSliderValue($t, [byte]0); Start-Sleep -Milliseconds 150
}
