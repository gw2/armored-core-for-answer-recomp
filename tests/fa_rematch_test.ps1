# Armored Core: For Answer, a rematch: two ONLINE matches one after the other in the same room, through the real menus and the matchmaking server
# (tools\fa_mp2.ps1). Each is fought to its end, with one winner, the same on both copies, and the server counts each of them.
#
#   powershell -File tools\run_tests.ps1 -Rematch        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 6
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
. "$root\tools\fa_match_check.ps1"
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name$(if ($why) { "  ($why)" })" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
$logs = [ordered]@{ A = $FaPair.LogA; B = $FaPair.LogB }; $from = @{ A = 0L; B = 0L }
function Since([string]$c) { $s = [IO.File]::Open($logs[$c], 'Open', 'Read', 'ReadWrite,Delete'); try { [void]$s.Seek([math]::Min($from[$c], $s.Length), 'Begin'); (New-Object IO.StreamReader($s, [Text.Encoding]::UTF8)).ReadToEnd() } finally { $s.Close() } }
# What the server said to both copies' results of the match in hand: the room, and how often it was counted.
function Counted {
    $end = (Get-Date).AddSeconds(30)
    do { $said = @(foreach ($c in 'A', 'B') { [regex]::Matches((Since $c), '(?:win|loss|draw) reported for room (\w+): (\d+) (.*)') }); if ($said.Count -ge 2) { break }; Start-Sleep -Milliseconds 500 } while ((Get-Date) -lt $end)
    $rooms = @($said | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    [pscustomobject]@{ Room = $rooms -join ' and '; Ok = $said.Count -eq 2 -and $rooms.Count -eq 1 -and @($said | Where-Object { $_.Groups[3].Value -match '"status": ?"counted"' }).Count -eq 1; Says = (@($said | ForEach-Object { $_.Value.Trim() }) -join ' | ') }
}
try {
    $out = @(& "$root\tools\fa_mp2.ps1" -Online -Server $Server -Join -Ready -Fight -Result *>&1 | ForEach-Object { "$_" }); $out | ForEach-Object { "  $_" }; $text = $out -join "`n"
    $ok = $text -match '(?m)^MATCH OK' -and $text -notmatch '(?m)^MATCH BAD'
    Result 'the first match is fought to its end, the same on both, and both are in the lobby again' $ok "$([regex]::Match($text, '(?m)^MATCH .*$').Value)"
    $one = Counted; Result 'the server counts it' $one.Ok $one.Says
    if (-not $ok) { throw 'no first match' }
    foreach ($c in 'A', 'B') { $from[$c] = (Get-Item -LiteralPath $logs[$c]).Length }
    $out = @(& "$root\tools\fa_mp2.ps1" -Next -Online -Server $Server -Ready -Fight *>&1 | ForEach-Object { "$_" }); $out | ForEach-Object { "  $_" }; $text = $out -join "`n"
    Result 'READY on both in the same room, and the second match begins' ($text -match 'both pilots fight') ''
    $ids = @(Get-Content $FaPair.Pids | ForEach-Object { [int]$_ }); $end = (Get-Date).AddMinutes(6)
    while ((Get-Date) -lt $end -and @($ids | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue }).Count -eq 2 -and -not ((Since 'A') -match 'online: match over' -and (Since 'B') -match 'online: match over')) { Start-Sleep -Seconds 1 }
    $two = Counted   # (its lines come after the result's, and the word about the other pilot before it)
    $part = @{}; foreach ($c in 'A', 'B') { $part[$c] = "$root\work\rematch_$c.log"; [IO.File]::WriteAllText($part[$c], (Since $c)) }
    $bad = @(Fa-MatchResult $part.A $part.B -Minutes 0)
    Result 'it is fought to its end too, the same on both' (-not $bad.Count) ($bad -join '; ')
    Result 'the server counts it as another match of that room' ($two.Ok -and $two.Room -eq $one.Room) "first room $($one.Room); $($two.Says)"
    $run = @(foreach ($c in 'A', 'B') { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$root\work\rematch_$c.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\fa_mp2.ps1`"", '-Phase', 'lobby', '-Copy', $c, '-CopyPid', $ids[[int]($c -eq 'B')], '-Online'; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 120 -ErrorAction SilentlyContinue; $said = @(foreach ($c in 'A', 'B') { Get-Content "$root\work\rematch_$c.txt" -ErrorAction SilentlyContinue })
    Result 'both are in the lobby once more, and neither crashed' (-not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count -and -not (Select-String -LiteralPath $logs.A, $logs.B -Pattern '\[acfa\] crash:' -Quiet)) ($said -join '; ')
} catch { "stopped: $_" } finally {
    Get-Content $FaPair.Pids -ErrorAction SilentlyContinue | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force }
    . "$root\tools\nav.ps1"; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
