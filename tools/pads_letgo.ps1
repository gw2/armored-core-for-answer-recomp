# Holds what a virtual pad (tools\pads.ps1) should hold in a match, and only while the games are in it: started by Nav-PadHold (nav.ps1).
# Every 200 ms it reads the last "state:" line of each log; while every one says the game shows no menu (InMatch), the pad holds State,
# otherwise nothing. It ends, holding nothing, once a log has a line like Pattern (the match is over) or after Seconds, also if the test
# that started it has stopped or failed. A held stick and triggers therefore never go through a menu on their own.
# Without InMatch: State is held from the start (it was written by Nav-PadHold) until Pattern or Seconds.
param([int]$Pad, [string]$State = '', [string]$Logs = '', [string]$Pattern = '', [string]$InMatch = '', [int]$Seconds = 180, [string]$PadsDir)
$logFiles = @($Logs -split '\|' | Where-Object { $_ })   # (one string, the paths with | between them)
$file = Join-Path $PadsDir "$Pad.hold"
$nothing = '0 0 0 0 0 0'
$script:wrote = $null
function Write-Hold([string]$what, [string]$why) {
    $script:wrote = $what
    Add-Content (Join-Path $PadsDir 'letgo.log') "$(Get-Date -Format HH:mm:ss.fff) pad $Pad [$what] $why" -ErrorAction SilentlyContinue
    for ($try = 0; $try -lt 50; $try++) {   # (the pads' own program reads the file now and then)
        try { Set-Content $file $what -ErrorAction Stop; return } catch { Start-Sleep -Milliseconds 100 }
    }
}
# Each log is read as it grows, from where the last look ended, so its last "state:" line is always known (during a match the game logs a lot
# and the state not at all, so a look at its end only would not find it).
$script:readTo = @{}; $script:lastState = @{}
function Read-State([string]$path) {
    try {
        $s = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite,Delete')
        try {
            $from = if ($script:readTo.ContainsKey($path) -and $script:readTo[$path] -le $s.Length) { $script:readTo[$path] } else { 0 }
            $s.Seek($from, 'Begin') | Out-Null
            $r = New-Object IO.StreamReader($s)
            while ($null -ne ($line = $r.ReadLine())) { if ($line.Contains('state: ')) { $script:lastState[$path] = $line } }
            $script:readTo[$path] = $s.Length
        } finally { $s.Close() }
    } catch {}
    return $script:lastState[$path]
}
$since = @{}; foreach ($l in $logFiles) { $since[$l] = (Get-Item $l -ErrorAction SilentlyContinue).Length }
$start = (Get-Item $file -ErrorAction SilentlyContinue).LastWriteTimeUtc
$holding = -not $InMatch
Add-Content (Join-Path $PadsDir 'letgo.log') "$(Get-Date -Format HH:mm:ss.fff) pad $Pad watching (in match: [$InMatch], over: [$Pattern], logs: $($logFiles.Count))" -ErrorAction SilentlyContinue
for ($end = (Get-Date).AddSeconds($Seconds); (Get-Date) -lt $end; Start-Sleep -Milliseconds 200) {
    if (-not $InMatch -and (Get-Item $file -ErrorAction SilentlyContinue).LastWriteTimeUtc -ne $start) { exit }   # (held anew since: not ours)
    if ($Pattern -and $logFiles -and (Select-String -Path $logFiles -Pattern $Pattern -Quiet -ErrorAction SilentlyContinue)) { break }
    if ($InMatch) {
        if ($null -ne $script:wrote -and ((Get-Content $file -ErrorAction SilentlyContinue) -join '') -ne $script:wrote) { exit }   # (somebody else holds or let go since)
        $in = $logFiles.Count -gt 0
        foreach ($l in $logFiles) { if ((Read-State $l) -notmatch $InMatch) { $in = $false } }
        if ($in -and -not $holding) { Write-Hold $State 'in the match'; $holding = $true }
        elseif (-not $in -and $holding) { Write-Hold $nothing 'a menu'; $holding = $false }
    }
}
Write-Hold $nothing 'done'
