# Armored Core: For Answer: voice chat over ONLINE, as players use it: two copies through the real menus and the matchmaking server (tools\fa_mp2.ps1, a virtual
# pad each). No microphone is opened: each copy speaks with a made-up tone of its own (--acfa_voice_test_tone, one second on, one off), and the
# other copy's log says which tone its game played (acfa\src\acfa_voice.cpp, --acfa_log_voice: read where the voice library hands its mix on).
#
#   powershell -File tools\run_tests.ps1 -Voice     (this file is run by it)       ... -Count   prints how many checks it makes, and runs nothing
#
# Prints each check and "n checks, n failed" (work\fa_voice_test.txt); the exit code is the number of failures.
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 9
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
$logs = @{ A = "$root\acfa\run.log"; B = "$env:USERPROFILE\acfa_prof_b\b.log" }
$tone = @{ A = 500; B = 800 }
$res = @(); $fails = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
function Lines([string]$copy, [string]$rx, [int]$from = 0) { @(Get-Content -LiteralPath $logs[$copy] -ErrorAction SilentlyContinue | Select-Object -Skip $from) -match $rx }
function Wait-Lines([string]$copy, [string]$rx, [int]$seconds, [int]$from = 0, [int]$least = 1) {
    $end = (Get-Date).AddSeconds($seconds)
    do { $l = @(Lines $copy $rx $from); if ($l.Count -ge $least) { return $true }; Start-Sleep -Milliseconds 400 } while ((Get-Date) -lt $end)
    $false
}
# The tones a copy's game played, from line $from on: how often each.
function Heard([string]$copy, [int]$from) { (@(Lines $copy 'voice: heard level' $from | ForEach-Object { [regex]::Match($_, 'tone (\d+)').Groups[1].Value } | Group-Object | Sort-Object Count -Descending | ForEach-Object { "$($_.Name) Hz x$($_.Count)" }) -join ', ') }
function Near([int]$hz) { "voice: heard level \d+, tone ($(@(-20, 0, 20 | ForEach-Object { $hz + $_ }) -join '|')) Hz" }
try {
    $said = @(try { & "$root\tools\fa_mp2.ps1" -Online -Server $Server -Join -GameArgs '--acfa_log_voice=true' -GameArgsA "--acfa_voice_test_tone=$($tone.A)" -GameArgsB "--acfa_voice_test_tone=$($tone.B)" 2>&1 | ForEach-Object { "$_" } } catch { "$_" })
    $said | ForEach-Object { "      $_" }
    Check 'both are in the lobby through ONLINE and the server' (($said -match '^A: in the lobby').Count -and ($said -match '^B: in the lobby').Count) (($said | Select-Object -Last 2) -join ' | ')
    foreach ($c in 'A', 'B') {
        $o = if ($c -eq 'A') { 'B' } else { 'A' }
        Check "${c}: the game opened the headset, and no microphone" ((Wait-Lines $c 'voice: headset of user \d+ opened' 10) -and -not (Lines $c 'voice: the microphone is open')) (@(Lines $c 'voice: (headset|the microphone)') -join ' | ')
        Check "${c}: $o's voice is played in the lobby" (Wait-Lines $c (Near $tone[$o]) 25 0 3) "played: $(Heard $c 0)"
        Check "${c}: the speaking icon comes and goes in the lobby" ((Wait-Lines $c 'versus lobby, row \w+: speaking icon on' 15 0 2) -and (Wait-Lines $c 'versus lobby, row \w+: speaking icon off' 5 0 2)) (@(Lines $c 'voice: versus lobby') -join ' | ')
        Check "${c}: nobody is shown as muted" (-not (Lines $c 'lobby, row \w+: muted icon on')) (@(Lines $c 'muted icon') -join ' | ')
    }
} finally {
    . "$root\tools\fa_nav.ps1"
    foreach ($i in @(Get-Content "$root\work\mp2_pids.txt" -ErrorAction SilentlyContinue)) { Get-Process -Id ([int]$i) -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force -ErrorAction SilentlyContinue }
    Nav-PadsStop
}
$res + "$($res.Count) checks, $fails failed" | Set-Content "$root\work\fa_voice_test.txt"
"$($res.Count) checks, $fails failed"
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
