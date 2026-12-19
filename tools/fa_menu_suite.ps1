# Armored Core: For Answer: the menu test suite. Runs the groups of
# tests\fa_menu_cases.ps1: each group reaches a screen, tries its controls,
# checks what the game reported, and the next group goes on from there. Run it
# between builds; a FAIL names the group and the case.
#
# Every group says how it is played: Input = 'Pad', 'Mouse' or 'Keyboard'. The suite runs the Pad groups
# (the mouse and keyboard ones are turned off for now: they stay in the file and run only when asked for), and
# it refuses to run a step of another input in a group: a mouse or keyboard step in a Pad group is a FAIL of
# that group, and nothing of it is run.
#
#   powershell -File tools\fa_menu_suite.ps1               the Pad groups
#   ... -Mouse | -Keyboard | -All   the Mouse groups, the Keyboard groups, or every group (each copy's own mouse and keyboard, never the real ones)
#   ... -Only video        only the groups / cases whose name matches (a regular expression)
#   ... -New               only the groups marked New = $true in the cases file
#   ... -Short             only the short suite: the cases marked Short (tools\menu_scope.ps1 says which, and when
#                          tools\run_tests.ps1 plays it); without -Short, every case
#   ... -Copies 2          two copies of the game, each with a pad of its own, side by side, take the groups from one queue: whichever
#                          copy is free takes the next group, until none is left (a group's cases stay together and in order)
#   ... -NoBoot            use a game that is already at the mission menu (started by these tools, with its pad)
#   ... -List              print the groups (with their input) and the cases, and stop
#   ... -KeepRunning       leave the game up afterwards
#   ... -CasesFile <file>  the groups of another cases file (tests\fa_menu_read.ps1: the reading pass that measures pages and values)
#
# Every copy the suite starts listens to one virtual pad of its own (tools\pads.ps1, --acfa_test_pad) and to no
# other controller, plays from a copy of the test save in a folder of its own (never the player's saves), writes its
# own log, is muted, and is put on the screen Armored Core 4's window is not on. The Pad groups start at the title
# (acfa_skip_intro) and boot to the mission menu with the pad; the game stays up from group to group, and a
# group's "goto <SCREEN>" walks the menu map (tests\fa_menu_map.ps1) from wherever the last group left it.
#
# The suite reads the game's own report, not the picture: the highlighted control ("[acfa] state: dialog X
# focus ID"), the values ("state: grid / slider / selector / page ..."), and what the mouse code did. Each wait is
# for a log line, with a limit. Results, with each group's time, go to work\fa_menu_suite.txt; the exit code is the
# number of failures.
param([string]$Only = '', [switch]$New, [switch]$NoBoot, [switch]$List, [switch]$KeepRunning,
      [switch]$Mouse, [switch]$Keyboard, [switch]$All, [switch]$Short, [ValidateRange(1, 2)][int]$Copies = 1,
      [int]$Worker = 0, [int]$Workers = 1, [string]$CasesFile = '')
$root = Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot\fa_nav.ps1"
. "$PSScriptRoot\fa_suite_rules.ps1"
. "$PSScriptRoot\menu_scope.ps1"
$out = if ($Worker) { "$root\work\fa_menu_suite_w$Worker.txt" } else { "$root\work\fa_menu_suite.txt" }

$inputs = if ($All) { @('Pad', 'Mouse', 'Keyboard') } else { @(if ($Mouse) { 'Mouse' }; if ($Keyboard) { 'Keyboard' }) }
if (-not $inputs) { $inputs = @('Pad') }
$groups = @(& $(if ($CasesFile) { $CasesFile } else { "$root\tests\fa_menu_cases.ps1" }))
$groups = @(Select-Groups $groups $inputs $Only $New)
if ($Short) { $groups = @(Select-ShortGroups $groups) }
if (-not $groups.Count) { 'no group to run'; return }
if ($List) { foreach ($g in $groups) { "[$($g.Name)] ($($g.Input))$(if (Test-InputRule $g) { '  REFUSED: ' + (Test-InputRule $g) })"; foreach ($c in $g.Cases) { "    $($c.Name)" } }; return }

# --- two copies: two workers, each its own copy and pad, taking the groups from one queue, the results put together ---
if ($Copies -eq 2 -and -not $Worker) {
    # (the mouse and keyboard groups too: each copy has its own mouse and keyboard, --acfa_test_input, 2026-12-17)
    $slots = Nav-PadsStart 2
    $pass = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Workers', '2')
    if ($Only) { $pass += '-Only', "`"$Only`"" }; if ($New) { $pass += '-New' }; if ($Short) { $pass += '-Short' }; if ($KeepRunning) { $pass += '-KeepRunning' }; if ($Mouse) { $pass += '-Mouse' }; if ($Keyboard) { $pass += '-Keyboard' }; if ($All) { $pass += '-All' }
    # (the queue: the groups' numbers in the map's order, one a line; a worker takes the first under a lock, work\fa_menu_queue.lock)
    Set-Content "$root\work\fa_menu_queue.txt" @(0..($groups.Count - 1)) -Encoding ascii
    $w = @(); $seen = @{}
    foreach ($n in 1, 2) {
        Remove-Item "$root\work\fa_menu_suite_w$n.out", "$root\work\fa_menu_suite_w$n.txt" -ErrorAction SilentlyContinue
        $w += Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$root\work\fa_menu_suite_w$n.out" -RedirectStandardError "$root\work\fa_menu_suite_w$n.err" -ArgumentList ($pass + '-Worker', "$n")
        $seen[$n] = 0
    }
    $w | ForEach-Object { $null = $_.Handle }
    # (the workers' lines as they come, each marked with its copy: tools\run_tests.ps1's status window counts the cases from them, live)
    $echo = { foreach ($n in 1, 2) { $l = @(Get-Content "$root\work\fa_menu_suite_w$n.out" -ErrorAction SilentlyContinue); for ($i = $seen[$n]; $i -lt $l.Count; $i++) { if ($l[$i] -match '^\[') { $l[$i] } else { "$($l[$i])  (copy $n)" } }; $seen[$n] = $l.Count } }
    while (@($w | Where-Object { -not $_.HasExited }).Count) { & $echo; Start-Sleep -Seconds 1 }
    & $echo
    $merged = @(); foreach ($n in 1, 2) { $merged += @(Get-Content "$root\work\fa_menu_suite_w$n.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch '^\d+ checks' }) }
    $fails = @($merged | Where-Object { $_ -like 'FAIL*' }).Count
    $checks = @($merged | Where-Object { $_ -match '^(ok|FAIL)' }).Count
    $merged + "$checks checks, $fails failed (two copies)" | Set-Content $out
    "$checks checks, $fails failed (two copies)"   # (only the total: each case was shown as it came)
    # (the two copies the workers started are closed whatever -KeepRunning says: they are the workers' own, not a copy the caller gave;
    # 2026-12-16 one was left running after a run_tests run)
    Fa-StopTests 'a', 'b'
    Nav-PadsStop
    exit $fails
}
# A worker of -Copies 2 takes its groups one at a time from the queue (Next-Group: the number of the next group, -1 when none is left).
$script:queue = if ($Worker -and $Workers -gt 1) { "$root\work\fa_menu_queue.txt" } else { '' }
function Next-Group {
    $end = (Get-Date).AddSeconds(30); $lock = $null
    while (-not $lock -and (Get-Date) -lt $end) { try { $lock = [IO.File]::Open("$root\work\fa_menu_queue.lock", 'OpenOrCreate', 'ReadWrite', 'None') } catch { Start-Sleep -Milliseconds 50 } }
    if (-not $lock) { return -1 }
    try {
        $left = @(Get-Content $script:queue -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\d+$' })
        if (-not $left.Count) { return -1 }
        Set-Content $script:queue @($left | Select-Object -Skip 1) -Encoding ascii
        return [int]$left[0]
    } finally { $lock.Dispose() }
}

function ReadLog {
    try {
        $fs = New-Object IO.FileStream($script:FaLog, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
        $sr = New-Object IO.StreamReader($fs, [Text.Encoding]::UTF8)
        $t = $sr.ReadToEnd(); $sr.Dispose(); $fs.Dispose()
        $a = @($t -split "`n")
        if ($a.Count -and $a[-1] -eq '') { $a = $a[0..($a.Count - 2)] }
        return $a
    } catch { return @() }
}
# The id last reported as highlighted, read from the lines given.
function FocusOf($lines) {
    for ($i = $lines.Count - 1; $i -ge 0; $i--) { if ($lines[$i] -match 'state: dialog [0-9A-F]+ focus ([0-9A-F]+)') { return $Matches[1] } }
    return ''
}

# The overlay's last state line (the ONLINE forms and the on-screen keys, acfa_keyboard.cpp: "overlay: ...").
function Last-Overlay { $m = @(ReadLog | Where-Object { $_ -match '\[acfa\] overlay: ' }) | Select-Object -Last 1; if ($m) { return ($m -replace '^.*\[acfa\] overlay: ', '').TrimEnd() }; return '' }

# Steps, separated by ';' (see the top of tests\fa_menu_cases.ps1 for each one). Every step is checked against
# the group's input first (Test-StepInput): a step of another input is never run.
function Run-Steps([string]$steps, [string]$kind) {
    foreach ($s in ($steps -split ';')) {
        $s = $s.Trim(); if (-not $s) { continue }
        $bad = Test-StepInput $s $kind
        if ($bad) { throw $bad }
        if ($s -like 'pad:*') { Nav-Keys $s.Substring(4); Nav-PadDisconnect; continue }
        # The copy's own keyboard (tools\nav.ps1, Nav-Strokes): "kb:enter,wait:0.5,shift+up,type:abc,lmb"
        if ($s -like 'kb:*') { $said = @(Nav-Strokes $s.Substring(3)); if ($said.Count) { throw "${s}: $($said -join '; ')" }; continue }
        #   kbto:<key>,<id>   the key again and again until <id> is highlighted, each press once the game has answered the last
        if ($s -match '^kbto:(\w+),([0-9A-Fa-f]{4})$') {
            $k = $Matches[1]; $want = $Matches[2].ToUpper()
            for ($i = 0; $i -lt 16 -and (FocusOf (ReadLog)) -ne $want; $i++) {
                $was = FocusOf (ReadLog); Nav-Strokes $k | Out-Null
                $e = (Get-Date).AddMilliseconds(1200); while ((Get-Date) -lt $e -and (FocusOf (ReadLog)) -eq $was) { Start-Sleep -Milliseconds 30 }
                if ((FocusOf (ReadLog)) -eq $was) { Fa-Note RETRY "key '$k' on $was did nothing in 1.2 s: pressed again" }
            }
            if ((FocusOf (ReadLog)) -ne $want) { throw "kbto:${k}: the highlight did not get to $want (it is on $(FocusOf (ReadLog)))" }
            continue
        }
        if ($s -eq 'usekeys') { Fa-UseKeys $true; continue }
        if ($s -eq 'usepad') { Fa-UseKeys $false; continue }
        # "keyson": INPUT DEVICE to KEY + CON by pad and kept with OK, as a player turns the keyboard on; back at the mission menu.
        # Once for each start of the copy: the next keyboard group finds it on.
        if ($s -eq 'keyson') {
            if (-not $script:KeysOn) {
                Fa-UseKeys $false
                Run-Steps "goto KEYBOARD / MOUSE; focus 2410; until right 8 state: page '[^']+' row 0 value KEY \+ CON\s*$; focus 2430; step a=2402; at SYSTEM; wait 500; goto MISSION" $kind
                $script:KeysOn = $true
            }
            continue
        }
        # The port's own overlay (the ONLINE forms, the on-screen keys, the match list: acfa\src\acfa_keyboard.cpp) says its state for
        # tests in an "overlay: ..." line (acfa_log_state). As in Armored Core 4's suite:
        #   padovl:<key>,<regex>   the pad's <key> again and again until the overlay's line matches <regex> (how a player moves in a form)
        #   padkey:<label>         an on-screen key reached with the pad: right along a row, down to the next, until the line says it is selected
        if ($s -match '^padovl:(\w+),(.+)$') {
            $k = $Matches[1]; $want = $Matches[2]
            for ($i = 0; $i -lt 15 -and (Last-Overlay) -notmatch $want; $i++) {
                $was = Last-Overlay; Nav-Keys $k | Out-Null
                $e = (Get-Date).AddMilliseconds(1500); while ((Get-Date) -lt $e -and (Last-Overlay) -eq $was) { Start-Sleep -Milliseconds 30 }
                if ((Last-Overlay) -eq $was) { Fa-Note RETRY "'$k' in the overlay did nothing in 1.5 s: pressed again" }
            }
            Nav-PadDisconnect
            if ((Last-Overlay) -notmatch $want) { throw "padovl:${k}: the overlay did not get to '$want' ($(Last-Overlay))" }
            continue
        }
        if ($s -match '^padkey:(.+)$') {
            $label = $Matches[1]; $want = "key $([regex]::Escape($label)),"
            for ($r = 0; $r -lt 6 -and (Last-Overlay) -cnotmatch $want; $r++) {
                for ($i = 0; $i -lt 12 -and (Last-Overlay) -cnotmatch $want; $i++) {
                    $was = Last-Overlay; Nav-Keys 'd' | Out-Null
                    $e = (Get-Date).AddMilliseconds(1500); while ((Get-Date) -lt $e -and (Last-Overlay) -eq $was) { Start-Sleep -Milliseconds 30 }
                }
                if ((Last-Overlay) -cnotmatch $want) { $was = Last-Overlay; Nav-Keys 's' | Out-Null; $e = (Get-Date).AddMilliseconds(1500); while ((Get-Date) -lt $e -and (Last-Overlay) -eq $was) { Start-Sleep -Milliseconds 30 } }
            }
            Nav-PadDisconnect
            if ((Last-Overlay) -cnotmatch $want) { throw "padkey:${label}: not reached ($(Last-Overlay))" }
            continue
        }
        # "pause <id>": the pad's START until the highlight is <id> (a pause menu's first button). A press right
        # after a test field starts is not always taken, and a second one on an open menu would close it again.
        if ($s -like 'pause *') {
            $want = ($s -split '\s+')[1]
            for ($try = 0; $try -lt 5; $try++) {
                if ((FocusOf (ReadLog)) -eq $want) { break }
                if ($try) { Fa-Note RETRY "START for the pause menu did nothing in 2.5 s: pressed again" }
                Nav-Keys 'enter'; Nav-PadDisconnect
                if (Wait-FocusIs $want 2500) { break }
            }
            continue
        }
        $p = $s -split '\s+'
        $settle = 500
        switch ($p[0]) {
            # --- the pad, by the menu map ---
            'goto' { if (-not (Fa-Goto ($s.Substring(5).Trim()))) { throw "goto $($s.Substring(5).Trim()): $script:FaWhy" }; $settle = 0 }
            'focus' { if (-not (Fa-MoveTo $p[1])) { throw "focus $($p[1]): $script:FaWhy" }; $settle = 0 }
            'press' { if (-not (Fa-MoveTo $p[1])) { throw "press $($p[1]): $script:FaWhy" }; Fa-Step 'a' '' | Out-Null; $settle = 0 }
            'step' { $kv = $p[1] -split '=', 2; if (-not (Fa-Step $kv[0] $(if ($kv.Count -gt 1) { $kv[1] } else { '' }))) { throw "step $($p[1]): highlight on $(Fa-Focus)" }; $settle = 0 }
            'at' { $script:FaAt = $s.Substring(3).Trim(); $settle = 0 }
            'stick' { Fa-PadStick $p[1] ([double]$p[2]) ([double]$p[3]) $(if ($p.Count -gt 4) { [int]$p[4] } else { 300 }); $settle = 0 }
            'trigger' { Fa-PadTrigger $p[1] $(if ($p.Count -gt 2) { [int]$p[2] } else { 300 }); $settle = 0 }
            # "sweep <key> <max> <regex>" (the reading pass): <key> again and again, each press as soon as the game has answered
            # the last, until no new log line matches <regex> for two presses (the end) or a line comes back (it goes round), at
            # most <max> presses. Says what it read: "read: right x7: <line> | <line> ... (stops)".
            'sweep' {
                $key = $p[1]; $max = [int]$p[2]; $rx = ($s -split '\s+', 4)[3]
                $lastOf = { param($from) $l = @(ReadLog); $m = @(if ($l.Count -gt $from) { $l[$from..($l.Count - 1)] | Where-Object { $_ -match $rx } }); if ($m.Count) { ($m[-1] -replace '^.*?\] \[acfa\] ', '').Trim() } else { '' } }
                $vals = @(); $miss = 0; $how = 'stops'; $n = 0
                for ($n = 1; $n -le $max; $n++) {
                    $from = @(ReadLog).Count
                    Nav-Keys (Fa-KeyOf $key)
                    $v = ''; $end = (Get-Date).AddMilliseconds(1500)
                    while (-not $v -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 60; $v = & $lastOf $from }
                    if (-not $v) { $miss++; if ($miss -ge 2) { break }; continue }
                    $miss = 0
                    if ($vals -contains $v) { $vals += $v; $how = 'goes round'; break }
                    $vals += $v
                }
                if ($n -gt $max -and $how -eq 'stops') { $how = "still changing after $max presses" }
                "    read: $key x$([math]::Min($n, $max)): $($vals -join ' | ') ($how)"
                $settle = 0
            }
            # "until <key> <max> <regex>": <key> again and again, each press as soon as the game has answered the last, until a new
            # log line matches <regex> (a value reached: its lowest or highest); a failure if it is not there after <max> presses.
            'until' {
                $key = $p[1]; $max = [int]$p[2]; $rx = ($s -split '\s+', 4)[3]; $hit = $false
                for ($n = 1; $n -le $max -and -not $hit; $n++) {
                    $from = @(ReadLog).Count
                    Nav-Keys (Fa-KeyOf $key)
                    $end = (Get-Date).AddMilliseconds(1200)
                    # (the next press as soon as the game has answered this one with any state line: a slider of 100 steps takes
                    # 100 quick presses, not 100 waits)
                    $answered = $false
                    while (-not $hit -and -not $answered -and (Get-Date) -lt $end) {
                        Start-Sleep -Milliseconds 40; $l = @(ReadLog)
                        if ($l.Count -gt $from) { $new = @($l[$from..($l.Count - 1)]); $hit = [bool]($new -match $rx); $answered = [bool]($new -match '\[acfa\] state:') }
                    }
                    if (-not $hit -and -not $answered) { Fa-Note RETRY "'$key' got no answer in 1.2 s: pressed again (until)" }
                }
                if (-not $hit) { throw "until $key ${max}: no log line matching '$rx'" }
                $settle = 0
            }
            # "restart" (a case that checks something is kept, an option after a restart): the copy is closed and started again
            # with the same pad, on its save folder as it was left, and booted to the mission menu. A planned restart, counted
            # apart from a crash; the run's master script is told the new copy (shared_pid.txt).
            'restart' {
                $script:plannedRestarts++
                $copy = ([IO.Path]::GetFileName((Split-Path $script:FaLog -Parent)) -replace '^acfa_test_', '')
                Fa-StopTests $copy
                # (in its own place of the layout: until 2026-12-18 copy A came back over copy B)
                Fa-LaunchTest -Copy $copy -Pad ([int]$env:NAV_PAD) -KeepData -Spot $(if ($Workers -eq 2 -and $Worker -eq 1) { 'A' } else { 'B' }) | Out-Null
                Fa-UseKeys ($p.Count -gt 1 -and $p[1] -eq 'keys')   # ("restart keys": from PRESS START on with the keys alone)
                $r = Fa-PadBoot
                $rtDir = if ($env:RUN_TESTS_DIR) { $env:RUN_TESTS_DIR } else { "$root\work\run_tests" }
                Set-Content "$rtDir\shared_pid.txt" $env:NAV_PID
                if ($r -ne 'at the mission menu') { throw "the planned restart did not reach the mission menu: $r" }
                $script:FaAt = 'MISSION'; $settle = 0
            }
            'waitlog' { if (-not (Fa-WaitLog ($s.Substring(8).Trim()) 15 $script:CaseFrom)) { throw "no log line matching '$($s.Substring(8).Trim())'" }; $settle = 0 }
            # --- the mouse ---
            'hover' { $xy = $p[1] -split ','; if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-MouseTo ([double]$xy[0]) ([double]$xy[1]) }
            'click' { $xy = $p[1] -split ','; if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-Click ([double]$xy[0]) ([double]$xy[1]) }
            'right' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-RightClick }
            'wheel' { if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-Wheel ([int]$p[1]) }
            'middle' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-MiddleClick }
            'side' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-SideClick 1 }
            'drag' { $a = $p[1] -split ','; $b = $p[2] -split ','; if ($p.Count -gt 3) { $settle = [int]$p[3] }; Fa-Drag ([double]$a[0]) ([double]$a[1]) ([double]$b[0]) ([double]$b[1]) }
            'wait' { $settle = [int]$p[1] }
            default { throw "unknown step '$s'" }
        }
        if ($settle) { Start-Sleep -Milliseconds $settle }
    }
}
# Waits (up to $ms) until the highlight is $id.
function Wait-FocusIs([string]$id, [int]$ms = 6000) {
    $end = (Get-Date).AddMilliseconds($ms)
    while ((Get-Date) -lt $end) { if ((FocusOf (ReadLog)) -eq $id) { return $true }; Start-Sleep -Milliseconds 150 }
    return $false
}

$results = @(); $fails = 0
$script:plannedRestarts = 0
"menu suite: $(if ($Short) { 'Short' } else { 'Full' }) ($($groups.Count) groups, $(@($groups | ForEach-Object { $_.Cases }).Count) cases)"
function Report([string]$group, [string]$case, [string]$why) {
    if ($why) { $script:fails++; $line = "FAIL  [$group] $case : $why" } else { $line = "ok    [$group] $case" }
    $script:results += $line; $line
}

$padRun = -not ($inputs -contains 'Mouse')
$clock = [Diagnostics.Stopwatch]::StartNew()
if ($padRun) {
    # The Pad groups: a copy of their own, with its own pad and a copy of the test save (the player's saves are never used).
    if (-not $NoBoot) {
        if (-not $Worker) { Nav-PadsStart 1 | Out-Null; $Worker = 1 }
        $copy = [char](96 + $Worker)
        try { Fa-LaunchTest -Copy $copy -Pad $Worker -Spot $(if ($Workers -eq 2 -and $Worker -eq 1) { 'A' } else { 'B' }) | Out-Null } catch { Report 'Boot' 'a copy with a pad of its own' "$_" | Out-Null; $results | Set-Content $out; exit 1 }
        $t = [Diagnostics.Stopwatch]::StartNew()
        $r = Fa-PadBoot
        if ($r -ne 'at the mission menu') { Report 'Boot' 'pad: PRESS START, LOAD GAME, the save, OK, OK' $r | Out-Null; Nav-Shot "fa_suite_boot_$copy" | Out-Null; $results | Set-Content $out; if (-not $KeepRunning) { Fa-StopTests $copy }; exit 1 }
        Report 'Boot' "pad: PRESS START, LOAD GAME, the save, OK, OK ($([math]::Round($t.Elapsed.TotalSeconds, 1)) s)" ''
    } elseif (-not $env:NAV_PAD) { throw '-NoBoot: the game must be one these tools started with its own pad (NAV_PID, NAV_LOG, NAV_PAD set)' }
} else {
    # The mouse and keyboard groups (asked for): like the Pad groups, a copy of their own (Fa-LaunchTest: a fresh copy of the test save,
    # its own pad, and its own mouse and keyboard, --acfa_test_input), never the player's saves, the real pointer or real keys. It is
    # booted with the copy's own mouse (tools\fa_mouse_menu.ps1 -NoLaunch).
    if (-not $NoBoot) {
        if (-not $Worker) { Nav-PadsStart 1 | Out-Null; $Worker = 1 }
        $copy = [char](96 + $Worker)
        try { Fa-LaunchTest -Copy $copy -Pad $Worker -Spot $(if ($Workers -eq 2 -and $Worker -eq 1) { 'A' } else { 'B' }) | Out-Null } catch { Report 'Boot' 'a copy with its own pad, mouse and keyboard' "$_" | Out-Null; $results | Set-Content $out; exit 1 }
        $r = & "$PSScriptRoot\fa_mouse_menu.ps1" -To menu -NoLaunch
        . "$PSScriptRoot\fa_nav.ps1"
        if ("$r" -notmatch 'at the mission menu') { Report 'Boot' 'mouse only: movie, PRESS START, LOAD GAME, slot 1, OK, OK' "$r" | Out-Null; $results | Set-Content $out; $results; exit 1 }
        Report 'Boot' 'mouse only: movie, PRESS START, LOAD GAME, slot 1, OK, OK' ''
        $script:FaAt = 'MISSION'
    }
}

# A group marked Fresh (the save and part groups, whose checks are exact values the save holds) starts from the fresh test data: the
# copy is started again on a new copy of the test save and booted to the mission menu, unless nothing has run since it was started, so
# it never sees what an earlier group saved (with the queue, any group can come before it). As in Armored Core 4's suite.
# A keyboard group changes INPUT DEVICE and the keys, which stay while the copy runs: a group of another input after it starts on a fresh
# copy too ($script:KeysOn), and so does any group after one marked NextFresh (it leaves the game changed, or in a mission) or after a
# keyboard group with a failure ($script:dirty).
$script:sinceBoot = $false; $script:KeysOn = $false; $script:dirty = $false
function Start-Fresh {
    $script:KeysOn = $false; $script:dirty = $false; Fa-UseKeys $false
    $copy = ([IO.Path]::GetFileName((Split-Path $script:FaLog -Parent)) -replace '^acfa_test_', '')
    Fa-StopTests $copy
    Fa-LaunchTest -Copy $copy -Pad ([int]$env:NAV_PAD) -Spot $(if ($Workers -eq 2 -and $Worker -eq 1) { 'A' } else { 'B' }) | Out-Null
    $r = if ($padRun) { Fa-PadBoot } else { "$(& "$PSScriptRoot\fa_mouse_menu.ps1" -To menu -NoLaunch)"; . "$PSScriptRoot\fa_nav.ps1" }
    $rtDir = if ($env:RUN_TESTS_DIR) { $env:RUN_TESTS_DIR } else { "$root\work\run_tests" }
    if (Test-Path $rtDir) { Set-Content "$rtDir\shared_pid.txt" $env:NAV_PID }
    $script:FaAt = 'MISSION'
    return ("$r" -match 'at the mission menu')
}

for ($gi = 0; ; $gi++) {
    if ($script:queue) { $k = Next-Group; if ($k -lt 0) { break }; $g = $groups[$k] } else { if ($gi -ge $groups.Count) { break }; $g = $groups[$gi] }
    $gt = [Diagnostics.Stopwatch]::StartNew()
    $refused = Test-InputRule $g
    if ($refused) { Report $g.Name '(input rule)' $refused | Out-Null; continue }
    if (-not (Nav-Game)) { Report $g.Name '(group)' 'the game is not running'; break }
    if ($script:sinceBoot -and ($g.Fresh -or $script:dirty -or ($script:KeysOn -and $g.Input -ne 'Keyboard'))) {
        "    (starting the game again on fresh test data for $($g.Name))"
        if (-not (Start-Fresh)) { Report $g.Name '(enter)' 'the game did not start again on fresh test data'; break }
    }
    $script:sinceBoot = $true; $failsBefore = $script:fails
    if ($g.NextFresh) { $script:dirty = $true }
    if ($g.Enter) {
        $why = ''
        try { Run-Steps $g.Enter $g.Input } catch { $why = "$_" }
        $ew = [Diagnostics.Stopwatch]::StartNew()
        if (-not $why -and $g.EnterFocus -and -not (Wait-FocusIs $g.EnterFocus 15000)) { $why = "highlight on $(FocusOf (ReadLog)), expected $($g.EnterFocus)" }
        if ($why) {
            Report $g.Name '(enter)' $why
            Nav-Shot "fa_suite_enter_$($g.Name -replace '\W', '_')" | Out-Null
            if ($g.Leave) { try { Run-Steps $g.Leave $g.Input } catch {} }
            if ($g.Input -eq 'Keyboard') { $script:dirty = $true }
            continue
        }
        if ($g.EnterFocus -and $ew.Elapsed.TotalSeconds -gt $script:FaSlow) { Fa-Note SLOW "[$($g.Name)] (enter): $([math]::Round($ew.Elapsed.TotalSeconds, 1)) s after the steps until $($g.EnterFocus)" }
        if ($g.Input -ne 'Pad') { Start-Sleep -Milliseconds 800 }
    }
    foreach ($c in $g.Cases) {
        $before = @(ReadLog).Count; $script:CaseFrom = $before
        $why = ''
        try { Run-Steps $c.Steps $g.Input } catch { $why = "$_" }
        Start-Sleep -Milliseconds $(if ($c.Settle) { $c.Settle } elseif ($g.Input -eq 'Pad') { 150 } else { 300 })
        if (-not $why -and -not (Nav-Game)) { $why = 'the game closed' }
        $cw = [Diagnostics.Stopwatch]::StartNew()
        if (-not $why -and $c.Focus) { if (-not (Wait-FocusIs $c.Focus 3000)) { $why = "highlight on $(FocusOf (ReadLog)), expected $($c.Focus)" } }
        if (-not $why -and $c.NotFocus) { $f = FocusOf (ReadLog); if ($f -eq $c.NotFocus) { $why = "highlight went to $f" } }
        # (a log line the case waits for may come a moment after the steps: up to 3 s for each)
        foreach ($rx in @($c.LogRx)) {
            if ($why -or -not $rx) { continue }
            $end = (Get-Date).AddSeconds(3); $hit = $false
            while (-not $hit -and (Get-Date) -lt $end) { $logAll = @(ReadLog); $hit = ($logAll.Count -gt $before) -and (($logAll[$before..($logAll.Count - 1)] -join "`n") -match $rx); if (-not $hit) { Start-Sleep -Milliseconds 150 } }
            if (-not $hit) { $why = "no log line matching '$rx'" }
        }
        if (-not $why -and $cw.Elapsed.TotalSeconds -gt 1) { Fa-Note SLOW "[$($g.Name)] $($c.Name): $([math]::Round($cw.Elapsed.TotalSeconds, 1)) s more than the case allows for" }
        # (Exists / Missing: what a save, load or delete really did: entries of the copy's own save folder, the test save's
        # content folder, e.g. 'GAMEDAT0001' for slot 2; up to 8 s for the game to write it)
        $saveDir = Join-Path (Split-Path $script:FaLog -Parent) 'B13EBABEBABEBABE\465307DA\00000001'
        foreach ($f in @($c.Exists)) { if ($why -or -not $f) { continue }; $end = (Get-Date).AddSeconds(8); while (-not (Test-Path (Join-Path $saveDir $f)) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 250 }; if (-not (Test-Path (Join-Path $saveDir $f))) { $why = "no $f in the save folder" } }
        foreach ($f in @($c.Missing)) { if ($why -or -not $f) { continue }; $end = (Get-Date).AddSeconds(8); while ((Test-Path (Join-Path $saveDir $f)) -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 250 }; if (Test-Path (Join-Path $saveDir $f)) { $why = "$f is still in the save folder" } }
        # (Toml: what the game wrote to the copy's own settings file, e.g. @{ keybind_left_shoulder = '"Z"' })
        if (-not $why -and $c.Toml) {
            $file = @(Get-Content (Join-Path (Split-Path $script:FaLog -Parent) 'acfa.toml') -ErrorAction SilentlyContinue)
            foreach ($k in $c.Toml.Keys) {
                $l = @($file | Where-Object { $_ -match "^\s*$([regex]::Escape($k))\s*=" }) | Select-Object -Last 1
                $have = if ($l) { ($l -replace '^[^=]*=\s*', '').Trim() } else { '(not there)' }
                if ($have -cne [string]$c.Toml[$k]) { $why = "acfa.toml: wanted $k = $($c.Toml[$k]), have $have" }
            }
        }
        $logAll = @(ReadLog)
        $text = if ($logAll.Count -gt $before) { $logAll[$before..($logAll.Count - 1)] -join "`n" } else { '' }
        # (a case's fixed waits hide a game that stands still: the game says so itself, acfa_hooks.cpp "stall: ...")
        foreach ($m in [regex]::Matches($text, 'stall: the game read no controller for (\d+) ms')) { Fa-Note SLOW "[$($g.Name)] $($c.Name): the game stood still for $($m.Groups[1].Value) ms" }
        if ($env:FA_CASE_LOG) { New-Item -ItemType Directory -Force $env:FA_CASE_LOG | Out-Null; Add-Content "$env:FA_CASE_LOG\$($g.Name -replace '\W+', '_').txt" ("=== $($c.Name)`n$text") }   # (what the game said in each case, for writing its check)
        foreach ($rx in @($c.NoLogRx)) { if (-not $why -and $rx -and $text -match $rx) { $why = "a log line matches '$rx'" } }
        if ($text -match 'test input: LOST') { $why = "the test's own input was lost on the way to the game$(if ($why) { " ($why)" })" }
        if (-not $why -and $text -match 'Guest crashed|access violation|assert') { $why = 'crash or assert text in the log' }
        if ($c.Shot -or $why) { Nav-Shot "fa_suite_$(if ($c.Shot) { $c.Shot } else { ($c.Name -replace '\W', '_') })" | Out-Null }
        Report $g.Name $c.Name $why
        if ($c.After) { try { Run-Steps $c.After $g.Input } catch { Report $g.Name "$($c.Name) (afterwards)" "$_" } }
        if ($c.AfterFocus -and -not (Wait-FocusIs $c.AfterFocus 8000)) { Report $g.Name "$($c.Name) (afterwards)" "highlight on $(FocusOf (ReadLog)), expected $($c.AfterFocus)" }
    }
    if ($g.Leave) {
        try { Run-Steps $g.Leave $g.Input } catch { Report $g.Name '(leave)' "$_" }
        if ($g.LeaveFocus -and -not (Wait-FocusIs $g.LeaveFocus 15000)) { Report $g.Name '(leave)' "highlight on $(FocusOf (ReadLog)), expected $($g.LeaveFocus)" }
        if ($g.Input -ne 'Pad') { Start-Sleep -Milliseconds 1500 }
        $script:FaAt = ''
    }
    if ($g.Input -eq 'Keyboard') { Fa-UseKeys $false; if ($script:fails -gt $failsBefore) { $script:dirty = $true } }
    $line = "time  [$($g.Name)] $([math]::Round($gt.Elapsed.TotalSeconds, 1)) s"
    $results += $line; $line
}
$checks = @($results | Where-Object { $_ -match '^(ok|FAIL)' }).Count
if ($script:plannedRestarts) { "planned restarts in the cases: $script:plannedRestarts (not crashes)" }
"" ; "$checks checks, $fails failed, $([math]::Round($clock.Elapsed.TotalMinutes, 1)) min"
$results + "$checks checks, $fails failed, $([math]::Round($clock.Elapsed.TotalMinutes, 1)) min" | Set-Content $out
if (-not $KeepRunning) {
    if ($padRun) { Fa-StopTests ([string][char](96 + [math]::Max(1, $Worker))); if (-not $Workers -or $Workers -eq 1) { Nav-PadsStop } }
    else { Fa-StopTests ([string][char](96 + [math]::Max(1, $Worker))); if (-not $Workers -or $Workers -eq 1) { Nav-PadsStop } }   # (the copy's own test save: nothing of the player's to put back)
}
exit $fails
