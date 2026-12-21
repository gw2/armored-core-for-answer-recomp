# A check of a copy's own mouse and keyboard (--acfa_test_input, acfa\src\acfa_test_input.cpp; tools\nav.ps1 Nav-Input), as in Armored
# Core 4 (tests\test_input_check.ps1 there): one copy, with its own pad and test input, at the title. It must ignore the real mouse and
# keyboard (Windows messages posted straight to its window, the way the real devices reach it; the person's pointer is not moved and no
# real key is pressed) and take its test input: a click passes PRESS START, a key (S, the left stick down of the keyboard emulation)
# moves the title menu's highlight. A control copy without test input first shows that the posted messages do reach a copy that has
# none. Prints each check; the exit code is the number of failures.
#
#   powershell -File tests\fa_test_input_check.ps1
#   ... -Count   prints how many checks it makes (11), and runs nothing (tools\run_tests.ps1 counts every total before a run)
param([switch]$Count)
$Declared = 11
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
$env:NAV_PADS_DIR = "$root\work\pads_inputcheck"   # (pads of its own: another test run may be using work\pads)
. "$root\tools\fa_nav.ps1"
$fails = 0; $checks = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { $script:checks++; if ($ok) { "ok    $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
Add-Type -AssemblyName System.Windows.Forms
function Lines { @(Get-Content $script:FaLog -ErrorAction SilentlyContinue) }
function Since([int]$n, [string]$pat) { @(Lines | Select-Object -Skip $n | Where-Object { $_ -match $pat }) }
function Post-Click([IntPtr]$h) {   # (the real mouse's way in: WM_MOUSEMOVE 0x200, WM_LBUTTONDOWN / UP 0x201 / 0x202 at 600,300 of the client area)
    $lp = [IntPtr](300 * 65536 + 600)
    foreach ($m in 0x200, 0x201, 0x202) { [Drv]::PostMessage($h, $m, [IntPtr]$(if ($m -eq 0x201) { 1 } else { 0 }), $lp) | Out-Null; Start-Sleep -Milliseconds 120 }
}
try {
    $slots = @(Nav-PadsStart 1)
    # The control: a copy WITHOUT test input does take those posted messages (so "nothing happens" below means something).
    $env:NAV_NO_TEST_INPUT = '1'
    Fa-LaunchTest -Copy 'inputcheck' -Pad 1 -GameArgs @('--acfa_skip_intro=true') | Out-Null   # (a test of the test's own mouse and keyboard: the short start will do)
    Remove-Item Env:NAV_NO_TEST_INPUT
    Check 'control: the copy reaches the title' (Fa-WaitLog 'movie open: .*title_nosound' 90 0)
    Start-Sleep -Seconds 3
    $n = @(Lines).Count
    Post-Click (Nav-Game).MainWindowHandle
    $end = (Get-Date).AddSeconds(6); while (-not (Since $n 'PRESS START taken|skipping the Xbox Live regulation check').Count -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 200 }
    Check 'control: without test input, a click posted to the window passes PRESS START' ((Since $n 'PRESS START taken|skipping the Xbox Live regulation check').Count -gt 0)
    Fa-StopTests 'inputcheck'; Start-Sleep -Seconds 1
    $script:InputOf = @{}
    # The copy with its own test input (mnk_mode: the keyboard emulation of the pad, so a key moves the title menu).
    Fa-LaunchTest -Copy 'inputcheck' -Pad 1 -GameArgs @('--mnk_mode=true', '--acfa_skip_intro=true') | Out-Null
    Check 'the copy was started with its own test input' ([bool](Nav-InputDir)) "dir: $(Nav-InputDir)"
    Check 'the copy reaches the title' (Fa-WaitLog 'movie open: .*title_nosound' 90 0)
    Check 'the copy says the real mouse and keyboard are ignored' ((Since 0 'test input: on, from').Count -gt 0)
    Start-Sleep -Seconds 3
    $h = (Nav-Game).MainWindowHandle
    $n = @(Lines).Count
    Post-Click $h
    [Drv]::PostMessage($h, 0x100, [IntPtr]0x0D, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds 80; [Drv]::PostMessage($h, 0x101, [IntPtr]0x0D, [IntPtr]0xC0000001) | Out-Null
    Start-Sleep -Seconds 3
    Check 'a real mouse click and key do nothing (still at PRESS START)' ((Since $n 'PRESS START taken|skipping the Xbox Live regulation check').Count -eq 0) ((Since $n 'mouse menu|PRESS START') -join ' / ')
    # The test input: a click passes PRESS START
    $n = @(Lines).Count
    $c = Nav-ClientPoint 640 400
    Fa-MouseTo 640 400
    $at = [Windows.Forms.Cursor]::Position; $rc = Nav-Rect   # (the real pointer, right after the test's own went there)
    Fa-Click
    $end = (Get-Date).AddSeconds(8); while (-not (Since $n 'PRESS START taken|skipping the Xbox Live regulation check').Count -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 200 }
    Check 'the test input''s moves and click reach the game' ((Since $n 'test input: click left').Count -gt 0)
    Check 'the test input''s click passes PRESS START' ((Since $n 'PRESS START taken|skipping the Xbox Live regulation check').Count -gt 0)
    $menu = Fa-WaitFocus @('01F4', '01F5', '01F6') 20
    Check 'the title menu comes up' $menu "highlight on $(Fa-Focus)"
    Nav-Shot 'fa_test_input_check_title' | Out-Null
    Start-Sleep -Seconds 2
    $was = Fa-Focus
    Nav-Strokes 's' | Out-Null   # (S: the left stick down, the keyboard emulation's default)
    $end = (Get-Date).AddSeconds(4); while ((Fa-Focus) -eq $was -and (Get-Date) -lt $end) { Start-Sleep -Milliseconds 150 }
    Check 'the test input''s key (S, the left stick down) moves the title menu''s highlight' ((Fa-Focus) -and (Fa-Focus) -ne $was) "was $was, now $(Fa-Focus)"
    # (the person may be using their mouse meanwhile: the real pointer must not be where the test's went, not that it stood still. The
    # title bar and borders lie between the window's corner and the client area's: anywhere within them counts as there)
    $dx = $at.X - ($rc.L + $c[0]); $dy = $at.Y - ($rc.T + $c[1])
    Check 'the person''s pointer was not moved to where the test''s went' ($dx -lt -2 -or $dx -gt 12 -or $dy -lt -2 -or $dy -gt 48) "the pointer is at $at, the test's went to $($c -join ',') in the window at $($rc.L),$($rc.T)"
} catch { Check 'the check ran' $false "$_" }
finally { Fa-StopTests 'inputcheck'; Nav-PadsStop }
""
"$checks checks, $fails failed"
if ($checks -ne $Declared) { "this run made $checks checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
