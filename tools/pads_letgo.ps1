# Lets go of what the virtual pads hold once a log has a line like Pattern, or after Seconds: started by the two-copy scripts when they make the
# copies fight, so that a held stick and triggers never go through a menu on their own.
param([string[]]$Logs, [string]$Pattern, [int]$Seconds = 180, [string]$PadsDir)
for ($i = 0; $i -lt $Seconds; $i++) {
    if (Select-String -Path $Logs -Pattern $Pattern -Quiet -ErrorAction SilentlyContinue) { break }
    Start-Sleep -Seconds 1
}
foreach ($n in 1, 2) {   # (the pads' own program reads the file now and then: try again while it does)
    for ($try = 0; $try -lt 50; $try++) {
        try { Set-Content (Join-Path $PadsDir "$n.hold") '0 0 0 0 0 0' -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 100 }
    }
}
