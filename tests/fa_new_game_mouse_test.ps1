# Armored Core: For Answer: a NEW GAME with the mouse alone, from the title to the first mission won (only the mission itself is flown with the pad): the
# game settings and the control options it asks for, the training (left with the mouse's forward side button and its PAUSE), a name typed with clicks, a
# client, past the movie to the mission menu; the first mission's briefing and question, its report (it has no button: a click closes it) and
# ACCEPT; then the game saved, loaded and deleted for real. What happened comes from the game's log (acfa_log_state) and its save folder.
#
#   powershell -File tools\run_tests.ps1 -NewGame        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 14
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"; . "$root\tools\fa_mouse_player.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
# What the log says since line $From: the last match of $Pattern, or nothing.
function Said([int]$From, [string]$Pattern) { Get-Content $script:FaLog | Select-Object -Skip $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
# The pilot's saves by that name (it is at 0x7B0C of a save, two bytes a letter).
function Named { @(Get-ChildItem "$(Fa-TestFolder 'newmouse')\B13EBABEBABEBABE" -Recurse -Filter 'APGD.DAT' | Where-Object { [Text.Encoding]::BigEndianUnicode.GetString([IO.File]::ReadAllBytes($_.FullName), 0x7B0C, 2 * $name.Length + 2) -ceq "$name$([char]0)" }) }
function Wait-Named([int]$Want) { $e = (Get-Date).AddSeconds(10); while (@(Named).Count -ne $Want -and (Get-Date) -lt $e) { Start-Sleep -Milliseconds 400 }; @(Named).Count -eq $Want }
$purge = 'state: value 2336 (\S+)'; $name = 'mouse7'
try {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'newmouse' -Pad 1 | Out-Null
    if (-not (Fa-MouseTitle -NoLaunch)) { throw 'the title menu did not come up' }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    # --- the settings a new game asks for ---
    Click-For 640 440 (On '0001') 20 'NEW GAME'; Answer '0001' (On '2332') -Alone
    $p = Middle '233D'; $script:from = Fa-LogCount; Fa-Click 764 $p[1]; $set = Fa-WaitLog 'state: slider \w+ value (49|50|51)\b' 3 $script:from
    Result 'a click on NEW GAME asks for the game settings, and a click on MUSIC''s slider sets it' ([bool]$set) "$(Said $script:from 'state: slider.*')"
    Press '2339' (On '2333')
    $p = Middle '2336'; Click-For 549 $p[1] $purge 5 'AUTO PURGE''s right arrow'; $p1 = "$((Said $script:from $purge).Groups[1].Value)"
    Result 'then for the control options, and AUTO PURGE''s arrow changes it' ($p1 -in 'ON', 'OFF') "it is '$p1'"
    Press '23B4' 'press 23B4'
    Result 'a click on OK, and the training begins' (Fa-WaitLog 'state: mission begins' 60 $script:from)
    # --- the training, the name, the client ---
    for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '2713'; $i++) { Start-Sleep -Seconds 3; Fa-SideClick 2; $null = Fa-WaitFocus @('2713') 2 }
    $paused = (Fa-Focus) -eq '2713'; Start-Sleep -Milliseconds 700; Click-For 640 407 'press 2710' 5 'PAUSE''s last button'; Answer '0001' -Alone
    $null = Fa-WaitLog 'overlay: keyboard, key' 20 $script:from
    Result 'the forward side button brings up PAUSE, a click leaves the training, and the pilot''s name is asked for' ($paused -and (Fa-Overlay) -match '^keyboard, key') "PAUSE: $paused, highlight on $(Fa-Focus), $(Fa-Overlay)"
    Type-Name $name
    Result 'the name is typed with clicks, and OK takes it' (Fa-WaitLog (On '0001') 15 $script:from) "highlight on $(Fa-Focus)"
    Answer '0001' (On '02D0') -Alone
    $not = Not-Pointed '02D1', '02D2', '02D0'; Press '02D0' (On '0001'); $f = Fa-LogCount; Answer '0001'
    Click-Past '02BC' 90
    Result 'the clients take the pointer; a click on one, on OK and on the movie, and the mission menu is there' (-not $not.Count -and [bool](Said $f 'movie open: ')) "not under the pointer: $($not -join ', ')"
    # --- the choice made at the start is the game's (OPTION, CONTROL OPTIONS) ---
    Press '02C6' (On '0384'); Start-Sleep -Seconds 1; Click-For 200 462 (On '2396') 15 'OPTION'; Click-For 200 295 (On '2333') 15 'CONTROL OPTIONS'; Start-Sleep -Seconds 1
    Click-For 791 378 $purge 5 'AUTO PURGE''s right arrow'; $p2 = "$((Said $script:from $purge).Groups[1].Value)"
    Result 'CONTROL OPTIONS has the value chosen at the start' ($p2 -in 'ON', 'OFF' -and $p2 -ne $p1) "AUTO PURGE goes from $p1 to $p2"
    if (-not (Back (On '0002'))) { throw "nothing asked whether to drop the change (highlight on $(Fa-Focus))" }; Answer '0001' (On '2399'); Start-Sleep -Seconds 1
    foreach ($to in '038C', '02C6') { if (-not (Back (On $to) 12)) { throw "a right click did not go back to $to (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1 }
    # --- the first mission ---
    $f = Fa-LogCount; Press '02BC' 'movie open: .*brf_' 15; Click-Past '0001' 25; Start-Sleep -Milliseconds 1500; Answer '0001'; Fa-MousePark
    if (-not (Fa-WaitLog 'state: mission AP [1-9]\d* ' 60 $f)) { throw 'the mission did not begin' }
    # (as in tests\fa_new_game_test.ps1)
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', '1', '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$script:FaLog`"", '-Fire', '"A|X"', '-Boost', '-Alone', '-Every', '1.2', '-Hitless', '6', '-Near', '110', '-Far', '400', '-Bridges', '-Seconds', '700'
    $end = (Get-Date).AddSeconds(700); $last = ''; $since = Get-Date
    while ((Get-Date) -lt $end -and -not (Said $f 'state: mission result \w+')) { Start-Sleep -Seconds 1; $ap = "$(Said $f 'mission AP .*') $(Said $f 'mission enemy AP -?\d+')"; if ($ap -ne $last) { $last = $ap; $since = Get-Date }; if (((Get-Date) - $since).TotalSeconds -gt 300) { break } }
    Result 'clicks on the mission, its briefing and OK start it, and it is won' ("$(Said $f 'state: mission result \w+')" -match 'success') "$(Said $f 'state: mission result \w+'), $last"
    # --- the Mission Report ---
    if (-not (Fa-WaitLog 'state: mission results: ' 60 $f)) { throw "no report after the mission (highlight on $(Fa-Focus))" }
    $total = [int](Said $f 'mission results: .* total (-?\d+)').Groups[1].Value
    Start-Sleep -Seconds 3; $asked = $false; $clicked = $false
    for ($i = 0; $i -lt 6 -and -not $asked; $i++) { $script:from = Fa-LogCount; Fa-Click 640 600; $clicked = $clicked -or [bool](Fa-WaitLog 'click on a message without buttons' 1 $script:from); $asked = [bool](Fa-WaitFocus @('02F8') 4) }
    Result 'the Mission Report takes the mouse: a click closes it, and it is asked whether to accept' ($clicked -and $asked) "click taken: $clicked, highlight on $(Fa-Focus)"; if (-not $asked) { throw 'no question after the report' }
    Start-Sleep -Seconds 1; $not = Not-Pointed '02F9', '02FA', '02F8'; Press '02F8' 'press 02F8'
    $end = (Get-Date).AddSeconds(60); while ((Get-Date) -lt $end -and -not (Fa-WaitFocus @('02BC') 1.5)) { if ((Fa-Focus) -eq '0001') { Answer '0001' -Alone } }   # (the notes about what is new)
    Result 'its three buttons take the pointer, and clicks on OK and on the notes go back to the mission menu' (-not $not.Count -and (Fa-Focus) -eq '02BC') "not under the pointer: $($not -join ', '), highlight on $(Fa-Focus)"
    if ((Fa-Focus) -ne '02BC') { throw 'no mission menu' }; Start-Sleep -Seconds 1
    # --- saved, loaded and deleted ---
    $f = Fa-LogCount; Press '02C8' (On '2328'); $money = [int](Said $f 'state: money (-?\d+)').Groups[1].Value
    Press '2328' (On '23F0'); Start-Sleep -Seconds 1; Click-For 640 310 (On '0001') 10 'the second place'; Answer '0001'; $kept = Wait-Named 1
    Answer '0001' (On '23F0') -Alone
    Result 'SAVE GAME: clicks on an empty place, OK and OK keep the game under the name as typed' $kept "saves of ${name}: $(@(Named).Count)"
    if (-not (Back (On '2328'))) { throw 'SAVE GAME did not close' }; Start-Sleep -Seconds 1
    Press '2329' (On '23F0'); Start-Sleep -Seconds 1; Click-For 640 310 (On '0001') 10 'the second place'; $f = Fa-LogCount; Answer '0001'; $read = Fa-WaitLog 'help 0001 Game progress loaded' 15 $f; Answer '0001' -Alone
    Start-Sleep -Seconds 2; if (-not (Fa-WaitFocus @('2329', '02BC', '02C8', '23F0') 15)) { throw "after the load the highlight is on $(Fa-Focus)" }
    for ($i = 0; $i -lt 3 -and (Fa-Focus) -notin '02BC', '02C8'; $i++) { [void](Back (On '02BC|02C8') 5) }
    $f = Fa-LogCount; Press '02C8' (On '2328'); $again = [int](Said $f 'state: money (-?\d+)').Groups[1].Value
    Result 'LOAD GAME: clicks load it, with the money the mission gave' ($read -and $again -eq $money -and $money -ge $total) "loaded: $([bool]$read), money $money, then $again, the mission's total $total"
    Start-Sleep -Seconds 1; Press '232A' (On '23F0'); Start-Sleep -Seconds 1; Click-For 640 310 (On '0001') 10 'the second place'; Answer '0001'; $gone = Wait-Named 0; Answer '0001' (On '23F0') -Alone
    Result 'DELETE: clicks take it away again, and only it' ($gone -and @(Get-ChildItem "$(Fa-TestFolder 'newmouse')\B13EBABEBABEBABE" -Recurse -Filter 'APGD.DAT').Count -ge 1) "saves of ${name}: $(@(Named).Count)"
    Result 'nothing crashed' ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_new_game_mouse_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\new_game_mouse.log" -ErrorAction SilentlyContinue; Copy-Item "$script:PadsDir\duel1.log" "$root\work\new_game_mouse_pilot.log" -ErrorAction SilentlyContinue; Fa-StopTests 'newmouse'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
