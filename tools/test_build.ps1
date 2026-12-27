# Every test runs the game from the same few fixed folders (this file is the same in both games). Windows' firewall asks about a program once
# for each place it lies in, and each piece of work builds the game in a folder of its own: run from there, every one of them was a new
# program to Windows, and the user was asked again each time.
#   Test-Build <folder>   the folder a build was made in (the build for playing, the damaged-data test's, a release). Copies the program and its
#                         libraries to a fixed folder, unless they are there already, and returns that folder: the game is started from it.
#   ... -Copy 2           the folder of a match's second copy (3 and 4: of the third and fourth). Give it the build's own folder each time.
# The fixed folders are work\test_games\<ac4 or acfa>\1 to 4, beside the repositories' folders, the same for all of them. Four, because at most
# four copies of a game run at once, so there is one for every copy. Which one a copy runs from is given by the test master, by the copy's window
# spot (TEST_FOLDERS, "1;2": a number for each copy of the test; X360 decomp\tools\test_queue.ps1): 1 and 2 for a match, 3 and 4 for the match beside it.
# Without it the lowest free one is taken, the same for all copies of the test.
# No other place is ever used: the repository's folder is taken where it really lies, also when a test was started through a link to it, and
# TEST_GAMES_DIR (the self-tests' own fixed folders) is only for a pretended build that lies beside them; for a real one the test stops, before
# any game starts (2026-12-27: a run through a link made new folders, and the firewall asked about them).
# No test ever runs another build than its own: a folder is only used when its files are, by their contents, the ones asked for, and it is only
# written over when nobody uses it. The test holds the folder's in_use.lock open for as long as it runs (Windows closes it with the test, however
# that ends), and a copy still running from the folder counts too.
# Only for tests run by tools\run_tests.ps1 (it gives each RUN_TESTS_LOGS): a copy started by hand runs from where it was built.
# ($global:TestBuildsHeld, copy -> @{ Id; Dir; Lock }: the folders this program uses now, for every script in it, so the locks are held to its end)
function Build-Files([string]$Dir) { @(Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue | Where-Object { $_.Extension -in '.exe', '.dll' } | Sort-Object Name) }
# What a build is, by its files' names and contents.
function Build-Id([string]$Dir) { @(Build-Files $Dir | ForEach-Object { "$($_.Name) $((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256 -ErrorAction Stop).Hash)" }) -join '; ' }
# Where a folder really lies, every link on the way to it followed.
function Real-Path([string]$Path) {
    $rest = ''; $at = [IO.Path]::GetFullPath($Path).TrimEnd('\')
    while ($at) {
        $i = Get-Item -LiteralPath $at -Force -ErrorAction SilentlyContinue
        if ($i -and $i.LinkType -in 'Junction', 'SymbolicLink') { return (Real-Path "$([IO.Path]::Combine((Split-Path $at -Parent), @($i.Target)[0]))$rest") }
        $up = Split-Path $at -Parent; if (-not $up) { break }
        $rest = "\$(Split-Path $at -Leaf)$rest"; $at = $up
    }
    "$("$at".TrimEnd('\'))$rest"
}
function Test-Build([string]$From, [int]$Seconds = 900, [int]$Copy = 1) {
    if (-not $env:RUN_TESTS_LOGS) { return $From }
    $From = Real-Path $From
    $all = "$(Split-Path (Split-Path (Real-Path $PSScriptRoot) -Parent) -Parent)\test_games"
    if ($env:TEST_GAMES_DIR -and (Real-Path $env:TEST_GAMES_DIR) -ne $all) {
        $all = Real-Path $env:TEST_GAMES_DIR
        if (-not "$From\".StartsWith("$(Split-Path $all -Parent)\", [StringComparison]::OrdinalIgnoreCase)) { throw "TEST_GAMES_DIR names $all, which is not where the tests' games run from: the firewall would ask about them" }
    }
    if ("$From\".StartsWith("$all\", [StringComparison]::OrdinalIgnoreCase)) { return $From }   # (a fixed folder already)
    $game = @('ac4', 'acfa' | Where-Object { Test-Path -LiteralPath "$From\$_.exe" }) | Select-Object -First 1
    if (-not $game) { throw "there is no build of the game in $From" }
    $given = @("$env:TEST_FOLDERS" -split ';' | Where-Object { $_ } | ForEach-Object { [int]$_ })
    if ($given.Count) { if ($Copy -gt $given.Count) { throw "this test has $($given.Count) game copies by the test queue, and asks for a folder for copy $Copy" }; $may = @($given[$Copy - 1]) } else { $Copy = 1; $may = 1..4 }
    $id = Build-Id $From
    if (-not $global:TestBuildsHeld) { $global:TestBuildsHeld = @{} }
    $held = $global:TestBuildsHeld[$Copy]
    if ($held -and $held.Id -eq $id) { return $held.Dir }
    if ($held) { $held.Lock.Dispose(); $global:TestBuildsHeld.Remove($Copy) }   # (built again since)
    $one = New-Object Threading.Mutex $false, "Local\ac_test_games_$(("$all\$game".ToLowerInvariant()) -replace '[^a-z0-9]', '_')"
    $end = (Get-Date).AddSeconds($Seconds); $said = $false
    while ($true) {
        $mine = $false
        try {
            try { $mine = $one.WaitOne(120000) } catch [Threading.AbandonedMutexException] { $mine = $true }   # (a test was stopped while it had it: what it left is checked below)
            if (-not $mine) { throw "the fixed folders of the tests ($all\$game) were busy for 2 minutes" }
            $take = { param($dir) $global:TestBuildsHeld[$Copy] = @{ Id = $id; Dir = $dir; Lock = [IO.File]::Open("$dir\in_use.lock", 'OpenOrCreate', 'Read', 'Read') }; $dir }
            foreach ($n in $may) { $dir = "$all\$game\$n"; if ((Test-Path -LiteralPath "$dir\$game.exe") -and (Build-Id $dir) -eq $id) { return (& $take $dir) } }
            $up = @(Get-CimInstance Win32_Process -Filter "Name='$game.exe'" -ErrorAction Stop | ForEach-Object { "$($_.ExecutablePath)" })
            foreach ($n in $may) {
                $dir = "$all\$game\$n"
                if (@($up | Where-Object { $_.StartsWith("$dir\", [StringComparison]::OrdinalIgnoreCase) }).Count) { continue }
                New-Item -ItemType Directory -Force $dir -ErrorAction Stop | Out-Null
                try { $alone = [IO.File]::Open("$dir\in_use.lock", 'OpenOrCreate', 'ReadWrite', 'None') } catch [IO.IOException] { continue }   # (a test uses it)
                try {
                    Build-Files $dir | Remove-Item -Force -ErrorAction Stop
                    Build-Files $From | Copy-Item -Destination $dir -ErrorAction Stop
                    if ((Build-Id $dir) -ne $id) { throw "the build in $From was not copied whole to $dir (was it being built?)" }
                } finally { $alone.Dispose() }
                "$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss') $n <- $From" | Add-Content -LiteralPath "$all\$game\builds.log" -Encoding UTF8 -ErrorAction SilentlyContinue
                return (& $take $dir)
            }
        } finally { if ($mine) { $one.ReleaseMutex() } }
        if ((Get-Date) -gt $end) { throw "$(if ($given.Count) { "the fixed folder $($may[0]) of the tests ($all\$game) was" } else { "all four fixed folders of the tests ($all\$game) were" }) in use by other builds for $Seconds s" }
        if (-not $said) { $said = $true; "  waiting for a free folder to run the game from ($all\$game)" | Out-Host }
        Start-Sleep -Seconds 1
    }
}
# Start-Turn: called right before every start of the game by a test. Two copies never start in the same moment, whichever test or game they belong to:
# each waits until the last one's start is a second ago. The SDK names a copy's whole memory after the PC's clock ("xenia_memory_<tenths of a
# microsecond>"), and two copies started together came to that point together: with the same name they had one memory, one crashed at once and the
# other hung (2026-12-25).
function Start-Turn([int]$Apart = 1000, [string]$File = "$env:TEMP\ac_test_last_start.txt") {
    $one = New-Object Threading.Mutex $false, 'Local\ac_test_start_turn'; $mine = $false
    try {
        try { $mine = $one.WaitOne(60000) } catch [Threading.AbandonedMutexException] { $mine = $true }
        $now = [DateTime]::UtcNow.Ticks; $last = 0L
        if (Test-Path -LiteralPath $File) { [void][long]::TryParse("$(Get-Content -LiteralPath $File -TotalCount 1 -ErrorAction SilentlyContinue)", [ref]$last) }
        $turn = $now; if ($last -le $now + 600000000L -and $last + $Apart * 10000L -gt $now) { $turn = $last + $Apart * 10000L }   # (more than a minute ahead: the clock was set back)
        Set-Content -LiteralPath $File $turn -Encoding ascii
    } finally { if ($mine) { $one.ReleaseMutex() } }
    $wait = [int](($turn - [DateTime]::UtcNow.Ticks) / 10000); if ($wait -gt 0) { Start-Sleep -Milliseconds $wait }
}
