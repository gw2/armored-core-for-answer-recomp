@echo off
rem Builds and runs the tests of the cheat detection's judging (tests\watch), with the address and undefined behaviour checks of Clang.
rem "count": how many results it gives, without running it (tools\run_tests.ps1 counts every total before a run).
setlocal
set "ROOT=%~dp0.."
if /i "%~1"=="count" ( python -I "%ROOT%\tools\count_tests.py" --table "%ROOT%\tests\watch\test_match_watch.cpp" & exit /b 0 )
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio 2022 was not found. & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%VS%\VC\Tools\Llvm\x64\bin;%PATH%"
set "OUT=%ROOT%\acfa\out\test"
if not exist "%OUT%" mkdir "%OUT%"
clang++ -std=c++23 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I "%ROOT%\acfa\src" "%ROOT%\tests\watch\test_match_watch.cpp" "%ROOT%\acfa\src\match_watch.cpp" -o "%OUT%\test_match_watch.exe" || exit /b 1
for /f "delims=" %%i in ('clang++ -print-runtime-dir') do set "PATH=%%i;%PATH%"
"%OUT%\test_match_watch.exe"
exit /b %ERRORLEVEL%
