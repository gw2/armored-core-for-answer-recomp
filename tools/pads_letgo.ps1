# Holds what a virtual pad (tools\pads.ps1) should hold in a match, and only while the games are in it: started by Nav-PadHold (nav.ps1).
# Every 200 ms it reads the last "state:" line of each log; while every one says the game shows no menu (InMatch), the pad holds State,
# otherwise nothing. It ends, holding nothing, once a log has a line like Pattern (the match is over) or after Seconds, also if the test
# that started it has stopped or failed. A held stick and triggers therefore never go through a menu on their own.
# State can be a round of several, each with its seconds: "0 32767 0 0 255 0 @25; 0 0 32767 0 255 0 @2" goes forward for 25 s, then climbs and
# turns for 2 s, and begins again, from the moment the match does.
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
            # (only whole lines, and the next look starts right after the last of them: what the game wrote during the look, or half a line at
            # its end, was skipped before 2026-12-19, and with it the line that says the match has begun: the pads then held nothing)
            $buf = New-Object byte[] ($s.Length - $from); $n = 0
            while ($n -lt $buf.Length -and ($k = $s.Read($buf, $n, $buf.Length - $n)) -gt 0) { $n += $k }
            $whole = if ($n) { [Array]::LastIndexOf($buf, [byte]10, $n - 1) + 1 } else { 0 }
            foreach ($line in ([Text.Encoding]::UTF8.GetString($buf, 0, $whole) -split "`n")) { if ($line.Contains('state: ')) { $script:lastState[$path] = $line.TrimEnd() } }
            $script:readTo[$path] = $from + $whole
        } finally { $s.Close() }
    } catch {}
    return $script:lastState[$path]
}
$round = @($State -split ';' | Where-Object { $_.Trim() } | ForEach-Object { $q = $_ -split '@'; @{ Hold = $q[0].Trim(); Seconds = $(if ($q.Count -gt 1) { [double]$q[1] } else { 0 }) } })
$total = 0.0; foreach ($r in $round) { $total += $r.Seconds }
# What the round holds $t seconds after the match began.
function Round-At([double]$t) {
    if ($round.Count -lt 2 -or $total -le 0) { return $round[0].Hold }
    $t = $t % $total
    foreach ($r in $round) { if ($t -lt $r.Seconds) { return $r.Hold }; $t -= $r.Seconds }
    return $round[-1].Hold
}
$began = $null
$since = @{}; foreach ($l in $logFiles) { $since[$l] = (Get-Item $l -ErrorAction SilentlyContinue).Length }
$start = (Get-Item $file -ErrorAction SilentlyContinue).LastWriteTimeUtc
$holding = -not $InMatch
Add-Content (Join-Path $PadsDir 'letgo.log') "$(Get-Date -Format HH:mm:ss.fff) pad $Pad watching (in match: [$InMatch], over: [$Pattern], logs: $($logFiles.Count))" -ErrorAction SilentlyContinue
# It ends too when the pads it was started for are gone (their slots.txt is another one or none): a match that never began left it holding, and it
# pressed through the menus of the next copies on a pad with the same number (2026-12-20).
$pads = Join-Path $PadsDir 'slots.txt'; $padsAt = (Get-Item $pads -ErrorAction SilentlyContinue).LastWriteTimeUtc
for ($end = (Get-Date).AddSeconds($Seconds); (Get-Date) -lt $end; Start-Sleep -Milliseconds 200) {
    if ((Get-Item $pads -ErrorAction SilentlyContinue).LastWriteTimeUtc -ne $padsAt) { exit }
    if (-not $InMatch -and (Get-Item $file -ErrorAction SilentlyContinue).LastWriteTimeUtc -ne $start) { exit }   # (held anew since: not ours)
    if ($Pattern -and $logFiles -and (Select-String -Path $logFiles -Pattern $Pattern -Quiet -ErrorAction SilentlyContinue)) { break }
    if ($InMatch) {
        if ($null -ne $script:wrote -and ((Get-Content $file -ErrorAction SilentlyContinue) -join '') -ne $script:wrote) { exit }   # (somebody else holds or let go since)
        $in = $logFiles.Count -gt 0
        foreach ($l in $logFiles) { if ((Read-State $l) -notmatch $InMatch) { $in = $false } }
        if ($in -and -not $holding) { $began = Get-Date; Write-Hold (Round-At 0) 'in the match'; $holding = $true }
        elseif ($in -and (Round-At ((Get-Date) - $began).TotalSeconds) -ne $script:wrote) { Write-Hold (Round-At ((Get-Date) - $began).TotalSeconds) 'the next of the round' }
        elseif (-not $in -and $holding) { Write-Hold $nothing 'a menu'; $holding = $false }
    }
}
Write-Hold $nothing 'done'
