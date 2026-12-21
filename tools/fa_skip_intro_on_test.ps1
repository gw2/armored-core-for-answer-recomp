# Armored Core: For Answer: with acfa_skip_intro the game starts at the title: the boot by pad reaches the mission menu through it, and no
# movie but the title's own is opened before it. The other half is tools\fa_skip_intro_off_test.ps1. One copy of its own, tied to its own pad
# (Fa-LaunchTest). Prints one line, PASS or FAIL; the exit code is 0 or 1.
. "$PSScriptRoot\fa_nav.ps1"
function Test-SkipIntro([string]$boot) {
    if ($boot -ne 'at the mission menu') { return "the boot did not reach the mission menu: $boot" }
    $l = @(Get-Content $script:FaLog -ErrorAction SilentlyContinue)
    $title = $l | Select-String 'movie open: .*title_nosound' | Select-Object -First 1
    if (-not $title) { return 'no title movie in the log' }
    $before = @(if ($title.LineNumber -gt 1) { $l[0..($title.LineNumber - 2)] | Where-Object { $_ -match 'movie open:' } })
    if ($before.Count) { return "a movie was opened before the title: $($before[0] -replace '^.*movie open: ', '')" }
    return ''
}
try {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'introon' -Pad 1 -GameArgs '--acfa_skip_intro=true' | Out-Null
    $why = Test-SkipIntro (Fa-PadBoot)
} catch { $why = "$_" } finally { Fa-StopTests 'introon'; Nav-PadsStop }
if ($why) { "FAIL  ON: the title comes with no movie before it : $why"; exit 1 }
'PASS  ON: the title comes with no movie before it'
exit 0
