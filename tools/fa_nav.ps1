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
$script:FaLog = "$script:Root\acfa\run.log"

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
function Fa-WaitLog([string]$Pattern, [int]$Seconds = 30) {
    $end = (Get-Date).AddSeconds($Seconds)
    $from = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue).Count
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
