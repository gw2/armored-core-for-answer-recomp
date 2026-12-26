# Armored Core: For Answer, a pilot's page (ONLINE, LEADERBOARDS, A on a pilot): one copy with a virtual pad, through the real menus, against the
# matchmaking server. Every number the page draws (its line in the log, acfa_log_state) must be the one the server gives for that pilot: the first
# pilot of 1 VS 1, the second one, and the first of MORE THAN 2 PILOTS; and the same for STATISTICS. BACK goes to the ranking the page came from.
#
#   powershell -File tools\run_tests.ps1 -PilotPage        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Declared = 8
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Ask([string]$path) { Invoke-RestMethod -Uri "https://$Server$path" -TimeoutSec 20 }
function Go([string]$Id, [string[]]$Then) {
    if ($Id -and -not (Fa-FocusTo $Id)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; if (-not (Fa-WaitFocus $Then 20)) { throw "after $Id the highlight is on $(Fa-Focus), not on $($Then -join ' or ')" }; Start-Sleep -Milliseconds 900
}
# The page's line for this pilot of the ranking, as the server's answers say it.
function Page-Line($row) {
    $p = Ask "/v1/pilots/$([uri]::EscapeDataString($row.name))?limit=4&game=acfa"
    $s = "'$($row.name)', rank $($row.rank), rating $($p.rating), battles $($p.battles), wins $($p.wins), losses $($p.losses), draws $($p.draws), kills $($p.kills), deaths $($p.deaths), seconds $($p.seconds), best AP $($p.best_ap), rating of 3 or more $($p.rating_multi), matches"
    foreach ($m in @($p.recent | Select-Object -First 4)) { $s += " [vs '$($m.opponent)' $($m.outcome) $($m.kills) $($m.deaths) $($m.seconds) $($m.ap)]" }
    $s
}
function Stat-Line($row) {
    $p = Ask "/v1/pilots/$([uri]::EscapeDataString($row.name))/statistics?game=acfa"
    $s = "'$($row.name)', shots $($p.shots), average AP $($p.average_ap), parts"; foreach ($u in @($p.parts | Select-Object -First 5)) { $s += " '$($u.name)' x$($u.count)" }
    $s += ', schematics'; foreach ($u in @($p.schematics | Select-Object -First 5)) { $s += " '$($u.name)' x$($u.count)" }
    $s
}
# LEADERBOARDS, the ranking $multi: its rows have come from the server.
function Open-Board([bool]$multi) {
    $from = Fa-LogCount
    if (-not (Fa-WaitLog 'overlay: LEADERBOARDS' 1 0) -or (Fa-Overlay) -notmatch '^LEADERBOARDS') { if (-not (Fa-FocusTo '1B6F')) { throw "LEADERBOARDS could not be reached (highlight on $(Fa-Focus))" }; Nav-Keys 'space'; Start-Sleep -Seconds 2 }
    $no = Fa-OverlayTo $(if ($multi) { 's' } else { 'w' }) "^LEADERBOARDS, row $([int]$multi)\b"; if ($no) { throw $no }
    Nav-Keys 'space'; if (-not (Fa-WaitLog 'overlay: closed' 10 $from)) { throw 'the ranking was not chosen' }; Start-Sleep -Seconds 5
}
# A on the pilot the highlight is on: the page's line, once it has come.
function Open-Page { $from = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'overlay: pilot page' 20 $from)) { return "no page (highlight on $(Fa-Focus), overlay '$(Fa-Overlay)')" }; Start-Sleep -Milliseconds 700; Fa-Overlay }
function Same([string]$name, [string]$got, [string]$want) { Result $name $got.EndsWith($want) "the page: $got; the server: $want" }
try {
    Nav-PadsStart 1 | Out-Null
    $p = Fa-LaunchTest -Copy 'page' -Pad 1 -GameArgs @('--acfa_log_net=true')
    $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
    Go '' @('0006', '0007'); if ((Fa-Focus) -ne '0007') { Nav-Keys 'right'; [void](Fa-WaitFocus @('0007') 5) }
    Go '' @('1B58'); Go '1B58' @('1B6C', '1B6D', '1B71')
    $duel = @(Ask '/v1/leaderboard?limit=100&game=acfa&board=duel' | ForEach-Object { $_ }); $multi = @(Ask '/v1/leaderboard?limit=100&game=acfa&board=multi' | ForEach-Object { $_ })
    "  the server ranks $($duel.Count) pilots in 1 VS 1 and $($multi.Count) in MORE THAN 2 PILOTS"
    if ($duel.Count -lt 2 -or -not $multi.Count) { throw 'the server ranks too few pilots for this test' }
    Open-Board $false
    Same "the first pilot's page has the server's numbers and matches" (Open-Page) (Page-Line $duel[0])
    $no = Fa-OverlayTo 'l' '^pilot statistics' 3; Same "X: STATISTICS has the server's shots, average AP, parts and schematics" (Fa-Overlay) (Stat-Line $duel[0])
    $no = Fa-OverlayTo 'l' '^pilot page' 3; Result 'X again brings the matches back' (-not $no) $no
    $from = Fa-LogCount; Nav-Keys 'space'   # (BACK, the button the page starts on)
    Result 'BACK closes the page' (Fa-WaitLog 'overlay: closed' 5 $from) (Fa-Overlay)
    Start-Sleep -Seconds 1; Nav-Keys 'down'; Start-Sleep -Milliseconds 800
    Same "the second pilot's page has that pilot's numbers" (Open-Page) (Page-Line $duel[1])
    $from = Fa-LogCount; Nav-Keys 'backspace'; $shut = Fa-WaitLog 'overlay: closed' 5 $from; Start-Sleep -Seconds 1
    # (out of the ranking, to the ONLINE menu)
    for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '1B6F'; $i++) { if ((Fa-Focus) -in '0001', '0006') { Nav-Keys 'space' } else { Nav-Keys 'backspace' }; Start-Sleep -Milliseconds 1500 }
    Result 'B closes it too, and leaves the ranking for the ONLINE menu' ($shut -and (Fa-Focus) -eq '1B6F') "highlight on $(Fa-Focus)"
    Open-Board $true
    Same "MORE THAN 2 PILOTS: the first pilot's page has the server's numbers" (Open-Page) (Page-Line $multi[0])
    Nav-Keys 'backspace'; Start-Sleep -Seconds 1
    Result 'the game did not close or crash' ([bool](Get-Process -Id $p.Id -ErrorAction SilentlyContinue) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_pilot_page_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\pilot_page.log" -ErrorAction SilentlyContinue; Fa-StopTests 'page'; Nav-PadsStop }
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
