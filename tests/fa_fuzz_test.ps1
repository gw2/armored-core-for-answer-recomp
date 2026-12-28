# Armored Core: For Answer: the game's network code against damaged messages, from the inside, in the real game as players play it. The
# match is sealed, so damage on the way is only refused (the security tests); what the game reads can only be damaged by the test hook
# (acfa\src\acfa_net_fuzz.cpp: copy B damages a share of the messages it receives, after they are unpacked, before the game reads them).
# The hook is only in the test's own build (tools\fuzz_build.ps1: acfa\out\build\fuzz, made or brought up to date first), never in the one
# for playing. (The same test as Armored Core 4's.)
#
#   powershell -File tests\fa_fuzz_test.ps1 [-Server acmp.duckdns.org] [-Rounds 3] [-Share 0.05] [-MatchMinutes 4]
#
# First the build (1 check). Then each round: two copies of that build through ONLINE and the matchmaking server (tools\fa_mp2.ps1
# -Online -Join -Ready -Fight: real menus, a virtual pad each, B joins A's listed room), B with the hook on (a seed of its own each round);
# the match runs to its end, or for up to -MatchMinutes. When the game takes READY back, that copy's pad presses it again, as a player would.
# Round 1 damages from the start, the lobby too: that may keep the match from beginning (the two games no longer agree on the start), which
# is no fault, so it is said and not checked; the round is over 90 s after READY then. The other rounds damage from the moment the match has
# begun on both, and there it must begin.
# Checks a round (5): both in the lobby; the match began on both (not in round 1); the hook damaged messages
# ('fuzz:' lines in B's log); both copies still running at the end; no crash, assert or access violation in either log.
# Prints each check and "n checks, n failed" (work\fa_fuzz_test.txt); the exit code is the number of failures. Each round's logs are
# kept in work\fa_fuzz\<round>.
#   ... -Count   prints how many checks it makes (Rounds x 5), and runs nothing (tools\run_tests.ps1 counts every total before a run)
param([string]$Server = 'acmp.duckdns.org', [int]$Rounds = 3, [double]$Share = 0.05, [int]$MatchMinutes = 4, [switch]$Count)
$Declared = $Rounds * 5   # (the build; five a round, but four in the first)
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_pair.ps1"   # ($FaPair: this pair of copies' own folders, logs and addresses)
$logA = $FaPair.LogA; $logB = $FaPair.LogB
$out = "$root\work\fa_fuzz_test.txt"
$keep = "$root\work\fa_fuzz"; New-Item -ItemType Directory -Force $keep | Out-Null
$res = @(); $fails = 0
function Check([string]$name, [bool]$ok, [string]$why = '') { if ($ok) { $l = "ok    $name" } else { $script:fails++; $l = "FAIL  $name : $why" }; $script:res += $l; $l }
# How many of the two copies are in the match, or were.
function Began { @($logA, $logB | Where-Object { Select-String -LiteralPath $_ -SimpleMatch 'picture: gameplay' -Quiet -ErrorAction SilentlyContinue }).Count }
function MatchOver([string]$log) { [bool](Select-String -LiteralPath $log -SimpleMatch 'online: match over' -Quiet -ErrorAction SilentlyContinue) }

# The test's own build, made or brought up to date.
"the fuzz build (tools\fuzz_build.ps1)"
$built = @(& powershell -NoProfile -ExecutionPolicy Bypass -File "$root\tools\fuzz_build.ps1" 2>&1 | ForEach-Object { "$_" })
$built | ForEach-Object { "      $_" }
$exe = "$root\acfa\out\build\fuzz\acfa.exe"
$ok = $LASTEXITCODE -eq 0 -and (Test-Path $exe)
. "$root\tools\test_build.ps1"; $runs = @(if ($ok) { 1, 2 | ForEach-Object { "$(Test-Build (Split-Path $exe) -Copy $_)\acfa.exe" } })   # (tests run it from fixed folders, A and B each from its own: tools\test_build.ps1)
Check 'the fuzz build is made and up to date, with the hook in it' $ok (($built | Select-Object -Last 3) -join ' | ')

$settings = "$($FaPair.ProfB)\fuzz_inside.txt"
for ($round = 1; $round -le $Rounds; $round++) {
    "round $round"
    if (-not $ok) { foreach ($w in 'both in the lobby', 'the match began on both', 'the hook damaged messages', 'both copies still running', 'no crash' | Where-Object { $round -gt 1 -or $_ -notmatch 'began' }) { Check "round ${round}: $w" $false 'no fuzz build' }; continue }
    try {
        # (the hook's settings: the share of messages to damage, a seed, and no made-up messages; read by the copy every second)
        New-Item -ItemType Directory -Force (Split-Path $settings) | Out-Null
        Set-Content $settings "$(if ($round -eq 1) { $Share } else { 0 }) $(1000 + $round) 0" -Encoding ascii
        $mp2 = @{ Online = $true; Server = $Server; Join = $true; Ready = $true; Fight = $true; Exe = $exe; GameArgsB = @("--acfa_net_fuzz=$($settings -replace '\\', '/')") }
        # (a build of its own is a new program to Windows, whose firewall asks about it once: the question is the user's to answer. The round
        # waits for that, up to 15 minutes, with its copies left up, or the question would go with them, and is then played from its start)
        for ($try = 1; $try -le 2; $try++) {
            $said = @(try { & "$root\tools\fa_mp2.ps1" @mp2 2>&1 | ForEach-Object { "$_" } } catch { "$_" })
            if ($try -eq 2 -or -not ($said -match 'Windows Security question')) { break }
            Write-Host '      Windows'' firewall asks about the test build: waiting for the user''s answer'
            $until = (Get-Date).AddMinutes(15)
            while ((Get-Date) -lt $until -and (Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowTitle -eq 'Windows Security' })) { Start-Sleep -Seconds 2 }
        }
        $said | ForEach-Object { "      $_" }
        Check "round ${round}: both in the lobby through ONLINE and the server" (($said -match '^B: in the lobby').Count -gt 0) (($said | Select-Object -Last 2) -join ' | ')
        $a = Get-Process -Id ([int](($said -match '^A pid (\d+)')[0] -replace '^A pid (\d+).*', '$1')) -ErrorAction SilentlyContinue
        $b = Get-Process -Id ([int](($said -match '^B pid (\d+)')[0] -replace '^B pid (\d+).*', '$1')) -ErrorAction SilentlyContinue
        $other = @($a, $b | Where-Object { $_ -and $_.Path -notin $runs }); if ($other.Count) { throw "a copy runs another build, not the test's: $($other[0].Path)" }
        # (the match runs to its end; when the game takes READY back, that copy's pad presses it again, as a player would)
        $end = (Get-Date).AddMinutes($MatchMinutes); $lobbyEnd = (Get-Date).AddSeconds(90); $on = $round -eq 1
        $again = @{ A = 0; B = 0 }; $pressed = @{ A = Get-Date; B = Get-Date }
        while ((Get-Date) -lt $end -and -not ((MatchOver $logA) -and (MatchOver $logB))) {
            if (($a -and $a.HasExited) -or ($b -and $b.HasExited)) { break }
            if ((Began) -eq 2) { if (-not $on) { Set-Content $settings "$Share $(1000 + $round) 0" -Encoding ascii; $on = $true; '      the match has begun on both: the damage begins' } }
            elseif ($round -eq 1 -and (Get-Date) -gt $lobbyEnd) { break }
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
        $began = Began
        if ($round -gt 1) { Check "round ${round}: the match began on both" ($began -eq 2) "it began on $began of 2 copies" }
        else { "      the match began on $began of 2 copies (damage in the lobby may keep it from beginning)" }
        $damaged = @(Select-String -LiteralPath $logB -Pattern '\[acfa\] fuzz: ' -ErrorAction SilentlyContinue).Count
        "      damaged by the hook: $damaged messages; match over: A $(MatchOver $logA), B $(MatchOver $logB)"
        Check "round ${round}: the hook damaged messages B received" ($damaged -gt 0) 'no fuzz: lines in B''s log'
        Check "round ${round}: both copies still running" ($a -and -not $a.HasExited -and $b -and -not $b.HasExited) $(if (-not $a -or $a.HasExited) { 'A is gone' } else { 'B is gone' })
        $bad = @(Select-String -LiteralPath $logA, $logB -Pattern 'Guest crashed|game assert|access violation|fatal' -ErrorAction SilentlyContinue | Select-Object -First 3)
        Check "round ${round}: no crash, assert or access violation in the logs" ($bad.Count -eq 0) (($bad | ForEach-Object { "$(Split-Path $_.Path -Leaf): $($_.Line.Trim())" }) -join ' | ')
    } catch { Check "round ${round}: the round ran" $false "$_" }
    $d = "$keep\$round"; New-Item -ItemType Directory -Force $d | Out-Null
    Copy-Item -LiteralPath $logA "$d\a.log" -Force -ErrorAction SilentlyContinue; Copy-Item -LiteralPath $logB "$d\b.log" -Force -ErrorAction SilentlyContinue
    . "$root\tools\fa_nav.ps1"; Nav-Stop; Nav-PadsStop   # (the round's two copies and their pads; the next round starts its own)
}
Remove-Item $settings -ErrorAction SilentlyContinue
$res + "$($res.Count) checks, $fails failed" | Set-Content $out
"$($res.Count) checks, $fails failed"
. "$root\tools\fa_nav.ps1"; Nav-Stop; Nav-PadsStop   # (the test copies, each started with its own pad, and their pads)
if ($res.Count -ne $Declared) { "this run made $($res.Count) checks, but the script declares $Declared"; exit ($fails + 1000) }
exit $fails
