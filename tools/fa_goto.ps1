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
$env:NAV_GAME = 'acfa'
. "$PSScriptRoot\nav.ps1"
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
    Nav-Launch $GameArgs
    if ((Wait-Log 'movie open: .*opening\.wmv' 90) -lt 0) { "the opening movie did not start"; return }
    # Skip the opening movie (a press too early is not taken, so press until it ends).
    $title = $false
    for ($try = 0; $try -lt 12 -and -not $title; $try++) {
        Start-Sleep -Seconds 2
        Nav-Keys 'enter'
        $title = (Wait-Log 'movie open: .*title_nosound' 3) -ge 0
    }
    if (-not $title -and (Wait-Log 'movie open: .*title_nosound' 90) -lt 0) { "the title screen did not come up"; return }
    # PRESS START BUTTON: the title takes a moment to listen, so press until it answers.
    $started = $false
    for ($try = 0; $try -lt 6 -and -not $started; $try++) {
        Start-Sleep -Seconds 2
        Nav-Keys 'enter'
        $started = (Wait-Log 'skipping the Xbox Live regulation check' 4) -ge 0
    }
    if (-not $started) { "START did nothing on the title screen"; return }
    Start-Sleep -Seconds 2
}
if ($To -eq 'title') { Nav-PadDisconnect; "at the title menu"; return }
# LOAD GAME, save slot 1, OK on "Load game progress.", OK on "loaded".
# (With a save on the disk the title menu starts on LOAD GAME.)
Nav-Keys 'space,wait:4,space,wait:3,space,wait:8,space,wait:10'
if ($To -eq 'menu') { Nav-PadDisconnect; "at the mission menu (if the save loaded)"; return }
if ($To -eq 'acsis') { Nav-Keys 'wait:3,d,wait:1.5,space,wait:12'; Nav-PadDisconnect; "at the ACSIS menu (if the save loaded)"; return }
Nav-Keys 'd,wait:0.5,s,wait:0.5,space,wait:3'
Nav-PadDisconnect   # (so the caller can use nav.ps1 itself)
"at the SYSTEM menu (if the save loaded)"
