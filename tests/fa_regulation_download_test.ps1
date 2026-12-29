# Armored Core: For Answer: regulations 1.30 and 1.40 are downloaded when they are not there. One copy of its own, on its own folder and pad, which has
# none of them, started four times as a player starts it:
#   1  the server never answers (one of this script's, on this PC): the game goes on to its title menu, gives up after 5 s and uses the disc's
#   2  the server sends a wrong file of the right size (this script's too): nothing of it is kept
#   3  the real one, archive.org, and the download ends after the title is passed (acfa_regulations_test_delay): LOAD GAME takes it at once, and
#      OPTION > REGULATIONS has all six versions
#   4  started again: nothing is downloaded, and it is still used
# What happened comes from the game's log and its folder.
#   powershell -File tools\run_tests.ps1 -Regulation        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 12
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function At([string[]]$l, [string]$rx) { for ($i = 0; $i -lt $l.Count; $i++) { if ($l[$i] -match $rx) { return $i } }; return -1 }
function Time-Of([string[]]$l, [int]$i) { for (; $i -ge 0; $i--) { if ($l[$i] -match '^\[(\d{4}-\S+ [\d:.]+)\]') { return [datetime]::ParseExact($Matches[1], 'yyyy-MM-dd HH:mm:ss.fff', [Globalization.CultureInfo]::InvariantCulture) } } }
function Log-Lines { @(Get-Content $script:FaLog -ErrorAction SilentlyContinue) }
function Md5([string]$File) { "$((Get-FileHash -LiteralPath $File -Algorithm MD5 -ErrorAction SilentlyContinue).Hash)" }
function Ours { "$($l | Where-Object { $_ -match 'regulations: ' } | ForEach-Object { $_ -replace '^.*\[acfa\] ', '' } | Select-Object -Last 4)" }
$whole = '3A5D39B14131F217BD0DF107C942D7DD'   # REGU.DAT 1.40, the same as in a console's save
$dir = Fa-TestFolder 'regdownload'; $kept = "$dir\regulations\REGU.DAT"; $own = "$dir\B13EBABEBABEBABE\465307DA\00000001\REGULAT0000\REGU.DAT"
$asked = 'regulations: .*Downloading 1\.30 and 1\.40'; $title = 'title: skipping the Xbox Live regulation check'; $disc = "$title.*the disc's"; $theirs = "$title.*the downloaded file"
$server = New-Object Net.Sockets.TcpListener([Net.IPAddress]'127.0.0.4', 0); $server.Start(); $url = "http://127.0.0.4:$($server.LocalEndpoint.Port)/r"
$clients = New-Object Collections.Generic.List[object]
# Presses START until the title menu is up and the download has ended ($Until); $Wrong: the server answers each request with a wrong file.
function To-Title([string]$Until, [switch]$Wrong) {
    $end = (Get-Date).AddSeconds(60); $pressed = Get-Date; $l = @()
    while ((Get-Date) -lt $end -and (Nav-Game) -and ((At $l $Until) -lt 0 -or (At $l $title) -lt 0)) {
        while ($server.Pending()) {
            $c = $server.AcceptTcpClient(); $clients.Add($c)
            if ($Wrong) { $body = New-Object byte[] 307200; $h = [Text.Encoding]::ASCII.GetBytes("HTTP/1.1 200 OK`r`nContent-Length: $($body.Length)`r`nConnection: close`r`n`r`n"); $s = $c.GetStream(); $s.Write($h, 0, $h.Length); $s.Write($body, 0, $body.Length); $s.Flush() }
        }
        if ((At $l $title) -lt 0 -and ((Get-Date) - $pressed).TotalSeconds -ge 1.5) { Nav-Keys 'enter' | Out-Null; $pressed = Get-Date }
        Start-Sleep -Milliseconds 150; $l = Log-Lines
    }
    return $l
}
function Nothing-Kept { -not @(Get-ChildItem $dir -Recurse -File | Where-Object { $_.Name -match '^REGU\.DAT|\.download$|\.part$' }).Count }
try {
    Nav-PadsStart 1 | Out-Null
    $gone = 'Could not download regulations 1\.30 and 1\.40'
    Fa-LaunchTest -Copy 'regdownload' -Pad 1 -NoRegulations -GameArgs "--acfa_regulations_url=$url" | Out-Null
    $l = To-Title $gone; $a = At $l $asked; $g = At $l $gone; $t = if ($a -ge 0 -and $g -ge 0) { [math]::Round(((Time-Of $l $g) - (Time-Of $l $a)).TotalSeconds, 1) } else { -1 }
    Result 'a server that never answers is given up after 5 s' ($t -ge 4.5 -and $t -le 6) "after $t s; $(Ours)"
    $files = At $l 'game loaded the regulation file'
    Result 'meanwhile the game loads its files, and it goes on to the title menu with the disc''s regulations' ($a -ge 0 -and $files -gt $a -and $files -lt $g -and (At $l $disc) -ge 0) "asked line $a, files loaded $files, given up $g; $(Ours)"
    Copy-Item $script:FaLog "$root\work\regulation_download_1.log"; Fa-StopTests 'regdownload'; Start-Sleep -Milliseconds 500
    Result 'and nothing half downloaded is left' (Nothing-Kept)

    $bad = 'failed verification and was discarded'
    Fa-LaunchTest -Copy 'regdownload' -Pad 1 -KeepData -NoRegulations -GameArgs "--acfa_regulations_url=$url" | Out-Null
    $l = To-Title $bad -Wrong
    Result 'a wrong file is seen, and the disc''s regulations are used' ((At $l $bad) -ge 0 -and (At $l $disc) -ge 0) (Ours)
    Copy-Item $script:FaLog "$root\work\regulation_download_2.log"; Fa-StopTests 'regdownload'; Start-Sleep -Milliseconds 500
    Result 'and nothing of it is kept' (Nothing-Kept)

    # (30 s: a start takes about 15 s to the title menu, and the test waits there)
    $done = 'Downloaded and installed regulations 1\.30 and 1\.40'
    Fa-LaunchTest -Copy 'regdownload' -Pad 1 -KeepData -NoRegulations -GameArgs '--acfa_regulations_test_delay=30' | Out-Null
    $l = To-Title "$done|$gone|$bad"
    Result 'archive.org''s file is downloaded into the player''s folder, the same as a console''s' ((At $l $done) -ge 0 -and (Md5 $kept) -eq $whole) "$(Ours); REGU.DAT: $(Md5 $kept)"
    Result '(it came after the title was passed with the disc''s)' ((At $l $disc) -ge 0 -and (At $l $disc) -lt (At $l $done)) (Ours)
    $r = Fa-PadBoot; if ($r -ne 'at the mission menu') { throw $r }
    $l = Log-Lines
    Result 'LOAD GAME takes it, from the player''s own saves' ((At $l 'the downloaded file is used from now on') -ge 0 -and (Md5 $own) -eq $whole) "$(Ours); in the saves: $(Md5 $own)"
    if (-not (Fa-Goto 'REGULATIONS')) { throw "REGULATIONS: $script:FaWhy" }; Start-Sleep -Milliseconds 1200
    $seen = @(); for ($i = 0; $i -lt 9; $i++) {
        $f = Fa-LogCount; Nav-Keys 'right'; Start-Sleep -Milliseconds 900
        $v = Log-Lines | Select-Object -Skip $f | Select-String 'state: selector 23AA value (\d+)' | Select-Object -Last 1 | ForEach-Object { [int]$_.Matches[0].Groups[1].Value }
        if ($null -eq $v -or $seen -contains $v) { break }; $seen += $v }
    Result 'OPTION > REGULATIONS has all six, 1.00 to 1.40' ("$($seen | Sort-Object)" -eq '0 1 2 3 4 5') "versions seen: $($seen -join ', ')"
    Copy-Item $script:FaLog "$root\work\regulation_download_3.log"; Fa-StopTests 'regdownload'; Start-Sleep -Milliseconds 500

    # (the server that never answers again: a download would be seen)
    $saw = (Get-Item $kept).LastWriteTimeUtc
    Fa-LaunchTest -Copy 'regdownload' -Pad 1 -KeepData -GameArgs "--acfa_regulations_url=$url" | Out-Null
    $r = Fa-PadBoot; $l = Log-Lines
    Result 'started again, nothing is downloaded' ((At $l 'Regulations 1\.00 - 1\.40 are already installed') -ge 0 -and (At $l $asked) -lt 0 -and -not $server.Pending() -and (Get-Item $kept).LastWriteTimeUtc -eq $saw) (Ours)
    Result 'and the downloaded ones are used from the title on, up to the mission menu' ((At $l $theirs) -ge 0 -and $r -eq 'at the mission menu') "$r; $(Ours)"
    Result 'nothing crashed' ((Nav-Game) -and (At $l '\[acfa\] crash:|\[critical\]') -lt 0)
} catch { "stopped: $_"; Nav-Shot 'fa_regulation_download_stuck' | Out-Null } finally {
    Copy-Item $script:FaLog "$root\work\regulation_download_4.log" -ErrorAction SilentlyContinue
    Fa-StopTests 'regdownload'; Nav-PadsStop; foreach ($c in $clients) { $c.Close() }; $server.Stop()
}
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
