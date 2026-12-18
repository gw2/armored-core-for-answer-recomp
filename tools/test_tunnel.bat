@echo off
rem Builds and runs the tests of ONLINE's protocol (tests\tunnel), with the address and undefined behaviour checks of Clang.
setlocal
set "ROOT=%~dp0.."
rem "count": how many results this test gives, without running it (tools\run_tests.ps1 counts every total before a run): one per
rem entry of test_core's table, one for test_relay
if /i "%~1"=="count" ( python -I "%ROOT%\tools\count_tests.py" --table "%ROOT%\tests\tunnel\test_core.cpp" --plus 1 & exit /b 0 )
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio 2022 was not found. & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%VS%\VC\Tools\Llvm\x64\bin;%PATH%"
set "OUT=%ROOT%\acfa\out\test"
if not exist "%OUT%" mkdir "%OUT%"
clang++ -std=c++23 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I "%ROOT%\acfa\src" "%ROOT%\tests\tunnel\test_core.cpp" "%ROOT%\acfa\src\tunnel_core.cpp" "%ROOT%\acfa\src\match_crypto.cpp" -lbcrypt -o "%OUT%\test_core.exe" || exit /b 1
for /f "delims=" %%i in ('clang++ -print-runtime-dir') do set "PATH=%%i;%PATH%"
"%OUT%\test_core.exe"
if errorlevel 1 exit /b 1
clang++ -std=c++23 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I "%ROOT%\acfa\src" "%ROOT%\tests\tunnel\test_relay.cpp" "%ROOT%\acfa\src\tunnel_core.cpp" "%ROOT%\acfa\src\match_crypto.cpp" "%ROOT%\acfa\src\relay_core.cpp" -lbcrypt -o "%OUT%\test_relay.exe" || exit /b 1
"%OUT%\test_relay.exe"
exit /b %ERRORLEVEL%
