# Armored Core: For Answer: stops the game, builds, and prints the compiler's
# errors (the build's own output goes to acfa\build.log). Returns $true when
# the build worked.
# (the game's test copies only, never the player's own game: a running copy of the player's holds the exe, and the build then fails)
Get-CimInstance Win32_Process -Filter "Name='acfa.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -match '--acfa_test_pad=\d' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
cmd /c "`"$PSScriptRoot\build.bat`" acfa" | Out-Null
if ($LASTEXITCODE -ne 0) {
    Select-String -Path "$PSScriptRoot\..\acfa\build.log" -Pattern 'error' | Select-Object -First 12 | ForEach-Object { $_.Line }
    return $false
}
return $true
