# Armored Core: For Answer: starts the game and walks it to a known place with
# the virtual pad, waiting on the game's log lines instead of fixed times.
#
#   tools\fa_goto.ps1 [-To title|menu|system] [-GameArgs ...] [-NoLaunch]
#
#   title   the title menu (NEW GAME / LOAD GAME / MULTIPLAYER)
#   menu    the mission menu, after LOAD GAME of save slot 1 (needs a save)
#   system  the SYSTEM menu, from the mission menu
#   acsis   the ACSIS (garage) menu, from the mission menu
param([ValidateSet('title', 'menu', 'system', 'acsis')][string]$To = 'menu', [string[]]$GameArgs = @(), [switch]$NoLaunch)
. "$PSScriptRoot\fa_nav.ps1"
$log = "$script:Root\acfa\run.log"

# Waits until the log has a line matching $Pattern (after line $From); returns
# the number of lines read so far, or -1 on timeout.
function Wait-Log([string]$Pattern, [int]$Seconds = 60, [int]$From = 0) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) {
        if (Test-Path $log) {
            $lines = @(Get-Content $log -ErrorAction SilentlyContinue)
            for ($i = $From; $i -lt $lines.Count; $i++) { if ($lines[$i] -match $Pattern) { return $lines.Count } }
        }
        if (-not (Nav-Game)) { return -1 }
        Start-Sleep -Milliseconds 300
    }
    return -1
}

if (-not $NoLaunch) {
    Nav-Launch (@('--acfa_log_state=true') + $GameArgs)
    if ((Wait-Log 'movie open: .*opening\.wmv' 90) -lt 0) { "the opening movie did not start"; return }
    # Skip the opening movie (a press too early is not taken, so press until it ends).
    $title = $false
    for ($try = 0; $try -lt 60 -and -not $title; $try++) {
        Start-Sleep -Milliseconds 400
        Nav-Keys 'enter'
        $title = (Wait-Log 'movie open: .*title_nosound' 1) -ge 0
    }
    if (-not $title -and (Wait-Log 'movie open: .*title_nosound' 90) -lt 0) { "the title screen did not come up"; return }
    # PRESS START BUTTON: the title takes a moment to listen, so press until it answers.
    $started = $false
    for ($try = 0; $try -lt 20 -and -not $started; $try++) {
        Start-Sleep -Milliseconds 700
        Nav-Keys 'enter'
        $started = (Wait-Log 'skipping the Xbox Live regulation check' 1) -ge 0
    }
    if (-not $started) { "START did nothing on the title screen"; return }
    Start-Sleep -Seconds 2
}
if ($To -eq 'title') { Nav-PadDisconnect; "at the title menu"; return }
# LOAD GAME, save slot 1, OK on "Load game progress.", OK on "loaded".
# (With a save on the disk the title menu starts on LOAD GAME.) The mission
# menu is there when the highlight is on its first mission (02BC).
function Wait-Focus([string]$Id, [int]$Seconds = 20) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) { if ((Fa-Focus) -eq $Id) { return $true }; Start-Sleep -Milliseconds 300 }
    return $false
}
Nav-Keys 'space,wait:4,space,wait:3,space'
for ($try = 0; $try -lt 8 -and -not (Wait-Focus '02BC' 4); $try++) { Nav-Keys 'space' }
if ((Fa-Focus) -ne '02BC') { Nav-PadDisconnect; "the mission menu did not come up (highlight on $(Fa-Focus))"; return }
Start-Sleep -Seconds 4    # the mission menu ignores input for a moment after it appears
if ($To -eq 'menu') { Nav-PadDisconnect; "at the mission menu"; return }
# The mission menu's side buttons: 02C6 ACSIS, 02C8 SYSTEM.
$side = if ($To -eq 'acsis') { '02C6' } else { '02C8' }
if (-not (Fa-FocusTo '02C6' 'd' 6)) { Nav-PadDisconnect; "could not reach the mission menu's side buttons (highlight on $(Fa-Focus))"; return }
if (-not (Fa-FocusTo $side 's' 4)) { Nav-PadDisconnect; "could not reach $side (highlight on $(Fa-Focus))"; return }
Nav-Keys 'space'
if ($To -eq 'acsis') {
    $ok = Wait-Focus '0384' 25       # ASSEMBLE
    Start-Sleep -Seconds 2
    Nav-PadDisconnect
    if ($ok) { "at the ACSIS menu" } else { "the ACSIS menu did not come up (highlight on $(Fa-Focus))" }
    return
}
$ok = Wait-Focus '2328' 20           # SAVE GAME
Start-Sleep -Seconds 1
Nav-PadDisconnect   # (so the caller can use nav.ps1 itself)
if ($ok) { "at the SYSTEM menu" } else { "the SYSTEM menu did not come up (highlight on $(Fa-Focus))" }
