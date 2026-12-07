# Armored Core: For Answer: from a cold start into the first mission (Attack on
# Line Ark), for tests that need gameplay. The pad walks to the mission menu
# (tools\fa_goto.ps1), opens the mission, skips the briefing with START and
# A presses OK on "Accept this mission?". Needs a save in slot 1.
#
#   tools\fa_mission.ps1 [-GameArgs ...]
#
# Prints "in the mission" when the HUD is up (the game logs it), else what
# went wrong. The game is left running.
param([string[]]$GameArgs = @(), [switch]$FromMenu)   # -FromMenu: the game is at the mission menu already
if (-not $FromMenu) {
    Get-Process acfa -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Seconds 1
    Remove-Item "$PSScriptRoot\..\acfa\run.log" -ErrorAction SilentlyContinue
    $r = & "$PSScriptRoot\fa_goto.ps1" -To menu -GameArgs (@('--acfa_log_mouse_menu=true') + $GameArgs)
    if ("$r" -notmatch 'at the mission menu') { "$r"; return }
}
. "$PSScriptRoot\fa_nav.ps1"
$n = Fa-LogCount
$briefing = $false                                    # A on the first mission: its briefing starts
for ($i = 0; $i -lt 4 -and -not $briefing; $i++) {   # (the first press after the pad is plugged in again can be lost)
    Nav-Focus | Out-Null                             # (the game does not go on while another window is in front)
    Nav-Keys 'wait:0.5,space'
    $briefing = Fa-WaitLog 'movie open: .*brf_' 7 $n
}
# (START before the briefing is up opens the mission menu's KEY GUIDE instead: wait for the briefing's movie.)
if (-not $briefing) { Nav-PadDisconnect; "the briefing did not start"; return }
Start-Sleep -Milliseconds 1500
# START skips the briefing's parts; the question is up when the highlight is on its OK (0001).
$asked = $false
for ($i = 0; $i -lt 60 -and -not $asked; $i++) {
    Nav-Focus | Out-Null
    Nav-Keys 'enter,wait:0.6'
    $asked = (Fa-Focus) -eq '0001'
}
if (-not $asked) { Nav-PadDisconnect; "the mission's question did not come up"; return }
Start-Sleep -Seconds 2
$n = Fa-LogCount
Nav-Focus | Out-Null
Nav-Keys 'space'                                     # A on OK of "Accept this mission?" (the pad only: the mouse is left alone)
$started = Fa-WaitLog 'state: dialog 00000000' 40 $n
Nav-PadDisconnect
if (-not $started) { "the mission did not start"; return }
Start-Sleep -Seconds 12
"in the mission"
