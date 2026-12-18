# Holds one ViGEm virtual Xbox pad and sets its sticks / triggers from work\padhold.txt (polled every 100 ms):
#   "LX LY RX RY LT RT [Button,Button..]" (buttons: Xbox360Button names, e.g. RightShoulder)  (sticks -32768..32767, triggers 0..255); the word "quit" ends it.
#   Its pad is a test pad of its own: its XInput slot is written to work\padhold.slot, and the copies that are to get its input are started
#   with --acfa_test_pad=<that slot> (both copies the same slot: a two-copy test where every pilot does the same thing). A pad Windows
#   gave no slot (255) is refused: it would be heard by nobody.
$root = Split-Path $PSScriptRoot -Parent
Add-Type -Path "$root\work\vigem\lib\netstandard2.0\Nefarius.ViGEm.Client.dll"
$client = New-Object Nefarius.ViGEm.Client.ViGEmClient
$pad = $client.CreateXbox360Controller()
$pad.Connect()
$slot = -1; $end = (Get-Date).AddSeconds(5)
while ($slot -lt 0 -and (Get-Date) -lt $end) { try { $slot = [int]$pad.UserIndex } catch { Start-Sleep -Milliseconds 100 } }
if ($slot -lt 0 -or $slot -gt 3) { $pad.Disconnect()
Remove-Item "$root\work\padhold.slot" -ErrorAction SilentlyContinue; Remove-Item "$root\work\padhold.slot" -ErrorAction SilentlyContinue; throw "the pad got no controller slot (slot $slot): Windows has four, and other pads hold them" }
Set-Content "$root\work\padhold.slot" $slot
$f = "$root\work\padhold.txt"
Set-Content $f "0 0 0 0 0 0"
$bt = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Button]; $names = @($bt.GetFields('Public,Static') | % { $_.Name })
$ax = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Axis]; $sl = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Slider]
while ($true) {
    $t = (Get-Content $f -ErrorAction SilentlyContinue | Select-Object -First 1)
    if ($t -eq 'quit') { break }
    $v = $t -split '\s+'
    if ($v.Count -ge 6) {
        $pad.SetAxisValue($ax::LeftThumbX, [int16]$v[0]); $pad.SetAxisValue($ax::LeftThumbY, [int16]$v[1])
        $pad.SetAxisValue($ax::RightThumbX, [int16]$v[2]); $pad.SetAxisValue($ax::RightThumbY, [int16]$v[3])
        $pad.SetSliderValue($sl::LeftTrigger, [byte]$v[4]); $pad.SetSliderValue($sl::RightTrigger, [byte]$v[5])
    }
    $want = if ($v.Count -ge 7) { $v[6] -split ',' } else { @() }
    foreach ($n in $names) { $pad.SetButtonState($bt.GetField($n).GetValue($null), ($want -contains $n)) }
    Start-Sleep -Milliseconds 100
}
$pad.Disconnect()
Remove-Item "$root\work\padhold.slot" -ErrorAction SilentlyContinue
