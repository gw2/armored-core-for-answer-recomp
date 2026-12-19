# Holds one private test controller (tools\testpad.ps1) and sets its sticks / triggers from work\padhold.txt (polled every 100 ms):
#   "LX LY RX RY LT RT [Button,Button..]" (buttons: e.g. RightShoulder)  (sticks -32768..32767, triggers 0..255); the word "quit" ends it.
#   Its pad is a test pad of its own: its number is written to work\padhold.slot, and the copies that are to get its input are started
#   with --acfa_test_pad=<that slot> (both copies the same slot: a two-copy test where every pilot does the same thing).
$root = Split-Path $PSScriptRoot -Parent
. "$PSScriptRoot\testpad.ps1"
$pad = New-TestPad; $slot = $pad.Slot
if ($slot -lt 0) { Remove-Item "$root\work\padhold.slot" -ErrorAction SilentlyContinue; throw "no number is free for the test controller" }
Set-Content "$root\work\padhold.slot" $slot
$f = "$root\work\padhold.txt"
Set-Content $f "0 0 0 0 0 0"
while ($true) {
    $t = (Get-Content $f -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($t -eq 'quit') { break }
    $v = $t -split '\s+'
    if ($v.Count -ge 6) {
        $pad.Axis('LeftThumbX', [int16]$v[0]); $pad.Axis('LeftThumbY', [int16]$v[1])
        $pad.Axis('RightThumbX', [int16]$v[2]); $pad.Axis('RightThumbY', [int16]$v[3])
        $pad.Slider('LeftTrigger', [byte]$v[4]); $pad.Slider('RightTrigger', [byte]$v[5])
    }
    $want = if ($v.Count -ge 7) { $v[6] -split ',' } else { @() }
    foreach ($n in $script:PadButtonNames) { $pad.Button($n, ($want -contains $n)) }
    Start-Sleep -Milliseconds 100
}
$pad.Disconnect()
Remove-Item "$root\work\padhold.slot" -ErrorAction SilentlyContinue
