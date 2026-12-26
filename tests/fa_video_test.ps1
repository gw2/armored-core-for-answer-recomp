# Armored Core: For Answer: VIDEO OPTIONS' FRAME RATE and ASPECT RATIO, one copy, with the pad as a player sets them.
#   FRAME RATE 90 and ASPECT RATIO AUTO are chosen and kept with OK. Then the mission menu runs at 60 a second and 16:9, the first mission's briefing
#   (a movie) is 16:9, and the mission runs at 90 and fills the display's shape. The game is started again: FRAME RATE is still 90; 60 is chosen, and the
#   same mission runs at 60, 16:9 (the test's own window is that shape again).
#   At both rates the game's time is held against the clock, and the AC, walking straight ahead, goes as fast at 90 as at 60.
# All of it from the game's log, once a second with --acfa_log_fps (acfa\src\acfa_perf_overlay.cpp, acfa_frameprof.cpp):
#   fps: <frames a second> (menu|mission) in <seconds> s step <seconds>, ..., the game went on <seconds> s, picture <width>x<height>
# and where the AC is ("sight: ... at <x> <y> <z>", acfa_mission_log.cpp). Within 3 percent; the walk 5. A rate this PC does not reach fails: the PC's limit.
#
#   powershell -File tools\run_tests.ps1 -Video        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 14
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name$(if ($why) { "  ($why)" })" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Lines([int]$From, [int]$To = [int]::MaxValue) { $l = @(Get-Content $script:FaLog); if ($From -lt $l.Count) { $l[$From..([math]::Min($To, $l.Count) - 1)] } }
# What the frame rate lines from $From on say of the place asked for: at least $Take of them, the first two left out. (0: those there are, all.)
function Measure-Fps([string]$Where, [int]$From, [int]$Take, [int]$To = [int]::MaxValue) {
    $rx = "fps: ([0-9.]+) \($Where\) in ([0-9.]+) s .*the game went on ([0-9.]+) s, picture (\d+x\d+)"; $end = (Get-Date).AddSeconds($Take + 12)
    do { $m = @(Lines $From $To | Select-String $rx); if ($Take -and $m.Count -lt $Take + 2) { Start-Sleep -Milliseconds 300 } } while ($Take -and $m.Count -lt $Take + 2 -and (Get-Date) -lt $end)
    if ($Take) { $m = @($m | Select-Object -Skip 2) }
    if (-not $m.Count) { return @{ N = 0; Fps = 0; Clock = 0; Shapes = 'none'; Text = 'the game logged no frame rate' } }
    $sum = { param($i) ($m | ForEach-Object { [double]$_.Matches[0].Groups[$i].Value } | Measure-Object -Sum).Sum }
    $r = @{ N = $m.Count; Fps = [math]::Round((& $sum 1) / $m.Count, 1); Clock = (& $sum 3) / (& $sum 2); Shapes = @($m | ForEach-Object { $_.Matches[0].Groups[4].Value } | Select-Object -Unique) -join ', ' }
    $r.Text = "$($r.Fps) a second, the game's second lasts $([math]::Round($r.Clock, 3)) s, picture $($r.Shapes), over $($r.N) readings"; $r
}
function Near([double]$v, [double]$want, [double]$part) { [math]::Abs($v - $want) -le $part * $want }
# A row of VIDEO OPTIONS until its value is $Want.
function Set-Row([string]$Id, [int]$Row, [string]$Want) {
    if (-not (Fa-MoveTo $Id)) { throw "VIDEO OPTIONS: $script:FaWhy" }
    for ($i = 0; $i -lt 14; $i++) { $f = Fa-LogCount; Nav-Keys 'right'; if (-not (Fa-WaitLog "state: page '[^']+' row $Row value" 3 $f)) { throw "right on $Id changed nothing" }; Start-Sleep -Milliseconds 400
        $v = "$(@(Lines $f) -match "row $Row value" | Select-Object -Last 1)" -replace '^.* value ', ''; if ($v -match $Want) { return $v } }
    throw "row $Id never came to $Want (it is on '$v')"
}
function Keep-It { $f = Fa-LogCount; if (-not (Fa-MoveTo '2430') -or -not (Fa-Step 'a' '2401')) { throw "OK on VIDEO OPTIONS: $script:FaWhy (highlight on $(Fa-Focus))" }; $script:FaAt = 'SYSTEM'; Fa-WaitLog 'settings kept and saved' 3 $f }
# The first mission of the list, from the mission menu. Returns the log's lines between which its briefing plays.
function Start-Mission {
    if (-not (Fa-Goto 'MISSION') -or -not (Fa-MoveTo '02BC')) { throw "the first mission: $script:FaWhy" }
    Start-Sleep -Seconds 1; $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $f)) { throw "no briefing (highlight on $(Fa-Focus))" }
    $a = Fa-LogCount; Start-Sleep -Seconds 4; $b = Fa-LogCount
    Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 2500; $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'state: mission AP [1-9]\d* ' 60 $f)) { throw 'the mission did not begin' }
    $a, $b
}
# The AC walks straight ahead for 4 s: metres a second over the last 2.5 of them.
function Walk {
    $f = Fa-LogCount; Fa-PadStick 'L' 0 1 4000
    $p = @(Lines $f | Select-String '^\[\S+ (\S+?)\].*sight: .* at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)' | ForEach-Object { $g = $_.Matches[0].Groups; , @(([timespan]::Parse($g[1].Value)).TotalSeconds, [double]$g[2].Value, [double]$g[4].Value) })
    if ($p.Count -lt 20) { return 0 }
    $z = $p[-4]; $a = @($p | Where-Object { $_[0] -ge $z[0] - 2.5 })[0]
    [math]::Round([math]::Sqrt([math]::Pow($z[1] - $a[1], 2) + [math]::Pow($z[2] - $a[2], 2)) / ($z[0] - $a[0]), 1)
}
Add-Type -AssemblyName System.Windows.Forms
$screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds; $wide = "$([math]::Floor(720 * $screen.Width / $screen.Height / 2) * 2)x720"
try {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'video' -Pad 1 -GameArgs '--acfa_log_fps=true' | Out-Null
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw $r }
    if (-not (Fa-Goto 'VIDEO OPTIONS')) { throw "VIDEO OPTIONS: $script:FaWhy" }
    $shape = Set-Row '2412' 2 '^AUTO'; $rate = Set-Row '2418' 8 '^90$'
    $kept = Keep-It; $toml = "$(Get-Content "$(Fa-TestFolder 'video')\acfa.toml" -Raw)"
    Result 'FRAME RATE 90 and ASPECT RATIO AUTO are kept with OK, in the settings file' ($kept -and $toml -match '(?m)^acfa_frame_rate = 90\s*$' -and $toml -match "(?m)^video_mode_width = $($wide -replace 'x720')\s*$") "$rate, $shape, $(@([regex]::Matches($toml, '(?m)^(acfa_frame_rate|video_mode_width) = .*$') | ForEach-Object { $_.Value.Trim() }) -join ', ')"
    if (-not (Fa-Goto 'MISSION')) { throw "the mission menu: $script:FaWhy" }
    $r = Measure-Fps 'menu' (Fa-LogCount) 6
    Result 'the mission menu stays at 60, and 16:9' ((Near $r.Fps 60 0.03) -and $r.Shapes -eq '1280x720') $r.Text
    $a, $b = Start-Mission; $m = Measure-Fps 'menu' $a 0 $b
    Result 'the briefing, a movie of 30 pictures a second, stays at 30, and 16:9' ($m.N -ge 2 -and $m.Fps -ge 28.5 -and $m.Fps -le 40 -and $m.Shapes -eq '1280x720') $m.Text
    $fast = Walk; $r = Measure-Fps 'mission' (Fa-LogCount) 15
    Result 'the mission runs at 90' (Near $r.Fps 90 0.03) $r.Text
    Result 'its time goes as the clock does' (Near $r.Clock 1 0.03) $r.Text
    Result "its picture fills the display's shape ($wide)" ($r.Shapes -eq $wide) $r.Text
    # out of the mission by PAUSE: the menus are 16:9 again
    # ("Abandon the mission?" starts on CANCEL, and OK is left of it. It is all PAUSE has in a mission: no way to VIDEO OPTIONS from there)
    Nav-Keys 'enter'; if (-not (Fa-WaitFocus @('0002') 8)) { throw "PAUSE did not ask (highlight on $(Fa-Focus))" }; Start-Sleep -Milliseconds 700
    Nav-Keys 'left'; if (-not (Fa-WaitFocus @('0001') 3)) { throw "OK was not reached (highlight on $(Fa-Focus))" }; $f = Fa-LogCount; Nav-Keys 'space'
    # (a mission given up asks MISSION FAILED's question: 02FB on the left, try again, highlighted first; 02FC, back to the missions)
    for ($i = 0; $i -lt 12 -and (Fa-Focus) -ne '02BC'; $i++) { $null = Fa-WaitFocus @('02BC') 4; if ((Fa-Focus) -eq '02FB') { Nav-Keys 'right'; $null = Fa-WaitFocus @('02FC') 3 }; if ((Fa-Focus) -in '0000', '0001', '02FC', '02FD', '02FE') { Nav-Keys 'space' } }
    Result 'left by PAUSE, it is back at the mission menu' ((Fa-Focus) -eq '02BC') "highlight on $(Fa-Focus)"
    $r = Measure-Fps 'menu' (Fa-LogCount) 4
    Result 'which is at 60, and 16:9, again' ((Near $r.Fps 60 0.03) -and $r.Shapes -eq '1280x720') $r.Text
    Copy-Item $script:FaLog "$root\work\video_90.log"; Fa-StopTests 'video'
    Fa-LaunchTest -Copy 'video' -Pad 1 -KeepData -GameArgs '--acfa_log_fps=true' | Out-Null
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw "the second start: $r" }
    if (-not (Fa-Goto 'VIDEO OPTIONS') -or -not (Fa-MoveTo '2418')) { throw "VIDEO OPTIONS: $script:FaWhy" }
    $f = Fa-LogCount; Nav-Keys 'left'; $null = Fa-WaitLog 'row 8 value' 3 $f; Start-Sleep -Milliseconds 400; $v = "$(@(Lines $f) -match 'row 8 value' | Select-Object -Last 1)" -replace '^.* value ', ''
    Result 'started again, FRAME RATE is still 90 (left goes to 75)' ($v -eq '75') "left went to $v"
    $null = Set-Row '2418' 8 '^60'; $null = Keep-It
    $null = Start-Mission; $slow = Walk; $r = Measure-Fps 'mission' (Fa-LogCount) 15
    Result 'with 60 chosen the same mission runs at 60' (Near $r.Fps 60 0.03) $r.Text
    Result 'and its time goes as the clock does' (Near $r.Clock 1 0.03) $r.Text
    Result 'at ASPECT RATIO 16:9 a mission is 16:9 too' ($r.Shapes -eq '1280x720') $r.Text
    Result 'the AC walks as fast at 90 as at 60' ($slow -gt 5 -and (Near $fast $slow 0.05)) "$fast m/s at 90, $slow m/s at 60"
    Result 'nothing crashed' (-not (Select-String -LiteralPath $script:FaLog, "$root\work\video_90.log" -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_video_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\video_60.log" -ErrorAction SilentlyContinue; Fa-StopTests 'video'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
