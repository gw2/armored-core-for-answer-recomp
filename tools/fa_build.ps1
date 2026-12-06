# Armored Core: For Answer: stops the game, builds, and prints the compiler's
# errors (the build's own output goes to acfa\build.log). Returns $true when
# the build worked.
Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
cmd /c "`"$PSScriptRoot\build.bat`" acfa" | Out-Null
if ($LASTEXITCODE -ne 0) {
    Select-String -Path "$PSScriptRoot\..\acfa\build.log" -Pattern 'error' | Select-Object -First 12 | ForEach-Object { $_.Line }
    return $false
}
return $true
