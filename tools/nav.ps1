# Shared helpers for driving the game from scripts (dot-sourced by drive.ps1 and
# menu_test.ps1, so the key-press code is compiled once per run, not once per call).
#
#   Nav-Launch [args]   start the game with keyboard emulation (closes a running copy)
#   Nav-Keys "a,b,..."  press buttons on the copy's own test controller (tools\testpad.ps1), so the game needs no
#                       focus and the keyboard is left alone. Items: enter=Start,
#                       space=A, backspace=B, tab=Back, up/down/left/right and w/a/s/d=D-pad,
#                       l=X, k=Y, q=LB, e=RB, "pad:a" "pad:start" ... for any button by
#                       name, "wait:<seconds>", or "kb:<key>" for a real keystroke (needs
#                       the game focused; for typing into the key-capture screen)
#   Nav-Probe x y       r,g,b of a pixel (x,y in half-size screenshot coordinates)
#   Nav-Lit x y         true if that pixel is the orange menu highlight
#   Nav-Shot name [-Full]  screenshot of the game window to work\<name>.png
#   Nav-Stop            close the game
$script:Root = Split-Path $PSScriptRoot -Parent
# Drives Armored Core: For Answer (NAV_GAME names the project folder and program; default: acfa).
$script:Game = if ($env:NAV_GAME) { $env:NAV_GAME } else { 'acfa' }
$script:Build = "$script:Root\$script:Game\out\build\win-amd64-relwithdebinfo"
. "$PSScriptRoot\test_build.ps1"
Add-Type -AssemblyName System.Drawing
if (-not ('Drv' -as [type])) {
Add-Type @"
using System; using System.Runtime.InteropServices;
public class Drv {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll", EntryPoint = "SetForegroundWindow")] static extern bool ToFront(IntPtr h);
  [DllImport("user32.dll")] static extern bool AttachThreadInput(uint a, uint b, bool attach);
  [DllImport("user32.dll", EntryPoint = "GetWindowThreadProcessId")] static extern uint ThreadOf(IntPtr h, IntPtr none);
  [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
  [StructLayout(LayoutKind.Sequential)] struct POINT { public int X, Y; }
  [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(POINT p);
  [DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr h, uint which);
  [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
  [DllImport("user32.dll", EntryPoint = "GetWindowThreadProcessId")] static extern uint ProcessOf(IntPtr h, out uint process);
  static bool IsGame(IntPtr h) {
    uint id;
    ProcessOf(h, out id);
    try { string n = System.Diagnostics.Process.GetProcessById((int)id).ProcessName; return n == "ac4" || n == "acfa"; } catch { return false; }
  }
  // Windows refuses this to a program in the background (a click then goes nowhere), except to one that shares the front window's input, and
  // not always to that. So the game's window is kept above all others (only the game's, until it closes), and if it is still not the active
  // one, a click on its title bar makes it so, as a person would.
  public static bool SetForegroundWindow(IntPtr h) {
    bool game = IsGame(h);
    if (game) SetWindowPos(h, (IntPtr)(-1), 0, 0, 0, 0, 0x13);
    for (int i = 0; i < 3; ++i) {
      if (Try(h)) return true;
      System.Threading.Thread.Sleep(100);
    }
    RECT r;
    if (!game || !GetWindowRect(h, out r)) return false;
    POINT p;
    p.X = r.L + 300;
    p.Y = r.T + 14;
    SetCursorPos(p.X, p.Y);
    System.Threading.Thread.Sleep(50);
    if (GetAncestor(WindowFromPoint(p), 2) != h) return false;
    mouse_event(2, 0, 0, 0, UIntPtr.Zero);
    System.Threading.Thread.Sleep(40);
    mouse_event(4, 0, 0, 0, UIntPtr.Zero);
    System.Threading.Thread.Sleep(250);
    return GetForegroundWindow() == h;
  }
  static bool Try(IntPtr h) {
    if (ToFront(h) && GetForegroundWindow() == h) return true;
    uint front = ThreadOf(GetForegroundWindow(), IntPtr.Zero), me = GetCurrentThreadId();
    if (front == 0 || front == me) return false;
    bool attached = AttachThreadInput(me, front, true);
    ToFront(h);
    if (attached) AttachThreadInput(me, front, false);
    return GetForegroundWindow() == h;
  }
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern IntPtr GetShellWindow();
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  // Sends the key straight to the window, so the game need not have the focus
  // (and the person at the keyboard keeps theirs).
  public static void Post(IntPtr h, byte vk, bool extended, int holdMs) {
    PostMessage(h, 0x0007, IntPtr.Zero, IntPtr.Zero);  // WM_SETFOCUS: the game's input only listens while it believes it has focus
    uint scan = MapVirtualKey(vk, 0);
    uint ext = extended ? 1u : 0u;
    IntPtr down = (IntPtr)(1 | (scan << 16) | (ext << 24));
    IntPtr up = (IntPtr)(1 | (scan << 16) | (ext << 24) | (1u << 30) | (1u << 31));
    PostMessage(h, 0x100, (IntPtr)vk, down);
    System.Threading.Thread.Sleep(holdMs);
    PostMessage(h, 0x101, (IntPtr)vk, up);
  }
  // Keeps the window above others without activating it (no keyboard focus), so
  // screenshots of it are not covered by whatever the person is using.
  public static void KeepOnTop(IntPtr h) {
    SetWindowPos(h, (IntPtr)(-1), 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010);  // NOSIZE | NOMOVE | NOACTIVATE
  }
  public static void Press(byte vk, bool extended, int holdMs) {
    byte scan = (byte)MapVirtualKey(vk, 0);
    uint ext = extended ? 1u : 0u;
    keybd_event(vk, scan, ext, UIntPtr.Zero);
    System.Threading.Thread.Sleep(holdMs);
    keybd_event(vk, scan, ext | 2u, UIntPtr.Zero);
  }
}
"@
}
[Drv]::SetProcessDPIAware() | Out-Null

# The test copies' controllers (tools\testpad.ps1, tools\pads.ps1).
$script:Pad = $null
$script:PadMap = @{
    enter = 'Start'; space = 'A'; backspace = 'B'; tab = 'Back'
    up = 'Up'; down = 'Down'; left = 'Left'; right = 'Right'
    w = 'Up'; s = 'Down'; a = 'Left'; d = 'Right'
    l = 'X'; k = 'Y'; q = 'LeftShoulder'; e = 'RightShoulder'
}
if (-not ('XPad' -as [type])) {
Add-Type -MemberDefinition '[DllImport("xinput1_4.dll")] public static extern int XInputGetState(int i, out long s);' -Name XPad -Namespace NavNative
}
function Nav-PadSlotTaken([int]$i) {
    $st = 0L
    return ([NavNative.XPad]::XInputGetState($i, [ref]$st) -eq 0)
}
# A pad server (work\padserver.ps1) keeps one virtual pad connected for a whole session; while it runs, presses are handed to it
# and nothing connects or disconnects.
function Nav-PadServerAlive {
    $f = "$script:Root\work\pad.alive"
    if (-not (Test-Path $f)) { return $false }
    return (((Get-Date).Ticks - [int64](Get-Content $f)) -lt 30000000)
}
# The pads of tools\pads.ps1, one for each copy of a multiplayer test. $env:NAV_PAD (1, 2, ...) says whose pad the presses go to. A copy started
# with its slot (--ac4_test_pad, --acfa_test_pad) listens to no other, and needs neither the mouse nor the front window.
$script:PadsDir = if ($env:NAV_PADS_DIR) { $env:NAV_PADS_DIR } else { "$script:Root\work\pads" }   # (NAV_PADS_DIR: a test run of its own, beside another)
# One game's tests use at most two REAL virtual pads (-Real) at a time, so both games' fit in Windows' four controller slots; private ones
# take none, and any number may be up. The pads of this repository's tools\pads.ps1 that are up in other folders count, but not the ones of the folder about to
# be started again (Nav-PadsStart stops those first).
$script:MostPads = 2
function Nav-PadsInUse([string]$Except = '') {
    $n = 0
    foreach ($p in @(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" -ErrorAction SilentlyContinue)) {
        $c = "$($p.CommandLine)"
        if ($c -notmatch [regex]::Escape("$PSScriptRoot\pads.ps1") -or $c -notmatch '-Real\b' -or $c -notmatch '-Count (\d+)') { continue }
        $count = [int]$Matches[1]
        if ($Except -and $c -match '-Dir "([^"]+)"' -and $Matches[1] -eq $Except) { continue }
        $n += $count
    }
    $n
}
# The controllers are private (tools\testpad.ps1): numbers from 10 up, unknown to Windows. -Real: virtual Xbox controllers in Windows (slots 0 to
# 3), for the own-pad test only, since Windows' own apps hear those too.
function Nav-PadsStart([int]$Count = 2, [switch]$Real) {
    Nav-PadsStop
    $up = Nav-PadsInUse $script:PadsDir
    if ($Real -and $up + $Count -gt $script:MostPads) { throw "the game's tests may use $($script:MostPads) virtual pads at a time: $up are up already, $Count more asked for" }
    $argv = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\pads.ps1`"", '-Count', $Count, '-Dir', "`"$script:PadsDir`"", '-Owner', $PID)
    if ($Real) { $argv += '-Real' }
    Start-Process powershell -WindowStyle Hidden -ArgumentList $argv
    $end = (Get-Date).AddSeconds(20)
    while (-not (Test-Path "$script:PadsDir\slots.txt") -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 100 }
    $slots = @(Get-Content "$script:PadsDir\slots.txt" -ErrorAction SilentlyContinue | ForEach-Object { [int]$_ })
    # (-Real: a pad Windows gave no controller slot says 255 (XInput has four slots, 0 to 3): a copy tied to it would hear nothing)
    if ($slots.Count -ne $Count -or @($slots | Where-Object { $_ -lt $(if ($Real) { 0 } else { 10 }) -or $_ -gt $(if ($Real) { 3 } else { 99 }) }).Count) {
        Nav-PadsStop
        throw "the test controllers did not come up (numbers: $slots)$(if ($Real) { ': Windows has four controller slots, and other pads hold them' })"
    }
    return $slots
}
function Nav-PadsStop {
    if (-not (Test-Path "$script:PadsDir\slots.txt")) { return }
    Set-Content "$script:PadsDir\quit" 'quit'
    $end = (Get-Date).AddSeconds(5)
    while ((Test-Path "$script:PadsDir\slots.txt") -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 100 }
    Remove-Item "$script:PadsDir\*" -ErrorAction SilentlyContinue   # (one that was ended by force left these)
}
# Sticks and triggers of one pad, until the next call: "LX LY RX RY LT RT [Button,Button]".
# Mutes the game copies a test started (2026-12-14: no sound in any test). Only their own volume in Windows' mixer: tools\mute.ps1.
function Nav-Mute([int[]]$Ids) {
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\mute.ps1`"", '-Ids', ($Ids -join ',') | Out-Null
}
# Holds sticks and triggers of one pad: "LX LY RX RY LT RT [Button,Button]". Every hold goes through here, and is let go by
# tools\pads_letgo.ps1, a program of its own: once one of $Logs has a line like $Pattern (the match is over), or after $Seconds, also if the
# test that held it stops or fails. -InMatch: held only while the logs (the copies') say the game shows no menu, and nothing otherwise:
# held in a menu, a stick and triggers go through it on their own.
$script:InMatch = 'state: dialog 00000000'   # (what this game's "state:" line says during a match)
function Nav-PadHold([int]$Pad, [string]$State, [string[]]$Logs = @(), [string]$Pattern = '', [int]$Seconds = 180, [switch]$InMatch) {
    $nothing = $State -match '^[0\s]*$'
    if (-not $InMatch -or $nothing) {
        for ($try = 0; $try -lt 30; $try++) {   # (the pads' own program reads the file now and then)
            try { Set-Content "$script:PadsDir\$Pad.hold" $State -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 100 }
        }
    }
    if ($nothing) { return }
    $argv = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSScriptRoot\pads_letgo.ps1`"", '-Pad', "$Pad", '-Seconds', "$Seconds", '-PadsDir', "`"$script:PadsDir`"")
    if ($Logs) { $argv += '-Logs', "`"$($Logs -join '|')`"" }
    if ($Pattern) { $argv += '-Pattern', "`"$Pattern`"" }
    if ($InMatch) { $argv += '-State', "`"$State`"", '-InMatch', "`"$script:InMatch`"" }
    Start-Process powershell -WindowStyle Hidden -ArgumentList $argv | Out-Null
}
# Whether the pads of the folder are really there. (Their slots.txt alone says nothing: pads ended by force leave it, and their numbers are given to another
# test's pads: two copies then listened to one controller, 2026-12-25)
function Nav-PadsAlive {
    if (-not (Test-Path "$script:PadsDir\slots.txt")) { return $false }
    return [bool]@(Get-CimInstance Win32_Process -Filter "Name='powershell.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine -match 'pads\.ps1"' -and $_.CommandLine.Contains("-Dir `"$script:PadsDir`"") }).Count
}
function Nav-PadConnect {
    if ($env:NAV_PAD) { $script:Pad = 'pads'; return }
    # (a copy started by these tools listens to its own pad only: a pad of this script's own would not be heard)
    if (Get-Process $script:Game -ErrorAction SilentlyContinue | Where-Object { (Get-CimInstance Win32_Process -Filter "ProcessId=$($_.Id)").CommandLine -match '_test_pad=\d' }) {
        throw 'the game was started with a pad of its own (tools\pads.ps1): set NAV_PAD to its number (1) to press its buttons'
    }
    if ($script:Pad) { return }
    if (Nav-PadServerAlive) { $script:Pad = 'server'; return }
    # (a script that made no pads of its own: one private controller, until the script ends)
    if (-not (Nav-PadsAlive)) { Nav-PadsStart 1 | Out-Null }
    $env:NAV_PAD = '1'; $script:Pad = 'pads'
}
function Nav-PadDisconnect {
    $script:Pad = $null
}
function Nav-PadPress([string]$Name, [int]$Ms = 80) {
    if ($script:Pad -eq 'pads') {
        $f = "$script:PadsDir\$($env:NAV_PAD).press"
        Set-Content "$f.new" "$Name $Ms"; Move-Item "$f.new" $f -Force
        $end = (Get-Date).AddSeconds(5)
        while ((Test-Path $f -ErrorAction SilentlyContinue) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 15 }
        if (Test-Path $f -ErrorAction SilentlyContinue) { "the virtual pads do not answer (tools\pads.ps1)"; return }
        Start-Sleep -Milliseconds 110
        return
    }
    if ($script:Pad -eq 'server') {
        $dir = "$script:Root\work"
        Remove-Item "$dir\pad.done" -ErrorAction SilentlyContinue
        Set-Content "$dir\pad.cmd" "$Name,WaitMs=0"
        $end = (Get-Date).AddSeconds(10)
        while (-not (Test-Path "$dir\pad.done") -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 20 }
        Start-Sleep -Milliseconds 110
        return
    }
    "no test controller is connected (Nav-PadConnect)"
}

$script:Vk = @{ enter = 0x0D; space = 0x20; backspace = 0x08; esc = 0x1B; tab = 0x09
                up = 0x26; down = 0x28; left = 0x25; right = 0x27 }
1..12 | ForEach-Object { $script:Vk["f$_"] = 0x6F + $_ }
$script:Extended = @('up', 'down', 'left', 'right')

# NAV_PID picks one of several running copies (two-copy multiplayer tests).
function Nav-Game { if ($env:NAV_PID) { Get-Process -Id ([int]$env:NAV_PID) -ErrorAction SilentlyContinue } else { Get-Process $script:Game -ErrorAction SilentlyContinue | Select-Object -First 1 } }

# Closes the game's TEST copies only (each started with a pad of its own, --<game>_test_pad): never the player's own game, never the other game.
function Nav-Stop {
    # (a test of the shared queue, TEST_PLACES: only its own copies, those on its own pads; other tests' copies may be up beside it)
    $mine = if ($env:TEST_PLACES) { @(Get-Content "$script:PadsDir\slots.txt" -ErrorAction SilentlyContinue) -join '|' } else { '\d+' }
    if (-not $mine) { return }
    Get-CimInstance Win32_Process -Filter "Name='$($script:Game).exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -match "--$($script:Game)_test_pad=($mine)(?!\d)" } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
}

# The options run_tests.ps1 -GameArgs gave copy $n (1 is the first): one set for all copies, or one for each with | between them.
function Nav-GameArgs([int]$n) {
    $sets = @("$env:NAV_GAME_ARGS" -split '\|'); $set = if ($sets.Count -eq 1) { $sets[0] } elseif ($n -le $sets.Count) { $sets[$n - 1] } else { '' }
    @($set -split '\s+' | Where-Object { $_ })
}
. "$PSScriptRoot\keep_logs.ps1"
function Nav-Launch([string[]]$GameArgs = @()) {
    # Every copy a test starts listens to one virtual pad of its own (tools\pads.ps1), never to every controller: other
    # games' tests can then run at the same time, and the player's own pad is left out. No copy is started without one.
    if (@($GameArgs | Where-Object { $_ -match "^--$($script:Game)_test_pad" }).Count) { throw 'the pad is given by Nav-Launch, not in its arguments' }
    Nav-Stop
    Start-Sleep -Milliseconds 500
    Clear-OldLog "$script:Root\$script:Game\run.log"
    # ($script:LaunchPads = 2, tools\fa_pad2.ps1: player 2 has one too)
    $slots = @(Nav-PadsStart $(if ($script:LaunchPads) { $script:LaunchPads } else { 1 }))
    $env:NAV_PAD = '1'
    $GameArgs = @($GameArgs) + "--$($script:Game)_test_pad=$($slots[0])"
    if ($slots.Count -gt 1) { $GameArgs += "--$($script:Game)_test_pad2=$($slots[1])" }
    # (the copy's own mouse and keyboard: it ignores the real ones; Nav-Input writes to the folder)
    if (-not @($GameArgs | Where-Object { $_ -like "--$($script:Game)_test_input=*" }).Count) {
        $in = "$script:Root\work\input_launch"
        New-Item -ItemType Directory -Force $in | Out-Null
        $GameArgs = @($GameArgs) + "--$($script:Game)_test_input=`"$($in -replace '\\', '/')`""   # (quoted: the folder's path has a space)
    }
    $script:Build = Test-Build $script:Build   # (tests run it from a fixed folder: tools\test_build.ps1)
    $launch = @{ FilePath = "$script:Build\$script:Game.exe"; WorkingDirectory = $script:Build }
    if ($GameArgs.Count) { $launch.ArgumentList = $GameArgs }
    Start-Turn   # (never two in the same moment: tools\test_build.ps1)
    $game = Start-Process @launch -PassThru
    Nav-Mute $game.Id
}

# Puts the copies of a multiplayer test next to each other, in the order given: on the main screen as many as fit (in the middle of it), the
# others on the next screen. None covers another, so each can be seen, photographed and clicked. Everything here that clicks asks for the
# window's place every time, so a window may also be moved by hand.
function Nav-SideBySide([int[]]$Ids) {
    Add-Type -AssemblyName System.Windows.Forms
    $left = New-Object System.Collections.Generic.List[object]
    foreach ($id in $Ids) {
        $end = (Get-Date).AddSeconds(30); $p = $null
        while ((Get-Date) -lt $end) {
            $p = Get-Process -Id $id -ErrorAction SilentlyContinue
            if (-not $p -or $p.MainWindowHandle -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 200
        }
        if ($p -and $p.MainWindowHandle -ne [IntPtr]::Zero) { $left.Add($p.MainWindowHandle) }
    }
    $screens = @([Windows.Forms.Screen]::AllScreens | Sort-Object { -not $_.Primary })
    for ($n = 0; $n -lt $screens.Count -and $left.Count; $n++) {
        $area = $screens[$n].WorkingArea
        $row = @(); $wide = 0; $high = 0
        foreach ($h in $left) {
            $r = New-Object Drv+RECT
            [Drv]::GetWindowRect($h, [ref]$r) | Out-Null
            if ($row.Count -and $wide + $r.R - $r.L -gt $area.Width) { break }
            $row += , @($h, ($r.R - $r.L)); $wide += $r.R - $r.L; $high = [math]::Max($high, $r.B - $r.T)
        }
        # (a screen too narrow for two, and no other screen: they overlap as little as they can)
        if ($n -eq $screens.Count - 1 -and $row.Count -lt $left.Count) {
            $row = @($left | ForEach-Object { $r = New-Object Drv+RECT; [Drv]::GetWindowRect($_, [ref]$r) | Out-Null; , @($_, ($r.R - $r.L)) })
            $step = [int](($area.Width - $row[-1][1]) / [math]::Max(1, $row.Count - 1))
            for ($i = 0; $i -lt $row.Count; $i++) { [Drv]::SetWindowPos($row[$i][0], [IntPtr]::Zero, $area.X + $i * $step, $area.Y, 0, 0, 0x15) | Out-Null }
            return
        }
        $x = $area.X + [int][math]::Max(0, ($area.Width - $wide) / 2); $y = $area.Y + [int][math]::Max(0, ($area.Height - $high) / 2)
        foreach ($w in $row) { [Drv]::SetWindowPos($w[0], [IntPtr]::Zero, $x, $y, 0, 0, 0x15) | Out-Null; $x += $w[1]; $left.Remove($w[0]) | Out-Null }   # (place only)
    }
}

function Nav-Focus {
    $p = Nav-Game
    if (-not $p) { return $false }
    # (a copy with its own mouse and keyboard is told it has the focus: no window is brought to the front, no real click)
    if (Nav-InputDir) { Nav-Input @('focus') | Out-Null; return $true }
    if ([Drv]::GetForegroundWindow() -ne $p.MainWindowHandle) {
        [Drv]::SetForegroundWindow($p.MainWindowHandle) | Out-Null
        Start-Sleep -Milliseconds 200
    }
    return $true
}

# --- the copy's own mouse and keyboard (--acfa_test_input, acfa\src\acfa_test_input.cpp; as in Armored Core 4) ---
# Every copy these tools start (Nav-Launch, Fa-LaunchTest, fa_mp2) gets a folder (work\input_<copy>) whose input.cmd the game reads as
# its mouse and keyboard; it then ignores the real ones. The steps write there, so a test never moves the person's pointer or presses a
# real key. A copy without the setting is refused: the mouse and keyboard steps never take the real pointer or keyboard.
$script:InputOf = @{}
function Nav-InputDir {
    $g = Nav-Game
    if (-not $g) { return '' }
    if ($script:InputOf.ContainsKey($g.Id)) { return $script:InputOf[$g.Id] }
    $c = (Get-CimInstance Win32_Process -Filter "ProcessId=$($g.Id)" -ErrorAction SilentlyContinue).CommandLine
    $name = "$($script:Game)_test_input"
    $d = if ($c -match "--$name=`"([^`"]+)`"") { $Matches[1] } elseif ($c -match "--$name=(\S+)") { $Matches[1] } else { '' }
    $d = $d -replace '/', '\'
    $script:InputOf[$g.Id] = $d
    return $d
}
# Hands lines to the copy (the commands are in acfa\src\acfa_test_input.cpp) and waits until it has done them all.
function Nav-Input([string[]]$Lines) {
    $d = Nav-InputDir
    if (-not $d) { throw "this game copy has no test input (--$($script:Game)_test_input): refusing to use the real mouse or keyboard" }
    Set-Content "$d\input.cmd.new" $Lines
    Move-Item "$d\input.cmd.new" "$d\input.cmd" -Force
    $end = (Get-Date).AddSeconds(15)
    # (the copy renames input.cmd to input.cmd.taken while its lines run, then deletes that: done when neither is there)
    while (((Test-Path "$d\input.cmd") -or (Test-Path "$d\input.cmd.taken")) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 10 }
    if ((Test-Path "$d\input.cmd") -or (Test-Path "$d\input.cmd.taken")) { throw "the game did not take its test input in 15 s ($d)" }
}
# A point of the 1280x720 menu space (drawn 16:9 in the middle of the window) in the window's client area, in pixels.
if (-not ('NavClient' -as [type])) { Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class NavClient { [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; } [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out R r); }' }
# (the client area's own size, not the window's: the title bar and borders are not the game's picture)
function Nav-ClientPoint([double]$x, [double]$y) {
    $g = Nav-Game
    if (-not $g) { return @(0, 0) }
    $c = New-Object NavClient+R
    if (-not [NavClient]::GetClientRect($g.MainWindowHandle, [ref]$c)) { return @(0, 0) }
    $w = $c.Rt - $c.L; $h = $c.B - $c.T
    $s = [math]::Min($w / 1280.0, $h / 720.0)
    return @([int](($w - 1280 * $s) / 2 + $x * $s), [int](($h - 720 * $s) / 2 + $y * $s))
}
# The key names of Nav-Keys' kb: items as SDL names (what the test input takes).
$script:SdlKey = @{ enter = 'Return'; space = 'Space'; backspace = 'Backspace'; esc = 'Escape'; tab = 'Tab'; up = 'Up'; down = 'Down'; left = 'Left'; right = 'Right'; period = '.' }   # (SDL's own name for that key)
1..12 | ForEach-Object { $script:SdlKey["f$_"] = "F$_" }
$script:SdlKey.shift = 'Left Shift'; $script:SdlKey.ctrl = 'Left Ctrl'; $script:SdlKey.alt = 'Left Alt'
$script:MouseKey = @{ lmb = 'left'; rmb = 'right'; mmb = 'middle' }   # (the mouse buttons, which keys of the game can be bound to)
function Nav-Strokes([string]$Keys) {
    if (-not (Nav-InputDir)) { throw "this game copy has no test input (--$($script:Game)_test_input): refusing to press real keys" }
    $lines = @('focus')   # (the copy's own keyboard: the window need not be in front, and no real key is pressed)
    foreach ($item in $Keys.Split(',')) {
        $k = $item.Trim().ToLower()
        if ($k -like 'wait:*') { $lines += "wait $([int]([double]$k.Substring(5) * 1000))"; continue }
        if ($script:MouseKey.ContainsKey($k)) { $lines += "click $($script:MouseKey[$k])", 'wait 140'; continue }
        if ($k -like 'type:*') {   # (text typed as a person does: for each character its key and the character it makes)
            foreach ($ch in $item.Trim().Substring(5).ToCharArray()) {
                $up = [char]::IsUpper($ch); $kn = ([string]$ch).ToUpper()
                if ($up) { $lines += 'keydown Left Shift' }
                $lines += "keydown $kn", "text $ch", 'wait 60', "keyup $kn"
                if ($up) { $lines += 'keyup Left Shift' }
                $lines += 'wait 100'
            }
            continue
        }
        if ($k -match '^(\w+)\+(.+)$') {   # (a key with another held: "shift+up", "w+space")
            $with = $Matches[1]; $kk = $Matches[2]
            $mod = if ($script:SdlKey.ContainsKey($with)) { $script:SdlKey[$with] } else { $with.ToUpper() }
            $kn = if ($script:SdlKey.ContainsKey($kk)) { $script:SdlKey[$kk] } elseif ($kk.Length -eq 1) { $kk.ToUpper() } else { $null }
            if (-not $kn) { "unknown key '$item'"; continue }
            $lines += "keydown $mod", 'wait 60', "key $kn", 'wait 60', "keyup $mod", 'wait 140'; continue
        }
        $n = if ($script:SdlKey.ContainsKey($k)) { $script:SdlKey[$k] } elseif ($k.Length -eq 1) { $k.ToUpper() } else { $null }
        if (-not $n) { "unknown key '$item'"; continue }
        $lines += "key $n", 'wait 140'
    }
    # (the pause after the last key is only for the game to see it let go: whoever pressed it waits for the game's answer)
    if ($lines[-1] -eq 'wait 140') { $lines[-1] = 'wait 40' }
    Nav-Input $lines
}
function Nav-Rect {
    $p = Nav-Game
    if (-not $p) { return $null }
    $r = New-Object Drv+RECT
    [Drv]::GetWindowRect($p.MainWindowHandle, [ref]$r) | Out-Null
    return $r
}

function Nav-Probe([int]$x, [int]$y) {
    $r = Nav-Rect
    if (-not $r) { return $null }
    $bmp = New-Object Drawing.Bitmap 1, 1
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($r.L + 2 * $x, $r.T + 2 * $y, 0, 0, $bmp.Size)
    $c = $bmp.GetPixel(0, 0)
    $g.Dispose(); $bmp.Dispose()
    return @([int]$c.R, [int]$c.G, [int]$c.B)
}

function Nav-Lit([int]$x, [int]$y) {
    $c = Nav-Probe $x $y
    # Orange, even while it fades in: red clearly above green and blue.
    # Unlit buttons are neutral grey (r ~ g ~ b); the highlight is orange-brown even while
    # it fades in dim, so look for red clearly above blue and above green, not for brightness.
    return ($null -ne $c -and $c[0] -ge 45 -and ($c[0] - $c[2]) -ge 14 -and $c[0] -ge 1.15 * $c[1])
}

function Nav-Shot([string]$Name, [switch]$Full) {
    if (-not (Nav-Game)) { "game is not running; no screenshot"; return }
    $r = Nav-Rect
    $w = $r.R - $r.L; $h = $r.B - $r.T
    $bmp = New-Object Drawing.Bitmap $w, $h
    $g = [Drawing.Graphics]::FromImage($bmp)
    # (from the window itself, 2 = what the graphics card draws too: whatever covers it on the screen is not the test's business)
    $dc = $g.GetHdc()
    $drawn = [Drv]::PrintWindow((Nav-Game).MainWindowHandle, $dc, 2)
    $g.ReleaseHdc($dc)
    if (-not $drawn) { $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size) }
    $out = "$script:Root\work\$Name.png"
    if ($Full) {
        $bmp.Save($out)
    } else {
        # Half size is plenty for reading menus and keeps the files small.
        $small = New-Object Drawing.Bitmap $bmp, ([int]($w / 2)), ([int]($h / 2))
        $small.Save($out); $small.Dispose()
    }
    $g.Dispose(); $bmp.Dispose()
    "shot -> $out"
}

function Nav-Keys([string]$Keys) {
    Nav-PadConnect
    foreach ($item in $Keys.Split(',')) {
        $k = $item.Trim().ToLower()
        if (-not (Nav-Game)) { "game is not running (stopped at '$item')"; break }
        if ($k -like 'wait:*') { Start-Sleep -Milliseconds ([int]([double]$k.Substring(5) * 1000)); continue }
        if ($k -like 'kb:*') { Nav-Strokes $k.Substring(3); continue }
        if ($k -like 'pad:*') { Nav-PadPress $k.Substring(4); continue }
        if ($k -match '^hold:(\w+):(\d{2,4})$' -and $script:PadMap.ContainsKey($Matches[1])) { Nav-PadPress $script:PadMap[$Matches[1]] ([math]::Min(1500, [int]$Matches[2])); continue }   # (held so many ms, 1.5 s at most: the pad counts as idle after 2 s with no word from its script)
        if ($script:PadMap.ContainsKey($k)) { Nav-PadPress $script:PadMap[$k]; continue }
        "unknown key '$item'"
    }
}
