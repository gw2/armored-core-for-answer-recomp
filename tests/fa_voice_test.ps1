# Armored Core: For Answer: voice chat over ONLINE, as players use it: two copies through the real menus and the matchmaking server (tools\fa_mp2.ps1, a virtual
# pad each). No microphone is opened: each copy speaks with a made-up tone of its own (--acfa_voice_test_tone, one second on, one off), and the
# other copy's log says which tone its game played (acfa\src\acfa_voice.cpp, --acfa_log_voice: read where the voice library hands its mix on).
#
#   powershell -File tools\run_tests.ps1 -Voice     (this file is run by it)       ... -Count   prints how many checks it makes, and runs nothing
#
# Prints each check and "n checks, n failed" (work\fa_voice_test.txt); the exit code is the number of failures.
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 16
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
function Copy-Is([string]$copy) {   # (the pad and the log of the keys that follow)
    $ids = @(Get-Content "$root\work\mp2_pids.txt")
    $env:NAV_PID = "$($ids[$(if ($copy -eq 'A') { 0 } else { 1 })])"; $env:NAV_LOG = $logs[$copy]; $env:NAV_PAD = if ($copy -eq 'A') { 1 } else { 2 }
    . "$root\tools\fa_nav.ps1"
    Nav-PadConnect
}
# The pilot's record of the other player, the way the player gets there: MEMBERS, MEMBER STATS, the member, X (SHOW GAMER CARD). '' or what went wrong.
function Open-Record([string]$copy) {
    . Copy-Is $copy
    if (-not (Fa-FocusTo '1B96')) { return "MEMBERS was not reached (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if (-not (Fa-WaitFocus @('1B8D', '1B8E', '1B8F', '1B93') 15)) { return "MEMBERS did not open (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 700
    if (-not (Fa-FocusTo '1B8E')) { return "MEMBER STATS was not reached (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; Start-Sleep -Milliseconds 1200
    for ($member = 0; $member -lt 2; $member++) {
        $from = Fa-LogCount
        Nav-PadPress 'X'
        if (-not (Fa-WaitLog 'overlay: pilot page' 15 $from)) { return "X on member $($member + 1) opened no record" }
        if ((Fa-Overlay) -match ', (not )?muted$') { return '' }
        Nav-PadPress 'B'; [void](Fa-WaitLog 'overlay: closed' 5 $from); Start-Sleep -Milliseconds 700   # (this player's own: it has no MUTE)
        Nav-Keys 's'; Start-Sleep -Milliseconds 500
    }
    "no member's record has MUTE ($(Fa-Overlay))"
}
function Count([string]$copy) { @(Get-Content -LiteralPath $logs[$copy]).Count }
# Holds B's talk button for some seconds and says how often A's game played B's tone meanwhile.
function Talk([int]$seconds) {
    $from = Count 'A'
    Nav-PadHold 2 '0 0 0 0 0 0 Back' -Seconds ($seconds + 10)
    Start-Sleep -Seconds $seconds
    Nav-PadHold 2 '0 0 0 0 0 0'
    Start-Sleep -Milliseconds 700
    @(Lines 'A' (Near $tone.B) $from).Count
}
Remove-Item "$env:USERPROFILE\acfa_prof_a\muted_pilots.txt", "$env:USERPROFILE\acfa_prof_b\muted_pilots.txt" -ErrorAction SilentlyContinue   # (the test copies' own folders)
try {
    $said = @(try { & "$root\tools\fa_mp2.ps1" -Online -Server $Server -Join -GameArgs '--acfa_log_voice=true' -GameArgsA "--acfa_voice_mic=open --acfa_voice_test_tone=$($tone.A)" -GameArgsB "--acfa_voice_mic=push --acfa_voice_test_tone=$($tone.B)" 2>&1 | ForEach-Object { "$_" } } catch { "$_" })
    $said | ForEach-Object { "      $_" }
    Check 'both are in the lobby through ONLINE and the server' (($said -match '^A: in the lobby').Count -and ($said -match '^B: in the lobby').Count) (($said | Select-Object -Last 2) -join ' | ')
    foreach ($c in 'A', 'B') { Check "${c}: the game opened the headset" (Wait-Lines $c 'voice: headset of user \d+ opened' 10) (@(Lines $c 'voice: headset') -join ' | ') }
    # A: OPEN MIC. B: PUSH TO TALK, and its button is up.
    Check 'OPEN MIC: B plays A''s voice in the lobby' (Wait-Lines 'B' (Near $tone.A) 25 0 3) "played: $(Heard 'B' 0)"
    Check 'B shows that A speaks, and that A is silent, in turn' ((Wait-Lines 'B' 'versus lobby, row \w+: speaking icon on' 15 0 2) -and (Wait-Lines 'B' 'versus lobby, row \w+: speaking icon off' 5 0 1)) (@(Lines 'B' 'voice: versus lobby') -join ' | ')
    Check 'PUSH TO TALK, not pressed: B sends nothing' (-not (Lines 'B' 'voice: (this player is on|microphone level)') -and -not (Lines 'A' 'voice: heard level')) "A played: $(Heard 'A' 0)"
    . Copy-Is 'B'
    $n = Talk 6
    Check 'PUSH TO TALK, held: A plays B''s voice' ($n -ge 2) "played: $(Heard 'A' 0)"
    $from = Count 'A'; Start-Sleep -Seconds 4
    Check 'PUSH TO TALK, let go: A plays nothing more' (-not (Lines 'A' 'voice: heard level' $from)) "played: $(Heard 'A' $from)"
    # MUTE, on the record of the other pilot.
    $w = Open-Record 'A'
    Check 'A: SHOW GAMER CARD opens B''s record, and it has MUTE' (-not $w) $w
    $from = Fa-LogCount; Nav-PadPress 'Y'
    Check 'A: Y mutes B' ((Fa-WaitLog 'overlay: pilot page.*, muted' 5 $from)) (Fa-Overlay)
    Nav-PadPress 'B'; Start-Sleep -Seconds 1
    Check 'A shows that B is muted' (Wait-Lines 'A' 'versus lobby, row \w+: muted icon on' 10) (@(Lines 'A' 'muted icon') -join ' | ')
    $n = Talk 6
    Check 'muted: A plays nothing of B' ($n -eq 0) "$n times"
    $from = Fa-LogCount; Nav-PadPress 'X'; [void](Fa-WaitLog 'overlay: pilot page' 15 $from); Start-Sleep -Milliseconds 700
    $from = Fa-LogCount; Nav-PadPress 'Y'
    Check 'A: Y again unmutes B' ((Fa-WaitLog 'overlay: pilot page.*, not muted' 5 $from)) (Fa-Overlay)
    Nav-PadPress 'B'; Start-Sleep -Seconds 1
    $n = Talk 6
    Check 'unmuted: A plays B''s voice again' ($n -ge 2) "$n times"
    foreach ($c in 'A', 'B') { Check "${c}: no real microphone was opened" (-not (Lines $c "voice: the PC's microphone")) (@(Lines $c "the PC's microphone") -join ' | ') }
} finally {
    . "$root\tools\fa_nav.ps1"
    foreach ($i in @(Get-Content "$root\work\mp2_pids.txt" -ErrorAction SilentlyContinue)) { Get-Process -Id ([int]$i) -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force -ErrorAction SilentlyContinue }
    Nav-PadsStop
}
$res + "$($res.Count) checks, $fails failed" | Set-Content "$root\work\fa_voice_test.txt"
"$($res.Count) checks, $fails failed"
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
