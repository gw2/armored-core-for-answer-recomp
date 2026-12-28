# Armored Core: For Answer: what a test with two game copies has for itself, so that two such tests can run at the same time. The test master
# (X360 decomp\tools\test_master.ps1) says which of the two a test is, TEST_PAIR: 1 on For Answer's own row of windows, 2 on the other one (started
# by hand, or alone: 1). Neither ever touches a file, an address or a pilot of the other.
#   $FaPair     Number 1 or 2; Tag '' or '_2' (at the end of its files in work\); ProfA, ProfB the two players' folders; LogA, LogB their logs;
#               Pids the file with the process ids of the copies that are up; IpA, IpB their addresses, and Ip1 the last number of the first;
#               Port the port its host asks for; NameA, NameB the pilots on the matchmaking server
# The addresses and ports are For Answer's own (Armored Core 4: 127.0.0.1, .2, .8, .9, ports from 5003). The test LAN adapter has only one pair of
# For Answer's (10.250.0.3 and .4), so tests over SYSTEM LINK run one at a time (tools\run_tests.ps1, the keys).
# The fixed folder each copy runs from (1 and 2, or 3 and 4) is given apart from this, TEST_FOLDERS (tools\test_build.ps1).
$FaPair = & {
    $root = Split-Path $PSScriptRoot -Parent; $two = $env:TEST_PAIR -eq '2'; $n = if ($two) { '2' } else { '' }
    $a = "$env:USERPROFILE\acfa_prof_a$n"; $b = "$env:USERPROFILE\acfa_prof_b$n"
    [pscustomobject]@{
        Number = if ($two) { 2 } else { 1 }; Tag = if ($two) { '_2' } else { '' }
        ProfA = $a; ProfB = $b; LogA = if ($two) { "$a\a.log" } else { "$root\acfa\run.log" }; LogB = "$b\b.log"
        Pids = "$root\work\mp2_pids$(if ($two) { '_2' }).txt"
        Ip1 = if ($two) { 6 } else { 4 }; IpA = if ($two) { '127.0.0.6' } else { '127.0.0.4' }; IpB = if ($two) { '127.0.0.7' } else { '127.0.0.5' }
        Port = if ($two) { 5014 } else { 5013 }
        NameA = "PilotA$n"; NameB = "PilotB$n"
    }
}
# The players' folders of both pairs, made when they are not there: the first pair's from the player's own save (read only), the second's from the
# first's, so that both pairs' tests play the same pilots. (Called before any copy of this pair is started; one test at a time makes them, and the
# first pair makes the second's too, while its own copies are not up yet. A folder is copied beside its place and moved there whole.)
function New-FaPairSaves {
    $one = New-Object Threading.Mutex $false, 'Local\acfa_test_pair_saves'; $mine = $false
    try {
        try { $mine = $one.WaitOne(120000) } catch [Threading.AbandonedMutexException] { $mine = $true }
        if (-not $mine) { throw 'the test players'' folders were being made by another test for 2 minutes' }
        $put = { param([string]$from, [string]$to) if (Test-Path -LiteralPath $to) { return }; Remove-Item "$to.new" -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null; Copy-Item -LiteralPath $from "$to.new" -Recurse -ErrorAction Stop; Move-Item -LiteralPath "$to.new" $to -ErrorAction Stop }
        $saved = "$env:USERPROFILE\Saved Games\Armored Core For Answer\B13EBABEBABEBABE"
        & $put $saved "$env:USERPROFILE\acfa_prof_a\B13EBABEBABEBABE"
        & $put $saved "$env:USERPROFILE\acfa_prof_b\B13EBABEBABEBABF"   # (B's: A's save and regulation file under the next profile ID)
        foreach ($p in 'a', 'b') { foreach ($d in Get-ChildItem -LiteralPath "$env:USERPROFILE\acfa_prof_$p" -Directory -Filter 'B13EBABEBABEBAB?') { & $put $d.FullName "$env:USERPROFILE\acfa_prof_${p}2\$($d.Name)" } }
    } finally { if ($mine) { $one.ReleaseMutex() } }
}
