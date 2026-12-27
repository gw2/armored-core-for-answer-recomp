# Armored Core: For Answer, a whole ONLINE match with the mouse alone (only the fight itself is flown with the pads): two copies on this PC through
# the real menus and the matchmaking server. The first makes the room (tools\fa_mp2.ps1 -Create); from there on every press is a click: the second
# finds the room in CUSTOM MATCH's list, the host changes the RULES, both open MEMBERS, TRADE and MEMBER STATS, READY, the match, and MATCH RESULTS'
# OK. A click goes to the middle of a button, where the game's own log has it ("rect ok"), and what it did comes from the log too.
#
#   powershell -File tools\run_tests.ps1 -MouseMatch        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 13
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
# (both play their test save's first pilot, whose schematic is traded: the saves are put back afterwards, so nothing gathers in them)
$saves = @("$($FaPair.ProfA)\B13EBABEBABEBABE", "$($FaPair.ProfB)\B13EBABEBABEBABF"); $kept = "$root\work\mouse_match\saves"
$logs = @{ A = $FaPair.LogA; B = $FaPair.LogB }; $id = @{}
$work = "$root\work\mouse_match"; New-Item -ItemType Directory -Force $work | Out-Null
. "$root\tools\fa_nav.ps1"; . "$root\tools\fa_match_check.ps1"
function Use([string]$c) { $env:NAV_PID = "$($id[$c])"; $env:NAV_PAD = "$('AB'.IndexOf($c) + 1)"; $env:NAV_LOG = $logs[$c]; $script:FaLog = $logs[$c]; $script:who = $c }
function Shot([string]$name) { Nav-Shot "mouse_match\${name}_$($script:who)" | Out-Null }
# Where a button of the screen that is up is (its last "rect ok" line): its middle. The log has a question and MEMBERS' menu before they have slid
# into their place: those are given here.
$place = @{ '0001' = @(640, 400); '1B8D' = @(257, 145); '1B8E' = @(257, 187); '1B8F' = @(257, 230); '1B93' = @(257, 273) }
function Middle([string]$Id) {
    if ($place[$Id]) { return $place[$Id] }
    $m = Select-String -LiteralPath $script:FaLog -Pattern "id $Id flags \w+ rect ok \((-?\d+),(-?\d+)\)-\((-?\d+),(-?\d+)\)" | Select-Object -Last 1
    if (-not $m) { throw "$($script:who): the log has no place for the button $Id" }
    $g = $m.Matches[0].Groups; @((([int]$g[1].Value + [int]$g[3].Value) / 2), (([int]$g[2].Value + [int]$g[4].Value) / 2), [int]$g[1].Value, [int]$g[3].Value)
}
# A click on a button, and the wait for what must come of it (a line of the log since the click).
function Press([string]$Id, [string]$Then, [double]$Seconds = 20) {
    $p = Middle $Id; $script:from = Fa-LogCount; Fa-Click $p[0] $p[1]
    if ($Then -and -not (Fa-WaitLog $Then $Seconds $script:from)) { Shot 'stuck'; throw "$($script:who): after a click on $Id the log does not say '$Then' (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 900
}
function On([string]$Ids) { "state: dialog \w+ focus ($Ids)\b" }
function Back([string]$Then, [double]$Seconds = 10) { Fa-MouseTo 1240 690; $script:from = Fa-LogCount; Fa-RightClick; $r = Fa-WaitLog $Then $Seconds $script:from; Start-Sleep -Milliseconds 700; [bool]$r }
$lobby = '1B8A|1B94|1B95|1B96'
Remove-Item $kept -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $kept | Out-Null
foreach ($d in $saves) { if (Test-Path $d) { Copy-Item $d $kept -Recurse } }
try {
    & powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\fa_mp2.ps1" -Online -Server $Server -Load -Create | Tee-Object -Variable said | ForEach-Object { "  $_" }
    if ("$said" -notmatch 'A: in the lobby') { throw 'the room was not made' }
    $id.A, $id.B = @(Get-Content $FaPair.Pids | ForEach-Object { [int]$_ })
    # --- the room is found and entered ---
    Use 'B'; Press '1B76' 'overlay: connect form'
    $script:from = Fa-LogCount; Fa-Click 344 333; [void](Fa-WaitLog (On '1B83|1BB3') 20 $script:from); Start-Sleep -Seconds 1; Shot 'conditions'
    Press '1BB3' (On '1BA8') 25; Shot 'rooms'
    $l = Middle '1BA8'; $script:from = Fa-LogCount; Fa-Click 612 145
    Result 'CUSTOM MATCH: a click on the room in the list goes into its lobby' (Fa-WaitLog (On $lobby) 45 $script:from) "highlight on $(Fa-Focus)"
    Start-Sleep -Seconds 3; Shot 'lobby'
    # --- RULES, with their arrows ---
    Use 'A'; Shot 'lobby'; Press '1B95' (On '1B81')
    $set = @{}
    foreach ($r in @(@('1B7E', 'UNLIMITED', 3), @('1B85', 'DESERT', 20))) {
        $p = Middle $r[0]; $script:from = Fa-LogCount
        for ($i = 0; $i -lt $r[2] -and -not (Fa-WaitLog "state: value $($r[0]) $($r[1])" 0.3 $script:from); $i++) { Fa-Click ($p[3] - 24) $p[1]; Start-Sleep -Milliseconds 300 }
        $set[$r[0]] = [bool](Fa-WaitLog "state: value $($r[0]) $($r[1])" 1 $script:from)
    }
    Shot 'rules'
    Result 'RULES: the arrows change BULLETS and MAP' ($set['1B7E'] -and $set['1B85']) "BULLETS UNLIMITED: $($set['1B7E']), MAP DESERT: $($set['1B85'])"
    Press '1BB4' 'press 1BB4'; $ok = @()
    foreach ($c in 'A', 'B') { Use $c; if (Fa-WaitFocus @('0001') 15) { Start-Sleep -Milliseconds 700; Press '0001' (On $lobby); $ok += $c } }
    Result 'RULES: OK, and OK on the note about them on both' ($ok.Count -eq 2) "taken on: $($ok -join ', ')"
    # --- MEMBERS: TRADE and MEMBER STATS ---
    Use 'A'; Press '1B96' (On '1B8D|1B8E|1B8F|1B93'); Shot 'members'
    $p = Middle '1B8E'; Fa-MouseTo $p[0] $p[1]; Start-Sleep -Milliseconds 600; $p = Middle '1B8D'; $script:from = Fa-LogCount; Fa-MouseTo $p[0] $p[1]
    Result 'MEMBERS: TRADE is under the pointer with somebody there' (Fa-WaitLog (On '1B8D') 3 $script:from) "highlight on $(Fa-Focus)"
    Press '1B8D' 'press 1B8D'; Start-Sleep -Seconds 2; Shot 'trade_who'
    Use 'B'; $fromB = Fa-LogCount; Use 'A'; $script:from = Fa-LogCount; Fa-Click 700 207; $m = Fa-WaitLog 'click on member' 3 $script:from; Start-Sleep -Seconds 4; Shot 'trade'
    Result 'MEMBERS: a click on a pilot of the list takes them' ([bool]$m) "highlight on $(Fa-Focus)"
    # --- the trade: B is asked, both choose their schematic, and OK, all with clicks ---
    Use 'B'; $asked = Fa-WaitLog (On '0001|0006') 15 $fromB; Start-Sleep -Milliseconds 1200; Shot 'trade_asked'; Fa-Click 533 444
    $met = @(foreach ($c in 'A', 'B') { Use $c; if (Fa-WaitFocus @('1BF2') 30) { $c } })
    Result 'TRADE: a click on YES brings both to the trade screen' ([bool]$asked -and $met.Count -eq 2) "asked: $([bool]$asked), there: $($met -join ', ')"
    if ($met.Count -ne 2) { throw 'no trade to go on with' }
    Start-Sleep -Seconds 4   # ("Loading....")
    $tabs = @(); foreach ($c in 'A', 'B') {
        Use $c; Press '1BF2' (On '1BF9') 10; Start-Sleep -Milliseconds 600; Shot 'trade_menu'; Press '1BF9' (On '1388') 10; Start-Sleep -Seconds 1; Shot 'trade_list'
        $script:from = Fa-LogCount; Fa-Click 400 135; $tab = Fa-WaitLog 'state: trade folder tab 2' 3 $script:from; Fa-Click 265 135; $tab1 = Fa-WaitLog 'state: trade folder tab 1' 3 $script:from; Start-Sleep -Milliseconds 700; if ($tab -and $tab1) { $tabs += $c }
        $script:from = Fa-LogCount; Fa-Click 700 233; if (-not (Fa-WaitLog (On '1BF2') 10 $script:from)) { Shot 'stuck'; throw "$($c): a click on the schematic does not offer it (highlight on $(Fa-Focus))" }; Start-Sleep -Seconds 1
    }
    Result 'TRADE: the folders'' tabs, and a click on a schematic offers it, on both' ($tabs.Count -eq 2) "tabs on: $($tabs -join ', ')"
    $before = @{}; foreach ($c in 'A', 'B') { Use $c; Press '1BF6' (On '0001') 10; Shot 'trade_ask'; $before[$c] = Fa-LogCount; Fa-Click 535 383 }
    $closed = @(foreach ($c in 'A', 'B') {
        Use $c; if (-not (Fa-WaitLog (On '0001') 40 $before[$c])) { continue }
        # ("Trade completed successfully." stands over the lobby, which is opened after it: the click must reach its OK, and the lobby be there then)
        Start-Sleep -Seconds 3; Shot 'trade_done'; $script:from = Fa-LogCount; Fa-Click 640 383
        if ((Fa-WaitLog 'mouse menu: press 0001' 3 $script:from) -and (Fa-WaitLog (On $lobby) 6 $script:from)) { $c } else { Shot 'trade_message' } })
    Result 'TRADE: a click on OK closes "Trade completed successfully." over the lobby, on both' ($closed.Count -eq 2) "closed on: $($closed -join ', ')"
    # (TRADE's questions and pages are left again with right clicks, on both, until the lobby is there)
    foreach ($c in 'B', 'A') { Use $c; for ($i = 0; $i -lt 6 -and (Fa-Focus) -notin '1B8A', '1B94', '1B95', '1B96'; $i++) { [void](Back (On $lobby) 4) } }
    $there = @(foreach ($c in 'A', 'B') { Use $c; if ((Fa-Focus) -in '1B8A', '1B94', '1B95', '1B96') { $c } })
    Result 'TRADE and MEMBERS are left with right clicks, back to the lobby' ($there.Count -eq 2) "in the lobby: $($there -join ', ')"
    Use 'B'; Press '1B96' (On '1B8D|1B8E|1B8F|1B93'); $p = Middle '1B8E'; Fa-MouseTo $p[0] $p[1]; Start-Sleep -Milliseconds 600
    Press '1B8E' 'press 1B8E'; $script:from = Fa-LogCount; Fa-Click 700 176; $m = Fa-WaitLog 'click on member \d+ \(X\)' 3 $script:from; $pg = Fa-WaitLog 'overlay: pilot' 8 $script:from; Shot 'stats'
    Result "MEMBER STATS: a click on a pilot opens the pilot's page" ([bool]$m -and [bool]$pg) "clicked: $m, page: $pg"
    $out = Back 'overlay: closed'; for ($i = 0; $i -lt 4 -and (Fa-Focus) -notin '1B8A', '1B94', '1B95', '1B96'; $i++) { [void](Back (On $lobby) 4) }
    Result "the pilot's page closes with a right click" $out "highlight on $(Fa-Focus)"
    # --- READY, the fight (the pads fly), MATCH RESULTS ---
    foreach ($c in 'B', 'A') { Use $c; Press '1B8A' 'press 1B8A' }
    foreach ($n in 2) {   # (this pilot's heavy gun destroys an AC with one shot: only B fires, as in tools\fa_mp2.ps1 -Load)
        $argv = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$root\tools\pad_duel.ps1`"", '-Pad', "$n", '-PadsDir', "`"$script:PadsDir`"", '-Log', "`"$($logs[@('A', 'B')[$n - 1]])`"", '-Fire', 'RightShoulder', '-Every', '2.5', '-Boost', '-Alone', '-Near', '22', '-Far', '45')
        Start-Process powershell -WindowStyle Hidden -ArgumentList $argv | Out-Null
    }
    $bad = @(Fa-MatchResult $logs.A $logs.B -Minutes 6 -Pids $id.A, $id.B -OneSided)
    Result 'READY with a click on both: the match is played to its end' (-not $bad.Count) ($bad -join '; ')
    $ok = @(); foreach ($c in 'A', 'B') {
        Use $c; $over = @(Select-String -LiteralPath $script:FaLog -Pattern 'match over')[-1].LineNumber
        if (Fa-WaitLog 'state: dialog [0-9A-F]*[1-9A-F][0-9A-F]* focus [0-9A-F]*[1-9A-F]' 30 $over) { Start-Sleep -Seconds 3; Shot 'results'; $f = Fa-Focus; $place[$f] = @(1105, 645); Press $f "press $f" 6; if (Fa-WaitLog (On $lobby) 45 $script:from) { $ok += $c } }
        "  $($c): highlight on $(Fa-Focus)"
    }
    Result 'MATCH RESULTS: a click on OK goes back to the lobby, on both' ($ok.Count -eq 2) "back: $($ok -join ', ')"
} catch { "stopped: $_" } finally {
    foreach ($c in 'A', 'B') { Copy-Item $logs[$c] "$work\$c.log" -ErrorAction SilentlyContinue }
    @($id.Values) | ForEach-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue | Where-Object ProcessName -eq 'acfa' | Stop-Process -Force }
    Nav-PadsStop
    Start-Sleep -Seconds 1; foreach ($d in $saves) { $k = "$kept\$(Split-Path $d -Leaf)"; if (Test-Path $k) { Remove-Item $d -Recurse -Force; Copy-Item $k $d -Recurse } }
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
