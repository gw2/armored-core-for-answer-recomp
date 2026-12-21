# Armored Core: For Answer: the damaged-data test's own build of the game (tests\fa_fuzz_test.ps1). It is the same game with the test hook
# built in (ACFA_NET_FUZZ=ON, src\acfa_net_fuzz.cpp: a copy started with --acfa_net_fuzz damages what other players send it), in a build
# folder of its own, acfa\out\build\fuzz. The build for playing (out\build\win-amd64-relwithdebinfo) is never touched.
#
#   powershell -File tools\fuzz_build.ps1
#
# The folder is set up the first time (the RelWithDebInfo preset, in that folder, with the hook on); every run after that builds again,
# and the build tool (Ninja) only does something when the code changed since the last time. Prints "built: <acfa.exe>" and exits 0, or
# prints the compiler's first errors and exits 1. The build's own output is in acfa\fuzz_build.log.
$root = Split-Path $PSScriptRoot -Parent
$proj = "$root\acfa"; $dir = "$proj\out\build\fuzz"; $log = "$proj\fuzz_build.log"; $exe = "$dir\acfa.exe"
# (the test's copies of this build only: a running one holds the exe, and the build would fail)
Get-CimInstance Win32_Process -Filter "Name='acfa.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.ExecutablePath -eq $exe } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
# (the SDK: REXSDK, or the one the build for playing was set up with)
$sdk = $env:REXSDK
if (-not $sdk) { $l = Select-String -LiteralPath "$proj\out\build\win-amd64-relwithdebinfo\CMakeCache.txt" -Pattern '^CMAKE_PREFIX_PATH:[^=]*=(.+)$' -ErrorAction SilentlyContinue | Select-Object -First 1; if ($l) { $sdk = $l.Matches[0].Groups[1].Value.Trim() } }
if (-not $sdk -or -not (Test-Path $sdk)) { "ReXGlue SDK not found (set REXSDK)"; exit 1 }
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
if (-not $vs) { 'Visual Studio 2022 was not found'; exit 1 }
$configure = if (Test-Path "$dir\build.ninja") { '' } else { "cmake --preset win-amd64-relwithdebinfo -B `"$dir`" -DACFA_NET_FUZZ=ON -DCMAKE_PREFIX_PATH=`"$($sdk -replace '\\', '/')`" > `"$log`" 2>&1 && " }
$env:PATH = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer;$vs\VC\Tools\Llvm\x64\bin;$env:PATH"   # (vcvars64.bat calls vswhere; clang)
$cmd = "call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && cd /d `"$proj`" && $configure" +
       "cmake -DACFA_NET_FUZZ=ON `"$dir`" >> `"$log`" 2>&1 && cmake --build `"$dir`" >> `"$log`" 2>&1"
$t = [Diagnostics.Stopwatch]::StartNew()
cmd /c $cmd
if ($LASTEXITCODE -ne 0 -or -not (Test-Path $exe)) {
    "the fuzz build failed after $([math]::Round($t.Elapsed.TotalMinutes, 1)) min (acfa\fuzz_build.log):"
    Select-String -Path $log -Pattern 'error|not recognized' | Select-Object -First 12 | ForEach-Object { "  $($_.Line)" }
    exit 1
}
# (the hook must be in it: its setting's name is in the exe)
if (-not (Select-String -LiteralPath $exe -SimpleMatch 'acfa_net_fuzz' -Quiet)) { "built, but $exe has no acfa_net_fuzz setting: the hook is not in it"; exit 1 }
"built: $exe ($([math]::Round($t.Elapsed.TotalMinutes, 1)) min)"
exit 0
