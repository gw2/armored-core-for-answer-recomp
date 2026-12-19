# Armored Core: For Answer: a second test controller (the game's player 2) for
# split-screen tests. Dot-source after tools\fa_nav.ps1, before the game is started (Nav-Launch then gives the copy both):
#
#   . tools\fa_nav.ps1; . tools\fa_pad2.ps1
#   Pad2-Keys 'enter,wait:2,space'     same key names as Nav-Keys (w/s/a/d, space = A, backspace = B, enter = START, ...)
#   Pad2-Off                           lets go of it (it stays connected, idle, until the pads quit)
#
# Both are private controllers (tools\testpad.ps1): pad 1 is player 1, pad 2 player 2 (--acfa_test_pad2), and Windows has none.
$script:LaunchPads = 2
function Pad2-Off { }
function Pad2-Keys([string]$keys) {
    $keep = $env:NAV_PAD; $env:NAV_PAD = '2'
    try { Nav-Keys $keys } finally { $env:NAV_PAD = $keep }
}
