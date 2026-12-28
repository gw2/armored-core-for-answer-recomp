# Armored Core: For Answer: the sealed ONLINE match against what somebody else could send, in the real game, as players play it:
# two copies through ONLINE and the matchmaking server (tools\fa_mp2.ps1 -Online -Server: real menus, a virtual pad each, B joins
# A's listed room), and one of the security scripts of tests\tunnel at the same time.
#
#   powershell -File tests\fa_security_test.ps1 -Kind strangers|damage|replay|relay [-Server acmp.duckdns.org] [-UdpPort 443]   (the port of the server's address: where the copies send their UDP)
#
#   strangers  both in the lobby; tests\tunnel\strangers.py sends A (the host) for 20 s everything a stranger on the internet could,
#              without the keys. Both must still be in the lobby afterwards, and A must have answered nothing but HELLOs.
#   damage     the match played through the server only (--acfa_online_direct=false), B's UDP for the server through
#              tests\tunnel\path_proxy.py, which changes a tenth of the match's datagrams on the way. Both must refuse them and
#              play the match to its end. When the game takes READY back (it does under damage, as the match starts), it is pressed
#              again by that copy's pad, as a player would.
#   replay     the same, with path_proxy.py sending earlier datagrams again instead.
#   relay      the same match through the server only, nobody in between: it is played to its end.
#
# Prints each check and "n checks, n failed" (work\fa_security_<kind>.txt); the exit code is the number of failures.
#   ... -Count   prints how many checks it makes, and runs nothing (tools\run_tests.ps1 counts every total before a run)
param([Parameter(Mandatory)][ValidateSet('strangers', 'damage', 'replay', 'relay')][string]$Kind, [string]$Server = 'acmp.duckdns.org',
      [int]$UdpPort = 443, [int]$MatchMinutes = 8, [switch]$Count)
$Declared = @{ strangers = 5; damage = 8; replay = 8; relay = 6 }[$Kind]
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$logA = $FaPair.LogA; $logB = $FaPair.LogB
$out = "$root\work\fa_security_$Kind.txt"
$res = @(); $fails = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
# How many sealed datagrams a copy's log says it refused (tunnel_core.cpp: "<n> sealed datagrams refused ...").
function Refused([string]$log) { $n = 0; foreach ($m in (Select-String -LiteralPath $log -Pattern '(\d+) sealed datagrams refused' -ErrorAction SilentlyContinue)) { $n += [int]$m.Matches[0].Groups[1].Value }; $n }
function MatchOver([string]$log) { [bool](Select-String -LiteralPath $log -SimpleMatch 'online: match over' -Quiet -ErrorAction SilentlyContinue) }
$proxy = $null
try {
    $mp2 = @{ Online = $true; Server = $Server; Join = $true }   # (named: an array splat hands '-Server' over as a value)
    if ($Kind -ne 'strangers') {
        $mp2.Ready = $true; $mp2.Fight = $true; $mp2.GameArgs = @('--acfa_online_direct=false')
        if ($Kind -ne 'relay') {
            $port = 5120
            $proxy = Start-Process python -PassThru -WindowStyle Hidden -RedirectStandardOutput "$root\work\fa_security_proxy_$Kind.txt" -RedirectStandardError "$root\work\fa_security_proxy_$Kind.err" `
                -ArgumentList '-I', '-u', "`"$root\tests\tunnel\path_proxy.py`"", "$($FaPair.IpB):$port", $Server, $UdpPort, $Kind, '0.1'
            $mp2.ViaB = "$($FaPair.IpB):$port"   # (B's own test address)
        }
    }
    $said = @(& "$root\tools\fa_mp2.ps1" @mp2 2>&1 | ForEach-Object { "$_" })
    $said | ForEach-Object { "      $_" }
    Check 'both in the lobby through ONLINE and the server' (($said -match '^B: in the lobby').Count -gt 0) (($said | Select-Object -Last 2) -join ' | ')
    $a = Get-Process -Id ([int](($said -match '^A pid (\d+)')[0] -replace '^A pid (\d+).*', '$1')) -ErrorAction SilentlyContinue
    $b = Get-Process -Id ([int](($said -match '^B pid (\d+)')[0] -replace '^B pid (\d+).*', '$1')) -ErrorAction SilentlyContinue
    if ($Kind -eq 'strangers') {
        $hostPort = (Select-String -LiteralPath $logA -Pattern '\[tunnel\] open on port (\d+) \(host\)' | Select-Object -Last 1).Matches.Groups[1].Value
        $sent = & python -I "$root\tests\tunnel\strangers.py" $FaPair.IpA $hostPort AFT4 20 2>&1
        "      strangers.py at $($FaPair.IpA):${hostPort}: $sent"
        Check 'strangers.py sent its datagrams' ("$sent" -match 'sent (\d+)' -and [int]$Matches[1] -gt 0) "$sent"
        # (A cannot open a datagram without the keys, and one of a session it does not have is dropped unseen: tunnel_core.cpp, Arrived.
        # At most a HELLO is answered, with a challenge that costs A nothing)
        Check 'A answered nothing but HELLOs' ("$sent" -match 'got (\d+) back \(at most one for each HELLO: (\d+)\)' -and [int]$Matches[1] -le [int]$Matches[2]) "$sent"
        foreach ($c in @(@('A', $a, $logA), @('B', $b, $logB))) {
            $env:NAV_PID = "$($c[1].Id)"; $env:NAV_LOG = $c[2]; . "$root\tools\fa_nav.ps1"
            $alive = $c[1] -and -not $c[1].HasExited
            Check "$($c[0]) is still in the lobby" ($alive -and (Fa-Focus) -eq '1B8A') $(if (-not $alive) { 'the copy is gone' } else { "highlight on $(Fa-Focus)" })
        }
    } else {
        $end = (Get-Date).AddMinutes($MatchMinutes)
        # (under damage the game sometimes takes READY back, as the match is being started: a player presses it again. So does this, by
        # that copy's pad, whenever a copy is back on the lobby's READY (1B8A) and its match has not begun)
        $again = @{ A = 0; B = 0 }; $pressed = @{ A = Get-Date; B = Get-Date }
        while ((Get-Date) -lt $end -and -not ((MatchOver $logA) -and (MatchOver $logB))) {
            if (($a -and $a.HasExited) -or ($b -and $b.HasExited)) { break }
            foreach ($c in @(@('A', $a, $logA, 1), @('B', $b, $logB, 2))) {
                if (((Get-Date) - $pressed[$c[0]]).TotalSeconds -lt 5) { continue }
                if (Select-String -LiteralPath $c[2] -SimpleMatch 'picture: gameplay' -Quiet -ErrorAction SilentlyContinue) { continue }
                $env:NAV_PID = "$($c[1].Id)"; $env:NAV_LOG = $c[2]; $env:NAV_PAD = "$($c[3])"; . "$root\tools\fa_nav.ps1"
                if ((Fa-Focus) -ne '1B8A') { continue }
                Nav-PadConnect; Nav-Keys 'space'; $pressed[$c[0]] = Get-Date; $again[$c[0]]++
                Fa-Note RETRY "$($c[0]): READY taken back by the game: pressed again"
            }
            Start-Sleep -Seconds 2
        }
        if ($again.A + $again.B) { "      READY pressed again: A $($again.A), B $($again.B)" }
        Check 'A played the match to its end' (MatchOver $logA) "no 'online: match over' within $MatchMinutes min"
        Check 'B played the match to its end' (MatchOver $logB) "no 'online: match over' within $MatchMinutes min"
        . "$root\tools\fa_match_check.ps1"
        $bad = @(Fa-MatchResult $logA $logB -Minutes 0)   # (both have ended, or the time is up: nothing to wait for)
        Check 'it was a real match: both played it, one win and one loss, the same match time' (-not $bad.Count) ($bad -join '; ')
        Check 'both copies still running' ($a -and -not $a.HasExited -and $b -and -not $b.HasExited) 'a copy is gone'
        $heard = @($logA, $logB | Where-Object { Select-String -LiteralPath $_ -SimpleMatch 'is heard through the server' -Quiet -ErrorAction SilentlyContinue }).Count
        $direct = @($logA, $logB | Where-Object { Select-String -LiteralPath $_ -SimpleMatch 'is reached directly' -Quiet -ErrorAction SilentlyContinue }).Count
        Check 'the match went through the server only (acfa_online_direct = false)' ($heard -eq 2 -and $direct -eq 0) "heard through the server in $heard of 2 logs, reached directly in $direct"
        if ($Kind -ne 'relay') {
            Start-Sleep -Seconds 6
            $said = @(Get-Content "$root\work\fa_security_proxy_$Kind.txt" -ErrorAction SilentlyContinue)
            "      path_proxy.py: $($said | Select-Object -Last 1)"
            $did = if ($Kind -eq 'damage') { 'changed' } else { 'sent again' }
            $last = "$($said | Select-Object -Last 1)"
            Check "path_proxy.py $did match datagrams on the way" ($last -match "(\d+) $did" -and [int]$Matches[1] -gt 0) $last
            $ra = Refused $logA; $rb = Refused $logB
            Check 'the copies refused them' (($ra + $rb) -gt 0) "A refused $ra, B $rb"
        }

    }
} catch { Check 'the test ran' $false "$_" }
if ($proxy -and -not $proxy.HasExited) { Stop-Process -Id $proxy.Id -Force -ErrorAction SilentlyContinue }
# (both copies' logs kept with the result: the next test's copies write over acfa\run.log and b.log)
Copy-Item -LiteralPath $logA "$root\work\fa_security_${Kind}_A.log" -Force -ErrorAction SilentlyContinue; Copy-Item -LiteralPath $logB "$root\work\fa_security_${Kind}_B.log" -Force -ErrorAction SilentlyContinue
$res + "$($res.Count) checks, $fails failed" | Set-Content $out
"$($res.Count) checks, $fails failed"
. "$root\tools\fa_nav.ps1"; Nav-Stop; Nav-PadsStop   # (the two test copies, each started with its own pad, and their pads)
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
