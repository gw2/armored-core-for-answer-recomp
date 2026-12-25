# Flies one test copy's AC in a two-pilot match until the match is over: turns to the other pilot, goes near, and fires, through the copy's own
# test controller (tools\pads.ps1, its .hold file), as a player does with the picture. What the picture would show comes from the copy's log
# (acfa_log_state, acfa\src\acfa_online.cpp): "sight: <metres> <degrees>", five times a second, the other pilot's distance and how far to the
# right (or left, negative) of straight ahead they are; and "state: match AP <own> <other>".
# (Until 2026-12-19 the pads were held the same way all through a match. In For Answer the pilots start on a ring, anywhere on it, looking at
# its middle: they passed each other, pushed walls or left the battlefield, and no shot was ever fired.)
#
#   pad_duel.ps1 -Pad 1 -Log <this copy's log> -PadsDir <dir> -Fire A,X [-First LeftShoulder] [-Wait 5] [-Seconds 330]
#     -Fire    the buttons that fire (pressed and let go over and over; LT, RT: the triggers)     -First  a button pressed once when the battle begins
#     -Near, -Far   metres: it goes on until nearer than Near, and again when farther than Far     -Boost  the left trigger held on a long way
#     -Wait    seconds after it is in range for the first time before it fires     -Stop  ... after which it stands there and fires no more
#     -Behind  how long the log was, in bytes, before this match (another one in the same log)
#     -Every   seconds from one shot to the next, for a heavy gun (0: pressed and let go all the time)
#     -Finish  this pilot is the one who wins. Both must be hit and one must win, whatever the ACs: so each pilot stops firing once it has
#              hit the other, until it has been hit too; then only this one goes on. (Two equal ACs firing freely destroy each other at
#              once, a draw, or the first hit of a heavy gun ends the match.)     -Alone  the other does not fire: no order of fire
# What it does goes to <dir>\duel<Pad>.log.
param([int]$Pad, [string]$Log, [string]$PadsDir, [string]$Fire = 'A', [string]$First = '', [double]$Every = 0, [switch]$Finish, [switch]$Alone, [int]$Near = 80, [int]$Far = 160, [switch]$Boost, [double]$Wait = 0, [double]$Stop = 0, [long]$Behind = 0, [int]$Seconds = 330, [switch]$Library)
# How the sticks are held for an angle: the turn, 0 when the other pilot is about straight ahead.
function Duel-Turn([double]$deg) {
    $a = [math]::Abs($deg)
    if ($a -le 1.5) { return 0 }
    return [int]([math]::Sign($deg) * [math]::Min(32767, 20000 + 400 * $a))   # (13500 did not turn the AC at all)
}
if ($Library) { return }
$file = Join-Path $PadsDir "$Pad.hold"; $said = Join-Path $PadsDir "duel$Pad.log"
function Say([string]$t) { Add-Content $said "$(Get-Date -Format HH:mm:ss.fff) $t" -ErrorAction SilentlyContinue }
function Hold([int]$lx, [int]$ly, [int]$rx, [int]$lt, [string]$buttons = '') {
    $rt = 0; $b = @($buttons -split ',' | Where-Object { $_ })   # (LT and RT among the buttons are the triggers)
    if ($b -contains 'LT') { $lt = 255 }; if ($b -contains 'RT') { $rt = 255 }; $b = @($b | Where-Object { $_ -notin 'LT', 'RT' }) -join ','
    $s = "$lx $ly $rx 0 $lt $rt$(if ($b) { " $b" })"
    if ($s -ne $script:held) { try { Set-Content $file $s -ErrorAction Stop; $script:held = $s } catch {} }   # (the pads' own program reads it now and then: the next look writes it)
}
$script:held = ''; $pos = $Behind; $dist = -1.0; $deg = 0.0; $rate = 0.0; $at = 0.0; $seen = $null; $over = $false; $ap = $null
$begun = $null; $inRange = $null; $closing = $true; $pressed = $false; $aside = $null; $side = 1
$full = $null; $shotAt = [datetime]::MinValue; $mark = $null; $markDist = 0.0; $hitAp = -1; $hitAt = $null; $firstLeft = [bool]$First
Say "watching $Log, fires $Fire$(if ($Every) { " every $Every s" })$(if ($Finish) { ', to win' })"
# It ends too when the pads it was started for are gone (their slots.txt is another one or none): a match that never began left it holding, and it
# pressed through the menus of the next copies on a pad with the same number (2026-12-20).
$pads = Join-Path $PadsDir 'slots.txt'; $padsAt = (Get-Item $pads -ErrorAction SilentlyContinue).LastWriteTimeUtc
for ($end = (Get-Date).AddSeconds($Seconds); (Get-Date) -lt $end -and -not $over; Start-Sleep -Milliseconds 100) {
    if ((Get-Item $pads -ErrorAction SilentlyContinue).LastWriteTimeUtc -ne $padsAt) { exit }
    # the new whole lines of the log
    try {
        $s = [IO.File]::Open($Log, 'Open', 'Read', 'ReadWrite,Delete')
        try {
            if ($s.Length -lt $pos) { $pos = 0 }
            [void]$s.Seek($pos, 'Begin'); $buf = New-Object byte[] ($s.Length - $pos); $n = 0
            while ($n -lt $buf.Length -and ($k = $s.Read($buf, $n, $buf.Length - $n)) -gt 0) { $n += $k }
        } finally { $s.Close() }
        $whole = if ($n) { [Array]::LastIndexOf($buf, [byte]10, $n - 1) + 1 } else { 0 }
        foreach ($l in ([Text.Encoding]::UTF8.GetString($buf, 0, $whole) -split "`n")) {
            if ($l -match '^\S+ (\d+):(\d+):([\d.]+)\].*\[acfa\] sight: (\d+) (-?\d+)') {
                $t = 3600 * [int]$Matches[1] + 60 * [int]$Matches[2] + [double]$Matches[3]; $d = [double]$Matches[4]; $deg = [double]$Matches[5]; $seen = Get-Date
                if ($dist -ge 0 -and $t -gt $at) { $rate = 0.5 * $rate + 0.5 * ($dist - $d) / ($t - $at) }   # (how fast they come nearer, m/s)
                $dist = $d; $at = $t
            }
            elseif ($l -match 'state: match AP (-?\d+) (-?\d+)') { $ap = @([int]$Matches[1], [int]$Matches[2]); if (-not $full) { $full = $ap }; Say "AP $($ap -join ' / ')" }
            elseif ($l -match 'match over') { $over = $true }
        }
        $pos += $whole
    } catch {}
    $now = Get-Date
    if ($over) { break }
    if (-not $seen -or ($now - $seen).TotalSeconds -gt 1.5) { Hold 0 0 0 0; continue }   # (no battle now)
    if (-not $begun) { $begun = $now; $mark = $now; $markDist = $dist; Say "the battle has begun: $dist m, $deg degrees" }
    if ($firstLeft -and ($now - $begun).TotalSeconds -gt 2) { Hold 0 0 0 0 $First; Start-Sleep -Milliseconds 150; Hold 0 0 0 0; $firstLeft = $false; continue }
    # something is in the way: up and to one side for a moment, the other side the next time
    if ($aside) { if ($now -lt $aside) { Hold (32767 * $side) 20000 0 255; continue }; $aside = $null; $side = -$side; $mark = $now; $markDist = $dist; $hitAt = $now }
    $closing = if ($closing) { $dist -gt $near } else { $dist -gt $far }
    $ahead = [math]::Abs($deg) -le 25
    if ($closing -and $ahead) {
        if ([math]::Abs($dist - $markDist) -gt 25) { $mark = $now; $markDist = $dist }
        elseif (($now - $mark).TotalSeconds -gt 4) { Say "no nearer for 4 s at $dist m: round it"; $aside = $now.AddSeconds(2); continue }
    } else { $mark = $now; $markDist = $dist }
    $shoot = $dist -le $far -and [math]::Abs($deg) -le [math]::Min(12, [math]::Max(4, 600 / [math]::Max(1, $dist)))   # (near enough to the middle to hit an AC, some 16 m wide)
    if ($shoot -and -not $inRange) { $inRange = $now; Say "in range: $dist m, $deg degrees" }
    if ($Stop -and $inRange -and ($now - $inRange).TotalSeconds -ge $Stop) { Hold 0 0 0 0; continue }
    $shoot = $shoot -and (-not $Wait -or ($inRange -and ($now - $inRange).TotalSeconds -ge $Wait))
    $iHit = $ap -and $ap[1] -lt $full[1]; $wasHit = $ap -and $ap[0] -lt $full[0]
    $shoot = $shoot -and ($Alone -or -not $iHit -or ($wasHit -and $Finish))
    if (-not $shoot) { $hitAt = $now }
    if ($shoot) {
        # (the shots do nothing: a wall or a hill is between)
        if ($ap -and $ap[1] -ne $hitAp) { $hitAp = $ap[1]; $hitAt = $now }
        if (-not $hitAt) { $hitAt = $now }
        if (($now - $hitAt).TotalSeconds -gt 8) { Say "8 s of fire without a hit at $dist m: round it"; $aside = $now.AddSeconds(2); continue }
    }
    $pressed = $shoot -and -not $pressed -and ($now - $shotAt).TotalSeconds -ge $Every
    if ($pressed) { $shotAt = $now }
    # (an AC glides on for a second or two: it brakes in time, with the stick back, or the two pass each other)
    $go = if (-not $ahead) { 0 } elseif ($rate -gt 40 -and $dist - 1.5 * $rate -lt $near) { -32767 } elseif ($closing) { 32767 } elseif ($dist -lt $near / 2) { -32767 } else { 0 }
    Hold 0 $go (Duel-Turn $deg) $(if ($Boost -and $go -gt 0 -and $dist -gt 500) { 255 } else { 0 }) $(if ($pressed) { $Fire } else { '' })
}
for ($i = 0; $i -lt 20; $i++) { try { Set-Content $file '0 0 0 0 0 0' -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 100 } }
Say "ended$(if ($over) { ': the match is over' }), AP $($ap -join ' / ')"
