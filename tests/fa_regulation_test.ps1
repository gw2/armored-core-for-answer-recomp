# Armored Core: For Answer: regulations 1.30 and 1.40, which a console kept as a save ("Regulations Data v1.40"). One copy, as a player does it:
# tools\fa_regulation.py puts the console's package into the player's folder (the copy's own, never the player's), the game is started, and with the
# pad OPTION > REGULATIONS shows the versions it brings; another version is chosen, SAVE GAME keeps it, the game is started again, and it is still
# that one; then the newest is chosen and the first mission is started with it.
# The package is the player's own copy off their console: X360 decomp\downloads\fa_reg\REGULAT0000 (it is not in the repository; without it: SKIP).
#
#   powershell -File tools\run_tests.ps1 -Regulation        (this file is run by it)
#   ... -Count   prints how many checks it makes, and runs nothing
param([switch]$Count)
$Declared = 9
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
if (-not $env:NAV_PADS_DIR) { $env:NAV_PADS_DIR = "$root\work\pads_regulation" }
. "$root\tools\fa_nav.ps1"
$package = "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_reg\REGULAT0000"
$fails = 0; $checks = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { $script:checks++; if ($ok) { "ok    $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Since([int]$n, [string]$rx) { @(Get-Content $script:FaLog | Select-Object -Skip $n | Where-Object { $_ -match $rx } | ForEach-Object { $_ -replace '^.*?\[acfa\] ', '' }) }
# The version REGULATIONS is on now ("state: selector 23AA value N"), after $Key; '' if it said nothing.
function Version-After([string]$Key) { $n = Fa-LogCount; Nav-Keys (Fa-KeyOf $Key); Start-Sleep -Milliseconds 900; $v = Since $n 'state: (selector|value) 23AA'; "      ${Key}: $($v -join ' | ')" | Write-Host; if ("$v" -match 'selector 23AA value (\d+)') { return [int]$Matches[1] }; return -1 }
# The version on the screen is taken with the OK button under it (B leaves the old one).
function Take-It { for ($i = 0; $i -lt 5 -and (Fa-Focus) -ne '23AB'; $i++) { Nav-Keys (Fa-KeyOf 'down'); Start-Sleep -Milliseconds 800 }; if ((Fa-Focus) -ne '23AB') { throw "OK not reached (highlight on $(Fa-Focus))" }; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('239A') 10)) { throw "OK did not close REGULATIONS (highlight on $(Fa-Focus))" } }
try {
    Nav-PadsStart 1 | Out-Null
    $dir = Fa-TestFolder 'regulation'
    # (without the download, and with nothing downloaded: the player's own save alone)
    Fa-LaunchTest -Copy 'regulation' -Pad 1 -NoRegulations -GameArgs '--acfa_auto_regulations=false' | Out-Null   # (makes the copy's folder, with the test save; closed again at once)
    Fa-StopTests 'regulation'
    $said = "$(& python -I "$root\tools\fa_regulation.py" $package $dir 2>&1)"
    Check 'fa_regulation.py puts the console''s regulation save into the player''s folder' ($said -match "installed '.*1\.40.*REGU\.DAT" -and (Test-Path "$dir\B13EBABEBABEBABE\465307DA\00000001\REGULAT0000\REGU.DAT")) $said
    Fa-LaunchTest -Copy 'regulation' -Pad 1 -KeepData -NoRegulations -GameArgs '--acfa_auto_regulations=false' | Out-Null
    $r = Fa-PadBoot
    Check 'the game starts and loads the save' ($r -eq 'at the mission menu') $r
    Check 'it takes the regulations from that save' (Fa-WaitLog "regulations: the downloaded file in the player's folder" 1 0)
    if (-not (Fa-Goto 'REGULATIONS')) { throw "REGULATIONS: $script:FaWhy" }
    Start-Sleep -Milliseconds 1200
    $seen = @(); for ($i = 0; $i -lt 9; $i++) { $v = Version-After 'right'; if ($seen -contains $v) { break }; $seen += $v }
    $top = ($seen | Measure-Object -Maximum).Maximum
    Check 'REGULATIONS has the versions the save brings (more than the four without it)' ($top -gt 3 -and $seen.Count -eq $top + 1) "versions seen: $($seen -join ', ')"
    # the last but one, kept by a save
    $want = $top - 1
    for ($i = 0; $i -lt 9 -and $v -ne $want; $i++) { $v = Version-After 'right' }
    Check "version $want is chosen" ($v -eq $want) "it is on $v"
    Take-It
    if (-not (Fa-Goto 'SYSTEM') -or -not (Fa-Goto 'REGULATIONS')) { throw "REGULATIONS again: $script:FaWhy" }; Start-Sleep -Milliseconds 1200
    $v = Version-After 'right'; Check "opened again it is still on version $want (right goes on to $top)" ($v -eq $top) "right went to $v"
    if (-not (Fa-Goto 'SAVE GAME')) { throw "SAVE GAME: $script:FaWhy" }
    Start-Sleep -Seconds 1
    $dat = "$dir\B13EBABEBABEBABE\465307DA\00000001\GAMEDAT0000"
    $was = (Get-ChildItem $dat -File -Recurse | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime
    Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 8)) { throw "no question from SAVE GAME (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 700; Nav-Keys 'space'
    $end = (Get-Date).AddSeconds(12); do { Start-Sleep -Milliseconds 300; $now = (Get-ChildItem $dat -File -Recurse | Sort-Object LastWriteTime | Select-Object -Last 1).LastWriteTime } while ($now -le $was -and (Get-Date) -lt $end)
    Check 'SAVE GAME saves over slot 1' ($now -gt $was) "the save is from $now"
    Start-Sleep -Seconds 2
    Copy-Item $script:FaLog "$root\work\fa_regulation_1.log"
    Fa-StopTests 'regulation'
    Fa-LaunchTest -Copy 'regulation' -Pad 1 -KeepData | Out-Null
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw "the second start: $r" }
    if (-not (Fa-Goto 'REGULATIONS')) { throw "REGULATIONS: $script:FaWhy" }
    Start-Sleep -Milliseconds 1200
    $v = Version-After 'right'
    Check "after a restart version $want is still the one in use (right goes on to $top)" ($v -eq $top) "right went to $v"
    Take-It
    if (-not (Fa-Goto 'MISSION')) { throw "MISSION: $script:FaWhy" }
    $n = Fa-LogCount
    if (-not (Fa-MoveTo '02BC')) { throw "the first mission: $script:FaWhy" }
    Nav-Keys 'space'; if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $n)) { throw 'no briefing' }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 2500; Nav-Keys 'space'
    Check 'a mission starts with it' ((Fa-WaitLog 'picture: gameplay' 40 $n) -and (Nav-Game)) "highlight on $(Fa-Focus)"
} catch { "stopped: $_"; Nav-Shot 'fa_regulation_stuck' | Out-Null } finally {
    Copy-Item $script:FaLog "$root\work\fa_regulation_2.log" -ErrorAction SilentlyContinue
    Fa-StopTests 'regulation'; Nav-PadsStop
}
"$checks checks, $fails failed"
if ($checks -ne $Declared) { "this run made $checks checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
