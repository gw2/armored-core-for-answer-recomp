# A test copy's controller (dot-sourced by pads.ps1 and hold_pad.ps1; the same file in both games' repositories).
#
#   New-TestPad          a private one: a small piece of shared memory that only a game copy started with its number reads
#                        (--ac4_test_pad=<number> / --acfa_test_pad=<number>, 10 and up). Windows has no controller then, so nothing else
#                        can hear it. (Windows lets any Xbox controller, a virtual one too, drive its own apps while they are in front:
#                        the tests' presses moved about in Snipping Tool, found 2026-12-19.)
#   New-TestPad -Real    a virtual Xbox controller in Windows (ViGEmBus), slot 0 to 3: only for the own-pad test, which shows that the
#                        games read a real one
# Both: .Slot, .Button(<name>, $true|$false), .Axis('LeftThumbX' ..., <-32768..32767>), .Slider('LeftTrigger' | 'RightTrigger', <0..255>),
# .Beat() (call it all the time: a private one whose writer is silent for 2 s counts as idle) and .Disconnect().
if (-not ('TestPads.PrivatePad' -as [type])) {
Add-Type -ReferencedAssemblies System.Core @'
using System; using System.IO; using System.IO.MemoryMappedFiles; using System.Runtime.InteropServices;
namespace TestPads {
public class PrivatePad {
  [DllImport("kernel32.dll")] static extern ulong GetTickCount64();
  public int Slot = -1;
  MemoryMappedFile f; MemoryMappedViewAccessor v;
  ushort buttons; byte lt, rt; short lx, ly, rx, ry;
  public PrivatePad() {
    // (a number nobody has: only one program can make the memory of that name, so both games' tests never share one by accident)
    for (int n = 10; n < 100 && f == null; n++) { try { f = MemoryMappedFile.CreateNew("Local\\ac_test_pad_" + n, 64); Slot = n; } catch (IOException) { } }
    if (f == null) return;
    v = f.CreateViewAccessor(0, 64);
    Write();
    v.Write(0, 0x44415054);  // "TPAD"
  }
  void Write() {
    // (the first eight bytes in one write, so a press and a stick never come apart)
    v.Write(8, (ulong)buttons | (ulong)lt << 16 | (ulong)rt << 24 | (ulong)(ushort)lx << 32 | (ulong)(ushort)ly << 48);
    v.Write(16, (uint)(ushort)rx | (uint)(ushort)ry << 16);
    Beat();
  }
  public void Beat() { if (v != null) v.Write(24, GetTickCount64()); }
  public void Button(string name, bool down) {
    int m;
    switch (name.ToLowerInvariant()) {
      case "up": m = 1; break; case "down": m = 2; break; case "left": m = 4; break; case "right": m = 8; break;
      case "start": m = 0x10; break; case "back": m = 0x20; break; case "leftthumb": m = 0x40; break; case "rightthumb": m = 0x80; break;
      case "leftshoulder": m = 0x100; break; case "rightshoulder": m = 0x200; break; case "guide": m = 0x400; break;
      case "a": m = 0x1000; break; case "b": m = 0x2000; break; case "x": m = 0x4000; break; case "y": m = 0x8000; break;
      default: return;
    }
    buttons = (ushort)(down ? buttons | m : buttons & ~m); Write();
  }
  public void Axis(string name, short value) {
    switch (name) { case "LeftThumbX": lx = value; break; case "LeftThumbY": ly = value; break; case "RightThumbX": rx = value; break; case "RightThumbY": ry = value; break; }
    Write();
  }
  public void Slider(string name, byte value) { if (name == "LeftTrigger") lt = value; else if (name == "RightTrigger") rt = value; Write(); }
  public void Disconnect() {
    if (f == null) return;
    buttons = 0; lt = rt = 0; lx = ly = rx = ry = 0; Write();
    v.Dispose(); f.Dispose(); f = null; v = null;
  }
}
}
'@
}
$script:PadButtonNames = 'Up', 'Down', 'Left', 'Right', 'Start', 'Back', 'LeftThumb', 'RightThumb', 'LeftShoulder', 'RightShoulder', 'Guide', 'A', 'B', 'X', 'Y'
function New-TestPad([switch]$Real) {
    if (-not $Real) { return New-Object TestPads.PrivatePad }
    Add-Type -Path "$(Split-Path $PSScriptRoot -Parent)\work\vigem\lib\netstandard2.0\Nefarius.ViGEm.Client.dll"
    if (-not $script:VigemClient) { $script:VigemClient = New-Object Nefarius.ViGEm.Client.ViGEmClient }
    $c = $script:VigemClient.CreateXbox360Controller(); $c.Connect()
    $slot = -1; $end = (Get-Date).AddSeconds(5)
    while ($slot -lt 0 -and (Get-Date) -lt $end) { try { $slot = $c.UserIndex } catch { Start-Sleep -Milliseconds 100 } }
    $named = { param($type, $name) foreach ($f in $type.GetFields('Public,Static')) { if ($f.Name -ieq $name) { return $f.GetValue($null) } } }
    $p = New-Object PSObject -Property @{ Slot = $slot; Pad = $c; Named = $named }
    $p | Add-Member ScriptMethod Button { param($n, $down) $b = & $this.Named ([Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Button]) $n; if ($b) { $this.Pad.SetButtonState($b, [bool]$down) } }
    $p | Add-Member ScriptMethod Axis { param($n, $v) $this.Pad.SetAxisValue((& $this.Named ([Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Axis]) $n), [int16]$v) }
    $p | Add-Member ScriptMethod Slider { param($n, $v) $this.Pad.SetSliderValue((& $this.Named ([Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Slider]) $n), [byte]$v) }
    $p | Add-Member ScriptMethod Beat { }
    $p | Add-Member ScriptMethod Disconnect { $this.Pad.Disconnect() }
    return $p
}
