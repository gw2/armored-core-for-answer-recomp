# Armored Core: For Answer: a SPLIT-SCREEN match with the mouse from the title to its end and into the next one. One copy with two controllers, whose only
# press in the menus is player 2's START (it is how the game knows who player 2 is); the rest are clicks: MULTIPLAYER, SPLIT-SCREEN, both players' LOAD
# GAME, START, "Begin match?". Player 1's AC is flown with its controller (tools\pad_duel.ps1) until player 2's is destroyed; then MATCH RESULTS' OK,
# and a second match. What happened comes from the game's log. (Each player's own saves are tests\fa_split_test.ps1's.)
# Player 1's save is the test save, player 2's a copy of the person's other one (neither is ever written to).
#
#   powershell -File tools\run_tests.ps1 -Split        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 10
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"; . "$root\tools\fa_mouse_player.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Said([int]$From, [string]$Pattern) { Get-Content $script:FaLog | Select-Object -Skip $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
$dir = Fa-TestFolder 'splitresults'; $one = 'B13EBABEBABEBABE'; $two = 'B13EBABEBABEBABF'
$other = "$env:USERPROFILE\Saved Games\Armored Core For Answer\$one"
# "Load P1 data?" YES, the first save of the list, OK, and the note: all clicks.
function Load-Player([int]$User) {
    Answer '0006' (On '23F0'); Start-Sleep -Seconds 1; $f = Fa-LogCount; Click-For 640 220 (On '0001') 10 'the first save'; Answer '0001'
    $loaded = Fa-WaitLog 'help 0001 Game progress loaded' 15 $f; Answer '0001' -Alone
    [bool]$loaded -and [bool](Said $f "ContentOpen\(user $User, 'GAMEDAT0000'.* -> 0 ")
}
function Begin { $f = Fa-LogCount; Press '1C2A' (On '0006'); Answer '0006'; Fa-MousePark; [bool](Fa-WaitLog 'state: match AP( \S*[1-9]\S*){2}' 60 $f) }
try {
    Nav-PadsStart 2 | Out-Null
    if (-not (Test-Path "$script:FaSeed\$one")) { Fa-LaunchTest -Copy 'splitresults' -Pad 1 | Out-Null; Fa-StopTests 'splitresults' }   # (it makes the test save)
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $dir | Out-Null
    Copy-Item "$script:FaSeed\$one" "$dir\$one" -Recurse; Copy-Item $other "$dir\$two" -Recurse
    Fa-LaunchTest -Copy 'splitresults' -Pad 1 -KeepData -GameArgs @("--acfa_test_pad2=$(Fa-PadSlot 2)", '--acfa_log_users=true') | Out-Null
    if (-not (Fa-MouseTitle -NoLaunch)) { throw 'the title menu did not come up' }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    Click-For 640 508 (On '0006') 20 'MULTIPLAYER'; Answer '0007' (On '1B58')
    Press '1B5A' (On '0002'); Start-Sleep -Seconds 2
    $env:NAV_PAD = '2'; Nav-Keys 'enter'; $env:NAV_PAD = '1'
    Result 'clicks go to SPLIT-SCREEN, and START on the second controller makes it player 2' (Fa-WaitFocus @('0006') 12) "highlight on $(Fa-Focus)"
    Result 'player 1''s save is loaded with clicks' (Load-Player 0) "highlight on $(Fa-Focus)"
    Result 'and player 2''s' (Load-Player 1) "highlight on $(Fa-Focus)"
    if (-not (Fa-WaitFocus @('1C2A') 15)) { throw "no SPLIT-SCREEN menu (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    $not = Not-Pointed '1C2B', '1C2F', '1C2E', '1C2A'
    Result 'SPLIT-SCREEN''s four buttons take the pointer' (-not $not.Count) "not under the pointer: $($not -join ', ')"
    $f = Fa-LogCount; $on = Begin; $fight = Fa-LogCount
    Result 'START and YES with clicks: the match begins with both ACs' $on "$(Said $f 'state: match.*'), highlight on $(Fa-Focus)"; if (-not $on) { throw 'no match' }
    # (this pilot's heavy gun, as in tests\fa_mouse_match_test.ps1; player 2 stands where they are)
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', '1', '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$script:FaLog`"", '-Fire', 'RightShoulder', '-Every', '2.5', '-Boost', '-Alone', '-Near', '22', '-Far', '45'
    $over = Fa-WaitLog 'state: match AP [1-9]\d* (0|-\d+)\s*$' 330 $f
    Result 'player 1 destroys player 2''s AC, which ends the match' ([bool]$over) "$(Said $f 'state: match AP.*')"
    $up = Fa-WaitLog 'has its dialog' 60 $f; $results = Fa-LogCount; $null = Fa-WaitFocus @('0001') 5
    $free = Get-Content $script:FaLog | Select-Object -Skip $fight | Select-String 'state: dialog [0-9A-F]*[1-9A-F][0-9A-F]* focus (?!0006|0001|1C2A)[0-9A-F]*[1-9A-F]' | Select-Object -First 1
    Result 'no menu is taken for open while they fight, and then MATCH RESULTS is' ([bool]$up -and -not $free) "results: $([bool]$up), $free"
    if (-not $up) { throw 'no MATCH RESULTS' }
    Start-Sleep -Seconds 3; Press '0001' (On '1C2A') 45
    Result 'a click on its OK goes back to SPLIT-SCREEN' ((Fa-Focus) -eq '1C2A') "highlight on $(Fa-Focus)"
    Start-Sleep -Seconds 2; $f = Fa-LogCount
    Result 'and clicks begin another match' (Begin) "$(Said $f 'state: match.*'), highlight on $(Fa-Focus)"
    Result 'nothing crashed' ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_split_results_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\fa_split_results.log" -ErrorAction SilentlyContinue; Copy-Item "$script:PadsDir\duel1.log" "$root\work\fa_split_results_pilot.log" -ErrorAction SilentlyContinue; Fa-StopTests 'splitresults'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
