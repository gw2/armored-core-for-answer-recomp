# Armored Core: For Answer: tries mouse steps on a running game and prints
# what the game reported after each (the highlight, and the mouse code's own
# lines). For finding out how a screen answers before a test is written.
#
#   tools\fa_probe.ps1 'hover 200,133; click 200,133 3000; shot name; right 2000; dump; pad:space,wait:1'
#
# Steps are the menu suite's (hover / click x,y [ms], right [ms], wheel n [ms],
# middle, side, wait ms, pad:keys), plus "shot <name>" (work\<name>.png) and
# "dump" (the top dialog's controls, in the log; printed with -Controls).
# The game must run with --acfa_log_state=true --acfa_log_mouse_menu=true.
param([string]$Steps, [switch]$Controls, [string]$Pattern = 'mouse menu: (?!key|dialog|no dialog)|state: ')
. "$PSScriptRoot\fa_nav.ps1"
foreach ($s in ($Steps -split ';')) {
    $s = $s.Trim(); if (-not $s) { continue }
    $n = Fa-LogCount
    $p = $s -split '\s+'
    $settle = 600
    if ($s -like 'pad:*') { Nav-Keys $s.Substring(4); Nav-PadDisconnect }
    else {
        switch ($p[0]) {
            'hover' { $xy = $p[1] -split ','; if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-MouseTo ([double]$xy[0]) ([double]$xy[1]) }
            'click' { $xy = $p[1] -split ','; if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-Click ([double]$xy[0]) ([double]$xy[1]) }
            'right' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-RightClick }
            'wheel' { if ($p.Count -gt 2) { $settle = [int]$p[2] }; Fa-Wheel ([int]$p[1]) }
            'middle' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-MiddleClick }
            'side' { if ($p.Count -gt 1) { $settle = [int]$p[1] }; Fa-SideClick 1 }
            'drag' { $a = $p[1] -split ','; $b = $p[2] -split ','; if ($p.Count -gt 3) { $settle = [int]$p[3] }; Fa-Drag ([double]$a[0]) ([double]$a[1]) ([double]$b[0]) ([double]$b[1]) }
            'wait' { $settle = [int]$p[1] }
            'shot' { Nav-Shot $p[1] | Out-Null; $settle = 0 }
            'dump' { Fa-Dump }
            'scan' { $r = Nav-Rect; [FaMs.Ms]::SetCursorPos($r.R - 40, $r.B - 40) | Out-Null; Start-Sleep -Milliseconds 150; [FaMs.Ms]::SetCursorPos($r.R - 3, $r.B - 3) | Out-Null; Start-Sleep -Milliseconds 400; [FaMs.Ms]::SetCursorPos($r.R - 300, $r.B - 300) | Out-Null }
            'raw' { Fa-MouseTo 1278 2; Start-Sleep -Milliseconds 300; Fa-MouseTo 1200 700 }
            'stick' { $xy = $p[2] -split ','; Fa-PadStick $p[1] ([double]$xy[0]) ([double]$xy[1]) ([int]$p[3]); Nav-PadDisconnect }
            'trig' { Fa-PadTrigger $p[1] ([int]$p[2]); Nav-PadDisconnect }
            default { throw "unknown step '$s'" }
        }
    }
    Start-Sleep -Milliseconds $settle
    $lines = @(Get-Content $script:FaLog | Select-Object -Skip $n)
    $out = @($lines | Where-Object { $_ -match $Pattern } | ForEach-Object { $_ -replace '^.*\[acfa\] ', '' } | Select-Object -Last 8)
    "== $s  -> focus $(Fa-Focus)"
    $out | ForEach-Object { "     $_" }
    if ($Controls -and $p[0] -eq 'dump') {
        $d = @($lines | Where-Object { $_ -match '\[acfa\]   |mouse menu: dialog' } | ForEach-Object { $_ -replace '^.*\[acfa\] ', '' })
        $head = $d | Where-Object { $_ -match '^mouse menu: dialog' } | Select-Object -First 1
        $last = -1; for ($i = 0; $i -lt $d.Count; $i++) { if ($d[$i] -eq $head) { $last = $i } }
        if ($last -ge 0) { $d[$last..($d.Count - 1)] | Where-Object { $_ -notmatch 'dialog \+20' } }
    }
}
