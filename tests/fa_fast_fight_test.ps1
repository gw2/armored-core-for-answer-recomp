# Armored Core: For Answer, an ONLINE match with one copy at FRAME RATE 90 and the other at 60, through the real menus and the matchmaking server
# (tools\fa_mp2.ps1): each keeps its rate in the fight, the game's time goes as the clock does on both, and both have the same match and result.
#
#   powershell -File tools\run_tests.ps1 -FastFight        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 5
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name$(if ($why) { "  ($why)" })" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
$out = @(& "$root\tools\fa_mp2.ps1" -Online -Server $Server -Join -Ready -Fight -Result -GameArgs '--acfa_log_fps=true' -GameArgsA '--acfa_frame_rate=90' -GameArgsB '--acfa_frame_rate=60' *>&1 | ForEach-Object { "$_" }); $out | ForEach-Object { "  $_" }
$text = $out -join "`n"
Result 'both copies reach the lobby, and the match starts' ($text -match 'A: in the lobby' -and $text -match 'B: in the lobby' -and $text -match 'both ready')
Result 'it is fought to its end, the same on both' ($text -match '(?m)^MATCH OK' -and $text -notmatch '(?m)^MATCH BAD') "$([regex]::Match($text, '(?m)^MATCH .*$').Value)"
$clocks = @()
foreach ($c in @(@('A', $FaPair.LogA, 90), @('B', $FaPair.LogB, 60))) {
    # (the battle alone: from the first shot or AP line to the match's end)
    $l = @(Get-Content $c[1] -ErrorAction SilentlyContinue); $from = 0; $to = $l.Count - 1
    for ($i = 0; $i -lt $l.Count; $i++) { if (-not $from -and $l[$i] -match 'state: match AP') { $from = $i }; if ($l[$i] -match 'online: match over') { $to = $i; break } }
    $m = @($l[$from..$to] | Select-String 'fps: ([0-9.]+) \(\w+\) in ([0-9.]+) s .*the game went on ([0-9.]+) s' | Select-Object -Skip 2)
    $fps = if ($m.Count) { ($m | ForEach-Object { [double]$_.Matches[0].Groups[1].Value } | Measure-Object -Average).Average } else { 0 }
    $s = ($m | ForEach-Object { [double]$_.Matches[0].Groups[2].Value } | Measure-Object -Sum).Sum; $g = ($m | ForEach-Object { [double]$_.Matches[0].Groups[3].Value } | Measure-Object -Sum).Sum
    Result "copy $($c[0]) fights at $($c[2])" ($m.Count -ge 5 -and [math]::Abs($fps - $c[2]) -le 0.05 * $c[2]) "$([math]::Round($fps, 1)) a second over $($m.Count) readings"
    $clocks += if ($s) { [math]::Round($g / $s, 3) } else { 0 }
}
Result 'the game''s time goes as the clock does, on both' (-not @($clocks | Where-Object { [math]::Abs($_ - 1) -gt 0.03 }).Count) "a second of the game lasts $($clocks -join ' and ') s"
Get-Content $FaPair.Pids -ErrorAction SilentlyContinue | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force }
. "$root\tools\nav.ps1"; Nav-PadsStop
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
