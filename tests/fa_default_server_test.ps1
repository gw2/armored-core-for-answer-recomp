# The server for everybody: a player who has never named a server gets it on every ONLINE form and in LEADERBOARDS, and one who names or picks another
# keeps that one. Three starts of one copy, through the real menus with the pad, against the real server; nothing is changed on it:
#   1  a new player (no online.txt): LEADERBOARDS, the forms, and START on one without typing anything. Then another server is typed
#      (a name that can never exist, so nobody else's server is asked): the game says that it was not found, and LEADERBOARDS asks it too
#   2  the game started again: that other server is still the player's. SERVER LIST brings the server for everybody back
#   3  an online.txt with an empty server, as versions before this one could leave it: that player gets the server for everybody too
#
#   powershell -File tools\run_tests.ps1 -DefaultServer        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 14
if ($Count) { $Declared; exit 0 }
$central = 'acmp.duckdns.org'; $rx = [regex]::Escape($central); $other = 'other.invalid'   # (.invalid: a name nobody can ever have)
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$dir = Fa-TestFolder 'defserver'; $kept = "$dir\online.txt"
$script:n = 0; $script:fails = 0; $script:from = 0; $script:crashed = $false
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Said { "$(@(Get-Content $script:FaLog | Select-Object -Skip $script:from) -match '\[acfa\] (overlay|online|ranking): ' | Select-Object -Last 3)" }
function Step([string]$Name, [scriptblock]$Do, [string]$Rx, [int]$Seconds = 10) { $script:from = Fa-LogCount; & $Do | Out-Null; $ok = Fa-WaitLog $Rx $Seconds $script:from; Result $Name $ok "wanted '$Rx', the game says: $(Said)" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20) {
    if ($Id -and -not (Fa-FocusTo $Id)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
$online = @('1B6C', '1B6D', '1B71'); $page = @('1B7A', '1B76', '1B77')
# Starts the copy on its folder as it is, and goes to ONLINE's menu, as a player does.
function To-Online {
    $script:p = Fa-LaunchTest -Copy 'defserver' -Pad 1 -KeepData
    Nav-PadConnect
    $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; Start-Sleep -Seconds 6                                                    # "Load game progress?" NO
    Nav-Keys 'right'; Start-Sleep -Milliseconds 400; Nav-Keys 'space'
    if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1
    Go '1B58' $online
}
function Stop-Copy([string]$Keep) { if ($script:p.HasExited -or (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:' -Quiet)) { $script:crashed = $true }; Copy-Item $script:FaLog "$root\work\default_server_$Keep.log"; Fa-StopTests 'defserver'; Start-Sleep -Milliseconds 800 }
# LEADERBOARDS, its first ranking (1 VS 1).
function Open-Board { if (-not (Fa-FocusTo '1B6F')) { throw "LEADERBOARDS could not be reached (highlight on $(Fa-Focus))" }; $f = Fa-LogCount; Nav-Keys 'space'; $null = Fa-WaitLog 'overlay: LEADERBOARDS, row 0' 10 $f; Start-Sleep -Milliseconds 700; Nav-Keys 'space' }
# The form on top closed with B.
function Close-Form { Start-Sleep -Milliseconds 800; for ($i = 0; $i -lt 3 -and (Fa-Overlay) -notmatch '^closed'; $i++) { [void](Fa-OverlayPress 'backspace') }; if ((Fa-Overlay) -notmatch '^closed') { throw "B did not close it ($(Fa-Overlay))" }; Start-Sleep -Milliseconds 1200 }
# A button that brings up a form: the server on it, with nothing typed. Then B.
function Form-Has([string]$Name, [string]$Id, [string]$Kind) { if (-not (Fa-FocusTo $Id)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }; Step $Name { Nav-Keys 'space' } "overlay: $Kind form, row \d col \d, server '$rx'"; Close-Form }
# (the server's answer to a search: rooms, or none)
$answered = "online: searching at \d+ address\(es\) from $rx|online: search: No rooms are listed on the server"
try {
    Nav-PadsStart 1 | Out-Null
    # --- 1: a new player ---
    # (Fa-LaunchTest keeps a folder that has a save: the test save, and the pilot this copy signs in as, kept and not signed up anew each time)
    $seed = "$script:FaSeed\B13EBABEBABEBABE"
    if (-not (Test-Path $seed)) { Fa-LaunchTest -Copy 'defserver' -Pad 1 | Out-Null; Fa-StopTests 'defserver'; Start-Sleep -Milliseconds 800 }   # (it makes the seed)
    Fa-StopTests 'defserver'; Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item $seed "$dir\B13EBABEBABEBABE" -Recurse
    $key = "$env:USERPROFILE\ac4_team_online\1\online_key.txt"; if (Test-Path $key) { Copy-Item $key "$dir\online_key.txt" }
    To-Online
    Result 'start 1: the player has never named a server' (-not (Test-Path $kept)) "online.txt: $(Get-Content $kept -ErrorAction SilentlyContinue)"
    Step 'start 1: LEADERBOARDS opens the ranking of the server for everybody' { Open-Board } "ranking: [1-9]\d* rows given to the game" 20
    Start-Sleep -Seconds 3; Nav-Keys 'backspace'; if (-not (Fa-WaitFocus @('0001') 10)) { throw "B did not ask whether to leave the ranking (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 700; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('1B6F') 15)) { throw "OK did not leave the ranking (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1
    Form-Has 'start 1: RANKED MATCH''s form has it' '1B6C' 'ranked'
    Go '1B6D' $page
    Form-Has 'start 1: CREATE MATCH''s form has it' '1B77' 'host'
    if (-not (Fa-FocusTo '1B76')) { throw "CUSTOM MATCH could not be reached (highlight on $(Fa-Focus))" }
    Step 'start 1: CUSTOM MATCH''s form has it' { Nav-Keys 'space' } "overlay: connect form, row \d col \d, server '$rx'"
    Start-Sleep -Milliseconds 800
    Step 'start 1: START on that form, nothing typed: the server answers' { Nav-Keys 'enter' } $answered 30
    Start-Sleep -Seconds 4
    # (no rooms: the form again; rooms: the game's own page of conditions)
    if ((Fa-Overlay) -match '^connect form') { Close-Form } else { Nav-Keys 'backspace'; if (-not (Fa-WaitFocus $page 15)) { throw "B did not go back to PLAYER MATCH (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1 }
    # (another server, typed on the on-screen keys)
    if (-not (Fa-FocusTo '1B76')) { throw "CUSTOM MATCH could not be reached (highlight on $(Fa-Focus))" }
    Step 'start 1: another server typed there is the one asked, and the form says that its name was not found' { Nav-Keys 'space'; $null = Fa-WaitLog 'overlay: connect form' 10 $script:from; Fa-Form 'connect' $other } "overlay: connect form, row \d col \d, server '$([regex]::Escape($other))', port \d+, error 'The server's name was not found" 30
    Close-Form; Nav-Keys 'backspace'; if (-not (Fa-WaitFocus $online 15)) { throw "B did not go back to ONLINE (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    Step 'start 1: LEADERBOARDS then asks the player''s own server, not the one for everybody' { Open-Board } "ranking: The server's name was not found" 30
    Stop-Copy '1'

    # --- 2: the other server stays the player's ---
    To-Online
    Go '1B6D' $page
    if (-not (Fa-FocusTo '1B76')) { throw "CUSTOM MATCH could not be reached (highlight on $(Fa-Focus))" }
    Step 'start 2: the form has the player''s own server' { Nav-Keys 'space' } "overlay: connect form, row \d col \d, server '$([regex]::Escape($other))'"
    Start-Sleep -Milliseconds 800
    $why = Fa-OverlayTo 's' 'row 1 '; if (-not $why) { $why = Fa-OverlayTo 'd' 'col 2' }; if ($why) { throw $why }
    $script:from = Fa-LogCount; Nav-Keys 'space'; $null = Fa-WaitLog 'overlay: SERVER LIST, row 0' 20 $script:from
    $there = "SERVER LIST, row \d+, .*: '[^']*' '$rx' '\d+ ms'"
    for ($i = 0; $i -lt 50 -and (Fa-Overlay) -notmatch $there; $i++) { if (-not (Fa-OverlayPress 's')) { break } }
    Result 'start 2: SERVER LIST has the server for everybody, with its ping' ((Fa-Overlay) -match $there) (Fa-Overlay)
    Start-Sleep -Milliseconds 500
    Step 'start 2: chosen there, it is on the form' { Nav-Keys 'space' } "overlay: connect form, row \d col \d, server '$rx'"
    Start-Sleep -Milliseconds 800
    Step 'start 2: START: it answers' { Nav-Keys 'enter' } $answered 30
    Stop-Copy '2'

    # --- 3: an empty server in the file ---
    Set-Content $kept "port=5013`nserver=" -Encoding ascii
    To-Online
    Step 'start 3: with an empty server in online.txt LEADERBOARDS opens the ranking of the server for everybody' { Open-Board } "ranking: [1-9]\d* rows given to the game" 20
    Stop-Copy '3'
    Result 'nothing crashed' (-not $script:crashed)
} finally { Fa-StopTests 'defserver'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
