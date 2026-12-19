# While tests run: a window the person clicks comes to the front also when a test window covers it (the same file in both games'
# repositories; started hidden by tools\run_tests.ps1, ends with it).
#
# The test windows open in front without taking the focus, so the window the person was using stays the active one, only covered. Windows
# brings a window to the front when a click makes it active; one that is active already stays where it is. This does it then: when the
# left button goes down on the window that is active, and a test window lies over a part of it, that window goes above the test windows.
# Nothing is activated, no input is made or taken, and nothing is written down about what is clicked.
#
#   raise_clicked.ps1 -RunPid <the run's process id>
#   . raise_clicked.ps1 -Library      only the function Raise-IfCovered <window clicked> <active window> (tests\raise_clicked_check.ps1)
param([int]$RunPid = 0, [switch]$Library)
if (-not ('RaiseClicked.Win' -as [type])) {
Add-Type @'
using System; using System.Runtime.InteropServices;
namespace RaiseClicked { public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct PT { public int X, Y; }
  [StructLayout(LayoutKind.Sequential)] public struct RC { public int L, T, R, B; }
  [DllImport("user32.dll")] static extern short GetAsyncKeyState(int k);
  [DllImport("user32.dll")] static extern bool GetCursorPos(out PT p);
  [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(PT p);
  [DllImport("user32.dll")] static extern IntPtr GetAncestor(IntPtr h, uint w);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h, uint c);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RC r);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint p);
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int c, uint f);
  [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
  static Win() { SetProcessDPIAware(); }
  // (the left button went down since the last look)
  public static bool Pressed() { return (GetAsyncKeyState(1) & 1) != 0; }
  public static IntPtr UnderPointer() { PT p; return GetCursorPos(out p) ? GetAncestor(WindowFromPoint(p), 2) : IntPtr.Zero; }
  public static IntPtr Active() { return GetForegroundWindow(); }
  // Is one of these programs' windows above h, over a part of it?
  public static bool CoveredBy(IntPtr h, int[] ids) {
    RC a; if (!GetWindowRect(h, out a)) return false;
    for (IntPtr w = GetWindow(h, 3); w != IntPtr.Zero; w = GetWindow(w, 3)) {
      if (!IsWindowVisible(w)) continue;
      uint p; GetWindowThreadProcessId(w, out p);
      if (Array.IndexOf(ids, (int)p) < 0) continue;
      RC b; if (GetWindowRect(w, out b) && b.L < a.R && b.R > a.L && b.T < a.B && b.B > a.T) return true;
    }
    return false;
  }
  public static void Raise(IntPtr h) { SetWindowPos(h, IntPtr.Zero, 0, 0, 0, 0, 0x4013); }  // (to the top of the ordinary windows; no move, size or activation; does not wait for that window)
} }
'@
}
# The test windows' programs: the two games' copies and the status windows.
function Get-TestPids {
    @(Get-CimInstance Win32_Process -Filter "Name='ac4.exe' or Name='acfa.exe' or Name='powershell.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -match '--ac(4|fa)_test_pad=|run_tests_status\.ps1' } | ForEach-Object { [int]$_.ProcessId })
}
function Raise-IfCovered([IntPtr]$Clicked, [IntPtr]$Active, [int[]]$TestPids) {
    if ($Clicked -eq [IntPtr]::Zero -or $Clicked -ne $Active -or -not $TestPids.Count) { return $false }
    if (-not [RaiseClicked.Win]::CoveredBy($Clicked, $TestPids)) { return $false }
    [RaiseClicked.Win]::Raise($Clicked); return $true
}
if ($Library) { return }
# (one for the whole PC, also when both games' runs are on: the second waits until the first has ended)
$one = New-Object Threading.Mutex $false, 'Local\ac_raise_clicked'
$mine = $false; $ids = @(); $look = [datetime]::MinValue
try {
    while (Get-Process -Id $RunPid -ErrorAction SilentlyContinue) {
        if (-not $mine) { try { $mine = $one.WaitOne(1000) } catch [Threading.AbandonedMutexException] { $mine = $true }; if (-not $mine) { continue }; [void][RaiseClicked.Win]::Pressed() }
        for ($i = 0; $i -lt 40; $i++) {
            if ([RaiseClicked.Win]::Pressed()) {
                $w = [RaiseClicked.Win]::UnderPointer()
                if ($w -eq [RaiseClicked.Win]::Active()) { if (((Get-Date) - $look).TotalSeconds -gt 2) { $ids = @(Get-TestPids); $look = Get-Date }; [void](Raise-IfCovered $w ([RaiseClicked.Win]::Active()) $ids) }
            }
            Start-Sleep -Milliseconds 25
        }
    }
} finally { if ($mine) { $one.ReleaseMutex() } }
