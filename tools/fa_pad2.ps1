# Armored Core: For Answer: a second virtual pad (the game's player 2) for
# split-screen tests. Dot-source after tools\fa_nav.ps1:
#
#   . tools\fa_nav.ps1; . tools\fa_pad2.ps1
#   Pad2-Keys 'enter,wait:2,space'     same key names as Nav-Keys (w/s/a/d, space = A, backspace = B, enter = START, ...)
#   Pad2-Off                           unplug it
#
# The first pad is plugged in too (and stays in while the second is), so the
# second one is the game's second controller.
$script:Pad2 = $null
function Pad2-Off { if ($script:Pad2) { try { $script:Pad2.Disconnect() } catch {}; $script:Pad2 = $null; Start-Sleep -Milliseconds 500 } }
function Pad2-Keys([string]$keys) {
    Nav-PadConnect
    if (-not $script:Pad2) {
        # (one more pad: the game's tests may use $script:MostPads at a time, tools\nav.ps1)
        if ((Nav-PadsInUse) + 1 -gt $script:MostPads) { throw "the game's tests may use $($script:MostPads) virtual pads at a time: $(Nav-PadsInUse) are up already, and player 2's would be one more" }
        $script:Pad2 = $script:PadClient.CreateXbox360Controller(); $script:Pad2.Connect(); Start-Sleep -Milliseconds 1500
    }
    $btn = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Button]
    foreach ($k in ($keys -split ',')) {
        $k = $k.Trim(); if (-not $k) { continue }
        if ($k -like 'wait:*') { Start-Sleep -Milliseconds ([int](1000 * [double]$k.Substring(5))); continue }
        $name = if ($script:PadMap.ContainsKey($k)) { $script:PadMap[$k] } else { $k }
        $b = $null
        foreach ($f in $btn.GetFields('Public,Static')) { if ($f.Name -ieq $name) { $b = $f.GetValue($null) } }
        if ($null -eq $b) { "Pad2-Keys: no button '$k'"; continue }
        $script:Pad2.SetButtonState($b, $true); Start-Sleep -Milliseconds 120; $script:Pad2.SetButtonState($b, $false); Start-Sleep -Milliseconds 180
    }
}
