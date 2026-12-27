# Armored Core: For Answer: a pilot of a test's own, made with the pad as a player does it. Dot-sourced after tools\fa_nav.ps1 by tests that have a
# function Go (tests\fa_rooms_test.ps1, tests\fa_save_place_test.ps1).
#   New-Game            from the title menu to the mission menu of a new pilot
#   Win-First <pad>     the first mission, alone, won, and back at the mission menu
#   Save-Pilot [down]   SAVE GAME, in the first place, or with 'down' in the second
# A movie or a briefing: A until the highlight is on one of these.
function Skip-To([string[]]$Ids, [int]$Seconds = 60) {
    $end = (Get-Date).AddSeconds($Seconds); while ((Get-Date) -lt $end) { if (Fa-WaitFocus $Ids 1.5) { Start-Sleep -Milliseconds 700; return }; if ((Fa-Focus) -eq '0000') { Nav-Keys 'space' } }
    throw "$($script:who): $($Ids -join ' or ') did not come up (highlight on $(Fa-Focus))"
}
# From the title menu: NEW GAME, its settings as they are, the training left, the name as it is, the first client, and past the movie to the mission menu.
function New-Game {
    if (-not (Fa-FocusTo '01F4' 'w')) { throw 'NEW GAME could not be highlighted' }
    Go '' @('0001'); Go '' @('2332'); Go '2339' @('2333') 20 'w'
    $n = Fa-LogCount; Go '23B4' @() 20 'w'
    if (-not (Fa-WaitLog 'state: mission begins' 60 $n)) { throw 'the training did not begin' }
    for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '2713'; $i++) { Start-Sleep -Seconds 3; Nav-Keys 'enter'; $null = Fa-WaitFocus @('2713') 2 }   # (START: PAUSE)
    Go '2710' @('0001') 20 'w'
    $n = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'state: opened dialog' 20 $n)) { throw 'the name was not asked for' }
    Start-Sleep -Seconds 2; Nav-Keys 'enter'; if (-not (Fa-WaitFocus @('0001') 15)) { throw 'the name was not taken' }; Start-Sleep -Seconds 1
    Go '' @('02D0'); Go '' @('0001'); Nav-Keys 'space'; Start-Sleep -Seconds 2; Skip-To @('02BC') 90
}
function Win-First([int]$Pad) {
    $f = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $f)) { throw "no briefing (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 2500; $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'state: mission AP [1-9]\d* ' 60 $f)) { throw 'the mission did not begin' }
    # (as in tests\fa_new_game_test.ps1)
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$Pad", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$script:FaLog`"", '-Fire', '"A|X"', '-Boost', '-Alone', '-Every', '1.2', '-Hitless', '6', '-Near', '110', '-Far', '400', '-Bridges', '-Seconds', '700'
    $ended = Fa-WaitLog 'state: mission result \w+' 700 $f; Copy-Item "$script:PadsDir\duel$Pad.log" "$root\work\first_mission_pilot.log" -ErrorAction SilentlyContinue   # (the pads' folder is emptied at the end)
    if (-not $ended) { throw 'the first mission did not end in 700 s' }
    if (-not (Fa-WaitLog 'state: mission result success' 1 $f)) { throw 'the first mission was not won' }
    if (-not (Fa-WaitLog 'state: mission results: ' 60 $f)) { throw "no page after the mission (highlight on $(Fa-Focus))" }
    for ($i = 0; $i -lt 14 -and (Fa-Focus) -ne '02BC'; $i++) { if ((Fa-Focus) -in '02FD', '02F8', '0000', '0001') { Nav-Keys 'space' }; $null = Fa-WaitFocus @('02BC') 4 }
    if ((Fa-Focus) -ne '02BC') { throw "not back at the mission menu (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
}
function Save-Pilot([string]$Key = '') {
    $script:FaAt = 'MISSION'; if (-not (Fa-Goto 'SAVE GAME')) { throw "SAVE GAME: $script:FaWhy" }
    if ($Key) { Nav-Keys $Key }; Start-Sleep -Seconds 1; Go '' @('0001'); $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'focus 0001' 15 $f)) { throw 'no word that the game is saved' }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('23F0') 10)) { throw "the saves did not come up again (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
}
