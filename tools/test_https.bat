@echo off
rem Builds the games' HTTPS client as a small program and tests it against servers on this PC (tests\https).
setlocal
set "ROOT=%~dp0.."
rem "count": how many results this test gives, without running it: the unittest cases of tests\https\test_client.py
if /i "%~1"=="count" ( python -I "%ROOT%\tools\count_tests.py" "%ROOT%\tests\https\test_client.py" & exit /b 0 )
set "SRC=%ROOT%\acfa\src"
set "OUT=%ROOT%\acfa\out\test"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio 2022 was not found. & exit /b 1
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=%VS%\VC\Tools\Llvm\x64\bin;%PATH%"
if not exist "%OUT%" mkdir "%OUT%"
clang++ -std=c++23 -O1 -g -Wall -Wextra -I "%SRC%" "%ROOT%\tests\https\client.cpp" "%SRC%\server_http.cpp" -lwinhttp -lws2_32 -lcrypt32 -o "%OUT%\https_client.exe" || exit /b 1
python -I "%ROOT%\tests\https\test_client.py" "%OUT%\https_client.exe"
exit /b %ERRORLEVEL%
