# Mutes the sound of game copies started by a test: only theirs, in Windows' own mixer (each program has its own volume there), never the
# PC's volume or any other program. A program has a mixer entry only once it plays sound, so this keeps looking while the copies run. Started by Nav-Mute (nav.ps1) for every copy a test starts.
# (-Ids 123,456 comes from powershell -File as one text, never as a list: as [int[]] it was refused, the helper quit at once, and no test with
# two copies was muted until 2026-12-20)
param([string[]]$Ids)
[int[]]$Ids = @($Ids -split ',' | Where-Object { $_.Trim() } | ForEach-Object { [int]$_ })
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class TestMute {
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator {}
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("A95664D2-9614-4F35-A746-DE8DB63617E6")]
    interface IMMDeviceEnumerator { int NotImpl1(); [PreserveSig] int GetDefaultAudioEndpoint(int flow, int role, out IMMDevice device); }
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("D666063F-1587-4E43-81F1-B948E807363F")]
    interface IMMDevice { [PreserveSig] int Activate(ref Guid iid, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F")]
    interface IAudioSessionManager2 { int NotImpl1(); int NotImpl2(); [PreserveSig] int GetSessionEnumerator(out IAudioSessionEnumerator e); }
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("E2F5BB11-0570-40CA-ACDD-3AA01277DEE8")]
    interface IAudioSessionEnumerator { [PreserveSig] int GetCount(out int n); [PreserveSig] int GetSession(int i, out IAudioSessionControl2 s); }
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("bfb7ff88-7239-4fc9-8fa2-07c950be9c6d")]
    interface IAudioSessionControl2 {
        int NotImpl0(); int NotImpl1(); int NotImpl2(); int NotImpl3(); int NotImpl4(); int NotImpl5(); int NotImpl6(); int NotImpl7(); int NotImpl8();
        int NotImpl9(); int NotImpl10(); [PreserveSig] int GetProcessId(out uint pid);
    }
    [InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("87CE5498-68D6-44E5-9215-6DA47EF883D8")]
    interface ISimpleAudioVolume { int NotImpl1(); int NotImpl2(); [PreserveSig] int SetMute(bool mute, ref Guid ctx); }
    // How many of the processes' mixer entries were muted.
    public static int Mute(int[] ids) {
        IMMDeviceEnumerator en = (IMMDeviceEnumerator)new MMDeviceEnumerator();
        IMMDevice dev; if (en.GetDefaultAudioEndpoint(0, 1, out dev) != 0) return 0;
        Guid iid = typeof(IAudioSessionManager2).GUID; object o;
        if (dev.Activate(ref iid, 23, IntPtr.Zero, out o) != 0) return 0;
        IAudioSessionEnumerator e; if (((IAudioSessionManager2)o).GetSessionEnumerator(out e) != 0) return 0;
        int n, done = 0; e.GetCount(out n);
        for (int i = 0; i < n; i++) {
            IAudioSessionControl2 s; if (e.GetSession(i, out s) != 0) continue;
            uint pid; s.GetProcessId(out pid);
            if (Array.IndexOf(ids, (int)pid) < 0) continue;
            Guid none = Guid.Empty; if (((ISimpleAudioVolume)s).SetMute(true, ref none) == 0) done++;
        }
        return done;
    }
}
'@
# A game can open more than one mixer entry, and later ones (For Answer opens its game sound after the movies): so every few seconds, for as
# long as the copies run, whatever entry of theirs is there is muted again.
# (four times a second for the first two minutes, when the entries appear: a new one is heard for at most a quarter of a second)
$start = Get-Date
while (Get-Process -Id $Ids -ErrorAction SilentlyContinue) {
    [TestMute]::Mute($Ids) | Out-Null
    Start-Sleep -Milliseconds $(if (((Get-Date) - $start).TotalSeconds -lt 120) { 250 } else { 2000 })
}
