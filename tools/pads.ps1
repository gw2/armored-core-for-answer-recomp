# Virtual Xbox pads for the tests (ViGEm), one for each copy of the game, kept connected until told to quit.
#
#   pads.ps1 -Count 2 [-Dir <folder>] [-Owner <pid>]      (start it hidden, see Nav-PadsStart in nav.ps1)
#
# -Owner: the script that started it. Once that script is gone AND no test copy of the game listens to one of these pads any more
# (acfa.exe started with --acfa_test_pad=<one of their slots>), the pads quit by themselves: a pad is never left holding one of Windows'
# four controller slots after a test, also not after one that was stopped or crashed. (While a copy still listens, they stay: fa_mp2 and
# fa_goto leave their copies up to be driven afterwards.)
#
# In the folder (work\pads):  slots.txt   the XInput slot of each pad, one per line: which controller a copy has to listen to
#                             <n>.press   "Button ms": pressed once, then the file is gone
#                             <n>.hold    "LX LY RX RY LT RT [Button,Button]": held until it changes (sticks -32768..32767, triggers 0..255)
#                             quit        ends it
param([int]$Count = 2, [string]$Dir = "$(Split-Path $PSScriptRoot -Parent)\work\pads", [int]$Owner = 0)
$root = Split-Path $PSScriptRoot -Parent
Add-Type -Path "$root\work\vigem\lib\netstandard2.0\Nefarius.ViGEm.Client.dll"
New-Item -ItemType Directory -Force $Dir | Out-Null
Remove-Item "$Dir\*" -ErrorAction SilentlyContinue
$client = New-Object Nefarius.ViGEm.Client.ViGEmClient
$buttons = @{}
foreach ($f in [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Button].GetFields('Public,Static')) { $buttons[$f.Name] = $f.GetValue($null) }
$ax = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Axis]; $sl = [Nefarius.ViGEm.Client.Targets.Xbox360.Xbox360Slider]
$pads = @()
for ($n = 1; $n -le $Count; $n++) {
    $pad = $client.CreateXbox360Controller(); $pad.Connect()
    $slot = -1; $end = (Get-Date).AddSeconds(5)
    while ($slot -lt 0 -and (Get-Date) -lt $end) { try { $slot = $pad.UserIndex } catch { Start-Sleep -Milliseconds 100 } }
    $pads += @{ Pad = $pad; Slot = $slot; Held = ''; Buttons = @() }
}
Set-Content "$Dir\slots.txt" ($pads | % { $_.Slot }) -Encoding ascii
$parent = $PID
$nextLook = (Get-Date).AddSeconds(1)
try {
    while (-not (Test-Path "$Dir\quit")) {
        if ($Owner -and (Get-Date) -ge $nextLook) {   # (the watchdog, once a second)
            $nextLook = (Get-Date).AddSeconds(1)
            if (-not (Get-Process -Id $Owner -ErrorAction SilentlyContinue)) {
                $mine = @($pads | ForEach-Object { $_.Slot })
                $heard = @(Get-CimInstance Win32_Process -Filter "Name='acfa.exe'" -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -match '--acfa_test_pad=(\d+)' -and $mine -contains [int]$Matches[1] })
                if (-not $heard.Count) { break }
            }
        }
        for ($i = 0; $i -lt $pads.Count; $i++) {
            $p = $pads[$i]; $n = $i + 1
            $press = "$Dir\$n.press"
            if (Test-Path $press) {
                $v = "$(Get-Content $press -ErrorAction SilentlyContinue | select -First 1)" -split '\s+'
                if ($v[0] -and $buttons.ContainsKey($v[0])) {
                    $p.Pad.SetButtonState($buttons[$v[0]], $true); Start-Sleep -Milliseconds $(if ($v.Count -gt 1) { [int]$v[1] } else { 70 })
                    $p.Pad.SetButtonState($buttons[$v[0]], $false)
                }
                if ($v[0]) { Remove-Item $press -ErrorAction SilentlyContinue }
            }
            $hold = "$(Get-Content "$Dir\$n.hold" -ErrorAction SilentlyContinue | select -First 1)"
            if ($hold -and $hold -ne $p.Held) {
                $v = $hold.Trim() -split '\s+'
                if ($v.Count -ge 6) {
                    $p.Pad.SetAxisValue($ax::LeftThumbX, [int16]$v[0]); $p.Pad.SetAxisValue($ax::LeftThumbY, [int16]$v[1])
                    $p.Pad.SetAxisValue($ax::RightThumbX, [int16]$v[2]); $p.Pad.SetAxisValue($ax::RightThumbY, [int16]$v[3])
                    $p.Pad.SetSliderValue($sl::LeftTrigger, [byte]$v[4]); $p.Pad.SetSliderValue($sl::RightTrigger, [byte]$v[5])
                    $want = @(if ($v.Count -gt 6) { $v[6] -split ',' })
                    foreach ($b in @($p.Buttons) + $want) { if ($b) { $p.Pad.SetButtonState($buttons[$b], ($want -contains $b)) } }
                    $p.Buttons = $want; $p.Held = $hold
                }
            }
        }
        Start-Sleep -Milliseconds 25
    }
} finally { foreach ($p in $pads) { $p.Pad.Disconnect() }; Remove-Item "$Dir\*" -ErrorAction SilentlyContinue }
