# Armored Core: For Answer: the menu test suite. Boots the game once to the
# mission menu with the mouse alone (which is itself the first test) and runs
# every case in tests\fa_menu_cases.ps1: each group enters a screen, tries its
# controls, checks what the game reported, and leaves again. Run it between
# builds; a FAIL names the group and the case.
#
#   powershell -File tools\fa_menu_suite.ps1               run everything
#   powershell -File tools\fa_menu_suite.ps1 -Only video   only the groups / cases whose name matches (a regular expression)
#   powershell -File tools\fa_menu_suite.ps1 -New          only the groups marked New = $true in the cases file
#   powershell -File tools\fa_menu_suite.ps1 -NoBoot      use a game that is already at the mission menu
#   powershell -File tools\fa_menu_suite.ps1 -List         print the cases and stop
#   powershell -File tools\fa_menu_suite.ps1 -KeepRunning  leave the game up afterwards
#
# The suite reads the game's own report, not the picture: the highlighted
# control ("[acfa] state: dialog X focus ID", --acfa_log_state=true) and what
# the mouse code did ("[acfa] mouse menu: ...", --acfa_log_mouse_menu=true).
# A case may also take a screenshot (work\fa_suite_<name>.png) for a person to
# look at. Results go to work\fa_menu_suite.txt; the exit code is the number
# of failures. What the suite does NOT cover is listed at the end of
# tests\fa_menu_cases.ps1.
param([string]$Only = '', [switch]$New, [switch]$NoBoot, [switch]$List, [switch]$KeepRunning)
$root = Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot\fa_nav.ps1"
$out = "$root\work\fa_menu_suite.txt"

$groups = & "$root\tests\fa_menu_cases.ps1"
# -New: only the groups marked New = $true, the ones written since the whole suite was last run.
if ($New) { $groups = @($groups | Where-Object { $_.New }); if (-not $groups.Count) { 'no group is marked New'; return } }
if ($Only) {
    $groups = @($groups | ForEach-Object {
        $g = $_
        if ($g.Name -match $Only) { $g } else {
            $c = @($g.Cases | Where-Object { $_.Name -match $Only })
            if ($c) { $h = $g.Clone(); $h.Cases = $c; $h }
        }
    })
}
if ($List) { foreach ($g in $groups) { "[$($g.Name)]"; foreach ($c in $g.Cases) { "    $($c.Name)" } }; return }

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

# Steps: "hover x,y [ms]; click x,y [ms]; drag x,y x,y [ms]; right [ms]; middle [ms]; side [ms]; wheel n [ms]; wait ms; pad:<keys>; pause <id>"
# separated by ';' (middle is the game's Y, side the back side button, the game's X).
# Positions are in the menu's 1280x720 space. The number after a mouse step is how long to wait after it (default 500 ms).
function Run-Steps([string]$steps) {
    foreach ($s in ($steps -split ';')) {
        $s = $s.Trim(); if (-not $s) { continue }
        if ($s -like 'pad:*') { Nav-Keys $s.Substring(4); Nav-PadDisconnect; continue }
        # "pause <id>": the pad's START until the highlight is <id> (a pause menu's first button). A press right
        # after a test field starts is not always taken, and a second one on an open menu would close it again.
        if ($s -like 'pause *') {
            $want = ($s -split '\s+')[1]
            for ($try = 0; $try -lt 5; $try++) {
                if ((FocusOf (ReadLog)) -eq $want) { break }
                Nav-Keys 'enter'; Nav-PadDisconnect; Start-Sleep -Milliseconds 2500
            }
            continue
        }
        $p = $s -split '\s+'
        $settle = 500
        switch ($p[0]) {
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
        Start-Sleep -Milliseconds $settle
    }
}
# Waits (up to $ms) until the highlight is $id.
function Wait-FocusIs([string]$id, [int]$ms = 6000) {
    $end = (Get-Date).AddMilliseconds($ms)
    while ((Get-Date) -lt $end) { if ((FocusOf (ReadLog)) -eq $id) { return $true }; Start-Sleep -Milliseconds 200 }
    return $false
}

$results = @(); $fails = 0
function Report([string]$group, [string]$case, [string]$why) {
    if ($why) { $script:fails++; $line = "FAIL  [$group] $case : $why" } else { $line = "ok    [$group] $case" }
    $script:results += $line; $line
}

# PAINT's groups change the player's paint data (PAINT writes it as it is
# left): a copy is kept and put back when the game has been closed.
$paintKept = Fa-PaintBackup
# (DESIGN's group makes and deletes schematics, and DESIGN writes the schematic data as it is left: the same.)
$designKept = Fa-DesignBackup
if (-not $NoBoot) {
    # The mouse-only boot: each step is checked by fa_mouse_menu.ps1 itself.
    $r = & "$PSScriptRoot\fa_mouse_menu.ps1" -To menu
    . "$PSScriptRoot\fa_nav.ps1"
    if ("$r" -notmatch 'at the mission menu') { Report 'Boot' 'mouse only: movie, PRESS START, LOAD GAME, slot 1, OK, OK' "$r" | Out-Null; $results | Set-Content $out; $results; exit 1 }
    Report 'Boot' 'mouse only: movie, PRESS START, LOAD GAME, slot 1, OK, OK' ''
}

foreach ($g in $groups) {
    if (-not (Nav-Game)) { Report $g.Name '(group)' 'the game is not running'; break }
    if ($g.Enter) {
        Run-Steps $g.Enter
        if ($g.EnterFocus -and -not (Wait-FocusIs $g.EnterFocus 15000)) {
            Report $g.Name '(enter)' "highlight on $(FocusOf (ReadLog)), expected $($g.EnterFocus)"
            Nav-Shot "fa_suite_enter_$($g.Name -replace '\W', '_')" | Out-Null
            if ($g.Leave) { Run-Steps $g.Leave }
            continue
        }
        Start-Sleep -Milliseconds 800
    }
    foreach ($c in $g.Cases) {
        $before = @(ReadLog).Count
        $why = ''
        try { Run-Steps $c.Steps } catch { $why = "$_" }
        Start-Sleep -Milliseconds $(if ($c.Settle) { $c.Settle } else { 300 })
        $all = @(ReadLog)
        $fresh = if ($all.Count -gt $before) { $all[$before..($all.Count - 1)] } else { @() }
        $text = $fresh -join "`n"
        if (-not $why -and -not (Nav-Game)) { $why = 'the game closed' }
        if (-not $why -and $c.Focus) { if (-not (Wait-FocusIs $c.Focus 3000)) { $why = "highlight on $(FocusOf (ReadLog)), expected $($c.Focus)" } }
        if (-not $why -and $c.NotFocus) { $f = FocusOf (ReadLog); if ($f -eq $c.NotFocus) { $why = "highlight went to $f" } }
        foreach ($rx in @($c.LogRx)) { if (-not $why -and $rx -and $text -notmatch $rx) { $why = "no log line matching '$rx'" } }
        foreach ($rx in @($c.NoLogRx)) { if (-not $why -and $rx -and $text -match $rx) { $why = "a log line matches '$rx'" } }
        if (-not $why -and $text -match 'Guest crashed|access violation|assert') { $why = 'crash or assert text in the log' }
        if ($c.Shot -or $why) { Nav-Shot "fa_suite_$(if ($c.Shot) { $c.Shot } else { ($c.Name -replace '\W', '_') })" | Out-Null }
        Report $g.Name $c.Name $why
        if ($c.After) { Run-Steps $c.After }
        if ($c.AfterFocus -and -not (Wait-FocusIs $c.AfterFocus 8000)) { Report $g.Name "$($c.Name) (afterwards)" "highlight on $(FocusOf (ReadLog)), expected $($c.AfterFocus)" }
    }
    if ($g.Leave) {
        Run-Steps $g.Leave
        if ($g.LeaveFocus -and -not (Wait-FocusIs $g.LeaveFocus 15000)) { Report $g.Name '(leave)' "highlight on $(FocusOf (ReadLog)), expected $($g.LeaveFocus)" }
        Start-Sleep -Milliseconds 1500
    }
}
"" ; "$($results.Count) checks, $fails failed"
$results + "$($results.Count) checks, $fails failed" | Set-Content $out
if (-not $KeepRunning) {
    Nav-Stop
    Start-Sleep -Seconds 2
    if ($paintKept) { if (Fa-PaintRestore) { "the paint data is as it was before the tests" } else { "the paint data could NOT be put back (the copy is in work\fa_paint_backup)" } }
    if ($designKept) { if (Fa-DesignRestore) { "the schematic data is as it was before the tests" } else { "the schematic data could NOT be put back (the copy is in work\fa_design_backup)" } }
} elseif ($paintKept -or $designKept) { "the game is left running: the paint and schematic data are not put back (the copies are in work\fa_paint_backup and work\fa_design_backup)" }
exit $fails
