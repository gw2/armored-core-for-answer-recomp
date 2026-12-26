# Armored Core: For Answer: the player's own data, one copy, with the pad as a player goes.
#   PAINT and DESIGN, by a pilot who has no paint data and no schematics yet: each opens at once and makes its data, with no question (tools\fa_paint.ps1
#   and fa_design.ps1 looked at that on the player's own folder until 2026-12-26).
#   The console's storage device: X on SAVE, LOAD and DELETE GAME asks for none, and GAME SETTINGS has no row for one.
#   SYSTEM > IMPORT DATA: Armored Core 4's schematics and paint data, a copy of the player's own Armored Core 4 saves (only read, never written) with a few
#   bytes of paint changed, so that they can be told from no paint; then one of the schematics is loaded in DESIGN and flown in a mission.
# What happened comes from the game's log, its save folder, and tools\fa_import_check.py, which reads both games' lists of schematics.
#
#   powershell -File tools\run_tests.ps1 -PlayerData        (this file is run by it; without Armored Core 4 schematics: SKIP)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 12
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Lines([int]$From) { @(Get-Content $script:FaLog | Select-Object -Skip $From) }
function Said([int]$From, [string]$Pattern) { Lines $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "after $Id the highlight is on $(Fa-Focus), not on $Then" }
    Start-Sleep -Milliseconds 700
}
$dir = Fa-TestFolder 'data'; $own = "$dir\B13EBABEBABEBABE\465307DA\00000001"; $ac4 = "$dir\ac4\B13EBABEBABEBABE\465307D6\00000001"
function Check-Import { $r = @(& python -I "$root\tools\fa_import_check.py" $ac4 $own 2>&1); @{ Ok = $LASTEXITCODE -eq 0; Text = "$($r | Select-Object -Last 2)"; List = "$($r | Where-Object { $_ -match '^For Answer' })" } }
function Paint-Of([string]$folder) { [IO.File]::ReadAllBytes("$folder\PAINT0000\PAINT.DAT") }
function AC-Name { $f = Fa-LogCount; if (-not (Fa-Goto 'SYSTEM')) { throw "SYSTEM: $script:FaWhy" }; if (-not (Fa-WaitLog "state: AC '" 8 $f)) { throw 'SYSTEM did not say which AC' }; (Said $f "state: AC '(.*)'").Groups[1].Value }
try {
    Nav-PadsStart 1 | Out-Null
    # the copy's folder, with the test save but no paint data and no schematics, and beside it a copy of the Armored Core 4 saves
    if (-not (Test-Path "$script:FaSeed\B13EBABEBABEBABE")) { Fa-LaunchTest -Copy 'data' -Pad 1 | Out-Null; Fa-StopTests 'data' }   # (the first test in this folder: it makes the test save)
    Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $dir, $ac4 | Out-Null
    Copy-Item "$script:FaSeed\B13EBABEBABEBABE" "$dir\B13EBABEBABEBABE" -Recurse
    foreach ($d in 'PAINT0000', 'ASSMBLY0000') { Remove-Item "$own\$d" -Recurse -Force -ErrorAction SilentlyContinue; Remove-Item "$dir\B13EBABEBABEBABE\465307DA\Headers\00000001\$d.header" -Force -ErrorAction SilentlyContinue; Copy-Item "$env:USERPROFILE\Saved Games\Armored Core 4\B13EBABEBABEBABE\465307D6\00000001\$d" "$ac4\$d" -Recurse }
    # (Armored Core 4's paint data gets a colour set, a colour and an image. PAINT.DAT: from 4 on 16 sets of six colours, from 388 on 36 colours, from
    # 532 on 64 images of 132 bytes: a kind, then 16 layers of 8 bytes. A colour whose fourth byte is 0, and an image without a kind or with no layer whose
    # second byte is set, count as none, and the import leaves them out)
    $p = Paint-Of $ac4; $made = @{ 4 = [byte[]](@(200, 100, 50, 255) * 6); 388 = [byte[]](10, 20, 30, 255); 532 = [byte[]](@(2, 0, 0, 0, 1, 255, 3, 4, 5, 6, 7, 8) + @(0) * 120) }
    foreach ($at in $made.Keys) { [Array]::Copy($made[$at], 0, $p, $at, $made[$at].Length) }; [IO.File]::WriteAllBytes("$ac4\PAINT0000\PAINT.DAT", $p)
    # (the test pilot has 810 C, and the schematics are of parts to be bought: in this copy of the save the pilot has 50 million. The money is the four bytes at 0x7B50)
    foreach ($g in Get-ChildItem $own -Filter 'GAMEDAT*' -Directory) { $b = [IO.File]::ReadAllBytes("$($g.FullName)\APGD.DAT"); $m = [BitConverter]::GetBytes([int]50000000); [Array]::Reverse($m); [Array]::Copy($m, 0, $b, 0x7B50, 4); [IO.File]::WriteAllBytes("$($g.FullName)\APGD.DAT", $b) }
    Fa-LaunchTest -Copy 'data' -Pad 1 -KeepData -GameArgs "--acfa_ac4_data_root=$("$dir\ac4" -replace '\\', '/')" | Out-Null
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw $r }
    foreach ($k in @(@{ Page = 'PAINT'; At = '1F40'; Say = 'paint: no paint data yet; creating it without asking'; File = 'PAINT0000\PAINT.DAT' }, @{ Page = 'DESIGN'; At = '1388'; Say = 'design: no schematic data yet; creating it without asking'; File = 'ASSMBLY0000\DESDOC.DAT' })) {
        $f = Fa-LogCount; $there = Fa-Goto $k.Page; Start-Sleep -Milliseconds 1500; $null = Fa-WaitFocus @($k.At, '0001') 8   # (the notice that it is being made has no button and goes by itself)
        Result "$($k.Page) opens at once for a pilot who has no such data yet: no question" ($there -and (Fa-Focus) -eq $k.At -and (Said $f $k.Say)) "$script:FaWhy, highlight on $(Fa-Focus)"
        if (-not (Fa-Goto 'ACSIS')) { throw "back to ACSIS: $script:FaWhy" }
        Result "and its data is in the save folder" (Test-Path "$own\$($k.File)") "no $($k.File)"
    }
    # X on the lists of saves was CHANGE STORAGE: nothing comes up
    $asked = @()
    foreach ($page in 'SAVE GAME', 'LOAD GAME', 'DELETE GAME') {
        if (-not (Fa-Goto $page)) { throw "${page}: $script:FaWhy" }; Start-Sleep -Seconds 1
        $f = Fa-LogCount; Nav-Keys (Fa-KeyOf 'x'); Start-Sleep -Milliseconds 1500
        if ((Lines $f) -match 'opened dialog|XamShowDeviceSelector' -or (Fa-Focus) -ne '23F0') { $asked += "$page (highlight on $(Fa-Focus))" }
    }
    Result 'X asks for no storage device on SAVE, LOAD and DELETE GAME' (-not $asked.Count) ($asked -join ', ')
    if (-not (Fa-Goto 'GAME SETTINGS')) { throw "GAME SETTINGS: $script:FaWhy" }; $rows = @(Fa-Focus)
    for ($i = 0; $i -lt 12; $i++) { Nav-Keys 'down'; Start-Sleep -Milliseconds 500; $at = Fa-Focus; if ($rows -contains $at) { break }; $rows += $at }
    Result 'GAME SETTINGS has its six rows, and none for a storage device' (($rows -join ' ') -eq '2332 233D 233E 233F 2338 2339') ($rows -join ' ')
    # IMPORT DATA
    $before = Check-Import
    if (-not (Fa-Goto 'SYSTEM') -or -not (Fa-MoveTo '2350')) { throw "IMPORT DATA: $script:FaWhy" }
    Nav-Keys 'space'
    $offered = $false   # (seen once is enough: "Loading." stands over the menu a moment later)
    for ($i = 0; $i -lt 6 -and -not ($offered = Fa-WaitFocus @('36B0') 4); $i++) { "      IMPORT DATA: on $(Fa-Focus)"; if ((Fa-Focus) -eq '0001') { Start-Sleep -Milliseconds 500; Nav-Keys 'space' } }
    Result 'IMPORT DATA finds Armored Core 4''s data and offers it' ([bool]$offered) "highlight on $(Fa-Focus)"
    foreach ($id in '36B0', '36B1') {
        # (at the menu, with no notice left over: it reads the data for a second first, and a press then is lost)
        for ($i = 0; $i -lt 10; $i++) { $null = Fa-WaitFocus @('36B0', '36B1', '36B2') 5; $was = Fa-LogCount; Start-Sleep -Milliseconds 1500; if (-not ((Lines $was) -match 'state: dialog ')) { break } }
        if (-not (Fa-FocusTo $id)) { throw "IMPORT DATA: $id was not reached (highlight on $(Fa-Focus))" }
        $f = Fa-LogCount; Nav-Keys 'space'; Start-Sleep -Seconds 1
        # (its question and its "complete": A on each, until the menu is back with nothing more to say)
        for ($i = 0; $i -lt 8; $i++) { if (Fa-WaitFocus @('0001') 5) { "      ${id}: a question or a message, A"; Start-Sleep -Milliseconds 700; Nav-Keys 'space'; Start-Sleep -Milliseconds 700 } elseif ((Fa-Focus) -eq $id) { break } else { "      ${id}: on $(Fa-Focus)"; Nav-Keys 'space' } }
    }
    $after = Check-Import
    Result 'IMPORT DESIGN DATA: every schematic of Armored Core 4 is in the list' (-not $before.Ok -and $after.Ok) "$($after.Text), $($after.List)"
    $mine = Paint-Of $own; Result 'IMPORT PAINT DATA: its colours and its image are For Answer''s' (-not @($made.Keys | Where-Object { ($mine[$_..($_ + $made[$_].Length - 1)] -join ' ') -ne ($made[$_] -join ' ') }).Count) "$(@($made.Keys | ForEach-Object { "at ${_}: $($mine[$_..($_ + 11)] -join ' ')" }) -join '; ')"
    if (-not (Fa-FocusTo '36B2')) { throw "IMPORT DATA: QUIT was not reached (highlight on $(Fa-Focus))" }; Go '' @('2350'); $script:FaAt = 'SYSTEM'
    # one of them, the first whose parts the pilot has, becomes the AC
    if (-not (Fa-Goto 'MISSION')) { throw "the mission menu: $script:FaWhy" }
    $was = AC-Name; if (-not (Fa-Goto 'DESIGN')) { throw "DESIGN: $script:FaWhy" }; Start-Sleep -Seconds 1; $loaded = $false
    for ($i = 0; $i -lt 12 -and -not $loaded; $i++) {
        $f = Fa-LogCount; Nav-Keys 'space'; Start-Sleep -Milliseconds 1200; "      schematic ${i}: menu on $(Fa-Focus)"
        if (Fa-FocusTo '1389' 's' 5) {
            # (LOAD asks up to four things, each on OK (0001) or YES (0006): the present AC is lost, tuning is discarded, parts are to be bought, and for how much)
            Nav-Keys 'space'
            for ($k = 0; $k -lt 8 -and (Fa-WaitFocus @('0001', '0006') 4); $k++) { Start-Sleep -Milliseconds 600; Nav-Keys 'space'; Start-Sleep -Milliseconds 900 }
            # (what it says when it cannot: damaged, not read, parts it does not have or know, too little money)
            $no = @((Lines $f) -match 'message: (17202|17203|17205|17207|17210|17221) ')
            $loaded = $k -gt 0 -and -not $no.Count; "      ${i}: $k questions answered, now on $(Fa-Focus); $($no -replace '^.*message: ')"
        }
        for ($k = 0; $k -lt 3 -and (Fa-Focus) -ne '1388'; $k++) { Nav-Keys 'backspace'; $null = Fa-WaitFocus @('1388') 3 }
        if (-not $loaded) { Nav-Keys 'down'; Start-Sleep -Milliseconds 500 }
    }
    if (-not (Fa-Goto 'MISSION')) { throw "out of DESIGN: $script:FaWhy" }
    $is = AC-Name
    Result 'one of them is loaded in DESIGN: the pilot has another AC' ($loaded -and $is -and $is -ne $was -and $after.List -match [regex]::Escape("'$is'")) "loaded: $loaded; '$was' before, '$is' now; $($after.List)"
    if (-not (Fa-Goto 'MISSION') -or -not (Fa-MoveTo '02BC')) { throw "the first mission: $script:FaWhy" }
    Start-Sleep -Seconds 1; $f = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $f)) { throw "no briefing (highlight on $(Fa-Focus))" }
    Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 2500; Nav-Keys 'space'
    Result 'a mission begins with it' (Fa-WaitLog 'state: mission AP [1-9]\d* ' 60 $f) "highlight on $(Fa-Focus)"
    Start-Sleep -Seconds 5
    Result 'nothing crashed' ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_player_data_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\player_data.log" -ErrorAction SilentlyContinue; Fa-StopTests 'data'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
