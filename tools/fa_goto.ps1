# Armored Core: For Answer: starts a test copy of the game and walks it by pad to a screen of the menu map
# (tests\fa_menu_map.ps1), checking the highlight from the log after every press; or, with -Crawl, walks the
# menus by pad alone and writes what it finds next to what the map says.
#
#   tools\fa_goto.ps1 [-To <SCREEN>] [-NoLaunch] [-GameArgs ...]
#       <SCREEN>: title, or any screen of the map (MISSION, ACSIS, SYSTEM, VIDEO OPTIONS, COCKPIT, ...);
#       the old names menu, system and acsis still work. Default: the mission menu.
#   tools\fa_goto.ps1 -Crawl [-Screens <regex>] [-NoLaunch]
#       for every screen of the map (or those matching): goes there by pad; notes what is highlighted on arrival;
#       goes down the rows with the D-pad to the end and back up, noting each control; presses A on each row that
#       is not marked NoPress and notes what opens (the highlight and the log's state lines), then B, and notes
#       where that went. Writes work\fa_menu_crawl.txt: a line per finding, "ok" where the game agrees with the map,
#       "DIFF" where it does not, "NEW" for what the map does not have. Exit code: the number of DIFF lines.
#
# The copy is a test copy (Fa-LaunchTest): its own pad (tools\pads.ps1), its own save folder and log, muted, on the
# screen Armored Core 4 is not on. -NoLaunch drives the copy named by NAV_PID / NAV_LOG / NAV_PAD instead.
param([string]$To = 'MISSION', [switch]$Crawl, [string]$Screens = '', [string[]]$GameArgs = @(), [switch]$NoLaunch)
. "$PSScriptRoot\fa_nav.ps1"
$old = @{ menu = 'MISSION'; system = 'SYSTEM'; acsis = 'ACSIS' }
if ($old.ContainsKey($To.ToLower())) { $To = $old[$To.ToLower()] }
$map = Fa-Map
if (-not $Crawl -and $To -ne 'title' -and -not $map[$To]) { "the map has no screen '$To' (tests\fa_menu_map.ps1: $(@($map.Keys) -join ', '))"; exit 1 }

if (-not $NoLaunch) {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'goto' -Pad 1 -GameArgs $GameArgs | Out-Null
    if ($To -eq 'title' -and -not $Crawl) {
        if (-not (Fa-WaitLog 'movie open: .*title_nosound' 120 0)) { 'the title did not come up'; exit 1 }
        $up = $false
        for ($i = 0; $i -lt 30 -and -not $up; $i++) { Nav-Keys 'enter'; $up = Fa-WaitLog 'skipping the Xbox Live regulation check' 1 0 }
        if (-not $up -or -not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { "the title menu did not come up (highlight on $(Fa-Focus))"; exit 1 }
        'at the title menu'; exit 0
    }
    $r = Fa-PadBoot
    if ($r -ne 'at the mission menu') { $r; exit 1 }
} elseif (-not $env:NAV_PAD) { '-NoLaunch: NAV_PID, NAV_LOG and NAV_PAD must name a copy these tools started with its own pad'; exit 1 }

if (-not $Crawl) {
    if (Fa-Goto $To) { "at $To"; exit 0 } else { "could not reach ${To}: $script:FaWhy"; exit 1 }
}

# --- the crawler ---
$out = "$script:Root\work\fa_menu_crawl.txt"
$lines = New-Object System.Collections.ArrayList
function Note([string]$kind, [string]$screen, [string]$what) { $l = '{0,-5} [{1}] {2}' -f $kind, $screen, $what; [void]$lines.Add($l); $l }
# The control highlighted after a press, waiting for the highlight to move (up to $sec): '' if it did not.
function Press-Note([string]$key, [double]$sec = 2.5) {
    $n = Fa-LogCount; $before = Fa-Focus
    Nav-Keys (Fa-KeyOf $key)
    $end = (Get-Date).AddSeconds($sec)
    while ((Get-Date) -lt $end) { if ((Fa-LastFocusLine) -ge $n) { break }; Start-Sleep -Milliseconds 150 }
    Start-Sleep -Milliseconds 400
    $state = @(Get-Content $script:FaLog | Select-Object -Skip $n | Where-Object { $_ -match '\[acfa\] state: (grid|slider|selector|panel|layers|page|opened|design)' } |
               ForEach-Object { ($_ -replace '^.*\[acfa\] state: ', '') } | Select-Object -First 3)
    return @{ Focus = Fa-Focus; Moved = ((Fa-LastFocusLine) -ge $n); Before = $before; State = ($state -join ' | ') }
}
$t0 = Get-Date
foreach ($name in @($map.Keys)) {
    if ($Screens -and $name -notmatch $Screens) { continue }
    $s = $map[$name]
    if (-not (Fa-Goto $name)) { Note 'DIFF' $name "not reached by pad: $script:FaWhy"; if (-not (Fa-Goto 'MISSION')) { Note 'DIFF' $name 'and the mission menu could not be reached again: stopped'; break }; continue }
    $arrived = Fa-Focus
    if ($s.Arrive -like 'rx:*') { Note 'ok' $name "opened (its log line came); highlight $arrived" }
    elseif ($arrived -eq $s.Arrive) { Note 'ok' $name "opens on $arrived" } else { Note 'DIFF' $name "opens on $arrived, the map says $($s.Arrive)" }
    $ids = @(Fa-RowIds $s)
    # Down from the first row to the end, then up to the top: the controls in the order the D-pad visits them.
    if ($ids.Count -and -not (Fa-MoveTo $ids[0])) { Note 'DIFF' $name "the first row $($ids[0]) is not reached: $script:FaWhy" }
    $seen = @(Fa-Focus)
    for ($i = 0; $i -lt 30; $i++) { $r = Press-Note 'down' 1.2; if (-not $r.Moved -or $seen -contains $r.Focus) { if ($r.Moved) { $seen += "(wraps to $($r.Focus))" }; break }; $seen += $r.Focus }
    $down = $seen -join ' '
    $plain = ($seen | Where-Object { $_ -notlike '(wraps*' }) -join ' '   # (a list that wraps round is as the map says if its order is)
    if ($ids.Count) { if ($plain -eq ($ids -join ' ')) { Note 'ok' $name "down: $down" } else { Note 'DIFF' $name "down: $down ; the map: $($ids -join ' ')" } }
    else { Note 'NEW' $name "down from $arrived : $down" }
    $seen = @(Fa-Focus)
    for ($i = 0; $i -lt 30; $i++) { $r = Press-Note 'up' 1.2; if (-not $r.Moved -or $seen -contains $r.Focus) { if ($r.Moved) { $seen += "(wraps to $($r.Focus))" }; break }; $seen += $r.Focus }
    Note 'info' $name "up: $($seen -join ' ')"
    # A on each row (not NoPress, and not one that opens a screen of the map: those are crawled as screens), then B.
    $children = @($map.Values | Where-Object { $_.Parent -eq $name } | ForEach-Object From)
    foreach ($id in $ids) {
        if (@($s.NoPress) -contains $id -or $children -contains $id) { continue }
        $script:FaAt = $name
        if (-not (Fa-MoveTo $id)) { Note 'DIFF' $name "row $id not reached: $script:FaWhy"; continue }
        $a = Press-Note 'a' 3
        $b = Press-Note 'b' 3
        $what = if ($a.Moved) { "A on $id opens something: highlight $($a.Focus)$(if ($a.State) { "; $($a.State)" })" } else { "A on ${id}: nothing moved$(if ($a.State) { "; $($a.State)" })" }
        $back = if ($b.Focus -eq $id) { 'B comes back to it' } else { "B leaves the highlight on $($b.Focus)" }
        Note $(if ($a.Moved) { 'NEW' } else { 'info' }) $name "$what; $back"
        if ($b.Focus -ne $id) { $script:FaAt = ''; if (-not (Fa-Goto $name)) { Note 'DIFF' $name "lost after A/B on $id (highlight $(Fa-Focus))"; [void](Fa-Goto 'MISSION'); break } }
    }
    if ($s.Pages) {
        $r = Press-Note 'rb' 2; $l = Press-Note 'lb' 2
        Note 'info' $name "RB: $(if ($r.State) { $r.State } else { 'no state line' }); LB: $(if ($l.State) { $l.State } else { 'no state line' })"
    }
}
$diffs = @($lines | Where-Object { $_ -like 'DIFF*' }).Count
[void]$lines.Add("crawled in $([math]::Round(((Get-Date) - $t0).TotalMinutes, 1)) min; $diffs DIFF")
$lines | Set-Content $out
"$diffs DIFF (work\fa_menu_crawl.txt)"
exit $diffs
