# Armored Core: For Answer: a player with nothing but a mouse, for the tests that go through the menus with clicks. Dot-sourced after tools\fa_nav.ps1.
#   Middle <id>                      where a button of the screen that is up is: from the game's own log, its last "rect ok" line
#   Point <id>                       the pointer on it: $true when the highlight is there
#   Press <id> <then> [seconds]      a click on it, and the wait for what must come of it (a log line since the click, kept in $script:from)
#   On '<id>|<id>'                   the log line for the highlight on one of these
#   Answer <id> <then> [seconds]     a question: the pointer on its other button, then on this one (the highlight must follow), and a click on it.
#                                    -Alone: a note with one button
#   Type-Name <text>                 the on-screen keyboard: the text typed over what is there, and OK, all with clicks
#   Back <then> [seconds]            a right click beside everything
$script:who = 'the game'
function On([string]$Ids) { "state: dialog \w+ focus ($Ids)\b" }
function Middle([string]$Id) {
    $m = Select-String -LiteralPath $script:FaLog -Pattern "id $Id flags \w+ rect ok \((-?\d+),(-?\d+)\)-\((-?\d+),(-?\d+)\)" | Select-Object -Last 1
    if (-not $m) { throw "$($script:who): the log has no place for the button $Id" }
    $g = $m.Matches[0].Groups; @((([int]$g[1].Value + [int]$g[3].Value) / 2), (([int]$g[2].Value + [int]$g[4].Value) / 2), [int]$g[1].Value, [int]$g[3].Value)
}
function Point([string]$Id) { $p = Middle $Id; Fa-MouseTo $p[0] $p[1]; [bool](Fa-WaitFocus @($Id) 2) }
# (each of these under the pointer, one after the other: those that were not)
function Not-Pointed([string[]]$Ids) { @($Ids | Where-Object { -not (Point $_) }) }
function Click-For([double]$X, [double]$Y, [string]$Then, [double]$Seconds = 20, [string]$What = '') {
    $script:from = Fa-LogCount; Fa-Click $X $Y
    if ($Then -and -not (Fa-WaitLog $Then $Seconds $script:from)) { throw "$($script:who): after a click on $(if ($What) { $What } else { "$X,$Y" }) the log does not say '$Then' (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 900
}
function Press([string]$Id, [string]$Then, [double]$Seconds = 20) { $p = Middle $Id; Click-For $p[0] $p[1] $Then $Seconds $Id }
function Back([string]$Then, [double]$Seconds = 10) { Fa-MouseTo 1240 690; $script:from = Fa-LogCount; Fa-RightClick; $r = Fa-WaitLog $Then $Seconds $script:from; Start-Sleep -Milliseconds 700; [bool]$r }
# A question's box is as high as its text, and the log has its buttons before the box has its size: so the pointer looks for them, down the places they
# can have. Two buttons are always at 535 and 745 across, one at 640.
function Answer([string]$Id, [string]$Then = '', [double]$Seconds = 20, [switch]$Alone) {
    if (-not (Fa-WaitFocus @('0001', '0002', '0006', '0007') $Seconds)) { throw "$($script:who): no question came up (highlight on $(Fa-Focus))" }
    Start-Sleep -Milliseconds 900
    $left = $Id -in '0001', '0006'; $other = @{ '0001' = '0002'; '0002' = '0001'; '0006' = '0007'; '0007' = '0006' }[$Id]
    foreach ($y in 383, 443, 409, 472, 427) {
        if ($Alone) {
            $script:from = Fa-LogCount; Fa-Click 640 $y; if (-not (Fa-WaitLog "mouse menu: press $Id" 1 $script:from)) { continue }
        } else {
            Fa-MouseTo $(if ($left) { 745 } else { 535 }) $y; if (-not (Fa-WaitFocus @($other) 0.8)) { continue }
            Fa-MouseTo $(if ($left) { 535 } else { 745 }) $y; if (-not (Fa-WaitFocus @($Id) 2)) { throw "$($script:who): the question's $Id does not take the pointer (highlight on $(Fa-Focus))" }
            $script:from = Fa-LogCount; Fa-Click
            if (-not (Fa-WaitLog "mouse menu: press $Id" 3 $script:from)) { throw "$($script:who): a click on the question's $Id did not press it (highlight on $(Fa-Focus))" }
        }
        if ($Then -and -not (Fa-WaitLog $Then $Seconds $script:from)) { throw "$($script:who): after the question's $Id the log does not say '$Then' (highlight on $(Fa-Focus))" }
        Start-Sleep -Milliseconds 700
        return
    }
    throw "$($script:who): the pointer found no button $Id on the question (highlight on $(Fa-Focus))"
}
# (the keys' places: BuildKeys, acfa\src\acfa_keyboard.cpp)
function Type-Name([string]$Text) {
    $end = (Get-Date).AddSeconds(15); while ((Get-Date) -lt $end -and (Fa-Overlay) -notmatch '^keyboard, key') { Start-Sleep -Milliseconds 100 }
    if ((Fa-Overlay) -notmatch '^keyboard, key') { throw "$($script:who): no keyboard ($(Fa-Overlay))" }
    Start-Sleep -Milliseconds 600
    for ($i = 0; $i -lt 40 -and (Fa-Overlay) -notmatch "text ''"; $i++) { Fa-Click 730 553 }
    foreach ($c in $Text.ToCharArray()) { $p = Fa-KeyPlace "$c"; if (-not $p) { throw "no key for '$c'" }; Fa-Click (280 + 80 * $p[1]) (317 + 58 * $p[0]) }
    if ((Fa-Overlay) -cnotmatch "text '$([regex]::Escape($Text))'") { throw "$($script:who): the keyboard has another text ($(Fa-Overlay))" }
    $script:from = Fa-LogCount; Fa-Click 981 553; if (-not (Fa-WaitLog 'overlay: closed \(accepted\)' 5 $script:from)) { throw "$($script:who): a click on OK did not take the name ($(Fa-Overlay))" }
}
# A movie or a briefing: clicks until the highlight is on one of these.
function Click-Past([string[]]$Ids, [int]$Seconds = 60) {
    $end = (Get-Date).AddSeconds($Seconds); while ((Get-Date) -lt $end) { if (Fa-WaitFocus $Ids 1.5) { Start-Sleep -Milliseconds 900; return }; if ((Fa-Focus) -eq '0000') { Fa-Click 900 600 } }
    throw "$($script:who): $($Ids -join ' or ') did not come up (highlight on $(Fa-Focus))"
}
