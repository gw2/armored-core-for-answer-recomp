# Armored Core: For Answer: voice chat over ONLINE, as players use it: two copies through the real menus and the matchmaking server (tools\fa_mp2.ps1, a virtual
# pad each). No microphone is opened: each copy speaks with a made-up tone of its own (--acfa_voice_test_tone, one second on, one off), and the
# other copy's log says which tone its game played (acfa\src\acfa_voice.cpp, --acfa_log_voice: read where the voice library hands its mix on).
#
#   -Kind lobby   A's microphone is OPEN MIC, B's PUSH TO TALK: who is heard and shown as speaking, the talk button, MUTE and UNMUTE on the pilot's record
#   -Kind off     nothing chosen, as the game comes: B's microphone is OFF. B hears A, and nothing of B is sent, whatever is pressed
#   -Kind fight   a match fought to its end: each hears the other in it, and again back in the lobby
#   -Kind coop    a PARTNERSHIP mission: the co-op lobby's icons, and PUSH TO TALK in the mission
#   -Kind link    SYSTEM LINK: no voice chat (nothing there is encrypted)
#
#   powershell -File tools\run_tests.ps1 -Voice     (this file is run by it, once for each)       ... -Count   prints how many checks it makes, and runs nothing
#
# Prints each check and "n checks, n failed" (work\fa_voice_test.txt); the exit code is the number of failures.
param([ValidateSet('lobby', 'off', 'fight', 'coop', 'link', 'speech')][string]$Kind = 'lobby', [string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = @{ lobby = 20; off = 8; fight = 8; coop = 9; link = 5; speech = 5 }[$Kind]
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
# How loud the other's tone was at most in the centre speaker, where the game plays voices and the music is not, from line $from on.
function Loudest([string]$copy, [int]$from) { [int](@(Lines $copy 'voice: speakers play' $from | ForEach-Object { [int][regex]::Match($_, ' at (\d+)').Groups[1].Value }) | Measure-Object -Maximum).Maximum }
# Holds B's talk button for some seconds and says how often A's game played B's tone meanwhile ($script:loud: how loud A's speakers had it).
function Talk([int]$seconds) {
    $from = Count 'A'
    Nav-PadHold 2 '0 0 0 0 0 0 Back' -Seconds ($seconds + 10)
    Start-Sleep -Seconds $seconds
    Nav-PadHold 2 '0 0 0 0 0 0'
    Start-Sleep -Milliseconds 1500   # (what is on its way is played, and logged half a second at a time)
    $script:loud = Loudest 'A' $from
    @(Lines 'A' (Near $tone.B) $from).Count
}
Remove-Item "$env:USERPROFILE\acfa_prof_a\muted_pilots.txt", "$env:USERPROFILE\acfa_prof_b\muted_pilots.txt" -ErrorAction SilentlyContinue   # (the test copies' own folders)
function Start-Two([string[]]$how, [string]$micA, [string]$micB) {
    $a = "--acfa_voice_test_tone=$($tone.A) --acfa_voice_test_listen=$($tone.B)"; if ($micA) { $a += " --acfa_voice_mic=$micA" }
    $b = "--acfa_voice_test_tone=$($tone.B) --acfa_voice_test_listen=$($tone.A)"; if ($micB) { $b += " --acfa_voice_mic=$micB" }
    $a += $moreA; $b += $moreB
    $more = @{}; foreach ($h in $how) { $more[$h] = $true }
    if ($Kind -ne 'link') { $more.Online = $true; $more.Server = $Server; $more.SameId = $true }   # (as on two PCs: the SDK gives every PC the same ID)
    $script:said = @(try { & "$root\tools\fa_mp2.ps1" @more -Join -GameArgs '--acfa_log_voice=true' -GameArgsA $a -GameArgsB $b 2>&1 | ForEach-Object { "$_" } } catch { "$_" })
    $said | ForEach-Object { "      $_" }
    $where = if ($Kind -eq 'link') { 'SYSTEM LINK' } else { 'ONLINE and the server' }
    Check "both are in the lobby through $where" (($said -match '^A: in the lobby').Count -and ($said -match '^B: in the lobby').Count) (($said | Select-Object -Last 2) -join ' | ')
}
# The lines of a copy between the first that says $first and the next that says $last (none: to the end).
function Between([string]$copy, [string]$first, [string]$last) {
    $in = $false; foreach ($l in @(Get-Content -LiteralPath $logs[$copy])) { if (-not $in) { $in = $l -match $first } elseif ($last -and $l -match $last) { return } else { $l } }
}
try {
switch ($Kind) {
'lobby' {
    Start-Two @() 'open' 'push'
    foreach ($c in 'A', 'B') { Check "${c}: the game opened the headset" (Wait-Lines $c 'voice: headset of user \d+ opened' 10) (@(Lines $c 'voice: headset') -join ' | ') }
    # A: OPEN MIC. B: PUSH TO TALK, and its button is up.
    Check 'OPEN MIC: B plays A''s voice in the lobby' (Wait-Lines 'B' (Near $tone.A) 25 0 3) "played: $(Heard 'B' 0)"
    Check 'B shows that A speaks, and that A is silent, in turn' ((Wait-Lines 'B' 'versus lobby, row \w+: speaking icon on' 15 0 2) -and (Wait-Lines 'B' 'versus lobby, row \w+: speaking icon off' 5 0 1)) (@(Lines 'B' 'voice: versus lobby') -join ' | ')
    Check 'PUSH TO TALK, not pressed: B sends nothing' (-not (Lines 'B' 'voice: (this player is on|microphone level)') -and -not (Lines 'A' 'voice: heard level')) "A played: $(Heard 'A' 0)"
    . Copy-Is 'B'
    $from = Count 'A'; Start-Sleep -Seconds 3; $quiet = Loudest 'A' $from
    $keys = Fa-LogCount
    $n = Talk 6; $talked = $loud
    Check 'BACK held to talk opens nothing in the lobby' (-not (Fa-WaitLog 'state: opened dialog|focus 1C85' 1 $keys)) "highlight on $(Fa-Focus)"
    Check 'PUSH TO TALK, held: A plays B''s voice' ($n -ge 2) "played: $(Heard 'A' 0)"
    $from = Count 'A'; Start-Sleep -Seconds 4
    Check 'PUSH TO TALK, let go: A plays nothing more' (-not (Lines 'A' 'voice: heard level' $from)) "played: $(Heard 'A' $from)"
    Nav-PadPress 'Back'; $opened = Fa-WaitFocus @('1C85') 5
    Check 'BACK tapped opens the MESSAGE window, as in the original' $opened "highlight on $(Fa-Focus)"
    if ($opened) { Start-Sleep -Milliseconds 700; Nav-PadPress 'B'; Start-Sleep -Seconds 1 }
    # MUTE, on the record of the other pilot.
    $w = Open-Record 'A'
    Check 'A: SHOW GAMER CARD opens B''s record, and it has MUTE' (-not $w) $w
    $from = Fa-LogCount; Nav-PadPress 'Y'
    Check 'A: Y mutes B' ((Fa-WaitLog 'overlay: pilot page.*, muted' 5 $from)) (Fa-Overlay)
    Nav-PadPress 'B'; Start-Sleep -Seconds 1
    Check 'A shows that B is muted' (Wait-Lines 'A' 'versus lobby, row \w+: muted icon on' 10) (@(Lines 'A' 'muted icon') -join ' | ')
    $n = Talk 6; $muted = $loud
    Check 'muted: A plays nothing of B' ($n -eq 0) "$n times"
    Check 'A''s speakers get B''s voice' ($talked -ge 100 -and $talked -ge 3 * [math]::Max($quiet, 1)) "$talked while B talks, $quiet before"
    Check 'A''s speakers get nothing of B while B is muted' ($talked -ge 3 * [math]::Max($muted, 1)) "$muted while B talks muted, $talked not muted"
    $from = Fa-LogCount; Nav-PadPress 'X'; [void](Fa-WaitLog 'overlay: pilot page' 15 $from); Start-Sleep -Milliseconds 700
    $from = Fa-LogCount; Nav-PadPress 'Y'
    Check 'A: Y again unmutes B' ((Fa-WaitLog 'overlay: pilot page.*, not muted' 5 $from)) (Fa-Overlay)
    Nav-PadPress 'B'; Start-Sleep -Seconds 1
    $n = Talk 6
    Check 'unmuted: A plays B''s voice again' ($n -ge 2) "$n times"
}
'off' {
    Start-Two @() 'open' ''
    foreach ($c in 'A', 'B') { Check "${c}: the game opened the headset" (Wait-Lines $c 'voice: headset of user \d+ opened' 10) (@(Lines $c 'voice: headset') -join ' | ') }
    Check 'B, with the microphone OFF, still hears A' (Wait-Lines 'B' (Near $tone.A) 25 0 3) "played: $(Heard 'B' 0)"
    . Copy-Is 'B'
    $n = Talk 6
    Check 'BACK held: nothing of B is sent' ($n -eq 0 -and -not (Lines 'B' 'voice: (this player is on|microphone level)') -and -not (Lines 'A' 'voice: heard level')) "A played: $(Heard 'A' 0)"
    Check 'nobody shows B as speaking' (-not (Lines 'A' 'versus lobby, row 1: speaking icon on')) (@(Lines 'A' 'speaking icon on') -join ' | ')
}
'fight' {
    Start-Two @('Ready', 'Fight', 'Result') 'open' 'open'
    Check 'the match was fought to its end' (@($said -match '^MATCH OK').Count -gt 0) (@($said -match '^MATCH') -join ' | ')
    foreach ($c in 'A', 'B') {
        $other = if ($c -eq 'A') { 'B' } else { 'A' }
        $in = @(Between $c 'state: match AP' 'match over')
        $n = @($in -match (Near $tone[$other])).Count
        Check "${c}: hears $other during the match" ($n -ge 3) "$n times in $($in.Count) lines"
        $from = Count $c
        Check "${c}: hears $other back in the lobby" (Wait-Lines $c (Near $tone[$other]) 15 $from 2) "played: $(Heard $c $from)"
    }
}
'coop' {
    Start-Two @('Coop', 'Load', 'Ready') 'open' 'push'
    Check 'B shows that A speaks, in the co-op lobby' (@(Lines 'B' 'co-op lobby, row \d+: speaking icon on').Count -gt 0) (@(Lines 'B' 'icon') -join ' | ')
    foreach ($c in 'A', 'B') { Check "${c}: the mission has begun, with both pilots" (Wait-Lines $c 'state: mission AP [1-9]\d* [1-9]\d* ' 60) (@(Lines $c 'state: mission') -join ' | ') }
    $from = Count 'B'
    Check 'B hears A in the mission' (Wait-Lines 'B' (Near $tone.A) 20 $from 3) "played: $(Heard 'B' $from)"
    . Copy-Is 'B'
    Check 'in the mission, B''s button up: A hears nothing' (-not (Lines 'A' 'voice: heard level')) "played: $(Heard 'A' 0)"
    $n = Talk 6
    Check 'in the mission, B''s button held: A hears B' ($n -ge 2) "$n times"
}
'speech' {
    # A spoken sentence stands in for A's microphone; B's copy saves what it hears of A and what its centre speaker plays.
    New-Item -ItemType Directory -Force "$env:USERPROFILE\acfa_prof_b\voice" | Out-Null
    Remove-Item "$env:USERPROFILE\acfa_prof_b\voice\*.raw", "$env:USERPROFILE\acfa_prof_b\voice\*.wav" -ErrorAction SilentlyContinue
    Add-Type -AssemblyName System.Speech
    $voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
    $voice.SetOutputToWaveFile("$env:USERPROFILE\acfa_prof_b\voice\said.wav", (New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo 16000, ([System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen), ([System.Speech.AudioFormat.AudioChannel]::Mono)))
    $voice.Speak('Enemy on your left. I am going high, follow me to the tower and watch the missiles.'); $voice.Dispose()
    $wav = [IO.File]::ReadAllBytes("$env:USERPROFILE\acfa_prof_b\voice\said.wav"); $at = 12
    while ([Text.Encoding]::ASCII.GetString($wav, $at, 4) -ne 'data') { $at += 8 + [BitConverter]::ToInt32($wav, $at + 4) }
    [IO.File]::WriteAllBytes("$env:USERPROFILE\acfa_prof_b\voice\said.raw", [byte[]]($wav[($at + 8)..($at + 7 + [BitConverter]::ToInt32($wav, $at + 4))] + (,[byte]0 * 32000)))   # (and a second of silence)
    $moreA = " --acfa_voice_test_sound=$env:USERPROFILE\acfa_prof_b\voice\said.raw"; $moreB = " --acfa_voice_test_save=$env:USERPROFILE\acfa_prof_b\voice\B"
    Start-Two @() 'open' ''
    Start-Sleep -Seconds 25
    # The loudness of every 50th of a second, of what was said and of what came out: how alike the two rise and fall (1: the same), and how loud it is
    # against what was said, where they fit best. (The game packs voices for speech: a plain tone comes out much quieter than it went in.)
    Add-Type -TypeDefinition @'
using System; using System.IO;
public static class VoiceLikeness {
    static double[] Loud(string file, int rate) {
        byte[] b; using (var f = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)) { b = new byte[f.Length]; int n = 0, k; while (n < b.Length && (k = f.Read(b, n, b.Length - n)) > 0) n += k; }
        int step = rate / 50; var e = new double[b.Length / 2 / step];
        for (int i = 0; i < e.Length; ++i) { double s = 0; for (int j = 0; j < step; ++j) { double v = BitConverter.ToInt16(b, (i * step + j) * 2); s += v * v; } e[i] = Math.Sqrt(s / step); }
        return e;
    }
    public static double[] Compare(string said, string got, int rate) {
        double[] t = Loud(said, 16000), e = Loud(got, rate); int n = t.Length - 50; double m = 0, tt = 0;
        for (int i = 0; i < n; ++i) m += t[i] / n;
        for (int i = 0; i < n; ++i) { t[i] -= m; tt += t[i] * t[i]; }
        double best = 0, gain = 0;
        for (int at = 0; at + n <= e.Length; ++at) {
            double k = 0, c = 0, w = 0; for (int i = 0; i < n; ++i) k += e[at + i] / n;
            for (int i = 0; i < n; ++i) { double v = e[at + i] - k; c += v * t[i]; w += v * v; }
            if (w > 0 && c / Math.Sqrt(w * tt) > best) { best = c / Math.Sqrt(w * tt); gain = c / tt; }
        }
        return new[] { best, gain };
    }
}
'@
    foreach ($x in @('heard', 8000, 'B''s copy hears the sentence as it was said'), @('speaker', 48000, 'B''s centre speaker plays the sentence as it was said, loud enough')) {
        $r = try { [VoiceLikeness]::Compare("$env:USERPROFILE\acfa_prof_b\voice\said.raw", "$env:USERPROFILE\acfa_prof_b\voice\B_$($x[0]).raw", $x[1]) } catch { "$_"; 0 }
        Check $x[2] ($r[0] -is [double] -and $r[0] -ge 0.8 -and $r[1] -ge 0.4 -and $r[1] -le 1.5) ('likeness {0:0.00}, {1:0.00} times as loud' -f $r[0], $r[1])
    }
}
'link' {
    Start-Two @('Lan') 'open' 'open'
    Start-Sleep -Seconds 8
    foreach ($c in 'A', 'B') { Check "${c}: SYSTEM LINK has no voice chat" (-not (Lines $c 'voice: (headset of user \d+ opened|this player is on|microphone level|heard level)')) (@(Lines $c 'voice:') -join ' | ') }
}
}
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
