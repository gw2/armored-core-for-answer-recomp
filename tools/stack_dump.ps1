# Prints the call stack of every thread of the running acfa.exe (host functions, including the game's
# recompiled ones as sub_XXXXXXXX), to see where a hung game is blocked. Uses dbghelp and the build's PDB.
#   -Tid n       only that thread
#   -Frames n    frames per thread (default 40)
param([int]$Tid = 0, [int]$Frames = 40)

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class Stk {
  [StructLayout(LayoutKind.Sequential)] public struct ADDRESS64 { public ulong Offset; public ushort Segment; public int Mode; }
  [StructLayout(LayoutKind.Sequential)] public struct KDHELP64 { public ulong Thread; public uint ThCallbackStack, ThCallbackBStore, NextCallback, FramePointer; public ulong KiCallUserMode, KeUserCallbackDispatcher, SystemRangeStart, KiUserExceptionDispatcher, StackBase, StackLimit; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 5)] public ulong[] Reserved; }
  [StructLayout(LayoutKind.Sequential)] public struct STACKFRAME64 { public ADDRESS64 AddrPC, AddrReturn, AddrFrame, AddrStack, AddrBStore; public IntPtr FuncTableEntry; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 4)] public ulong[] Params; public int Far, Virtual; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 3)] public ulong[] Reserved; public KDHELP64 KdHelp; }
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)] public struct SYMBOL_INFO { public uint SizeOfStruct, TypeIndex; [MarshalAs(UnmanagedType.ByValArray, SizeConst = 2)] public ulong[] Reserved; public uint Index, Size; public ulong ModBase; public uint Flags; public ulong Value, Address; public uint Register, Scope, Tag, NameLen, MaxNameLen; [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 512)] public string Name; }
  [DllImport("kernel32.dll")] public static extern IntPtr OpenThread(uint access, bool inherit, uint tid);
  [DllImport("kernel32.dll")] public static extern uint SuspendThread(IntPtr h);
  [DllImport("kernel32.dll")] public static extern uint ResumeThread(IntPtr h);
  [DllImport("kernel32.dll")] public static extern bool GetThreadContext(IntPtr h, IntPtr ctx);
  [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
  [DllImport("dbghelp.dll")] public static extern bool SymInitialize(IntPtr proc, string path, bool invade);
  [DllImport("dbghelp.dll")] public static extern uint SymSetOptions(uint o);
  [DllImport("dbghelp.dll")] public static extern bool SymFromAddr(IntPtr proc, ulong addr, out ulong disp, IntPtr sym);
  [DllImport("dbghelp.dll")] public static extern bool StackWalk64(uint machine, IntPtr proc, IntPtr thread, ref STACKFRAME64 frame, IntPtr ctx, IntPtr rd, IntPtr fta, IntPtr gmb, IntPtr tr);
  [DllImport("dbghelp.dll")] public static extern IntPtr SymFunctionTableAccess64(IntPtr proc, ulong addr);
  [DllImport("dbghelp.dll")] public static extern ulong SymGetModuleBase64(IntPtr proc, ulong addr);

  public static string Dump(uint pid, uint tid, int frames, string symPath) {
    var sb = new StringBuilder();
    IntPtr proc = OpenProcess(0x1F0FFF, false, pid);
    SymSetOptions(0x2 | 0x4 | 0x10000);   // undecorated names, defer loads, no prompts
    SymInitialize(proc, symPath, true);
    IntPtr th = OpenThread(0x1F03FF, false, tid);
    if (th == IntPtr.Zero) return "cannot open thread " + tid;
    SuspendThread(th);
    IntPtr ctx = Marshal.AllocHGlobal(1232 + 16);
    long aligned = (ctx.ToInt64() + 15) & ~15L;
    IntPtr c = new IntPtr(aligned);
    for (int i = 0; i < 1232; i++) Marshal.WriteByte(c, i, 0);
    Marshal.WriteInt32(c, 0x30, 0x10001F);  // CONTEXT_ALL (AMD64)
    if (!GetThreadContext(th, c)) { ResumeThread(th); return "no context"; }
    var f = new STACKFRAME64();
    f.Params = new ulong[4]; f.Reserved = new ulong[3]; f.KdHelp.Reserved = new ulong[5];
    ulong rip = (ulong)Marshal.ReadInt64(c, 0xF8), rsp = (ulong)Marshal.ReadInt64(c, 0x98), rbp = (ulong)Marshal.ReadInt64(c, 0xA0);
    f.AddrPC.Offset = rip; f.AddrPC.Mode = 3; f.AddrFrame.Offset = rbp; f.AddrFrame.Mode = 3; f.AddrStack.Offset = rsp; f.AddrStack.Mode = 3;
    IntPtr symMem = Marshal.AllocHGlobal(Marshal.SizeOf(typeof(SYMBOL_INFO)) + 600);
    for (int n = 0; n < frames; n++) {
      if (!StackWalk64(0x8664, proc, th, ref f, c, IntPtr.Zero, Marshal.GetFunctionPointerForDelegate(new FTA(SymFunctionTableAccess64)), Marshal.GetFunctionPointerForDelegate(new GMB(SymGetModuleBase64)), IntPtr.Zero)) break;
      if (f.AddrPC.Offset == 0) break;
      var si = new SYMBOL_INFO(); si.SizeOfStruct = 88; si.MaxNameLen = 512; si.Reserved = new ulong[2];
      Marshal.StructureToPtr(si, symMem, false);
      ulong disp; string name = "?";
      if (SymFromAddr(proc, f.AddrPC.Offset, out disp, symMem)) { var r = (SYMBOL_INFO)Marshal.PtrToStructure(symMem, typeof(SYMBOL_INFO)); name = r.Name + "+0x" + disp.ToString("X"); }
      sb.AppendLine(string.Format("  #{0,2} {1:X16} {2}", n, f.AddrPC.Offset, name));
    }
    ResumeThread(th); CloseHandle(th);
    return sb.ToString();
  }
  public delegate IntPtr FTA(IntPtr p, ulong a);
  public delegate ulong GMB(IntPtr p, ulong a);
}
"@

$p = Get-Process acfa -ErrorAction Stop | Select-Object -First 1
$sym = "$PSScriptRoot\..\acfa\out\build\win-amd64-relwithdebinfo"
foreach ($t in $p.Threads) {
    if ($Tid -and $t.Id -ne $Tid) { continue }
    "thread $($t.Id)  state=$($t.ThreadState) wait=$($t.WaitReason) cpu=$($t.TotalProcessorTime)"
    [Stk]::Dump([uint32]$p.Id, [uint32]$t.Id, $Frames, $sym)
}
