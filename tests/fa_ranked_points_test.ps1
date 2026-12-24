# Armored Core: For Answer: fewer points for ranked matches against the same opponent. Two pilots who have not met within 24 hours play four ranked matches of
# 1 VS 1, each through the real menus and the matchmaking server (tests\fa_ranked_test.ps1 -Kind points). After each one the server is asked for both
# pilots' points: the first three matches give all the points of the rule (server/README.md of Armored Core 4), the fourth gives half.
# The pilots are Rival1 to 4 (kept from run to run, one key for both games; marked on the server as test pilots, or no match from one address is rated).
# Four pilots make six pairs, so the test can run six times within 24 hours in each game; after that it says so and fails.
#
#   powershell -File tools\run_tests.ps1 -Ranked        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([string]$Server = 'acmp.duckdns.org', [switch]$Count)
$Matches4 = 4; $Declared = 1 + 2 * $Matches4
if ($Count) { $Declared; exit 0 }
$game = 'acfa'
$script:results = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:results++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
function Key-File([int]$p) { "$env:USERPROFILE\ac4_team_online\rival$p\online_key.txt" }
function Key-Of([int]$p) { [regex]::Match((Get-Content (Key-File $p) -Raw), '[A-Za-z0-9_-]{32}').Value }
# A pilot's page on the server; nothing for a pilot who has not played this game yet. Any other answer stops the test.
function Page-Of([int]$p) {
    try { Invoke-RestMethod -Uri "https://$Server/v1/pilots/Rival${p}?limit=50&game=$game" -Headers @{ 'X-Key' = (Key-Of $p) } -TimeoutSec 15 }
    catch { if ($_.Exception.Response -and [int]$_.Exception.Response.StatusCode -eq 404) { $null } else { throw "the server does not tell of Rival${p}: $_" } }
}
function Points-Of($page) { if ($page) { [int]$page.rating } else { 1000 } }
try {
    foreach ($p in 1..4) {
        if (Test-Path (Key-File $p)) { continue }
        $new = Invoke-RestMethod -Method Post -Uri "https://$Server/v1/players" -ContentType 'application/json' -Body "{`"name`": `"Rival$p`"}" -TimeoutSec 15
        New-Item -ItemType Directory -Force (Split-Path (Key-File $p)) | Out-Null
        [IO.File]::WriteAllText((Key-File $p), "server=https://$Server`nkey=$($new.key)`n")
        "  signed up: $($new.name) ($($new.player_id)); it has to be marked once on the server: ac4_admin.py test-pilot $($new.name) on"
    }
    $since = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - 86400
    $pair = $null
    foreach ($a in 1..3) {
        $page = Page-Of $a
        $met = @($page.recent | Where-Object { $_.at -gt $since } | ForEach-Object { $_.opponent })
        foreach ($b in ($a + 1)..4) { if (-not $pair -and $met -notcontains "Rival$b") { $pair = @($a, $b) } }
    }
    Result 'two pilots have not met within 24 hours' ([bool]$pair) 'all six pairs of Rival1 to 4 have; the first is free again 24 hours after its last match'
    if (-not $pair) { throw 'no pair left today' }
    $x, $y = $pair; "  Rival$x and Rival$y"
    foreach ($i in 1..$Matches4) {
        $px = Page-Of $x; $py = Page-Of $y; $was = @((Points-Of $px), (Points-Of $py)); $had = [int]$px.battles
        & powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\fa_ranked_test.ps1" -Kind points -Pair "$x,$y" -Server $Server | ForEach-Object { if ($_ -match '^FAIL|^stopped') { $bad = $_ }; "  match ${i}: $_" }
        $code = $LASTEXITCODE; $px = Page-Of $x; $py = Page-Of $y; $is = @((Points-Of $px), (Points-Of $py)); $how = "$($px.recent[0].outcome)"
        Result "match ${i} is played to its end and counted" ($code -eq 0 -and [int]$px.battles -eq $had + 1 -and $px.recent[0].opponent -eq "Rival$y") "exit code $code, $bad"
        # The rule: 24 points times the chance the winner had to lose (Elo); from the 4th match on half of the one before.
        $won, $lost = if ($how -eq 'win') { 0, 1 } else { 1, 0 }
        $full = 24 * (1 - 1 / (1 + [math]::Pow(10, ($was[$lost] - $was[$won]) / 400)))
        $due = [math]::Round($full * [math]::Pow(0.5, [math]::Max(0, $i - 3)))
        "  match ${i}: Rival$x $how, points $($was -join ' / ') before, $($is -join ' / ') after; in full it is $([math]::Round($full)), due $due"
        Result "match ${i} against the same opponent gives $(if ($i -le 3) { 'all its points' } else { 'half its points' })" ($how -in 'win', 'loss' -and $due -gt 0 -and $is[$won] - $was[$won] -eq $due -and $was[$lost] - $is[$lost] -eq $due) "$how, $($was -join ' / ') before, $($is -join ' / ') after, $due due"
        if ($script:fails) { throw "stopped after match $i" }   # (the next ones would only repeat it)
    }
} catch { "stopped: $_" }
if ($script:results -ne $Declared) { "this run gave $($script:results) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
