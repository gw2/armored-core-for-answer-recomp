# Armored Core: For Answer, SYSTEM LINK by a typed address, and the pilots' names in its lobby: two copies on this PC that do not find each other by
# themselves (each has an address of its own, and no list of addresses to search). Copy 1 makes a match. Copy 2 opens SYSTEM, NETWORK with the pad,
# sets FIND MATCHES to BY ADDRESS, types copy 1's address on the PC keyboard (the only thing that field takes) and keeps it with OK; then ENTER MATCH
# must find the match. Each plays with a saved pilot of its own name (without a save the game itself calls the pilot "Unknown"): each must have the other's.
# (No server: SYSTEM LINK has none.)
#
#   powershell -File tools\run_tests.ps1 -ByAddress        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count, [int]$Worker = 0, [int]$CopyPid = 0)
$Declared = 7
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
function Log-Of([int]$n) { "$env:USERPROFILE\acfa_test_addr$n\run.log" }
function Use-Copy([int]$n, [int]$id) { $env:NAV_PID = "$id"; $env:NAV_PAD = "$n"; $env:NAV_LOG = (Log-Of $n); $script:FaLog = $env:NAV_LOG; $script:who = "copy $n" }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "$($script:who): could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'
    if ($Id -and $Then -and -not (Fa-WaitFocus $Then 6) -and (Fa-Focus) -eq $Id) { Fa-Note RETRY "$($script:who): A on $Id did nothing in 6 s: pressed again"; Nav-Keys 'space' }
    if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "$($script:who): after $Id the highlight is on $(Fa-Focus), not on $($Then -join ' or ')" }
    Start-Sleep -Milliseconds 700
}
if ($Worker) {   # --- one copy's way to MULTI with its save, both at the same time
    $env:NAV_PID = "$CopyPid"; $env:NAV_PAD = "$Worker"; $env:NAV_LOG = Log-Of $Worker
    . "$root\tools\fa_nav.ps1"; Use-Copy $Worker $CopyPid; Nav-PadConnect
    try {
        $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
        if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
        if (-not (Fa-FocusTo '01F6')) { throw "MULTIPLAYER could not be highlighted (highlight on $(Fa-Focus))" }
        Nav-Keys 'space'; Start-Sleep -Seconds 6                                                    # "Load game progress?"
        Nav-Keys 'space'; if (-not (Fa-WaitFocus @('23F0') 15)) { throw "the saves did not come up (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; Nav-Keys 'space'; Start-Sleep -Seconds 3; Nav-Keys 'space'; Start-Sleep -Seconds 4
        for ($i = 0; $i -lt 6 -and (Fa-Focus) -ne '1B58'; $i++) { Nav-Keys 'space'; Start-Sleep -Seconds 2 }
        if (-not (Fa-WaitFocus @('1B58') 10)) { throw "MULTI did not come up (highlight on $(Fa-Focus))" }
        "copy ${Worker}: at MULTI"; exit 0
    } catch { "copy ${Worker}: $_"; exit 1 }
}
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
. "$root\tools\fa_nav.ps1"
$all = 1, 2; $id = @{}; $names = 'addr1', 'addr2'; $address = $FaPair.IpA
$work = "$root\work\address"; New-Item -ItemType Directory -Force $work | Out-Null
function Called([int]$n) { @(Select-String -LiteralPath (Log-Of $n) -Pattern "state: the lobby's player \d+ is called '(.*)'" | ForEach-Object { $_.Matches[0].Groups[1].Value } | Select-Object -Unique) }
try {
    Nav-PadsStart 2 | Out-Null
    foreach ($n in $all) {
        # (a new folder, so no address from the last time, with a copy of the test save whose pilot is under a name of their own: at 0x7B0C, two bytes a letter)
        $folder = Fa-TestFolder $names[$n - 1]; Remove-Item $folder -Recurse -Force -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force $folder | Out-Null; Set-Content "$folder\online.txt" "port=$($FaPair.Port)`nserver=acmp.duckdns.org" -Encoding ascii; Copy-Item "$script:FaSeed\B13EBABEBABEBABE" "$folder\B13EBABEBABEBABE" -Recurse
        foreach ($save in Get-ChildItem "$folder\B13EBABEBABEBABE" -Recurse -Filter 'APGD.DAT') { $bytes = [IO.File]::ReadAllBytes($save.FullName); $letters = [Text.Encoding]::BigEndianUnicode.GetBytes("Address$n$([char]0)"); [Array]::Copy($letters, 0, $bytes, 0x7B0C, $letters.Length); [IO.File]::WriteAllBytes($save.FullName, $bytes) }
        $p = Fa-LaunchTest -Copy $names[$n - 1] -Pad $n -Spot 'AB'[$n - 1] -KeepData -GameArgs @('--acfa_log_net=true', "--acfa_net_ip=127.0.0.$($FaPair.Ip1 - 1 + $n)"); $id[$n] = $p.Id
    }
    $run = @(foreach ($n in $all) { $w = Start-Process powershell -PassThru -WindowStyle Hidden -RedirectStandardOutput "$work\boot$n.txt" -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Worker', $n, '-CopyPid', $id[$n]; $null = $w.Handle; $w })
    $run | Wait-Process -Timeout 180 -ErrorAction SilentlyContinue
    foreach ($n in $all) { Get-Content "$work\boot$n.txt" | ForEach-Object { "  $_" } }
    $there = -not @($run | Where-Object { -not $_.HasExited -or $_.ExitCode }).Count
    Result 'both copies reach MULTI' $there; if (-not $there) { throw 'no way on' }
    Use-Copy 1 $id[1]; Go '1B59' @('1B78', '1B79'); Go '1B79' @('1B88') 15; Nav-Keys 'up'; Start-Sleep -Milliseconds 500; Go '' @('1B8A') 30
    # copy 2 as it is, on LOCAL NETWORK: it does not find the match, so the address is what finds it later
    Use-Copy 2 $id[2]; Go '1B59' @('1B78', '1B79'); Go '1B78'; $found = Fa-WaitFocus @('1B8A') 15; "  copy 2 on LOCAL NETWORK: highlight on $(Fa-Focus)"
    Result 'without the address the match is not found' (-not $found) "highlight on $(Fa-Focus)"; if ($found) { throw 'the address has nothing to show' }
    $end = (Get-Date).AddSeconds(45); while ((Get-Date) -lt $end -and (Fa-Focus) -notin '1B58', '1B59') { if ((Fa-Focus) -in '0001', '0006') { Nav-Keys 'space' } elseif ((Fa-Focus) -ne '0000') { Nav-Keys 'backspace' }; Start-Sleep -Milliseconds 1500 }
    # (MULTIPLAYER itself has no SYSTEM: the nearest one is ONLINE's)
    Go '1B58' @('1B6C', '1B6D', '1B71') 40 'w'; Go '1B5C' @('2328', '2329') 20 'w'
    Go '2403' @('2410'); $f = Fa-LogCount; Nav-Keys 'right'
    if (-not (Fa-WaitLog "page 'NETWORK' .*BY ADDRESS" 5 $f)) { throw 'FIND MATCHES did not go to BY ADDRESS' }
    Go '2411'; Start-Sleep -Milliseconds 800
    foreach ($c in $address.ToCharArray()) { Nav-Keys "kb:$(if ("$c" -eq '.') { 'period' } else { $c })"; Start-Sleep -Milliseconds 250 }
    Nav-Keys 'kb:enter'; Start-Sleep -Seconds 1
    $kept = Go '2430'; $toml = "$(Get-Content "$(Fa-TestFolder $names[1])\acfa.toml" -Raw)"
    Result 'NETWORK takes BY ADDRESS and the address, and keeps them' ($toml -match "acfa_net_peers = `"$([regex]::Escape($address))`"") "$([regex]::Match($toml, 'acfa_net_peers = .*').Value)"
    # (back out of SYSTEM and of ONLINE, whose "LEAVE ONLINE?" is answered with OK)
    for ($i = 0; $i -lt 14 -and (Fa-Focus) -notin '1B58', '1B59'; $i++) { switch (Fa-Focus) { '0000' { } '0001' { Nav-Keys 'space' } '0002' { Nav-Keys 'left' } default { Nav-Keys 'backspace' } }; Start-Sleep -Milliseconds 1500 }
    Go '1B59' @('1B78', '1B79') 20 'w'; Go '1B78'
    Result 'ENTER MATCH finds the match at that address' (Fa-WaitFocus @('1B8A') 45) "highlight on $(Fa-Focus)"
    Start-Sleep -Seconds 4
    # the host opens MEMBERS, the list of the players (the one who joined has only READY and LEAVE to choose in SYSTEM LINK)
    foreach ($n in 1) { Use-Copy $n $id[$n]; if ((Fa-Focus) -eq '1B8A') { Go '1B96' @('1B8D', '1B8E', '1B8F', '1B93') 15; Start-Sleep -Seconds 1; $env:NAV_PID = "$($id[$n])"; Nav-Shot "address\members$n" | Out-Null } }
    $c1 = @(Called 1); $c2 = @(Called 2); "  copy 1 calls the players: $($c1 -join ', '); copy 2: $($c2 -join ', ')"
    Result 'each player has a name, and none is Unknown' ($c1.Count -eq 2 -and $c2.Count -eq 2 -and -not (@($c1 + $c2) -notmatch '^Address[12]$')) "copy 1: $($c1 -join ', '); copy 2: $($c2 -join ', ')"
    Result 'and both copies have the same two' ((($c1 | Sort-Object) -join '|') -ceq (($c2 | Sort-Object) -join '|')) "copy 1: $($c1 -join ', '); copy 2: $($c2 -join ', ')"
    Result 'neither copy closed or crashed' (-not @($all | Where-Object { -not (Get-Process -Id $id[$_] -ErrorAction SilentlyContinue) -or (Select-String -LiteralPath (Log-Of $_) -Pattern '\[acfa\] crash:' -Quiet) }).Count)
} catch { "stopped: $_"; foreach ($n in $all) { if ($id[$n]) { $env:NAV_PID = "$($id[$n])"; Nav-Shot "address\stuck$n" | Out-Null } } } finally {
    foreach ($n in $all) { Copy-Item (Log-Of $n) "$work\copy$n.log" -ErrorAction SilentlyContinue }
    Fa-StopTests $names; Nav-PadsStop
}
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
