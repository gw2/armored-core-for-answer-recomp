# Armored Core: For Answer: a NEW GAME, alone, from the title to the second mission, with the pad as a player goes: the game settings and the control
# options it asks for (one value of each is changed), the training (left by its PAUSE), a name typed on the on-screen keys, the first client, past the
# movie to the mission menu; the first mission is played and won (tools\pad_duel.ps1 flies it), its results and money, the game saved, started again and
# loaded. What happened comes from the game's log (acfa_log_state) and its save folder. And neither the game's files nor the program's folder is written to.
#
#   powershell -File tools\run_tests.ps1 -NewGame        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 14
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
# What the log says since line $From: the last match of $Pattern, or nothing.
function Said([int]$From, [string]$Pattern) { Get-Content $script:FaLog | Select-Object -Skip $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
# A press of the D-pad on a row of settings, and the value the row has then.
function Turn([string]$Key, [string]$Pattern) { $f = Fa-LogCount; Nav-Keys $Key; if (-not (Fa-WaitLog $Pattern 3 $f)) { throw "'$Key' changed nothing (highlight on $(Fa-Focus))" }; Start-Sleep -Milliseconds 400; "$((Said $f $Pattern).Groups[1].Value)".Trim() }
function Files([string[]]$Dirs) { $l = @{}; foreach ($d in $Dirs) { Get-ChildItem -LiteralPath $d -Recurse -File -Force | Where-Object { $_.Name -ne 'in_use.lock' } | ForEach-Object { $l[$_.FullName] = "$($_.Length) $($_.LastWriteTimeUtc.Ticks)" } }; $l }
function Saves { @(Get-ChildItem "$(Fa-TestFolder 'newgame')\B13EBABEBABEBABE" -Recurse -File -Filter *.DAT | ForEach-Object { "$($_.Name) $((Get-FileHash $_.FullName).Hash)" }) -join '; ' }
function Money { $f = Fa-LogCount; if (-not (Fa-Goto 'SYSTEM')) { throw "SYSTEM: $script:FaWhy" }; if (-not (Fa-WaitLog 'state: money -?\d+' 8 $f)) { throw 'SYSTEM said no money' }; Start-Sleep -Seconds 1; [int](Said $f 'state: money (-?\d+)').Groups[1].Value }
# The first mission of the list: its briefing. Returns the briefing's movie.
function Briefing {
    if (-not (Fa-Goto 'MISSION')) { throw "the mission menu: $script:FaWhy" }
    # (left goes to the row beside SYSTEM, which is the second one once there are two missions: up from there)
    if ((Fa-Focus) -notmatch '^02B[C-F]$') { Nav-Keys 'left'; $null = Fa-WaitFocus @('02BC', '02BD', '02BE', '02BF') 5; Start-Sleep -Milliseconds 500 }
    if (-not (Fa-FocusTo '02BC' 'up')) { throw "the first mission was not reached (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1; $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $f)) { throw "no briefing (highlight on $(Fa-Focus))" }
    (Said $f "movie open: .*?(brf_\w+)").Groups[1].Value
}
$music = 'state: (?:slider|selector) \w+ value (-?\d+)'; $purge = 'state: value 2336 (.*)$'; $name = 'tester7'
try {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'newgame' -Pad 1 | Out-Null
    $dirs = @($script:Build, (Get-Item "$root\game_fa").FullName); $files = Files $dirs; $saves = Saves
    $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    if (-not (Fa-FocusTo '01F4' 'w')) { throw 'NEW GAME could not be highlighted' }
    Go '' @('0001'); Go '' @('2332')
    if (-not (Fa-FocusTo '233D')) { throw 'MUSIC was not reached' }
    $m1 = Turn 'left' $music; $m2 = Turn 'left' $music
    Result 'NEW GAME asks for the game settings, and MUSIC is changed there' ([int]$m2 -lt [int]$m1) "MUSIC went to $m1 and $m2"
    Go '2339' @('2333') 20
    if (-not (Fa-FocusTo '2336')) { throw 'AUTO PURGE was not reached' }
    $p1 = Turn 'right' $purge
    Result 'then for the control options, and AUTO PURGE is changed there' ($p1 -in 'ON', 'OFF') "it is '$p1'"
    $f = Fa-LogCount; Go '23B4' @() 20
    Result 'the training begins' (Fa-WaitLog 'state: mission begins' 60 $f)
    for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '2713'; $i++) { Start-Sleep -Seconds 3; Nav-Keys 'enter'; $null = Fa-WaitFocus @('2713') 2 }   # (START: PAUSE)
    Go '2710' @('0001') 20 'w'
    $f = Fa-LogCount; Nav-Keys 'space'
    $end = (Get-Date).AddSeconds(30); while ((Get-Date) -lt $end -and -not (Fa-WaitLog 'overlay: keyboard, key' 1 $f)) { }
    Result 'it can be left, and the pilot''s name is asked for' ((Fa-Overlay) -match '^keyboard, key') "highlight on $(Fa-Focus), $(Fa-Overlay)"
    Start-Sleep -Seconds 1
    if ((Fa-Overlay) -notmatch "text ''") { $why = Fa-OverlayKey 'DELETE'; if ($why) { throw $why }; $why = Fa-OverlayTo 'space' "text ''" 60; if ($why) { throw $why } }
    foreach ($c in $name.ToCharArray()) { $why = Fa-OverlayKey "$c"; if ($why) { throw $why }; if (-not (Fa-OverlayPress 'space')) { throw "A on the key $c typed nothing ($(Fa-Overlay))" } }
    $why = Fa-OverlayKey 'OK'; if ($why) { throw $why }; [void](Fa-OverlayPress 'space')
    if (-not (Fa-WaitFocus @('0001') 15)) { throw "the name was not taken (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    Go '' @('02D0'); Go '' @('0001'); $f = Fa-LogCount; Nav-Keys 'space'; Start-Sleep -Seconds 2
    $end = (Get-Date).AddSeconds(90); while ((Get-Date) -lt $end -and -not (Fa-WaitFocus @('02BC') 1.5)) { if ((Fa-Focus) -eq '0000') { Nav-Keys 'space' } }
    Result 'the name is typed, a client chosen, and past the movie comes the mission menu' ((Fa-Focus) -eq '02BC' -and (Said $f 'movie open: ')) "highlight on $(Fa-Focus)"
    if ((Fa-Focus) -ne '02BC') { throw 'no mission menu' }
    Start-Sleep -Seconds 1; $script:FaAt = 'MISSION'
    if (-not (Fa-Goto 'GAME SETTINGS') -or -not (Fa-MoveTo '233D')) { throw "GAME SETTINGS: $script:FaWhy" }
    $m3 = Turn 'left' $music
    if (-not (Fa-Goto 'CONTROL OPTIONS') -or -not (Fa-MoveTo '2336')) { throw "CONTROL OPTIONS: $script:FaWhy" }
    $p2 = Turn 'right' $purge
    Result 'the values chosen at the start are the game''s' ([int]$m3 -eq 2 * [int]$m2 - [int]$m1 -and $p2 -in 'ON', 'OFF' -and $p2 -ne $p1) "MUSIC goes from $m2 to $m3, AUTO PURGE from $p1 to $p2"
    $before = Money
    # the first mission, alone
    $first = Briefing
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 2500; $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'state: mission AP [1-9]\d* ' 60 $f)) { throw 'the mission did not begin' }
    # (6 s without a hit before it moves: far away only one of the two guns hits, once in 2.4 s, and after 4 s one miss made it leave)
    Start-Process powershell -WindowStyle Hidden -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', '1', '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$script:FaLog`"", '-Fire', '"A|X"', '-Boost', '-Alone', '-Every', '1.2', '-Hitless', '6', '-Near', '110', '-Far', '400', '-Bridges', '-Seconds', '700'
    # (nothing lost and no target less for 100 s: the pilot is stuck, and it ends there)
    # (given up after 300 s in which nothing is hit: the pilot can take 90 s to get out from between two buildings, and then wins)
    $end = (Get-Date).AddSeconds(700); $last = ''; $since = Get-Date
    while ((Get-Date) -lt $end -and -not (Said $f 'state: mission result \w+')) { Start-Sleep -Seconds 1; $ap = "$(Said $f 'mission AP .*') $(Said $f 'mission enemy AP -?\d+')"; if ($ap -ne $last) { $last = $ap; $since = Get-Date }; if (((Get-Date) - $since).TotalSeconds -gt 300) { break } }
    Result 'the first mission is won, alone' ("$(Said $f 'state: mission result \w+')" -match 'success') "$(Said $f 'state: mission result \w+'), $last"
    if (-not (Fa-WaitLog 'state: mission results: ' 60 $f)) { throw "no page after the mission (highlight on $(Fa-Focus))" }
    $m = Said $f "mission results: player '(.*?)' partner '(.*?)' rank (-?\d+) basic (-?\d+) special (-?\d+) reward (-?\d+) ammo (-?\d+) \+ (-?\d+) repair (-?\d+) \+ (-?\d+) cost (-?\d+) total (-?\d+)"
    $v = @($m.Groups | Select-Object -Skip 4 | ForEach-Object { [int]$_.Value })   # (basic, special, reward, ammunition twice, repairs twice, cost, total)
    # (the name on it is the craft's: a new pilot's is "Strayed")
    Result 'its report names the pilot''s craft, and its sums are right' ($m.Groups[1].Value -ceq 'Strayed' -and $v[0] -gt 0 -and $v[2] -eq $v[0] + $v[1] -and $v[7] -eq $v[3] + $v[4] + $v[5] + $v[6] -and $v[8] -eq $v[2] - $v[7]) $m.Value
    for ($i = 0; $i -lt 14 -and (Fa-Focus) -ne '02BC'; $i++) { if ((Fa-Focus) -in '02FD', '02F8', '0000', '0001') { Nav-Keys 'space' }; $null = Fa-WaitFocus @('02BC') 4 }
    if ((Fa-Focus) -ne '02BC') { throw "not back at the mission menu (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1; $script:FaAt = 'MISSION'
    $after = Money
    Result 'the money is what it was and the mission''s total' ($after -eq $before + $v[8]) "$before before, total $($v[8]), $after after"
    if (-not (Fa-Goto 'SAVE GAME')) { throw "SAVE GAME: $script:FaWhy" }
    Nav-Keys 'down'; Start-Sleep -Seconds 1; Go '' @('0001'); $f = Fa-LogCount; Nav-Keys 'space'
    if (-not (Fa-WaitLog 'focus 0001' 15 $f)) { throw 'no word that the game is saved' }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; $null = Fa-WaitFocus @('23F0') 10; Start-Sleep -Seconds 1
    # (the pilot's name is at 0x7B0C of a save, two bytes a letter)
    $named = @(Get-ChildItem "$(Fa-TestFolder 'newgame')\B13EBABEBABEBABE" -Recurse -Filter 'APGD.DAT' | Where-Object { [Text.Encoding]::BigEndianUnicode.GetString([IO.File]::ReadAllBytes($_.FullName), 0x7B0C, 2 * $name.Length + 2) -ceq "$name$([char]0)" }).Count
    Result 'the game is saved in an empty place under the name as typed, and the old save is as it was' ($named -eq 1 -and (Saves) -ne $saves -and -not @(($saves -split '; ' | Where-Object { $_ -match 'APGD' }) | Where-Object { (Saves) -notmatch [regex]::Escape($_) }).Count) "$named saves of $name; $(Saves)"
    $second = Briefing
    Result 'the story went on: another mission is the first of the list' ($second -ne $first) "$first, then $second"
    Copy-Item $script:FaLog "$root\work\new_game_1.log"
    Fa-StopTests 'newgame'; Fa-LaunchTest -Copy 'newgame' -Pad 1 -KeepData | Out-Null
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw "the second start: $r" }
    $loaded = Money; $again = Briefing
    Result 'started again, the save loads: the same money, the same next mission' ($loaded -eq $after -and $again -eq $second) "money $loaded, $again"
    $now = Files $dirs
    $changed = @($now.Keys | Where-Object { $now[$_] -ne $files[$_] }) + @($files.Keys | Where-Object { -not $now.ContainsKey($_) })
    Result 'nothing is written to the game''s files or beside the program' ($files.Count -gt 20 -and -not $changed.Count) "$($files.Count) files; changed: $(($changed | Select-Object -First 5) -join ', ')"
    Result 'nothing crashed' (-not (Select-String -LiteralPath $script:FaLog, "$root\work\new_game_1.log" -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_new_game_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\new_game_2.log" -ErrorAction SilentlyContinue; Copy-Item "$script:PadsDir\duel1.log" "$root\work\new_game_pilot.log" -ErrorAction SilentlyContinue; Fa-StopTests 'newgame'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
