# Armored Core: For Answer: the first starts with a bad network, with nothing downloaded yet (the controllers' mapping
# list; the regulations' download has a test of its own, fa_regulation_download_test.ps1): 1, the list's server never answers; 2, it sends a byte now and then and never ends. The game must
# not wait for it: it loads its files and reaches the title menu, gives the download up after 5 seconds (acfa_regulations_timeout, the limit of every
# download) and keeps nothing half downloaded. (Until 2026-12-21 a server that never answered held a download for 8 seconds.) One copy of its
# own, on its own folder and pad; the two servers are this script's, on this PC.
#   powershell -File tools\run_tests.ps1 -Startup        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 8
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function At([string[]]$l, [string]$rx) { for ($i = 0; $i -lt $l.Count; $i++) { if ($l[$i] -match $rx) { return $i } }; return -1 }
# When a line was written (a message's second line has no time of its own: the line before it has).
function Time-Of([string[]]$l, [int]$i) { for (; $i -ge 0; $i--) { if ($l[$i] -match '^\[(\d{4}-\S+ [\d:.]+)\]') { return [datetime]::ParseExact($Matches[1], 'yyyy-MM-dd HH:mm:ss.fff', [Globalization.CultureInfo]::InvariantCulture) } } }
function Took([string[]]$l, [int]$from, [int]$to) { if ($from -lt 0 -or $to -lt 0) { return -1 }; [math]::Round(((Time-Of $l $to) - (Time-Of $l $from)).TotalSeconds, 1) }
$silent = New-Object Net.Sockets.TcpListener([Net.IPAddress]'127.0.0.4', 0); $silent.Start()      # (Windows takes the connection, and nobody ever answers it)
$drip = New-Object Net.Sockets.TcpListener([Net.IPAddress]'127.0.0.4', 0); $drip.Start()
$clients = New-Object Collections.Generic.List[object]
$head = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 200 OK`r`nContent-Type: text/plain`r`nContent-Length: 600000`r`n`r`n")
$list = 'could not download the mapping list'; $title = 'title: skipping the Xbox Live regulation check'
# Starts the copy with the list at this port, feeds the dripping server, presses START until the title menu is up. Returns the log's lines.
function Start-Copy([int]$Port, [string]$Keep, [switch]$KeepData) {
    $script:p = Fa-LaunchTest -Copy 'startup' -Pad 1 -KeepData:$KeepData -GameArgs "--acfa_controller_db_url=http://127.0.0.4:$Port/c", '--acfa_list_settings=true'
    $end = (Get-Date).AddSeconds(60); $next = Get-Date; $pressed = Get-Date; $l = @()
    while ((Get-Date) -lt $end -and -not $script:p.HasExited -and ((At $l $list) -lt 0 -or (At $l $title) -lt 0)) {
        while ($drip.Pending()) { $c = $drip.AcceptTcpClient(); $c.GetStream().Write($head, 0, $head.Length); $clients.Add($c) }
        if ((Get-Date) -ge $next) { foreach ($c in $clients) { try { $c.GetStream().WriteByte(35) } catch { } }; $next = (Get-Date).AddSeconds(1) }
        if ((At $l $title) -lt 0 -and ((Get-Date) - $pressed).TotalSeconds -ge 1.5) { Nav-Keys 'enter' | Out-Null; $pressed = Get-Date }
        Start-Sleep -Milliseconds 150
        $l = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue)
    }
    Copy-Item $script:FaLog "$root\work\startup_$Keep.log" -ErrorAction SilentlyContinue
    return $l
}
function Judge([string[]]$l, [string]$what) {
    $asked = At $l 'no mapping list installed\. Downloading'; $gone = At $l $list; $loaded = At $l 'game loaded the regulation file'
    $t = Took $l $asked $gone
    Result "$what is given up after 5 s" ($t -ge 4.5 -and $t -le 6 -and "$($l -match $list)" -match 'timed out') "after $t s"
    Result "$what`: the game loads its files meanwhile, and START goes on to the title menu" ($asked -ge 0 -and $loaded -gt $asked -and $gone -gt $loaded -and (At $l $title) -ge 0) "asked line $asked, files loaded $loaded, given up $gone, title $(At $l $title)"
    Result "$what`: nothing half downloaded is left, and the game runs on" (-not @(Get-ChildItem (Fa-TestFolder 'startup') -Recurse -File | Where-Object { $_.Name -match '\.download$|^gamecontrollerdb\.txt$' }).Count -and -not $script:p.HasExited -and (At $l '\[acfa\] crash:') -lt 0)
}
try {
    Nav-PadsStart 1 | Out-Null
    Judge (Start-Copy $silent.LocalEndpoint.Port 'silent') 'a server that never answers'
    # (the four graphics settings the game adds to a settings file that does not name them, acfa_app.h; settings_list.txt: every setting as the game has it)
    $dir = Fa-TestFolder 'startup'; $toml = "$dir\acfa.toml"
    function Wrong([hashtable]$want) { $list = @(Get-Content "$dir\settings_list.txt" -ErrorAction SilentlyContinue); $text = "$(Get-Content $toml -Raw -ErrorAction SilentlyContinue)"
        @($want.Keys | Where-Object { @([regex]::Matches($text, "(?m)^$_ = `"?$($want[$_])`"?\s*$")).Count -ne 1 -or @($list -match "\| $_ \|.*\| now $($want[$_]) \|").Count -ne 1 } | ForEach-Object { "$_ ($(@($list -match "\| $_ \|") -replace ' \| allowed.*$', ''))" }) }
    $want = @{ execute_unclipped_draw_vs_on_cpu = 'true'; readback_resolve = 'fast'; clear_memory_page_state = 'false'; d3d12_submit_on_primary_buffer_end = 'false' }
    $bad = Wrong $want
    Result 'the four graphics settings For Answer needs are added to a new settings file, and the game has them' (-not $bad.Count) "wrong: $($bad -join '; ')"
    Fa-StopTests 'startup'; Start-Sleep -Milliseconds 500
    # (one of them turned on again by the player: it stays on. And a line only a version before 2026-12-22 wrote, the slow exact drawing path, with none of
    # the settings that replaced it: taken back)
    [IO.File]::WriteAllText($toml, ([IO.File]::ReadAllText($toml) -replace '(?m)^clear_memory_page_state = false', 'clear_memory_page_state = true' -replace '(?m)^execute_unclipped_draw_vs_on_cpu = true', 'render_target_path_d3d12 = "rov"')); $want.clear_memory_page_state = 'true'; $want.render_target_path_d3d12 = ''
    Judge (Start-Copy $drip.LocalEndpoint.Port 'drip' -KeepData) 'a server that sends a byte now and then'
    $bad = Wrong $want
    Result 'a graphics setting the player turned on again stays on, and the slow drawing path an older version chose is taken back' (-not $bad.Count) "wrong: $($bad -join '; ')"
} finally { Fa-StopTests 'startup'; Nav-PadsStop; foreach ($c in $clients) { $c.Close() }; $silent.Stop(); $drip.Stop() }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
