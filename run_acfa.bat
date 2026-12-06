@echo off
rem Launches the recompiled Armored Core: For Answer build.
rem Settings live in "Saved Games\Armored Core For Answer\acfa.toml" (or use VIDEO OPTIONS in the game's System menu).
rem The game folder is found automatically (the "game_fa" folder beside this file).
rem Keys: F10 quit, F11 toggle fullscreen.
set ROOT=%~dp0
start "" /D "%ROOT%acfa\out\build\win-amd64-relwithdebinfo" "%ROOT%acfa\out\build\win-amd64-relwithdebinfo\acfa.exe" %*
