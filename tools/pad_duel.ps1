# Flies one test copy's AC in a two-pilot match until the match is over: turns to the other pilot, goes near, and fires, through the copy's own
# test controller (tools\pads.ps1, its .hold file), as a player does with the picture. What the picture would show comes from the copy's log
# (acfa_log_state, acfa\src\acfa_online.cpp): "sight: <metres> <degrees>" (in a co-op mission also "<metres above> <degrees looked up>", acfa_mission_log.cpp), five times a second, the other pilot's distance and how far to the
# right (or left, negative) of straight ahead they are, in a TEAM MATCH the nearest enemy, and then " partner <metres> <degrees>" for each partner; and
# "state: match AP <own> <others>". A pilot who was destroyed and flies again (RESPAWNING) goes on, with the -First button pressed once more.
# (Until 2026-12-19 the pads were held the same way all through a match. In For Answer the pilots start on a ring, anywhere on it, looking at
# its middle: they passed each other, pushed walls or left the battlefield, and no shot was ever fired.)
#
#   pad_duel.ps1 -Pad 1 -Log <this copy's log> -PadsDir <dir> -Fire A,X [-First LeftShoulder] [-Wait 5] [-Seconds 330]
#     -Fire    the buttons that fire (pressed and let go over and over; LT, RT: the triggers)     -First  a button pressed once when the battle begins
#     -Near, -Far   metres: it goes on until nearer than Near, and again when farther than Far     -Boost  the left trigger held on a long way
#     -Wait    seconds after it is in range for the first time before it fires     -Stop  ... after which it stands there and fires no more
#     -Behind  how long the log was, in bytes, before this match (another one in the same log)
#     -Shots   how often it fires at most (0: no limit), for guns whose shots cost more than the mission pays
#     -Blade   blades: straight at the target with boost, no gliding past it, and a swing (-Fire, -Every) when it is nearer than -Far
#     -Bridges for a target on a bridge, or under one: it flies on over the ground once it is higher, and gets down from what it stands on
#     -Hitless how long it fires at one place without a hit before it goes round (8 s)
#     -Every   seconds from one shot to the next, for a heavy gun (0: pressed and let go all the time)
#     -Finish  this pilot is the one who wins. Both must be hit and one must win, whatever the ACs: so each pilot stops firing once it has
#              hit the other, until it has been hit too; then only this one goes on. (Two equal ACs firing freely destroy each other at
#              once, a draw, or the first hit of a heavy gun ends the match.)     -Alone  the other does not fire: no order of fire
# What it does goes to <dir>\duel<Pad>.log.
param([int]$Pad, [string]$Log, [string]$PadsDir, [string]$Fire = 'A', [string]$First = '', [double]$Every = 0, [switch]$Finish, [switch]$Alone, [int]$Near = 80, [int]$Far = 160, [switch]$Boost, [switch]$Blade, [switch]$Bridges, [int]$Shots = 0, [double]$Hitless = 8, [double]$Wait = 0, [double]$Stop = 0, [long]$Behind = 0, [int]$Seconds = 330, [switch]$Library)
# The same up and down (right stick), slower: only a co-op mission's log says it.
function Duel-Tilt([double]$deg) { if ([math]::Abs($deg) -le 2) { 0 } else { [int]([math]::Sign($deg) * [math]::Min(32767, 14000 + 500 * [math]::Abs($deg))) } }
# How the sticks are held for an angle: the turn, 0 when the other pilot is about straight ahead.
function Duel-Turn([double]$deg) {
    $a = [math]::Abs($deg)
    if ($a -le 1.5) { return 0 }
    return [int]([math]::Sign($deg) * [math]::Min(32767, 20000 + 400 * $a))   # (13500 did not turn the AC at all)
}
# Whether a partner is where the shots go ($partners: metres and degrees of each): -1 or 1, the side to step to for a free line, else 0. (As in Armored
# Core 4's pad_duel.ps1: shots hit partners too, and two of a team in each other's line destroyed each other there.)
function Duel-Clear($partners, [double]$dist) {
    foreach ($p in @($partners)) { if ($p -and $p[0] -lt $dist + 60 -and [math]::Abs($p[1]) -le [math]::Min(60, 6 + 1200 / [math]::Max(1, $p[0]))) { if ($p[1] -ge 0) { return -1 } else { return 1 } } }
    return 0
}
# -Blade: where the target is on the ground, seen from this AC but along the ground's own axes (metres), so that its turning does not count, and how fast
# that changes (m/s). $legs: how far it is along each axis, and in which direction from straight ahead (degrees).
function Duel-Track($k, $legs, [double]$t) {
    $far = { param($a, $b) [math]::Abs((($a - $b + 540) % 360) - 180) }
    $phi = $legs[1]; if ($k.phi -ne $null -and (& $far $phi $k.phi) -gt 90) { $phi = $phi + $(if ($phi -gt 0) { -180 } else { 180 }) }   # (where the first axis points)
    $x = $legs[0] * $(if ((& $far $legs[1] $phi) -lt 90) { 1 } else { -1 }); $y = $legs[2] * $(if ((& $far $legs[3] ($phi + 90)) -lt 90) { 1 } else { -1 })
    $dt = $t - $k.t
    if ($k.phi -ne $null -and $dt -gt 0 -and $dt -lt 1) { $k.vx = 0.5 * $k.vx + 0.5 * ($x - $k.x) / $dt; $k.vy = 0.5 * $k.vy + 0.5 * ($y - $k.y) / $dt } elseif ($dt -ne 0) { $k.vx = 0.0; $k.vy = 0.0 }
    if ($dt -ne 0) { $k.x = $x; $k.y = $y; $k.t = $t }; $k.phi = $phi
}
# -Blade: the left stick: towards the target, slower the nearer it is, and against every sideways glide past it.
function Duel-Stick($k, [double]$deg, [double]$dist) {
    $p = $k.phi / 57.3; $right = $k.vx * [math]::Sin($p) + $k.vy * [math]::Cos($p); $ahead = $k.vx * [math]::Cos($p) - $k.vy * [math]::Sin($p)   # (its speed, seen from here)
    $a = $deg / 57.3; $sin = [math]::Sin($a); $cos = [math]::Cos($a)
    $nearer = -($right * $sin + $ahead * $cos); $side = $right * $cos - $ahead * $sin
    $on = [math]::Max(-1.0, [math]::Min(1.0, ([math]::Max(50.0, 3.0 * $dist) - $nearer) / 40)); if ([math]::Abs($deg) -gt 35) { $on = [math]::Min(0.0, $on) }   # (first the turn)
    $off = [math]::Max(-1.0, [math]::Min(1.0, $side / 50))
    $l = $on * $sin + $off * $cos; $f = $on * $cos - $off * $sin; $m = [math]::Max(1.0, [math]::Sqrt($l * $l + $f * $f))   # (1, not 1.0: whole numbers)
    [int](32767 * $l / $m); [int](32767 * $f / $m); $nearer; $side
}
if ($Library) { return }
$file = Join-Path $PadsDir "$Pad.hold"; $said = Join-Path $PadsDir "duel$Pad.log"
function Say([string]$t) { Add-Content $said "$(Get-Date -Format HH:mm:ss.fff) $t" -ErrorAction SilentlyContinue }
function Hold([int]$lx, [int]$ly, [int]$rx, [int]$lt, [string]$buttons = '') {
    $rt = 0; $b = @($buttons -split ',' | Where-Object { $_ })   # (LT and RT among the buttons are the triggers)
    if ($b -contains 'LT') { $lt = 255 }; if ($b -contains 'RT') { $rt = 255 }; $b = @($b | Where-Object { $_ -notin 'LT', 'RT' }) -join ','
    $s = "$lx $ly $rx $(Duel-Tilt $script:tilt) $lt $rt$(if ($b) { " $b" })"
    if ($s -ne $script:held) { try { Set-Content $file $s -ErrorAction Stop; $script:held = $s } catch {} }   # (the pads' own program reads it now and then: the next look writes it)
}
# (stuck at the same place again, whichever way: first off to one side, longer each time and the other side the next time)
$offUntil = Get-Date; $offSide = 1; $offAt = -1.0; $offTimes = 0
function Off-Side {
    if (-not $script:legs) { return }
    if ([math]::Abs($script:dist - $script:offAt) -lt 20) { $script:offTimes++; $script:offSide = -$script:offSide; $script:offUntil = (Get-Date).AddSeconds([math]::Min(9, 1 + 2 * $script:offTimes)); Say "stuck at $script:dist m again: off to one side" } else { $script:offTimes = 0 }
    $script:offAt = $script:dist
}
$partners = @(); $blocked = $false; $others = ''   # (of a TEAM MATCH; $others: the AP of all the other pilots)
$legs = $null; $leg = 0; $legsLeft = 0   # (the way round something in a co-op mission: along one of the ground's axes, then the other)
$tilt = 0.0   # (how much higher than the middle of the picture the target is, degrees)
$guns = @($Fire -split '\|'); $gun = 0; $above = 0.0; $climb = $null; $climbFrom = 0.0; $climbUntil = Get-Date; $noClimb = Get-Date; $climbs = 0; $climbHad = -1; $highAt = $null; $highHad = ''; $highWay = 0; $highSaid = $false; $highFrom = 0.0; $highJump = $true; $outs = 0; $spot = $null; $outSpot = $null; $ways = $null; $way = $null   # ('|' in -Fire: one after the other)
$script:held = ''; $height = 0.0; $falls = $false; $pos = $Behind; $dist = -1.0; $deg = 0.0; $rate = 0.0; $at = 0.0; $seen = $null; $over = $false; $ap = $null
$begun = $null; $inRange = $null; $closing = $true; $pressed = $false; $aside = $null; $side = 1
$full = $null; $shotAt = [datetime]::MinValue; $mark = $null; $markDist = 0.0; $hitAp = -1; $hitAt = $null; $firstLeft = [bool]$First; $fired = 0
$foe = -1; $foeHad = -1; $hits = 0; $degRate = 0.0; $quickAt = Get-Date; $track = @{ phi = $null; x = 0.0; y = 0.0; vx = 0.0; vy = 0.0; t = 0.0 }   # (-Blade; $foe: the AP of the enemy AC a mission's log tells, the nearest one's: 7800, 7133, 7800, 7133 is two of them in turn and no hit; $hits: the times it fell otherwise)
Say "watching $Log, fires $Fire$(if ($Every) { " every $Every s" })$(if ($Finish) { ', to win' })"
# It ends too when the pads it was started for are gone (their slots.txt is another one or none): a match that never began left it holding, and it
# pressed through the menus of the next copies on a pad with the same number (2026-12-20).
$pads = Join-Path $PadsDir 'slots.txt'; $padsAt = (Get-Item $pads -ErrorAction SilentlyContinue).LastWriteTimeUtc
for ($end = (Get-Date).AddSeconds($Seconds); (Get-Date) -lt $end -and -not $over; Start-Sleep -Milliseconds $(if ($Blade) { 40 } else { 100 })) {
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
            if ($l -match '^\S+ (\d+):(\d+):([\d.]+)\].*\[acfa\] sight: (\d+) (-?\d+)(?: (-?\d+) (-?\d+) (\d+) (-?\d+) (\d+) (-?\d+))?(?: at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+))?') {
                $spot = if ($Matches[12]) { @([double]$Matches[12], [double]$Matches[14]) } else { $null }; $height = if ($Matches[12]) { [double]$Matches[13] } else { 0.0 }   # (where it is on the ground, and how high)
                $was = $deg; $t = 3600 * [int]$Matches[1] + 60 * [int]$Matches[2] + [double]$Matches[3]; $d = [double]$Matches[4]; $deg = [double]$Matches[5]; $above = if ($Matches[6]) { [double]$Matches[6] } else { 0.0 }; $tilt = if ($Matches[7]) { [math]::Atan2($above, [math]::Max(1, $d)) * 57.3 - [double]$Matches[7] } else { 0.0 }; $legs = if ($Matches[8]) { @([double]$Matches[8], [double]$Matches[9], [double]$Matches[10], [double]$Matches[11]) } else { $null }; $seen = Get-Date
                if ($dist -ge 0 -and $t -gt $at) { $rate = 0.5 * $rate + 0.5 * ($dist - $d) / ($t - $at) }   # (how fast they come nearer, m/s)
                if ($dist -ge 0 -and $t -gt $at) { $degRate = if ([math]::Abs($deg - $was) -lt 60) { 0.5 * $degRate + 0.5 * ($deg - $was) / ($t - $at) } else { 0.0 } }   # (degrees a second)
                if ($Blade -and $legs) { Duel-Track $track $legs $t }
                $dist = $d; $at = $t
                $partners = @([regex]::Matches($l, ' partner (\d+) (-?\d+)') | ForEach-Object { , @([double]$_.Groups[1].Value, [double]$_.Groups[2].Value) })
            }
            elseif ($l -match 'state: match AP (-?\d+) (-?\d+)((?: -?\d+)*)') {
                if ($ap -and $ap[0] -le 0 -and [int]$Matches[1] -gt 0) { $firstLeft = [bool]$First; $begun = $null; Say 'flies again' }
                $ap = @([int]$Matches[1], [int]$Matches[2]); $others = "$($Matches[2])$($Matches[3])"; if (-not $full) { $full = $ap }; Say "AP $($ap[0]) / $others"
            }
            # (a co-op mission: this pilot's AP, and how many targets are left instead of the other pilot's AP; its end is the mission's)
            elseif ($l -match 'state: mission AP (-?\d+) (-?\d+) targets (\d+) \(this copy flies (\d+)\)') { $ap = @([int]$Matches[1 + ([int]$Matches[4] - 1000)], [int]$Matches[3]); if (-not $full) { $full = $ap }; Say "AP $($ap[0]), targets $($ap[1])" }
            elseif ($l -match 'state: mission enemy AP (-?\d+)') { $new = [int]$Matches[1]; if ($foe -ge 0 -and $new -lt $foe -and $new -ne $foeHad) { $hits++ }; $foeHad = $foe; $foe = $new; Say "enemy AP $foe" }
            elseif ($l -match 'match over|state: mission (result|over)') { $over = $true }
            elseif ($l -match 'state: mission begins') { $over = $false; $full = $null }   # (an earlier one was over: NEW GAME's training)
        }
        $pos += $whole
    } catch {}
    $now = Get-Date
    if ($over) { break }
    if (-not $seen -or ($now - $seen).TotalSeconds -gt 1.5) { Hold 0 0 0 0; continue }   # (no battle now)
    if (-not $begun) { $begun = $now; $mark = $now; $markDist = $dist; Say "the battle has begun: $dist m, $deg degrees" }
    if ($firstLeft -and ($now - $begun).TotalSeconds -gt 2) { Hold 0 0 0 0 $First; Start-Sleep -Milliseconds 150; Hold 0 0 0 0; $firstLeft = $false; continue }
    # (-Bridges: 1200 m is the top of the battlefield, and the mission is lost there. In the air an AC goes on climbing, up to 130 m/s, for as long as the stick
    # is held forward or back, without a jump; with the stick let go it only falls. So from 800 m on everything is let go until it is under 500 m; then round)
    if ($Bridges -and -not $falls -and $height -gt 800) { $falls = $true; Say "$([int]$height) m up, near the top of the battlefield: the stick is let go" }
    if ($falls) {
        if ($height -gt 500) { Hold 0 0 (Duel-Turn $deg) 0; $mark = $now; $markDist = $dist; $hitAt = $now; continue }
        $falls = $false; $climb = $null; $highAt = $null; $highSaid = $false; $noClimb = $now.AddSeconds(5); $mark = $now; $markDist = $dist; Say "$([int]$height) m up: round it"
        if ($legs) { $aside = $now.AddSeconds(4); $legsLeft = 2 }
    }
    # something is in the way: up and to one side for a moment, the other side the next time
    if ($aside -and $legs -and $now -lt $offUntil) {
        $a = ($legs[$(if ($legs[0] -gt $legs[2]) { 1 } else { 3 })] + 90 * $offSide) / 57.3   # (across the longer way)
        Hold ([int](32767 * [math]::Sin($a))) ([int](32767 * [math]::Cos($a))) (Duel-Turn $deg) $(if ($above -gt 12 -and $above -le 400 -and $now.Second % 3 -lt 2) { 255 } else { 0 }); $aside = $now.AddSeconds(4); continue
    }
    if ($aside -and $legs) {
        if ($now -lt $aside -and $legs[2 * $leg] -gt 12) {
            $a = $legs[2 * $leg + 1] / 57.3
            Hold ([int](32767 * [math]::Sin($a))) ([int](32767 * [math]::Cos($a))) (Duel-Turn $deg) $(if ($above -gt 12 -and $above -le 400 -and $now.Second % 3 -lt 2) { 255 } else { 0 }); continue
        }
        $leg = 1 - $leg; $legsLeft--; if ($legsLeft -gt 0) { $aside = $now.AddSeconds(4); continue }
        $leg = 1 - $leg; $aside = $null; $mark = $now; $markDist = $dist; $hitAt = $now   # (the other one first, the next time)
    }
    if ($aside) { if ($now -lt $aside) { Hold (32767 * $side) 20000 0 255; continue }; $aside = $null; $side = -$side; $mark = $now; $markDist = $dist; $hitAt = $now }
    # (a target far above, on a bridge: stand still until the energy is back, then straight up, past its height; when it gets no higher,
    # something is overhead: out to one side, straight, and again)
    # (never after one more than 400 m up: no flight reaches it. And four climbs without a target less: elsewhere for 20 s)
    if ($climb -and $above -gt 400) { $climb = $null; Say "$above m below the target: too high, left" }
    if ($ap -and $ap[1] -ne $climbHad) { $climbHad = $ap[1]; $climbs = 0; $outs = 0 }
    if ($above -gt 40 -and $above -le 400 -and $dist -le 600 -and $now -ge $noClimb -and -not $Blade -or $climb) {
        if (-not $climb -and ++$climbs -gt 4) { $climbs = 0; $noClimb = $now.AddSeconds(20); Say "four climbs for nothing: elsewhere"; $aside = $now.AddSeconds(4); $legsLeft = 2; $script:offAt = $dist; Off-Side; continue }
        if (-not $climb) { $climb = 'rest'; $climbUntil = $now.AddSeconds(2.5); Say "$above m below the target: up" }
        $mark = $now; $markDist = $dist
        if ($climb -eq 'rest') { if ($now -ge $climbUntil) { $climb = 'up'; $climbUntil = $now.AddSeconds(1.5); $climbFrom = $above }; Hold 0 0 (Duel-Turn $deg) 0; continue }
        if ($climb -eq 'out') {
            # (the brackets count: -and and -or rank the same, and without them it left only once it had moved 120 m: against a wall, never)
            if ($now -ge $climbUntil -or -not $legs -or ($spot -and $outSpot -and [math]::Abs($spot[0] - $outSpot[0]) + [math]::Abs($spot[1] - $outSpot[1]) -gt 120)) { $climb = 'rest'; $climbUntil = $now.AddSeconds(2.5) }
            else { $a = ($legs[2 * $way[0] + 1] + $way[1]) / 57.3; Hold ([int](32767 * [math]::Sin($a))) ([int](32767 * [math]::Cos($a))) (Duel-Turn $deg) 0 }
            continue
        }
        # (-Bridges: a target up there but not overhead: higher than it, then on over the ground until it is near, still in the air)
        $ground = if ($legs) { [math]::Sqrt($legs[0] * $legs[0] + $legs[2] * $legs[2]) } else { 0.0 }
        if ($climb -eq 'over') {
            if ($ground -lt 60 -or $above -gt 15 -or $now -ge $climbUntil) { $climb = $null; Say "over: $above m, $([int]$ground) m over the ground" }
            # (some 70 m over the target is high enough: higher, and it comes down on the deck above)
            else { Hold 0 $(if ([math]::Abs($deg) -le 40) { 32767 } else { 0 }) (Duel-Turn $deg) $(if ($above -gt -70) { 255 } else { 0 }); continue }
        }
        elseif ($Bridges -and $ground -gt 100 -and $above -lt -60) { $climb = 'over'; $outs = 0; $climbUntil = $now.AddSeconds(8); Say "up: $above, $([int]$ground) m to go over the ground"; continue }
        elseif ($above -lt -25 -and -not ($Bridges -and $ground -gt 100)) { $climb = $null; $outs = 0; Say "up: $above" }
        elseif ([Math]::Abs($climbFrom - $above) -gt 8) { $climbUntil = $now.AddSeconds(1.5); $climbFrom = $above; Hold 0 0 (Duel-Turn $deg) 255; continue }
        elseif ($now -ge $climbUntil) {
            # (out along the ground's own axes, another way each time: "right" of a pilot that keeps its nose on the target is a circle under the same deck.
            # The target stands on that deck when it is less than 110 m off to one side: away from it to that side, a deck is narrow; else it is on another one: on towards it)
            if ($outs -ge 4 -or -not $legs) { $outs = 0; $climb = $null; $climbs = 0; $noClimb = $now.AddSeconds(20); Say "no higher at $above m below, four ways out tried: elsewhere"; $aside = $now.AddSeconds(4); $legsLeft = 2; $script:offAt = $dist; Off-Side; continue }
            if ($outs -eq 0) {
                $short = if ($legs[0] -le $legs[2]) { 0 } else { 1 }
                $ways = @(@($short, 180), @((1 - $short), 0), @((1 - $short), 180), @($short, 0)); if ($legs[2 * $short] -ge 110) { $ways = @($ways[1], $ways[0], $ways[2], $ways[3]) }
            }
            $way = $ways[$outs]; $outs++; $outSpot = $spot
            Say "no higher at $above m below: out from under it, $(if ($way[1]) { 'away from' } else { 'towards' }) the target along $(@('x', 'z')[$way[0]])"; $climb = 'out'; $climbUntil = $now.AddSeconds(4); continue
        }
        else { Hold 0 0 (Duel-Turn $deg) 255; continue }
    }
    # (-Bridges: high above the target, on a bridge or a roof, and nothing hit for 8 s: off it in a straight line, another way each time)
    # (that way can lead up a slope, out of the top of the battlefield, which loses the mission: 60 m higher than it began, back the opposite way, and no jump)
    if ($Bridges -and $above -lt -50) {
        $has = "$(if ($ap) { $ap[1] }) $hits"
        if (-not $highAt -or $has -ne $highHad) { $highAt = $now; $highHad = $has; $highJump = $true }
        if (($now - $highAt).TotalSeconds -gt 8 -and $legs) {
            if (($now - $highAt).TotalSeconds -gt 16) { $highAt = $now; $highWay++; $highJump = $true; $highSaid = $false; continue }
            if (-not $highSaid) { $highSaid = $true; $highFrom = $above; Say "$(-$above) m above the target and nothing hit: down, way $($highWay % 4)" }
            if ($above -lt $highFrom - 60) { $highWay += 2; $highFrom = $above; $highJump = $false; $highAt = $now.AddSeconds(-8.1); Say "$(-$above) m above the target, higher than before: back, way $($highWay % 4)" }
            $a = ($legs[1] + 90 * ($highWay % 4)) / 57.3
            Hold ([int](32767 * [math]::Sin($a))) ([int](32767 * [math]::Cos($a))) (Duel-Turn $deg) $(if ($highJump -and ($now - $highAt).TotalSeconds -lt 10) { 255 } else { 0 }); $mark = $now; $markDist = $dist; $hitAt = $now; continue   # (up for 2 s first: over the parapet)
        }
        $highSaid = $false
    } else { $highAt = $null; $highSaid = $false }
    $closing = if ($closing) { $dist -gt $near } else { $dist -gt $far }
    $ahead = [math]::Abs($deg) -le 25
    if ($closing -and $ahead -and (-not $Blade -or $dist -gt 150)) {
        if ([math]::Abs($dist - $markDist) -gt 25) { $mark = $now; $markDist = $dist }
        elseif (($now - $mark).TotalSeconds -gt 4) { Say "no nearer for 4 s at $dist m: round it"; $aside = $now.AddSeconds($(if ($legs) { 4 } else { 2 })); $legsLeft = 2; Off-Side; continue }
    } else { $mark = $now; $markDist = $dist }
    $shoot = $dist -le $far -and [math]::Abs($tilt) -le 5 -and [math]::Abs($deg) -le [math]::Min(12, [math]::Max(4, 600 / [math]::Max(1, $dist)))   # (near enough to the middle to hit an AC, some 16 m wide)
    if ($shoot -and -not $inRange) { $inRange = $now; Say "in range: $dist m, $deg degrees" }
    if ($Stop -and $inRange -and ($now - $inRange).TotalSeconds -ge $Stop) { Hold 0 0 0 0; continue }
    $shoot = $shoot -and (-not $Wait -or ($inRange -and ($now - $inRange).TotalSeconds -ge $Wait))
    $iHit = $ap -and $ap[1] -lt $full[1]; $wasHit = $ap -and $ap[0] -lt $full[0]
    $shoot = $shoot -and ($Alone -or -not $iHit -or ($wasHit -and $Finish))
    # (a partner in the line of fire: no shot, and a step to the side)
    $step = if ($dist -le $Far + 60) { Duel-Clear $partners $dist } else { 0 }
    if ([bool]$step -ne $blocked) { $blocked = [bool]$step; Say $(if ($blocked) { "a partner is in the line of fire: $(@($partners | ForEach-Object { "$($_[0]) m, $($_[1]) degrees" }) -join '; ')" } else { 'the line is free' }) }
    if ($step) { $pressed = $false; $hitAt = $now; Hold (32767 * $step) 0 (Duel-Turn $deg) 0; continue }
    if (-not $shoot) { $hitAt = $now }
    if ($shoot -and -not $Blade) {
        # (the shots do nothing: a wall or a hill is between)
        # (with more than one other pilot, a hit on any of them counts: which of them the nearest is, the log does not say)
        $has = "$(if ($others) { $others } elseif ($ap) { $ap[1] }) $hits"; if ($ap -and $has -ne $hitAp) { $hitAp = $has; $hitAt = $now }
        if (-not $hitAt) { $hitAt = $now }
        if (($now - $hitAt).TotalSeconds -gt $Hitless) { Say "$Hitless s of fire without a hit at $dist m: round it"; $aside = $now.AddSeconds($(if ($legs) { 4 } else { 2 })); $legsLeft = 2; Off-Side; continue }
    }
    if ($Blade) {
        # (straight at the target, a quick boost only when it is ahead and farther than 45 m; a swing carries the AC the last 30 to 45 m by itself)
        $aim = $deg + 0.2 * [math]::Max(-90, [math]::Min(90, $degRate)); $off = [math]::Abs($deg)
        $lx, $ly, $nearer, $glide = if ($track.phi -ne $null) { Duel-Stick $track $deg $dist } else { 0, $(if ($off -le 35) { 32767 } else { 0 }), 0.0, 0.0 }
        $quick = $ly -gt 25000 -and $off -le 8 -and [math]::Abs($glide) -le 40 -and $dist -gt 45 -and ($now - $quickAt).TotalSeconds -ge 2; if ($quick) { $quickAt = $now }
        $swing = -not $pressed -and $dist -le $Far -and $off -le 15 -and [math]::Abs($above) -le 15 -and ($now - $shotAt).TotalSeconds -ge $Every
        $b = @(if ($swing) { $guns[$gun]; $gun = ($gun + 1) % $guns.Count; $shotAt = $now; Say "swings at $dist m, $deg degrees, $above m above, $([int]$nearer) m/s nearer, $([int]$glide) m/s sideways" }) + @(if ($quick) { 'RT' }) -join ','
        $pressed = $swing
        Hold $lx $ly (Duel-Turn $aim) $(if ($above -gt 3 -or ($above -gt -10 -and ($dist -gt 15 -and $off -le 35 -or [math]::Abs($glide) -gt 40))) { 255 } else { 0 }) $b
        if ($b) { Start-Sleep -Milliseconds 80 }
        continue
    }
    $pressed = $shoot -and -not $pressed -and (-not $Shots -or $fired -lt $Shots) -and ($now - $shotAt).TotalSeconds -ge $Every
    if ($pressed) { $shotAt = $now; $fired++ }
    # (an AC glides on for a second or two: it brakes in time, with the stick back, or the two pass each other)
    $go = if (-not $ahead) { 0 } elseif ($rate -gt 40 -and $dist - 1.5 * $rate -lt $near) { -32767 } elseif ($closing) { 32767 } elseif ($dist -lt $near / 2) { -32767 } else { 0 }
    # (a co-op mission's targets can be up on something: it rises until it is as high)
    if ($pressed) { $gun = ($gun + 1) % $guns.Count }
    Hold 0 $go (Duel-Turn $deg) $(if ($above -lt 40 -and ($Boost -and $go -gt 0 -and $dist -gt 500 -or $above -gt 12) -and $now.Second % 5 -lt 3) { 255 } else { 0 }) $(if ($pressed) { $guns[$gun] } else { '' })
}
for ($i = 0; $i -lt 20; $i++) { try { Set-Content $file '0 0 0 0 0 0' -ErrorAction Stop; break } catch { Start-Sleep -Milliseconds 100 } }
Say "ended$(if ($over) { ': the match is over' }), AP $($ap -join ' / ')"
