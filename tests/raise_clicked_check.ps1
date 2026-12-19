# A check of tools\raise_clicked.ps1 (a clicked window that a test window covers comes to the front), with two small windows of its own:
# "the person's" window, and a "test" window put over it without the focus, as the test tools do. No click is made and no window takes the
# focus: the function the clicks call is called directly, with the window clicked and the active window given.
#
#   powershell -File tests\raise_clicked_check.ps1        prints each check; the exit code is the number of failures
#   ... -Count   prints how many checks it makes, and runs nothing
param([switch]$Count)
$Declared = 6
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
$fails = 0; $checks = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { $script:checks++; if ($ok) { "ok    $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\raise_clicked.ps1" -Library
Add-Type -ReferencedAssemblies System.Windows.Forms, System.Drawing @'
using System; using System.Windows.Forms; using System.Runtime.InteropServices;
public class QuietForm : Form {   // (a window that opens without taking the focus)
  protected override bool ShowWithoutActivation { get { return true; } }
  [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int c, uint f);
  [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h, uint c);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  public void OnTop() { SetWindowPos(Handle, (IntPtr)(-1), 0, 0, 0, 0, 0x13); SetWindowPos(Handle, (IntPtr)(-2), 0, 0, 0, 0, 0x13); }   // (as tools\nav.ps1 Nav-ToFront)
  public bool Above(IntPtr other) { for (IntPtr w = GetWindow(other, 3); w != IntPtr.Zero; w = GetWindow(w, 3)) if (w == Handle) return true; return false; }
}
'@
$front = [QuietForm]::GetForegroundWindow()
$area = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
$mk = { param($x, $text) $f = New-Object QuietForm; $f.Text = $text; $f.StartPosition = 'Manual'; $f.ShowInTaskbar = $false; $f.SetBounds($x, $area.Bottom - 140, 200, 120); $f.Show(); $f }
$person = & $mk ($area.Right - 420) 'raise check: yours'; $test = & $mk ($area.Right - 320) 'raise check: test'; $apart = & $mk ($area.Right - 660) 'raise check: apart'
try {
    $test.OnTop(); $apart.OnTop(); [Windows.Forms.Application]::DoEvents()
    $me = @($PID)
    Check 'the test window lies over the other one' ($test.Above($person.Handle))
    Check 'a click on a window that is not the active one is left to Windows' (-not (Raise-IfCovered $person.Handle $test.Handle $me) -and $test.Above($person.Handle))
    Check 'a window that no test window covers is left alone' (-not (Raise-IfCovered $apart.Handle $apart.Handle $me))
    $did = Raise-IfCovered $person.Handle $person.Handle $me
    $end = (Get-Date).AddSeconds(2); while ($test.Above($person.Handle) -and (Get-Date) -lt $end) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 20 }
    Check 'a click on the active window, covered by a test window, brings it above' ($did -and $person.Above($test.Handle))
    Check 'once it is above, another click changes nothing' (-not (Raise-IfCovered $person.Handle $person.Handle $me))
    Check 'nothing took the focus' ($front -eq [QuietForm]::GetForegroundWindow())
} finally { $person.Close(); $test.Close(); $apart.Close() }
""
"$checks checks, $fails failed"
if ($checks -ne $Declared) { "this run made $checks checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
