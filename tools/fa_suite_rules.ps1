# The menu suite's rules about input (dot-sourced by tools\fa_menu_suite.ps1, and tested on their own by
# tests\fa_suite_selftest.ps1, which needs no game).
#
# Every group of tests\fa_menu_cases.ps1 has Input = 'Pad', 'Mouse' or 'Keyboard'. A step belongs to one input:
#   Pad       pad:<keys> (the pad's buttons, never "kb:"), padovl:, padkey: (the overlay), pause, goto, focus, press, step, at, stick, trigger, sweep, until, restart, relaunched
#   Mouse     hover, click, right, wheel, middle, side, drag, forward (the forward side button), turn x,y (the mouse moved on by so many
#             pixels, where it turns something), with shift|ctrl|alt wheel n | turn x,y (the same with that key held)
#   Keyboard  kb:<keys> (key presses on the copy's own keyboard), pad:...kb:... (one inside a pad step), kbto:<key>,<id> (a key until <id>
#             is highlighted), keyson (INPUT DEVICE to KEY + CON), usekeys / usepad (what goto, focus, press, step, until press from
#             then on: the keys or the pad), restart keys (booted with the keys alone), look (the mouse moved on, for MOUSE LOOK, which is on with the keyboard only)
#   any       wait, waitlog
# A Pad group may hold pad steps only. A Mouse group may hold mouse and pad steps (its test field's pause menu is
# opened with the pad's START), never keyboard ones. A Keyboard group may hold keyboard and pad steps, never mouse ones.

$script:MouseSteps = @('hover', 'click', 'right', 'wheel', 'middle', 'side', 'drag', 'forward', 'turn', 'with')
$script:PadSteps = @('pause', 'goto', 'focus', 'press', 'step', 'at', 'stick', 'trigger', 'sweep', 'until', 'restart', 'relaunched')
$script:KeyboardSteps = @('keyson', 'usekeys', 'usepad', 'look')
$script:AnySteps = @('wait', 'waitlog')
$script:KnownInputs = @('Pad', 'Mouse', 'Keyboard')

# The input a step belongs to: Pad, Mouse, Keyboard, Any, or '' for a step the suite does not know.
function Get-StepInput([string]$Step) {
    $s = $Step.Trim()
    if (-not $s) { return 'Any' }
    if ($s -match '^kb(to)?:' -or $s -match '^restart\s+keys$') { return 'Keyboard' }
    if ($s -match '^pad(ovl|key):') { return 'Pad' }   # (the overlay's steps: padovl:<key>,<regex> and padkey:<label>, the pad's)
    if ($s -match '^pad:') { if ($s -match '(^|,)\s*kb:') { return 'Keyboard' } else { return 'Pad' } }
    $w = ($s -split '\s+')[0]
    if ($script:MouseSteps -contains $w) { return 'Mouse' }
    if ($script:PadSteps -contains $w) { return 'Pad' }
    if ($script:KeyboardSteps -contains $w) { return 'Keyboard' }
    if ($script:AnySteps -contains $w) { return 'Any' }
    return ''
}
# Why a step may not run in a group of input $Kind ('' if it may).
function Test-StepInput([string]$Step, [string]$Kind) {
    $is = Get-StepInput $Step
    if (-not $is) { return "unknown step '$($Step.Trim())'" }
    if ($is -eq 'Any' -or $is -eq $Kind) { return '' }
    if ($is -eq 'Pad' -and $Kind -in @('Mouse', 'Keyboard')) { return '' }
    return "a $($is.ToLower()) step in a $Kind group: '$($Step.Trim())'"
}
# Why a whole group is refused ('' if it may run): no input, an input not known, or a step of another input.
function Test-InputRule($Group) {
    if (-not $Group.Input) { return 'the group has no Input (Pad, Mouse or Keyboard)' }
    if ($script:KnownInputs -notcontains $Group.Input) { return "the group's Input '$($Group.Input)' is not Pad, Mouse or Keyboard" }
    $all = @($Group.Enter, $Group.Leave) + @($Group.Cases | ForEach-Object { $_.Steps; $_.After })
    foreach ($steps in $all) {
        if (-not $steps) { continue }
        foreach ($s in ($steps -split ';')) { $why = Test-StepInput $s $Group.Input; if ($why) { return $why } }
    }
    return ''
}
# The groups to run: those of the inputs asked for (a group with no or an unknown Input is kept, so that it is
# reported as refused), then -Only and -New as before.
function Select-Groups($Groups, [string[]]$Inputs, [string]$Only = '', [bool]$New = $false) {
    $g = @($Groups | Where-Object { $Inputs -contains $_.Input -or $script:KnownInputs -notcontains $_.Input })
    if ($New) { $g = @($g | Where-Object { $_.New }) }
    if ($Only) {
        $g = @($g | ForEach-Object {
            $x = $_
            if ($x.Name -match $Only) { $x } else {
                $c = @($x.Cases | Where-Object { $_.Name -match $Only })
                if ($c) { $h = $x.Clone(); $h.Cases = $c; $h }
            }
        })
    }
    return $g
}
