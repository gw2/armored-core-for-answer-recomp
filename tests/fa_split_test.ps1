# Armored Core: For Answer: SPLIT-SCREEN with two controllers, each player with saves of their own. One copy, as two players do it:
#   Player 2 first plays alone: START on the second controller at PRESS START makes them the player, with their own saves. In DESIGN their AC becomes a
#   schematic, PAINT makes their paint data, OPTION gives the AC another name and SAVE GAME keeps it: all of it in player 2's folder, nothing in player 1's.
#   Then both: the game is started again with the first controller, MULTIPLAYER > SPLIT-SCREEN, the second one joins, each loads their own save (player 2's
#   row with a click of the mouse), player 2 loads their schematic in DESIGN, SYSTEM shows each player's own AC, and the match starts with both ACs.
# Player 1's save is the test save, player 2's a copy of the person's other one, so that the two can be told apart (neither is ever written to).
# What happened comes from the game's log and the two save folders.
#
#   powershell -File tools\run_tests.ps1 -Split        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 16
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Lines([int]$From) { @(Get-Content $script:FaLog | Select-Object -Skip $From) }
function Said([int]$From, [string]$Pattern) { Lines $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
function By([int]$Player) { $env:NAV_PAD = "$Player" }   # (whose controller presses from here on)
function Expect([string[]]$Ids, [string]$What, [int]$Seconds = 12) { if (-not (Fa-WaitFocus $Ids $Seconds)) { throw "${What}: the highlight is on $(Fa-Focus), not on $Ids" }; Start-Sleep -Milliseconds 600 }
function Files([string]$Of) { @(Get-ChildItem "$dir\$Of\465307DA" -File -Recurse | Where-Object FullName -notmatch 'REGULAT0000' | Sort-Object FullName | ForEach-Object { "$($_.FullName.Substring($dir.Length)) $((Get-FileHash $_.FullName).Hash)" }) }
function Changed($Was, $Is) { @(Compare-Object $Was $Is | ForEach-Object { ($_.InputObject -split ' ')[0] } | Sort-Object -Unique) }
function Wait-Changed($Was, [string]$Of, [string]$What) { $e = (Get-Date).AddSeconds(10); do { Start-Sleep -Milliseconds 400; $c = @(Changed $Was (Files $Of) | Where-Object { $_ -match $What }) } while (-not $c.Count -and (Get-Date) -lt $e); $c.Count -gt 0 }
$acLine = "state: AC '(.*)'"
$dir = Fa-TestFolder 'split'; $one = 'B13EBABEBABEBABE'; $two = 'B13EBABEBABEBABF'
$other = "$env:USERPROFILE\Saved Games\Armored Core For Answer\$one"
function Launch { By 1; Fa-LaunchTest -Copy 'split' -Pad 1 -KeepData -GameArgs @("--acfa_test_pad2=$(Fa-PadSlot 2)", '--acfa_log_users=true') | Out-Null }
# A save list's first row, its question and "loaded": the list is up.
function Load-Row([scriptblock]$Pick) { & $Pick; Expect '0001' 'the question of the save list'; $f = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'help 0001 Game progress loaded' 12 $f)) { throw "the save was not loaded (highlight on $(Fa-Focus))" }; Start-Sleep -Milliseconds 700; Nav-Keys 'space' }
# SPLIT-SCREEN's DESIGN or SYSTEM for one of the players
function Open-For([string]$Row, [int]$Player) {
    if (-not (Fa-FocusTo $Row)) { throw "SPLIT-SCREEN: $Row was not reached (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; Expect '1C34', '1C35' 'whose'
    if (-not (Fa-FocusTo "1C3$(3 + $Player)")) { throw "PLAYER 0$Player was not reached (highlight on $(Fa-Focus))" }
    By $Player; Start-Sleep -Milliseconds 600; Nav-Keys 'space'   # (each player's row and page listen to that player's controller)
}
function AC-Of([int]$Player) {   # (the name SPLIT-SCREEN's SYSTEM shows for the player's AC)
    $f = Fa-LogCount; Open-For '1C2E' $Player; if (-not (Fa-WaitLog $acLine 10 $f)) { throw "SYSTEM for PLAYER 0$Player says no AC" }
    Start-Sleep -Milliseconds 700
    for ($k = 0; $k -lt 4 -and (Fa-Focus) -ne '1C2E'; $k++) { Nav-Keys 'backspace'; $null = Fa-WaitFocus @('1C2E') 3 }
    By 1
    (Said $f $acLine).Groups[1].Value
}
try {
    Nav-PadsStart 2 | Out-Null
    if (-not (Test-Path "$script:FaSeed\$one")) { Fa-LaunchTest -Copy 'split' -Pad 1 | Out-Null; Fa-StopTests 'split' }   # (the first test in this folder: it makes the test save)
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item "$script:FaSeed\$one" "$dir\$one" -Recurse; Copy-Item $other "$dir\$two" -Recurse
    Remove-Item "$dir\$two\465307DA\00000001\REGULAT0000", "$dir\$two\465307DA\Headers\00000001\REGULAT0000.header" -Recurse -Force -ErrorAction SilentlyContinue   # (nor the regulations: the game puts them there)
    Remove-Item "$dir\$two\465307DA\00000001\PAINT0000", "$dir\$two\465307DA\Headers\00000001\PAINT0000.header" -Recurse -Force -ErrorAction SilentlyContinue   # (player 2 has no paint data yet)
    $p1 = Files $one

    # --- player 2 alone ---
    Launch; By 2
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw "with the second controller: $r" }
    $log = Lines 0
    $bad = @($log -match 'ContentOpen\(user 0')[0]
    Result 'START on the second controller: the player is player 2, with their own saves' ([bool]($log -match "ContentOpen\(user 1, 'GAMEDAT0000'.* -> 0 ") -and -not $bad) "$bad"
    $f = Fa-LogCount; if (-not (Fa-Goto 'SYSTEM') -or -not (Fa-WaitLog "state: AC '" 8 $f)) { throw "SYSTEM: $script:FaWhy" }; $ac = (Said $f $acLine).Groups[1].Value
    if (-not (Fa-Goto 'DESIGN')) { throw "DESIGN: $script:FaWhy" }; Start-Sleep -Seconds 1
    $was = Files $two; $f = Fa-LogCount
    for ($k = 0; $k -lt 9 -and "$(Said $f 'design folder tab (\d)')" -ne 'design folder tab 2'; $k++) { Nav-Keys 'd'; Start-Sleep -Milliseconds 700 }
    Nav-Keys 'space'; Start-Sleep -Seconds 3
    if (-not (Fa-Goto 'ACSIS')) { throw "out of DESIGN: $script:FaWhy" }
    Result 'a schematic player 2 makes in DESIGN is in their folder' (Wait-Changed $was $two 'ASSMBLY0000') "changed: $(Changed $was (Files $two))"
    $was = Files $two
    if (-not (Fa-Goto 'PAINT')) { throw "PAINT: $script:FaWhy" }
    Result 'PAINT makes player 2''s paint data in their folder' (Wait-Changed $was $two 'PAINT0000\\PAINT.DAT') "changed: $(Changed $was (Files $two))"
    Start-Sleep -Seconds 2   # (the data is made right after the page is up: it takes no press until then)
    if (-not (Fa-Goto 'OPTION') -or -not (Fa-FocusTo '2397')) { throw "AC NAME ENTRY: $script:FaWhy (highlight on $(Fa-Focus))" }
    $f = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'overlay: keyboard, key' 8 $f)) { throw 'AC NAME ENTRY opened no keyboard' }; Start-Sleep -Milliseconds 700
    foreach ($k in 'z', 'OK') { $why = Fa-OverlayKey $k; if ($why) { throw $why }; [void](Fa-OverlayPress 'space') }
    Start-Sleep -Seconds 1; $f = Fa-LogCount
    if (-not (Fa-Goto 'SYSTEM') -or -not (Fa-WaitLog "state: AC '" 8 $f)) { throw "SYSTEM: $script:FaWhy" }; $named = (Said $f $acLine).Groups[1].Value
    if (-not (Fa-Goto 'SAVE GAME')) { throw "SAVE GAME: $script:FaWhy" }; Start-Sleep -Seconds 1
    $was = Files $two; Nav-Keys 'space'; Expect '0001' 'SAVE GAME''s question'; Nav-Keys 'space'
    Result 'SAVE GAME saves in player 2''s folder' (Wait-Changed $was $two 'GAMEDAT0000') "changed: $(Changed $was (Files $two))"
    Result 'and player 1''s folder is as it was' (-not (Changed $p1 (Files $one)).Count) "changed: $(Changed $p1 (Files $one))"
    Copy-Item $script:FaLog "$root\work\fa_split_1.log"; Start-Sleep -Seconds 2; Fa-StopTests 'split'

    # --- both ---
    Launch; $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
    Expect '01F4', '01F5', '01F6' 'the title menu' 20
    if (-not (Fa-MoveTo '01F6' (Fa-Edges @{ Rows = @('01F4', '01F5', '01F6') }))) { throw "MULTIPLAYER: $script:FaWhy" }
    Nav-Keys 'space'; Expect '0006', '0007' 'the question on the way to MULTIPLAYER'
    if (-not (Fa-FocusTo '0007' 'd')) { throw 'NO was not reached' }; Nav-Keys 'space'; Expect '1B58', '1B59', '1B5A' 'MULTIPLAYER'
    if (-not (Fa-MoveTo '1B5A' (Fa-Edges @{ Rows = @('1B58', '1B59', '1B5A') }))) { throw "SPLIT-SCREEN: $script:FaWhy" }
    $f = Fa-LogCount; Nav-Keys 'space'; Start-Sleep -Seconds 4; By 2; Nav-Keys 'enter'; By 1
    Expect '0006', '0007' 'the question for player 1''s data'
    Start-Sleep -Milliseconds 700; if (-not (Fa-FocusTo '0006' 'a')) { throw 'YES was not reached' }
    $f = Fa-LogCount; Nav-Keys 'space'; Expect '23F0' 'player 1''s saves'
    Load-Row { Nav-Keys 'space' }
    Result 'player 1''s LOAD GAME reads player 1''s saves only' ([bool](Said $f "ContentOpen\(user 0, 'GAMEDAT0000'.* -> 0 ") -and -not (Said $f 'ContentOpen\(user 1')) "$(Said $f 'ContentOpen.*')"
    Expect '0006', '0007' 'the question for player 2''s data'
    Start-Sleep -Milliseconds 700; By 2; if (-not (Fa-FocusTo '0006' 'a')) { throw 'YES was not reached by player 2' }
    $f = Fa-LogCount; Nav-Keys 'space'
    Result 'player 2''s saves come up at once, with no question about a storage device' ((Fa-WaitFocus @('23F0') 12) -and [bool](Said $f "player 2's storage device is chosen")) "highlight on $(Fa-Focus)"
    if ((Fa-Focus) -ne '23F0') { Nav-Keys 'space'; Expect '23F0' 'player 2''s saves' }
    Load-Row { Fa-MouseTo 640 330; Start-Sleep -Milliseconds 700; Fa-Click 640 220 }
    Result 'a click on player 2''s row loads their save, from their saves only' ([bool](Said $f "ContentOpen\(user 1, 'GAMEDAT0000'.* -> 0 ") -and -not (Said $f 'ContentOpen\(user 0')) "$(Said $f 'ContentOpen.*')"
    Fa-MousePark; By 1; Expect '1C2A' 'SPLIT-SCREEN'
    $acs = @((AC-Of 1), (AC-Of 2))
    Result 'SYSTEM shows each player their own AC, player 2''s with the name they saved' ($acs[1] -ceq $named -and $named -cne $ac -and $acs[0] -cne $named) "player 1 '$($acs[0])', player 2 '$($acs[1])', saved '$named', before '$ac'"
    $f = Fa-LogCount; Open-For '1C2B' 2; Expect '1388' 'DESIGN for PLAYER 02'
    Result 'DESIGN for PLAYER 02 reads player 2''s schematics only' ([bool](Said $f "ContentOpen\(user 1, 'ASSMBLY0000'.* -> 0 ") -and -not (Said $f 'ContentOpen\(user 0')) "$(Said $f 'ContentOpen.*')"
    # their own folder tab (2) has the schematic made above, first in the list: the AC as it was before the new name
    $f = Fa-LogCount
    for ($k = 0; $k -lt 9 -and "$(Said $f 'design folder tab (\d)')" -ne 'design folder tab 2'; $k++) { Nav-Keys 'd'; Start-Sleep -Milliseconds 700 }
    for ($k = 0; $k -lt 4 -and (Fa-Focus) -eq '1388'; $k++) { Nav-Keys 'space'; Start-Sleep -Milliseconds 1500 }
    for ($k = 0; $k -lt 4 -and (Fa-Focus) -in '1389', '0001'; $k++) { Nav-Keys 'space'; Start-Sleep -Milliseconds 1500 }
    for ($k = 0; $k -lt 5 -and (Fa-Focus) -ne '1C2B'; $k++) { Nav-Keys 'backspace'; $null = Fa-WaitFocus @('1C2B') 3 }
    By 1
    if ((Fa-Focus) -ne '1C2B') { throw "out of DESIGN: the highlight is on $(Fa-Focus)" }
    $is = AC-Of 2
    Result 'the schematic player 2 made is loaded: SYSTEM shows its AC for them' ($is -ceq $ac) "'$is', the schematic is of '$ac'"
    $one1 = AC-Of 1; Result 'and player 1 has the AC they had' ($one1 -ceq $acs[0]) "'$one1', before '$($acs[0])'"
    if (-not (Fa-FocusTo '1C2A' 'w')) { throw 'START was not reached' }
    $f = Fa-LogCount; Nav-Keys 'space'; Expect '0006', '0007' 'Begin match?'; if (-not (Fa-FocusTo '0006' 'a')) { throw 'YES was not reached' }; Nav-Keys 'space'
    Result 'the match begins with both ACs' (Fa-WaitLog 'state: match AP( \S*[1-9]\S*){2}' 60 $f) "$(Said $f 'state: match.*'), highlight on $(Fa-Focus)"
    $regu = @($one, $two | ForEach-Object { "$((Get-FileHash "$dir\$_\465307DA\00000001\REGULAT0000\REGU.DAT" -Algorithm MD5 -ErrorAction SilentlyContinue).Hash)" })
    Result 'both players have the downloaded regulations in saves of their own' (-not @($regu -ne '3A5D39B14131F217BD0DF107C942D7DD').Count) "REGU.DAT: $($regu -join ', ')"
    Result 'nobody''s save changed but by the player who saved' (-not (Changed $p1 (Files $one)).Count) "changed: $(Changed $p1 (Files $one))"
    Result 'nothing crashed' ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_split_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\fa_split.log" -ErrorAction SilentlyContinue; Fa-StopTests 'split'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
