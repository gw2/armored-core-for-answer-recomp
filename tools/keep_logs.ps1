# The logs of a failed test are kept. A test's game logs are always written to the same places (work's test folders, acfa\run.log,
# acfa_prof_b\b.log), and the next test that starts a copy there deletes them: the log of the 0:00 draw of 2026-12-15 was lost that way.
#   Keep-Log      right after a copy is started, for every start: the log gets a second name (a hard link) in the test's own folder,
#                 RUN_TESTS_LOGS, which run_tests.ps1 gives each test. The copy goes on writing to it, and it stays when the first name is deleted.
#   Close-Logs    when the test is over: a failed test's folder becomes <run_tests folder>\failed\<date>_<time>_<test>, with the test's output and
#                 why it failed; nothing deletes it. A passed test's is removed.
function Keep-Log([string]$Log, [string]$Copy, [int]$Id = 0) {
    if (-not $env:RUN_TESTS_LOGS) { return }   # (a copy started by hand: no test, nothing to keep)
    $end = (Get-Date).AddSeconds(15)
    while (-not (Test-Path -LiteralPath $Log) -and (Get-Date) -lt $end -and -not ($Id -and -not (Get-Process -Id $Id -ErrorAction SilentlyContinue))) { Start-Sleep -Milliseconds 50 }
    if (-not (Test-Path -LiteralPath $Log)) { "  the log of copy $Copy cannot be kept: there is none ($Log)" | Out-Host; return }
    try {
        New-Item -ItemType Directory -Force $env:RUN_TESTS_LOGS -ErrorAction Stop | Out-Null
        $n = 1; $at = Get-Date -Format 'HHmmss'
        do { $to = "$env:RUN_TESTS_LOGS\${at}_$Copy$(if ($n -gt 1) { "_$n" }).log"; $n++ } while (Test-Path -LiteralPath $to)
        New-Item -ItemType HardLink -Path $to -Value $Log -ErrorAction Stop | Out-Null
    } catch { "  the log of copy $Copy cannot be kept: $_" | Out-Host }
}
# Returns the failed test's folder, or '' for a passed one. ($Logs: the test's RUN_TESTS_LOGS; $Output: its output file, "<...>.txt")
function Close-Logs([string]$Dir, [string]$Name, [string]$Logs, [string]$Output, [string]$State, [string]$Why, [datetime]$Now = (Get-Date)) {
    if ($State -ne 'FAIL') { if (Test-Path -LiteralPath $Logs) { Remove-Item -LiteralPath $Logs -Recurse -Force -ErrorAction SilentlyContinue }; return '' }
    $base = "$Dir\failed\$($Now.ToString('yyyy-MM-dd_HHmmss'))_$Name"; $to = $base; $n = 2
    while (Test-Path -LiteralPath $to) { $to = "${base}_$n"; $n++ }
    New-Item -ItemType Directory -Force $to -ErrorAction Stop | Out-Null
    foreach ($f in @(Get-ChildItem -LiteralPath $Logs -File -ErrorAction SilentlyContinue)) { Move-Item -LiteralPath $f.FullName $to -ErrorAction Stop }
    foreach ($f in $Output, "$Output.err") { if (Test-Path -LiteralPath $f) { Copy-Item -LiteralPath $f $to -ErrorAction Stop } }
    Set-Content -LiteralPath "$to\why.txt" "$Name failed $($Now.ToString('yyyy-MM-dd HH:mm:ss'))", $Why -Encoding UTF8 -ErrorAction Stop
    return $to
}
