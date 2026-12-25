# The logs of a failed test are kept (this file is the same in both games). A test's game logs are always written to the same places (the
# test copies' folders, the game's run.log, copy B's b.log), and the next test that starts a copy there deletes them: the log of For Answer's
# 0:00 draw of 2026-12-15 was lost that way.
#   Keep-Log      right after a copy is started, for every start: the log gets a second name (a hard link) in the test's own folder,
#                 RUN_TESTS_LOGS, which run_tests.ps1 gives each test. The copy goes on writing to it, and it stays when the first name is deleted.
#                 -Folder: $Log is a folder, and the log the newest file in it. -Copy2: a copy as it is now instead of a second name, for
#                 a game about to start itself again, which writes over its last log.
#   Close-Logs    when the test is over: a failed test's folder becomes <run_tests folder>\failed\<date>_<time>_<test>, with the test's output and
#                 why it failed; nothing deletes it. A passed test's is removed.
function Keep-Log([string]$Log, [string]$Copy, [int]$Id = 0, [switch]$Folder, [switch]$Copy2) {
    if (-not $env:RUN_TESTS_LOGS) { return }   # (a copy started by hand: no test, nothing to keep)
    $end = (Get-Date).AddSeconds(15)
    $in = $Log; $find = { if ($Folder) { $f = Get-ChildItem -LiteralPath $in -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1; if ($f) { $f.FullName } } elseif (Test-Path -LiteralPath $in) { $in } }
    while (-not ($Log = & $find) -and (Get-Date) -lt $end -and -not ($Id -and -not (Get-Process -Id $Id -ErrorAction SilentlyContinue))) { Start-Sleep -Milliseconds 50 }
    if (-not $Log) { "  the log of copy $Copy cannot be kept: there is none ($in)" | Out-Host; return }
    try {
        New-Item -ItemType Directory -Force $env:RUN_TESTS_LOGS -ErrorAction Stop | Out-Null
        $n = 1; $at = Get-Date -Format 'HHmmss'
        do { $to = "$env:RUN_TESTS_LOGS\${at}_$Copy$(if ($n -gt 1) { "_$n" }).log"; $n++ } while (Test-Path -LiteralPath $to)
        if ($Copy2) { Copy-Item -LiteralPath $Log $to -ErrorAction Stop } else { New-Item -ItemType HardLink -Path $to -Value $Log -ErrorAction Stop | Out-Null }
    } catch { "  the log of copy $Copy cannot be kept: $_" | Out-Host }
}
# Returns the failed test's folder, or '' for a passed one. ($Logs: the test's RUN_TESTS_LOGS; $Output: its output file, "<...>.txt")
function Close-Logs([string]$Dir, [string]$Name, [string]$Logs, [string]$Output, [string]$State, [string]$Why, [datetime]$Now = (Get-Date)) {
    if ($State -ne 'FAIL') { if (Test-Path -LiteralPath $Logs) { Remove-Item -LiteralPath $Logs -Recurse -Force -ErrorAction SilentlyContinue }; return '' }
    $base = "$Dir\failed\$($Now.ToString('yyyy-MM-dd_HHmmss'))_$Name"; $to = $base; $n = 2
    while (Test-Path -LiteralPath $to) { $to = "${base}_$n"; $n++ }
    New-Item -ItemType Directory -Force $to -ErrorAction Stop | Out-Null
    # (copies, not the second names themselves: nothing that writes to the first name later can reach them)
    foreach ($f in @(Get-ChildItem -LiteralPath $Logs -File -ErrorAction SilentlyContinue)) { Copy-Item -LiteralPath $f.FullName $to -ErrorAction Stop }
    if (Test-Path -LiteralPath $Logs) { Remove-Item -LiteralPath $Logs -Recurse -Force -ErrorAction SilentlyContinue }
    foreach ($f in $Output, "$Output.err") { if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f $to -ErrorAction Stop } }
    Set-Content -LiteralPath "$to\why.txt" "$Name failed $($Now.ToString('yyyy-MM-dd HH:mm:ss'))", $Why -Encoding UTF8 -ErrorAction Stop
    return $to
}
# Deletes the last run's logs before a copy starts, and makes sure of it: a driver would take their lines for this run's and press too
# early. A file still in use for a moment (its copy is just ending) is tried again for up to 15 s; one that stays ends the test with the reason.
function Clear-OldLog([string[]]$Paths) {
    foreach ($log in $Paths) {
        for ($i = 0; $i -lt 60 -and (Test-Path -LiteralPath $log); $i++) { if ($i) { Start-Sleep -Milliseconds 250 }; Remove-Item -LiteralPath $log -ErrorAction SilentlyContinue }
        if (Test-Path -LiteralPath $log) { throw "the last run's log could not be deleted, something still has it open: $log" }
    }
}
