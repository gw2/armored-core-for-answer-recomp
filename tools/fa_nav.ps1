# Armored Core: For Answer: helpers for test scripts, on top of nav.ps1.
# The game must run with --acfa_log_state=true (fa_goto.ps1 starts it so): it
# then logs "[acfa] state: focus <id>" each time the highlight moves.
#
#   Fa-Focus                  the id (hex text, "2401") of the control last highlighted
#   Fa-FocusTo <id> [key]     press <key> (default down) until the highlight is on <id>; $true if it got there
#   Fa-WaitLog <regex> [sec]  wait for a log line; $true if it came
#   Fa-Press <id> [key]       Fa-FocusTo, then A
# Button ids: System menu 2328 SAVE, 2329 LOAD, 232A DELETE, 232B GAME SETTINGS, 2401 VIDEO OPTIONS,
# 2402 KEYBOARD / MOUSE, 232E QUIT TO TITLE, 2400 QUIT TO DESKTOP; settings pages: rows 2410..241A,
# 2430 OK, 2431 DEFAULT; ACSIS: 0384 ASSEMBLE .. 038C OPTION.
$env:NAV_GAME = 'acfa'
. "$PSScriptRoot\nav.ps1"
. "$PSScriptRoot\fa_pair.ps1"   # ($FaPair: what a test of two copies has for itself)
$script:FaLog = if ($env:NAV_LOG) { $env:NAV_LOG } else { "$script:Root\acfa\run.log" }   # (NAV_PID and NAV_LOG: one of two copies)

function Fa-Focus {
    $line = Select-String -Path $script:FaLog -Pattern 'state: dialog [0-9A-F]+ focus ([0-9A-F]{4})' | Select-Object -Last 1
    if ($line) { return $line.Matches[0].Groups[1].Value }
    return ''
}
function Fa-FocusTo([string]$Id, [string]$Key = 's', [int]$Max = 14) {
    $Id = $Id.ToUpper()
    for ($i = 0; $i -lt $Max; $i++) {
        if ((Fa-Focus) -eq $Id) { return $true }
        Nav-Keys $Key
        Start-Sleep -Milliseconds 350
    }
    return ((Fa-Focus) -eq $Id)
}
# A line of its own in a test's output, for whatever a test got past without failing: RETRY (something was pressed a second time because
# the game did not answer the first) and SLOW (the game answered late, or stood still). tools\run_tests.ps1 counts them for each test and
# shows them in the results. Written to the host, so a function's own result stays what it is.
function Fa-Note([ValidateSet('RETRY', 'SLOW')][string]$Kind, [string]$What) { Write-Host ('    {0,-6} {1}' -f $Kind, $What) }
$script:FaSlow = 3.0   # (seconds: an answer later than this is reported as SLOW)
# Waits until the highlight is on one of $Ids.
function Fa-WaitFocus([string[]]$Ids, [int]$Seconds = 20) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) { if ($Ids -contains (Fa-Focus)) { return $true }; Start-Sleep -Milliseconds 250 }
    return $false
}
# Waits for a log line matching $Pattern: one written after this call, or with
# -From (a count from Fa-LogCount, taken before the action) after that point.
function Fa-LogCount { @(Get-Content $script:FaLog -ErrorAction SilentlyContinue).Count }
function Fa-WaitLog([string]$Pattern, [double]$Seconds = 30, [int]$From = -1) {
    $end = (Get-Date).AddSeconds($Seconds)
    $from = if ($From -ge 0) { $From } else { Fa-LogCount }
    while ((Get-Date) -lt $end) {
        $lines = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue)
        for ($i = $from; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $Pattern) { return $true } }
        Start-Sleep -Milliseconds 250
    }
    return $false
}
function Fa-Press([string]$Id, [string]$Key = 's') {
    if (-not (Fa-FocusTo $Id $Key)) { "could not reach $Id (highlight on $(Fa-Focus))"; return $false }
    Nav-Keys 'space'
    return $true
}

# --- the mouse (the real pointer: the game window is brought to the front) ---
#   Fa-MouseTo x y        move the pointer to a place in the menu's own 1280 x 720 space
#   Fa-Click [x y]        left click (after moving, if a place is given)
#   Fa-Drag x y x y       the left button held from the first place to the second
#   Fa-RightClick, Fa-Wheel <notches>  (positive = up)
#   Fa-MousePark          put the pointer in the window's bottom right corner, off every control
Add-Type -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, int dx, int dy, int d, UIntPtr e);
'@ -Name Ms -Namespace FaMs -ErrorAction SilentlyContinue
function Fa-Point([double]$x, [double]$y) {
    $r = Nav-Rect
    if (-not $r) { return @(0, 0) }
    $w = $r.R - $r.L; $h = $r.B - $r.T
    $s = [math]::Min($w / 1280.0, $h / 720.0)
    return @([int]($r.L + ($w - 1280 * $s) / 2 + $x * $s), [int]($r.T + ($h - 720 * $s) / 2 + $y * $s))
}
# The mouse of a test copy is its own (--acfa_test_input, acfa\src\acfa_test_input.cpp; tools\nav.ps1, Nav-Input): the steps below
# hand the copy its pointer moves, clicks and wheel, and never move the person's pointer or press a real button. A copy without
# the test input is refused (Nav-Input throws).
function Fa-MouseTo([double]$x, [double]$y) {
    $p = Nav-ClientPoint $x $y
    Nav-Input @('focus', "move $($p[0] - 6) $($p[1] - 6)", 'wait 20', "move $($p[0]) $($p[1])", 'wait 250')
}
# Whether a click would land in the game: the copy is running (its own mouse: nothing else on the screen can get it).
function Fa-OnGame {
    $g = Nav-Game
    if (-not $g -or $g.MainWindowHandle -eq [IntPtr]::Zero) { Write-Warning 'no click: the game is not running'; return $false }
    return $true
}
function Fa-Click([double]$x = -1, [double]$y = -1) {
    if ($x -ge 0) { Fa-MouseTo $x $y }
    if (-not (Fa-OnGame)) { return }
    Nav-Input @('click left', 'wait 300')
}
# Presses the left button at one place, moves to another with it held, and lets go.
function Fa-Drag([double]$x1, [double]$y1, [double]$x2, [double]$y2) {
    Fa-MouseTo $x1 $y1
    if (-not (Fa-OnGame)) { return }
    $lines = @('down left', 'wait 150')
    for ($i = 1; $i -le 8; $i++) { $p = Nav-ClientPoint ($x1 + ($x2 - $x1) * $i / 8) ($y1 + ($y2 - $y1) * $i / 8); $lines += "move $($p[0]) $($p[1])", 'wait 60' }
    Nav-Input ($lines + 'wait 150', 'up left', 'wait 300')
}
function Fa-RightClick {
    if (-not (Fa-OnGame)) { return }
    Nav-Input @('click right', 'wait 300')
}
function Fa-Wheel([int]$Notches) {
    if (-not (Fa-OnGame)) { return }
    Nav-Input @("wheel $Notches", 'wait 300')
}function Fa-MousePark { Fa-MouseTo 1270 715 }

# Starts the game and gets to the title menu with the mouse alone: a click
# skips the logos, the next ends the opening movie, and one takes PRESS START, as a player with a mouse does.
function Fa-MouseTitle([string[]]$GameArgs = @(), [switch]$NoLaunch) {
    if (-not $NoLaunch) {
        Nav-Stop   # (its test copies only)
        Nav-Launch (@('--acfa_log_state=true', '--acfa_log_mouse_menu=true') + $GameArgs)
    }
    if (Fa-PassTitle { Fa-Click 900 600 } 'title state 8') { return $false }
    Start-Sleep -Seconds 2
    return $true
}
# From the start of the game past the logos, the opening movie and PRESS START, by pressing again and again as a player does (2026-12-21: until
# then the tests started with acfa_skip_intro, which no player has). $Press: what presses (a click, START); $Passed: the log line that says
# PRESS START was taken. Returns '' or what went wrong.
function Fa-PassTitle([scriptblock]$Press, [string]$Passed = 'skipping the Xbox Live regulation check', [int]$Seconds = 150, [double]$Again = 3) {
    $title = 'movie open: .*title_nosound'; $end = (Get-Date).AddSeconds($Seconds); $at = 0
    while ((Get-Date) -lt $end) {
        if (Fa-WaitLog $Passed 0.1 0) { if ($at -gt 1) { Fa-Note RETRY "PRESS START: pressed $at times" }; return '' }
        if (-not (Nav-Game)) { return 'the game closed' }
        $up = Fa-WaitLog $title 0.1 0
        & $Press | Out-Null
        if ($up) { $at++ }
        # (a press may be taken just as the title comes up: then it is given its time too, or the next one would press in the title's menu)
        if (Fa-WaitLog $Passed $(if ($up) { $Again } else { 0.8 }) 0) { continue }
        if (-not $up -and (Fa-WaitLog $title 0.1 0)) { [void](Fa-WaitLog $Passed $Again 0) }
    }
    return $(if (Fa-WaitLog $title 0.1 0) { 'PRESS START was not taken' } else { 'the title did not come up' })
}
# --- the port's overlay (the ONLINE forms, the on-screen keys: acfa\src\acfa_keyboard.cpp), read from its "overlay: ..." line, worked with the pad ---
#   Fa-Overlay              its last line
#   Fa-OverlayTo key rx     the pad's <key> again and again until the line matches <rx>; '' or what went wrong
#   Fa-OverlayKey label     an on-screen key reached with the D-pad, the short way (rows of ten, both ways round)
#   Fa-Form Kind Server     a form (host, connect) that has come up: the server's address typed into it with the pad if it is not there yet, then START
function Fa-Overlay { $m = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue | Where-Object { $_ -match '\[acfa\] overlay: ' }) | Select-Object -Last 1; if ($m) { return ($m -replace '^.*\[acfa\] overlay: ', '').TrimEnd() }; return '' }
function Fa-OverlayPress([string]$Key, [int]$Ms = 1500) {   # (one press, and the overlay's answer; $false: it said nothing)
    $was = Fa-Overlay; Nav-Keys $Key | Out-Null
    $e = (Get-Date).AddMilliseconds($Ms); while ((Get-Date) -lt $e) { if ((Fa-Overlay) -cne $was) { return $true }; Start-Sleep -Milliseconds 30 }
    return $false
}
function Fa-OverlayTo([string]$Key, [string]$Want, [int]$Max = 15) {
    for ($i = 0; $i -lt $Max -and (Fa-Overlay) -notmatch $Want; $i++) { if (-not (Fa-OverlayPress $Key)) { Fa-Note RETRY "'$Key' in the overlay did nothing in 1.5 s: pressed again" } }
    if ((Fa-Overlay) -notmatch $Want) { return "the overlay did not get to '$Want' ($(Fa-Overlay))" }
    return ''
}
$script:FaKeyRows = '1234567890', 'qwertyuiop', 'asdfghjkl-', "zxcvbnm,.'"
function Fa-KeyPlace([string]$Label) { for ($r = 0; $r -lt 4; $r++) { if ($Label.Length -eq 1) { $c = $script:FaKeyRows[$r].IndexOf($Label.ToLower()); if ($c -ge 0) { return @($r, $c) } } }; return $null }
function Fa-OverlayKey([string]$Label) {
    $want = "key $([regex]::Escape($Label)),"
    $to = Fa-KeyPlace $Label; $seen = @()
    for ($i = 0; $i -lt 40 -and (Fa-Overlay) -cnotmatch $want; $i++) {
        $at = if ((Fa-Overlay) -notmatch 'on the numpad' -and (Fa-Overlay) -match 'key (\S),') { Fa-KeyPlace $Matches[1] } else { $null }
        $key = if ($at -and $to) {
            if ($at[0] -ne $to[0]) { if ($at[0] -lt $to[0]) { 's' } else { 'w' } }
            elseif ((($to[1] - $at[1] + 10) % 10) -le 5) { 'd' } else { 'a' }
        } elseif ($at) { 's' } elseif ($to -and (Fa-Overlay) -notmatch 'on the numpad') { 'w' } else {   # (the numpad, and the last row's words: right along the row, and down once it has gone round)
            $k = if ((Fa-Overlay) -match 'key (\S+),') { $Matches[1] } else { '' }
            if ($seen -contains $k) { $seen = @(); 's' } else { $seen += $k; 'd' }
        }
        [void](Fa-OverlayPress $key)
    }
    if ((Fa-Overlay) -cnotmatch $want) { return "the key $Label was not reached ($(Fa-Overlay))" }
    return ''
}
function Fa-FormServer { if ((Fa-Overlay) -match "form, row \d col \d, server '([^']*)'") { $Matches[1] } else { $null } }
function Fa-Form([ValidateSet('host', 'connect')][string]$Kind, [string]$Server, [int]$From = -1) {
    if ($From -lt 0) { $From = 0 }
    $end = (Get-Date).AddSeconds(15); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch "^$Kind form, row") { Start-Sleep -Milliseconds 100 }
    if ((Fa-Overlay) -notmatch "^$Kind form, row") { throw "the $Kind form did not come up ($(Fa-Overlay))" }
    Start-Sleep -Milliseconds 500   # (the press that opened it is let go)
    if ((Fa-FormServer) -cne $Server) {
        "  the $Kind form says '$(Fa-FormServer)': $Server is typed with the pad"
        $why = Fa-OverlayTo 'w' 'row 0 '; if ($why) { throw $why }
        if (-not (Fa-OverlayPress 'space')) { throw 'A on SERVER did not open the keyboard' }
        if ((Fa-Overlay) -notmatch "text ''") { $why = Fa-OverlayKey 'DELETE'; if ($why) { throw $why }; $why = Fa-OverlayTo 'space' "text ''" 60; if ($why) { throw $why } }
        foreach ($c in $Server.ToCharArray()) { $why = Fa-OverlayKey "$c"; if ($why) { throw $why }; if (-not (Fa-OverlayPress 'space')) { throw "A on the key $c typed nothing ($(Fa-Overlay))" } }
        $why = Fa-OverlayKey 'OK'; if ($why) { throw $why }
        [void](Fa-OverlayPress 'space')
        if ((Fa-FormServer) -cne $Server) { throw "the form does not have the server that was typed ($(Fa-Overlay))" }
    }
    # (whatever comes after it, the form again with what went wrong, may be there at once: the line since START counts, not the last one)
    $had = Fa-LogCount
    Nav-Keys 'enter' | Out-Null
    if (-not (Fa-WaitLog 'overlay: closed \(accepted\)' 5 $had)) { throw "START did not take the $Kind form ($(Fa-Overlay))" }
    "  the $Kind form taken with START, server $Server"
}
# The log's mouse-menu and state lines after the last line matching $After.
function Fa-LogSince([string]$After, [int]$Max = 80, [string]$Pattern = 'mouse menu|\[acfa\]   |state: ') {
    $l = @(Get-Content "$script:Root\acfa\run.log")
    $m = $l | Select-String $After | Select-Object -Last 1
    $i = if ($m) { $m.LineNumber - 1 } else { 0 }
    $l[$i..($l.Count - 1)] | Where-Object { $_ -match $Pattern } | Select-Object -First $Max | ForEach-Object { $_.Substring([math]::Min(47, $_.Length)) }
}
# Has the game log the top dialog's controls again (needs --acfa_log_mouse_menu=true).
function Fa-Dump { Fa-MouseTo 300 300; Start-Sleep -Milliseconds 200; Fa-MouseTo 2 2; Start-Sleep -Milliseconds 400 }
# The mouse's other buttons: middle (the game's Y), back side button (X), forward side button (START).
function Fa-MiddleClick { if (-not (Fa-OnGame)) { return }; Nav-Input @('click middle', 'wait 300') }
# The mouse moved on by so many pixels, in ten parts, where the pointer is not what counts (APPLY DECAL, mouse look).
function Fa-Turn([int]$X, [int]$Y) {
    if (-not (Fa-OnGame)) { return }
    Nav-Input (@(1..10 | ForEach-Object { "rel $([math]::Round($X / 10.0, 1)) $([math]::Round($Y / 10.0, 1))"; 'wait 30' }) + 'wait 200')
}
function Fa-SideClick([int]$Button = 1) { if (-not (Fa-OnGame)) { return }; Nav-Input @("click x$Button", 'wait 300') }

# A Windows Security question (the firewall asking about acfa.exe when the game
# first listens on the network, say) is the user's to answer, never a test's.
# It sits in the middle of the screen, over the game, and takes whatever is
# sent next: a click, a key, and possibly a pad press. So while such a window
# exists the tools here send nothing at all: every mouse, key and pad helper
# stops with an error. (It was seen on 2026-12-06, after a test hosted a
# SYSTEM LINK match on the PC's own address; tests on 127.0.0.x do not raise
# it.)
function Fa-Guard {
    $open = @(Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq 'Windows Security' })
    if ($open.Count) { throw 'A Windows Security question is open. It is the user''s to answer; no input is sent while it is there.' }
}
# A page takes no press while it, or the page before it, still plays its opening or closing animation: the game drops it (2026-12-24: the
# ONLINE menu lost presses up to 0.62 s after its highlight came). The game logs "menu input: dialog <address> busy" and "ready"
# (acfa_log_state), and every pad press and every row of keys waits for "ready" first. Only what the log gained since the last look is read.
$script:FaInputSeen = @{}   # (for each log: how far it was read, its first line, and the last answer)
function Fa-TakesInput {
    if (-not $script:FaLog -or -not (Test-Path $script:FaLog)) { return $true }
    $f = [IO.File]::Open($script:FaLog, 'Open', 'Read', 'ReadWrite, Delete')
    try {
        $head = New-Object byte[] 64; $n = $f.Read($head, 0, 64); $first = [Text.Encoding]::ASCII.GetString($head, 0, $n)
        $seen = $script:FaInputSeen[$script:FaLog]
        # (a game started again writes a new log under the same name: from its start then)
        if (-not $seen -or $f.Length -lt $seen.At -or $first -ne $seen.First) { $seen = @{ At = 0L; First = $first; Ready = $true }; $script:FaInputSeen[$script:FaLog] = $seen }
        [void]$f.Seek($seen.At, 'Begin')
        $new = New-Object byte[] ($f.Length - $seen.At); $got = 0
        while ($got -lt $new.Length) { $r = $f.Read($new, $got, $new.Length - $got); if ($r -le 0) { break }; $got += $r }
    } finally { $f.Dispose() }
    $text = [Text.Encoding]::ASCII.GetString($new, 0, $got)
    $end = $text.LastIndexOf("`n") + 1   # (whole lines only)
    $seen.At += $end
    $all = [regex]::Matches($text.Substring(0, $end), 'menu input: dialog [0-9A-F]+ (ready|busy)')
    if ($all.Count) { $seen.Ready = $all[$all.Count - 1].Groups[1].Value -eq 'ready' }
    return $seen.Ready
}
function Fa-WaitInput([double]$Seconds = 3) {
    $t = [Diagnostics.Stopwatch]::StartNew()
    while (-not (Fa-TakesInput)) {
        if ($t.Elapsed.TotalSeconds -ge $Seconds) { Fa-Note SLOW "the menu (highlight on $(Fa-Focus)) took no input for $Seconds s: pressed anyway"; return }
        Start-Sleep -Milliseconds 20
    }
}
foreach ($name in 'Nav-Focus', 'Nav-Keys', 'Nav-Strokes', 'Nav-PadPress', 'Nav-PadConnect') {
    $original = (Get-Item "function:$name").ScriptBlock
    $wait = if ($name -in 'Nav-Strokes', 'Nav-PadPress') { 'Fa-WaitInput; ' } else { '' }   # (Nav-Keys presses through these two)
    Set-Item "function:$name" ([scriptblock]::Create("Fa-Guard; $wait& { $original } @args"))
}

# The player's paint data (colour sets, colours, emblems: PAINT0000 of player
# 1's saves). PAINT writes it when it is left, whatever is answered there, so
# a test that goes into PAINT keeps a copy and puts it back afterwards (with
# the game closed).
$script:FaPaintDir = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABE\465307DA"
$script:FaPaintCopy = "$script:Root\work\fa_paint_backup"
function Fa-PaintBackup {
    Remove-Item $script:FaPaintCopy -Recurse -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path "$script:FaPaintDir\00000001\PAINT0000")) { return $false }
    New-Item -ItemType Directory -Force $script:FaPaintCopy | Out-Null
    Copy-Item "$script:FaPaintDir\00000001\PAINT0000" "$script:FaPaintCopy\PAINT0000" -Recurse
    Copy-Item "$script:FaPaintDir\Headers\00000001\PAINT0000.header" $script:FaPaintCopy -ErrorAction SilentlyContinue
    return $true
}
function Fa-PaintRestore {
    if (-not (Test-Path "$script:FaPaintCopy\PAINT0000")) { return $false }
    if (Get-Process acfa -ErrorAction SilentlyContinue) { return $false }
    Remove-Item "$script:FaPaintDir\00000001\PAINT0000" -Recurse -Force -ErrorAction SilentlyContinue
    Copy-Item "$script:FaPaintCopy\PAINT0000" "$script:FaPaintDir\00000001\PAINT0000" -Recurse
    if (Test-Path "$script:FaPaintCopy\PAINT0000.header") { Copy-Item "$script:FaPaintCopy\PAINT0000.header" "$script:FaPaintDir\Headers\00000001\PAINT0000.header" -Force }
    return $true
}

# The player's schematic data (ASSMBLY0000 of player 1's saves) is the same
# case: DESIGN writes it when it is left, so a test that goes into DESIGN keeps
# a copy and puts it back afterwards (with the game closed).
$script:FaDesignCopy = "$script:Root\work\fa_design_backup"
function Fa-DesignBackup {
    Remove-Item $script:FaDesignCopy -Recurse -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path "$script:FaPaintDir\00000001\ASSMBLY0000")) { return $false }
    New-Item -ItemType Directory -Force $script:FaDesignCopy | Out-Null
    Copy-Item "$script:FaPaintDir\00000001\ASSMBLY0000" "$script:FaDesignCopy\ASSMBLY0000" -Recurse
    Copy-Item "$script:FaPaintDir\Headers\00000001\ASSMBLY0000.header" $script:FaDesignCopy -ErrorAction SilentlyContinue
    return $true
}
function Fa-DesignRestore {
    if (-not (Test-Path "$script:FaDesignCopy\ASSMBLY0000")) { return $false }
    if (Get-Process acfa -ErrorAction SilentlyContinue) { return $false }
    Remove-Item "$script:FaPaintDir\00000001\ASSMBLY0000" -Recurse -Force -ErrorAction SilentlyContinue
    Copy-Item "$script:FaDesignCopy\ASSMBLY0000" "$script:FaPaintDir\00000001\ASSMBLY0000" -Recurse
    if (Test-Path "$script:FaDesignCopy\ASSMBLY0000.header") { Copy-Item "$script:FaDesignCopy\ASSMBLY0000.header" "$script:FaPaintDir\Headers\00000001\ASSMBLY0000.header" -Force }
    return $true
}

# The virtual pad's sticks and triggers, held for a time (for the screens that are worked with them):
#   Fa-PadStick L|R x y ms    a stick pushed (x, y from -1 to 1; up is +y)
#   Fa-PadTrigger L|R ms      a trigger held
function Fa-PadHoldFor([string]$State, [int]$Ms) {
    Set-Content "$script:PadsDir\$($env:NAV_PAD).hold" $State; Start-Sleep -Milliseconds $Ms
    Set-Content "$script:PadsDir\$($env:NAV_PAD).hold" '0 0 0 0 0 0'; Start-Sleep -Milliseconds 150
}
function Fa-PadStick([string]$Which, [double]$x, [double]$y, [int]$Ms = 300) {
    Nav-PadConnect   # (held by tools\pads.ps1: the window is left alone)
    $vx = [int][math]::Round($x * 32767); $vy = [int][math]::Round($y * 32767)
    Fa-PadHoldFor $(if ($Which -eq 'R') { "0 0 $vx $vy 0 0" } else { "$vx $vy 0 0 0 0" }) $Ms
}
function Fa-PadTrigger([string]$Which, [int]$Ms = 300) {
    Nav-PadConnect
    Fa-PadHoldFor $(if ($Which -eq 'R') { '0 0 0 0 0 255' } else { '0 0 0 0 255 0' }) $Ms
}

# --- test copies, each tied to its own virtual pad (2026-12-15: every test run does it this way) -----------------------
# Fa-LaunchTest starts one copy of the game for a test: its own player folder (a fresh copy of the test save,
# work\fa_pad_seed), its own log, muted, windowed (1152x648) and placed in the test layout's For Answer row (Fa-PlaceTest), and
# listening to ONE controller only: the pad of tools\pads.ps1 it is given (--acfa_test_pad). It refuses to start a
# copy without such a pad. It sets NAV_PID, NAV_LOG and NAV_PAD, so every helper here drives that copy with that pad.
#   Fa-LaunchTest -Copy a -Pad 1 [-Spot B] [-GameArgs ...]      (Pad: the number of the pad in work\pads\slots.txt; Spot: A or B, Fa-PlaceTest)
$script:FaSeed = "$script:Root\work\fa_pad_seed"
function Fa-TestFolder([string]$Copy) { "$env:USERPROFILE\acfa_test_$Copy" }
function Fa-PadSlot([int]$Pad) {
    $slots = @(Get-Content "$script:PadsDir\slots.txt" -ErrorAction SilentlyContinue | ForEach-Object { [int]$_ })
    if ($Pad -lt 1 -or $Pad -gt $slots.Count -or $slots[$Pad - 1] -lt 0 -or $slots[$Pad - 1] -gt 99) { return -1 }   # (255: Windows gave a real pad no slot)
    return $slots[$Pad - 1]
}
. "$PSScriptRoot\keep_logs.ps1"
function Fa-LaunchTest([string]$Copy = 'a', [int]$Pad = 0, [ValidateSet('A', 'B')][string]$Spot = 'B', [string[]]$GameArgs = @(), [switch]$KeepData, [switch]$DefaultPlace, [switch]$NoRegulations) {   # (-NoRegulations: without the downloaded regulations, as on a first start; -KeepData: the copy's folder as the last launch left it, for a planned restart; -DefaultPlace: no save and no folder given, the copy's own stands in for Windows' Saved Games)
    $slot = Fa-PadSlot $Pad
    if ($slot -lt 0) { throw "no copy is started without a pad of its own: pad $Pad has no slot in $script:PadsDir\slots.txt (Nav-PadsStart first)" }
    if (@($GameArgs | Where-Object { $_ -match '^--acfa_test_pad=' }).Count) { throw 'the pad is given by Fa-LaunchTest, not in -GameArgs' }
    # The copy this function started last time under this name, and no other game.
    $pidFile = "$script:Root\work\fa_test_$Copy.pid"
    Get-Content $pidFile -ErrorAction SilentlyContinue | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force }
    Start-Sleep -Milliseconds 500
    # The test save: taken once from the player's own save, profile B13EBABEBABEBABF (read only: never written), then every copy starts
    # from that seed. The copies play as the SDK's one profile, B13EBABEBABEBABE, so the save goes into a folder of that name (as
    # fa_same_save_test's -SameId does). work\fa_pad_seed\from.txt names the save the seed was made from; another one makes it anew.
    $saved = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABF"
    if ((Get-Content "$script:FaSeed\from.txt" -ErrorAction SilentlyContinue | Select-Object -First 1) -ne $saved) {
        if (-not (Test-Path $saved)) { throw "there is no save to make the test save from ($saved)" }
        Remove-Item $script:FaSeed -Recurse -Force -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force $script:FaSeed | Out-Null
        Copy-Item $saved "$script:FaSeed\B13EBABEBABEBABE" -Recurse
        Set-Content "$script:FaSeed\from.txt" $saved
    }
    $dir = Fa-TestFolder $Copy
    if ($DefaultPlace) {
        if (-not $KeepData) { Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue }
        New-Item -ItemType Directory -Force $dir | Out-Null
    } elseif (-not ($KeepData -and (Test-Path "$dir\B13EBABEBABEBABE"))) {
        $pilot = if ($KeepData) { Get-Content "$dir\online_key.txt" -Raw -ErrorAction SilentlyContinue }   # (a kept pilot's key put into a folder that has no save yet: it stays)
        Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force $dir | Out-Null
        if ($pilot) { Set-Content "$dir\online_key.txt" $pilot -NoNewline -Encoding ascii }
        Copy-Item "$script:FaSeed\B13EBABEBABEBABE" "$dir\B13EBABEBABEBABE" -Recurse
        # (a player who has been ONLINE before: the game keeps the server of its form here. A player's first time, and typing one, is tests\fa_default_server_test.ps1's)
        Set-Content "$dir\online.txt" "port=$($FaPair.Port)`nserver=acmp.duckdns.org" -Encoding ascii
    }
    # (the regulations the game downloads when they are not there, 1.30 and 1.40: given to every copy, from the player's own files (read only), so that no
    # test but the download's own, tests\fa_regulation_download_test.ps1, asks archive.org for them)
    if (-not $DefaultPlace) {
        $mine = "$env:USERPROFILE\Saved Games\Armored Core For Answer"
        $has = @("$mine\regulations\REGU.DAT", "$mine\B13EBABEBABEBABE\465307DA\00000001\REGULAT0000\REGU.DAT" | Where-Object { Test-Path $_ })[0]
        if ($NoRegulations) { Remove-Item "$dir\regulations" -Recurse -Force -ErrorAction SilentlyContinue }
        elseif ($has -and -not (Test-Path "$dir\regulations\REGU.DAT")) { New-Item -ItemType Directory -Force "$dir\regulations" | Out-Null; Copy-Item $has "$dir\regulations\REGU.DAT" }
    }
    # (a kept folder can still have another port than this pair's: one Armored Core 4's test copies host on, or the other pair's. A host of each at once, and one of them has none)
    if (($Copy -like 'team*' -or $env:TEST_PAIR) -and (Test-Path "$dir\online.txt")) { (Get-Content "$dir\online.txt") -replace '^port=\d+$', "port=$($FaPair.Port)" | Set-Content "$dir\online.txt" -Encoding ascii }
    Clear-OldLog "$dir\run.log"   # (a kept folder: the boot reads a log of this launch only)
    $log = "$dir\run.log"
    New-Item -ItemType Directory -Force "$script:Root\work\input_$Copy" | Out-Null
    # (the graphics settings For Answer needs are not given here: the game writes them to the copy's own settings file, as it does for a player;
    #  no option twice, or the game takes none)
    $argv = @('--fullscreen=false', '--window_width=1152', '--window_height=648', '--log_level=debug', '--gpu_plugin=xenos', '--input_backend=xinput',
              '--video_mode_width=1280', '--video_mode_height=720',
              '--acfa_log_state=true', '--acfa_log_mouse_menu=true', '--acfa_log_pad=true',
              $(if ($DefaultPlace) { "--acfa_test_saved_games=$dir" } else { "--user_data_root=$dir" }), "--log_file=$($log -replace '\\', '/')", "--acfa_test_pad=$slot") + @(if (-not $env:NAV_NO_TEST_INPUT) { "--acfa_test_input=`"$("$script:Root\work\input_$Copy" -replace '\\', '/')`"" }) + $GameArgs   # (test_input: the copy's own mouse and keyboard, tools\nav.ps1 Nav-Input; NAV_NO_TEST_INPUT: the control copy of tests\fa_test_input_check.ps1 only)
    # (tests run it from a fixed folder, each copy of a test from its own: tools\test_build.ps1. It is asked for with the build's own folder, kept apart from where the last copy ran)
    if ($script:Build -ne $script:BuildAt) { $script:BuildFrom = $script:Build }
    $script:Build = $script:BuildAt = Test-Build $script:BuildFrom -Copy $(if (@("$env:TEST_FOLDERS" -split ';' | Where-Object { $_ }).Count -gt 1) { [math]::Max(1, $Pad) } else { 1 })   # (a menu copy is alone in its test, whatever its pad's number)
    # (a build without the option would write to the player's own Saved Games)
    if ($DefaultPlace -and -not (Select-String -LiteralPath "$script:Build\acfa.exe" -SimpleMatch 'acfa_test_saved_games' -Quiet)) { throw 'this build has no --acfa_test_saved_games: build the game first (tools\build.bat)' }
    Start-Turn   # (never two in the same moment: tools\test_build.ps1)
    $p = Start-Process -FilePath "$script:Build\acfa.exe" -WorkingDirectory $script:Build -PassThru -ArgumentList $argv
    Set-Content $pidFile $p.Id
    Keep-Log $log $Copy $p.Id   # (a failed test's logs are kept: tools\keep_logs.ps1)
    Nav-Mute $p.Id
    $env:NAV_PID = "$($p.Id)"; $env:NAV_LOG = $log; $env:NAV_PAD = "$Pad"; $script:FaLog = $log; $script:FaAt = ''
    Fa-PlaceTest $p.Id $Spot
    return $p
}
# The test layout (2026-12-16), by the windows' visible frames (without Windows' invisible resize borders), edge to edge: Armored Core 4's
# row at the very top of the main screen, For Answer's right under it, from y 680. Every test copy is 1152x648 (game area), 1154x680
# visible: A at x 0..1154, B at 1154..2308, the status window from 2308 (tools\run_tests_status.ps1). A one-copy test is the same row
# without A: its copy in B's place. Placed once, without making it the active window and without the mouse; nothing moves it afterwards.
$script:FaRowTop = 680
$script:FaSpotLeft = @{ A = 0; B = 1154 }
if (-not ('FaFrame' -as [type])) {
Add-Type -MemberDefinition '[StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
[DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out R r, int size);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
[DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);' -Name FaFrame -Namespace FaNative
}
function Fa-PlaceTest([int]$Id, [ValidateSet('A', 'B')][string]$Spot = 'B') {
    Add-Type -AssemblyName System.Windows.Forms
    $end = (Get-Date).AddSeconds(30); $h = [IntPtr]::Zero
    while ((Get-Date) -lt $end) {
        $p = Get-Process -Id $Id -ErrorAction SilentlyContinue
        if (-not $p) { return }
        if ($p.MainWindowHandle -ne [IntPtr]::Zero) { $h = $p.MainWindowHandle; break }
        Start-Sleep -Milliseconds 200
    }
    if ($h -eq [IntPtr]::Zero) { return }
    $main = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
    $w = New-Object FaNative.FaFrame+R; [void][FaNative.FaFrame]::GetWindowRect($h, [ref]$w)
    $v = New-Object FaNative.FaFrame+R
    if ([FaNative.FaFrame]::DwmGetWindowAttribute($h, 9, [ref]$v, 16) -ne 0) { $v = $w }   # (9: the visible frame)
    # (TEST_PLACES: the spots the test master gave this test, "x,y;x,y", A's and B's, or the one copy's; X360 decomp\tools\test_master.ps1)
    $at = @($main.X + $script:FaSpotLeft[$Spot]; $main.Y + $script:FaRowTop)
    $given = @("$env:TEST_PLACES" -split ';' | Where-Object { $_ })
    if ($given.Count) { $at = @($given[$(if ($Spot -eq 'A') { 0 } else { $given.Count - 1 })] -split ',' | ForEach-Object { [int]$_ }) }
    $x = $at[0] - ($v.L - $w.L); $y = $at[1] - ($v.T - $w.T)
    [void][FaNative.FaFrame]::SetWindowPos($h, [IntPtr]::Zero, $x, $y, 0, 0, 0x15)   # (place only: no size, no z-order, not activated)
    # (in front of the other windows as it opens, without the focus, as in Armored Core 4: put above all windows and back among the
    # ordinary ones, so it is on top until the person puts something over it, and the person keeps the window they are typing in)
    [void][FaNative.FaFrame]::SetWindowPos($h, [IntPtr](-1), 0, 0, 0, 0, 0x13)
    [void][FaNative.FaFrame]::SetWindowPos($h, [IntPtr](-2), 0, 0, 0, 0, 0x13)
}
# Closes the test copies Fa-LaunchTest started (only those).
function Fa-StopTests([string[]]$Copies = @()) {   # (-Copies a, b: only those; none: every one)
    Get-ChildItem "$script:Root\work\fa_test_*.pid" -ErrorAction SilentlyContinue | Where-Object { -not $Copies -or $Copies -contains ($_.BaseName -replace '^fa_test_', '') } | ForEach-Object {
        # (until it is really gone: while it closes it still holds its log and saves, and a copy started at once then went on in the old log
        # and took its lines for its own; 2026-12-18, a fresh start that "did not start again")
        Get-Content $_.FullName | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | ForEach-Object { Stop-Process -InputObject $_ -Force; [void]$_.WaitForExit(10000) } }
        Remove-Item $_.FullName
    }
}
# From the start of the game to the mission menu with the copy's pad: START past the logos, the movie and PRESS START, LOAD GAME, the first save, OK, OK. Each press
# waits for what the game logs, nothing is pressed blind. "at the mission menu" or what went wrong.
function Fa-PadBoot {
    # (with the keys: Enter, which is START until the title is passed and A from then on, so it is given longer before it is pressed again)
    $why = if (Fa-KeysUsed) { Fa-PassTitle { Nav-Keys 'kb:enter' } -Again 4 } else { Fa-PassTitle { Nav-Keys 'enter' } }
    if ($why) { return $why }
    # The title menu: 01F4 NEW GAME, 01F5 LOAD GAME, 01F6 MULTIPLAYER.
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { return "the title menu did not come up (highlight on $(Fa-Focus))" }
    if (-not (Fa-MoveTo '01F5' (Fa-Edges @{ Rows = @('01F4', '01F5', '01F6') }))) { return "LOAD GAME could not be highlighted (on $(Fa-Focus))" }
    if (-not (Fa-Step 'a' '23F0' 15)) { return "LOAD GAME did not open the saves (highlight on $(Fa-Focus))" }
    # The list starts on the newest save; the test save has one, in the first row. Right after it opens the list takes no press for a
    # moment (2026-12-16: A 86 and 122 ms after it opened did nothing, 190 and 445 ms worked), so A is pressed again until the question
    # comes (a new dialog on the list); once it is up no more A is pressed here, so a press never counts twice.
    $asked = $false
    for ($i = 0; $i -lt 4 -and -not $asked; $i++) { $n = Fa-LogCount; Nav-Keys (Fa-KeyOf 'a'); $asked = Fa-WaitLog 'state: opened dialog .* \(now 2 on it\)' 1.5 $n }
    if (-not $asked) { return 'A on the save list did not open the question (4 presses)' }
    if ($i -gt 1) { Fa-Note RETRY "A on the save list: pressed $i times" }
    # OK on "Load game progress.", OK on "loaded": A on each question, until the mission menu's first mission is highlighted.
    for ($i = 0; $i -lt 8; $i++) {
        if (Fa-WaitFocus @('02BC') 4) { break }
        if ((Fa-Focus) -eq '0001') { Nav-Keys (Fa-KeyOf 'a') }
    }
    if ((Fa-Focus) -ne '02BC') { return "the mission menu did not come up (highlight on $(Fa-Focus))" }
    $script:FaAt = 'MISSION'
    return 'at the mission menu'
}

# --- the menu map and "goto" (tests\fa_menu_map.ps1) ---------------------------------------------------------------
#   Fa-Map                the screens, by name
#   Fa-Step key expect [sec]   one pad press, then wait for what it must do: expect is a control id that must then be
#                         highlighted, "rx:<regex>" for a log line, or '' for nothing in particular. $true if it happened.
#   Fa-MoveTo id [edges]  D-pad presses along the current screen's rows until <id> is highlighted, each one checked
#   Fa-Goto SCREEN        the shortest way there by pad from where the game is: B back up, then A down, each press checked
#   $script:FaAt          the screen the game is on, as far as these know ('' = not known)
$script:FaAt = ''
$script:FaMapCache = $null
$script:FaKeyName = @{ a = 'pad:A'; b = 'pad:B'; x = 'pad:X'; y = 'pad:Y'; start = 'pad:Start'; back = 'pad:Back'; lb = 'pad:LeftShoulder'; rb = 'pad:RightShoulder'
                       up = 'pad:Up'; down = 'pad:Down'; left = 'pad:Left'; right = 'pad:Right' }
# The same moves with the PC keyboard (INPUT DEVICE on KEYBOARD or KEY + CON, the standard keys): Fa-UseKeys $true makes every helper below
# (Fa-Step, Fa-MoveTo, Fa-Goto, Fa-PadBoot) press these on the copy's own keyboard instead of its pad; Fa-UseKeys $false goes back to the pad.
$script:FaPadKeyName = $script:FaKeyName
$script:FaKbKeyName = @{ a = 'kb:enter'; b = 'kb:backspace'; x = 'kb:lmb'; y = 'kb:x'; start = 'kb:esc'; back = 'kb:tab'; lb = 'kb:q'; rb = 'kb:e'
                         up = 'kb:up'; down = 'kb:down'; left = 'kb:left'; right = 'kb:right' }
function Fa-UseKeys([bool]$On) { $script:FaKeyName = if ($On) { $script:FaKbKeyName } else { $script:FaPadKeyName } }
function Fa-KeysUsed { $script:FaKeyName -eq $script:FaKbKeyName }
function Fa-Map {
    if (-not $script:FaMapCache) {
        $script:FaMapCache = [ordered]@{}
        foreach ($s in & "$script:Root\tests\fa_menu_map.ps1") { $script:FaMapCache[$s.Name] = $s }
    }
    return $script:FaMapCache
}
function Fa-RowIds($s) { @($s.Rows | Where-Object { $_ } | ForEach-Object { ($_ -split '\s+', 2)[0] }) }
# A screen's D-pad moves: @{ '<id>' = @{ down = '<id>'; ... } } from its rows and edges.
function Fa-Edges($s) {
    $g = @{}
    $ids = Fa-RowIds $s
    for ($i = 0; $i -lt $ids.Count; $i++) {
        if (-not $g[$ids[$i]]) { $g[$ids[$i]] = @{} }
        if ($i + 1 -lt $ids.Count) { $g[$ids[$i]]['down'] = $ids[$i + 1] }
        if ($i -gt 0) { $g[$ids[$i]]['up'] = $ids[$i - 1] }
    }
    if ($s.Edges) {
        foreach ($k in $s.Edges.Keys) {
            if (-not $g[$k]) { $g[$k] = @{} }
            foreach ($m in ($s.Edges[$k] -split '\s+')) { if ($m) { $kv = $m -split '='; $g[$k][$kv[0]] = $kv[1] } }
        }
    }
    return $g
}
function Fa-KeyOf([string]$Key) { if ($script:FaKeyName.ContainsKey($Key.ToLower())) { $script:FaKeyName[$Key.ToLower()] } else { throw "unknown pad key '$Key'" } }
function Fa-LastFocusLine { $l = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue); for ($i = $l.Count - 1; $i -ge 0; $i--) { if ($l[$i] -match 'state: dialog [0-9A-F]+ focus') { return $i } }; return -1 }
function Fa-Step([string]$Key, [string]$Expect = '', [int]$Seconds = 6) {
    $n = Fa-LogCount
    $before = Fa-Focus
    Nav-Keys (Fa-KeyOf $Key)
    $ok = Fa-StepWait $Expect $Seconds $n
    # A screen that has just come up does not listen yet: if nothing at all happened (no new highlight line), once more.
    if (-not $ok -and $Expect -and (Fa-LastFocusLine) -lt $n -and (Fa-Focus) -eq $before) {
        Fa-Note RETRY "'$Key' on $before did nothing in $Seconds s: pressed again (for $Expect)"
        $n = Fa-LogCount
        Nav-Keys (Fa-KeyOf $Key)
        $ok = Fa-StepWait $Expect $Seconds $n
    }
    return $ok
}
function Fa-StepWait([string]$Expect, [int]$Seconds, [int]$From) {
    if (-not $Expect) { Start-Sleep -Milliseconds 250; return $true }
    $t = [Diagnostics.Stopwatch]::StartNew()
    $ok = if ($Expect -like 'rx:*') { Fa-WaitLog $Expect.Substring(3) $Seconds $From } else { Fa-WaitFocus @($Expect.ToUpper()) $Seconds }
    if ($ok -and $t.Elapsed.TotalSeconds -gt $script:FaSlow) { Fa-Note SLOW "$([math]::Round($t.Elapsed.TotalSeconds, 1)) s until $Expect" }
    return $ok
}
# Runs "key=expect; key=expect" moves; $true if every one did what it should.
function Fa-Moves([string]$Moves) {
    foreach ($m in ($Moves -split ';')) {
        $m = $m.Trim(); if (-not $m) { continue }
        $kv = $m -split '=', 2
        if (-not (Fa-Step $kv[0] $(if ($kv.Count -gt 1) { $kv[1] } else { '' }))) { $script:FaWhy = "after '$($kv[0])' expected $($kv[1]), highlight on $(Fa-Focus)"; return $false }
    }
    return $true
}
function Fa-MoveTo([string]$Id, $Edges = $null) {
    $Id = $Id.ToUpper()
    if (-not $Edges) { $Edges = Fa-Edges ((Fa-Map)[$script:FaAt]) }
    $from = Fa-Focus
    if ($from -eq $Id) { return $true }
    # The shortest way along the screen's moves (breadth first).
    $prev = @{ $from = $null }; $queue = New-Object System.Collections.Queue; $queue.Enqueue($from)
    while ($queue.Count -and -not $prev.ContainsKey($Id)) {
        $c = $queue.Dequeue()
        if (-not $Edges[$c]) { continue }
        foreach ($k in $Edges[$c].Keys) { $t = $Edges[$c][$k]; if (-not $prev.ContainsKey($t)) { $prev[$t] = @($c, $k); $queue.Enqueue($t) } }
    }
    if (-not $prev.ContainsKey($Id)) { $script:FaWhy = "no way from $from to $Id on $($script:FaAt)"; return $false }
    $path = @(); $c = $Id
    while ($prev[$c]) { $path = , @($prev[$c][1], $c) + $path; $c = $prev[$c][0] }
    foreach ($p in $path) { if (-not (Fa-Step $p[0] $p[1])) { $script:FaWhy = "'$($p[0])' did not highlight $($p[1]) (on $(Fa-Focus))"; return $false } }
    return $true
}
function Fa-PathOf([string]$Name) { $m = Fa-Map; $p = @(); while ($Name) { $p = , $Name + $p; $Name = $m[$Name].Parent }; return $p }
# Where the game is: the screen these helpers left it on, or else the one the highlighted control belongs to.
function Fa-Where {
    $m = Fa-Map; $f = Fa-Focus
    if ($script:FaAt -and $m[$script:FaAt]) {
        $s = $m[$script:FaAt]
        $mine = (Fa-RowIds $s) -contains $f -or $s.Arrive -eq $f -or ($s.Edges -and $s.Edges.ContainsKey($f))
        # (a screen with no rows in the map, e.g. LOAD GAME's list, is taken as where the game is unless the highlight is a control of
        # another screen: after a load the game is back at the mission menu (02C8 highlighted) while the suite still thought LOAD GAME)
        $elsewhere = -not $mine -and @($m.Values | Where-Object { $_.Name -ne $script:FaAt -and ((Fa-RowIds $_) -contains $f -or $_.Arrive -eq $f) }).Count
        if ($mine -or (-not $s.Rows -and -not $elsewhere)) { return $script:FaAt }
    }
    $hits = @($m.Values | Where-Object { (Fa-RowIds $_) -contains $f -or $_.Arrive -eq $f -or ($_.Edges -and $_.Edges.ContainsKey($f)) })
    if ($hits.Count -gt 1 -and $script:FaAt) {   # (the port's pages share their ids: the one next to where the game was)
        $near = @($hits | Where-Object { $_.Name -eq $script:FaAt -or $_.Parent -eq $script:FaAt -or $_.Name -eq $m[$script:FaAt].Parent })
        if ($near.Count -eq 1) { return $near[0].Name }
    }
    if ($hits.Count -eq 1) { return $hits[0].Name }
    return ''
}
function Fa-Goto([string]$Name) {
    $m = Fa-Map
    if (-not $m[$Name]) { $script:FaWhy = "the map has no screen '$Name'"; return $false }
    $at = Fa-Where
    if (-not $at) { $script:FaWhy = "where the game is is not known (highlight on $(Fa-Focus))"; return $false }
    $script:FaAt = $at
    $here = @(Fa-PathOf $at); $there = @(Fa-PathOf $Name)
    $common = 0
    while ($common -lt $here.Count -and $common -lt $there.Count -and $here[$common] -eq $there[$common]) { $common++ }
    for ($i = $here.Count - 1; $i -ge $common; $i--) {
        $s = $m[$here[$i]]
        $back = if ($s.Back) { $s.Back } else { "b=$($s.From)" }
        if (-not (Fa-Moves $back)) {
            # A page with a changed value asks before it is left (0001 OK: leave without keeping it, 0002 CANCEL): OK, so that the
            # player's settings are not changed by a test, then the parent's control must be highlighted.
            $why = $script:FaWhy
            $q = Fa-Edges @{ Rows = @('0001', '0002'); Edges = @{ '0001' = 'right=0002'; '0002' = 'left=0001' } }
            if (-not ((Fa-Focus) -in '0001', '0002' -and (Fa-MoveTo '0001' $q) -and (Fa-Step 'a' $s.From))) { $script:FaWhy = "leaving $($s.Name): $why"; return $false }
        }
        $script:FaAt = $s.Parent
    }
    for ($i = $common; $i -lt $there.Count; $i++) {
        $s = $m[$there[$i]]
        if (-not (Fa-MoveTo $s.From)) { $script:FaWhy = "on $($script:FaAt) to $($s.From): $script:FaWhy"; return $false }
        $open = if ($s.Open) { $s.Open } else { "a=$($s.Arrive)" }
        if (-not (Fa-Moves $open)) { $script:FaWhy = "opening $($s.Name): $script:FaWhy"; return $false }
        $script:FaAt = $s.Name
    }
    return $true
}

# The room a copy hosts now, by that copy's log: its number on the server. (Not by the host's name: two matches at once play the same pilots.)
function Fa-RoomOf([string]$HostLog) {
    $m = Select-String -LiteralPath $HostLog -Pattern 'server: room listed as (\w+) on' | Select-Object -Last 1
    if (-not $m) { throw "the host's log has no room on the server's list" }
    $m.Matches[0].Groups[1].Value
}
# The rows of the list of rooms the log has from line $From on: number -> @{ Row; Name (the host's); Ping; Room (its number on the server) }.
function Fa-RoomRows([string[]]$Lines) {
    $rows = @{}
    foreach ($l in $Lines) { if ($l -match "online: list of rooms, row (\d+): '(.*)' '([^']*)'(?: room (\w+))?(.*)$") { $rows[[int]$Matches[1]] = [pscustomobject]@{ Row = [int]$Matches[1]; Name = $Matches[2]; Ping = "$($Matches[3])$($Matches[5])"; Room = "$($Matches[4])" } } }
    $rows
}
# The list of rooms is up, with the highlight on its first row: down to this room. That row, as Fa-RoomRows has it. ($From: the log's lines when the list was asked for)
function Fa-ToRoom([string]$Room, [int]$From, [double]$Seconds = 8) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ($true) {
        $rows = Fa-RoomRows @(Get-Content $script:FaLog | Select-Object -Skip $From)
        $mine = @($rows.Values | Where-Object { $_.Room -eq $Room }) | Select-Object -First 1
        if ($mine) { break }
        if ((Get-Date) -gt $end) { throw "room $Room is not on the list, which has: $(@($rows.Values | Sort-Object Row | ForEach-Object { "$($_.Row) $($_.Name) $($_.Room)" }) -join ', ')" }
        Start-Sleep -Milliseconds 200
    }
    for ($i = 0; $i -lt $mine.Row; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 600 }
    $mine
}
# A PRIVATE room on the server's list whose host has the widest name there can be (24 letters, most of them W) and sends no ping, for the tests
# of the lists of rooms: @{ Id; Name; Headers }. Its pilot's key is kept. Fa-EndRoom takes the room away.
function Fa-WidestRoom([string]$Server, [string]$Rules = '') {
    $kept = "$env:USERPROFILE\ac4_team_online\widest\online_key.txt"
    if (-not (Test-Path $kept)) {
        $r = Invoke-RestMethod -Method Post -Uri "https://$Server/v1/players" -ContentType 'application/json' -TimeoutSec 15 -Body "{`"name`": `"$('W' * 24)`"}"
        New-Item -ItemType Directory -Force (Split-Path $kept) | Out-Null; Set-Content $kept "server=https://$Server`nkey=$($r.key)" -Encoding ascii
    }
    $headers = @{ 'X-Key' = "$(@(Get-Content $kept) -match '^key=' -replace '^key=', '')" }
    $body = @{ port = $FaPair.Port; version = '6'; game = 'acfa'; private = $true; relay = $true; sealed = 2; max_players = 2 }; if ($Rules) { $body.rules = $Rules }
    # (the server lists three rooms of one address at a time, and the tests of both games share this one: 429 until one of another test is gone)
    $end = (Get-Date).AddSeconds(60)
    while ($true) {
        try { $id = (Invoke-RestMethod -Method Post -Uri "https://$Server/v1/matches" -Headers $headers -ContentType 'application/json' -TimeoutSec 15 -Body ($body | ConvertTo-Json)).id; break }
        catch { if ((Get-Date) -gt $end -or -not $_.Exception.Response -or [int]$_.Exception.Response.StatusCode -ne 429) { throw }; Start-Sleep -Seconds 3 }
    }
    $all = Invoke-RestMethod -Uri "https://$Server/v1/matches?game=acfa&version=6&private=1" -Headers $headers -TimeoutSec 15
    @{ Id = $id; Name = "$(@($all | Where-Object { $_.id -eq $id })[0].host_name)"; Headers = $headers; Server = $Server }
}
function Fa-EndRoom($room) { if ($room) { try { $null = Invoke-RestMethod -Method Delete -Uri "https://$($room.Server)/v1/matches/$($room.Id)" -Headers $room.Headers -TimeoutSec 15 } catch { "  the widest name's room was not taken away: $_" } } }
# How that name was drawn, by the log of the copy that shows the list: '' if whole and ending before the ping, else what is wrong.
function Fa-WidestDrawn([string]$log, $room) {
    if (-not $room -or $room.Name.Length -ne 24) { return "no room with a name of 24 letters ('$($room.Name)')" }
    $m = Select-String -LiteralPath $log -Pattern "list of rooms: '(W.*)' is ([\d.]+) wide, drawn ([\d.]+), free before the ping ([\d.]+)" | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] }
    if (-not $m) { return 'the log does not say how it was drawn' }
    if ($m.Groups[1].Value -cne $room.Name) { return "drawn as '$($m.Groups[1].Value)', not '$($room.Name)'" }
    if ([double]$m.Groups[3].Value -le 0 -or [double]$m.Groups[3].Value -gt [double]$m.Groups[4].Value + 0.5) { return $m.Value }
    ''
}
