# Armored Core: For Answer: the port built and played from a clean folder, by the README's steps ("Building"), as a release: the repository's own files (those
# Git tracks, as they are now) are copied to work\clean build, beside them only the player's game folder and the SDK (as links); the code is
# generated, configured and built there, and that acfa.exe is played past the title menu: a save loaded, a menu, a mission, and F10.
# Nothing of the build the other tests use is read or changed.
#
#   powershell -File tools\run_tests.ps1 -CleanBuild        (this file is run by it; only when asked for: it builds everything, on all processors)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 10
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
$clean = "$root\work\clean build"; $links = "$clean\game_fa", "$clean\sdk"
function Clear-Clean { foreach ($l in $links) { if (Test-Path $l) { [IO.Directory]::Delete($l) } }; if (Test-Path $clean) { Remove-Item $clean -Recurse -Force } }   # (the links first, alone: what they point to stays)
$built = "$clean\acfa\out\build\win-amd64-release"
. "$root\tools\fa_nav.ps1"
try {
    Clear-Clean
    New-Item -ItemType Directory -Force $clean | Out-Null
    $files = @(& git -C $root -c core.quotepath=false ls-files)
    foreach ($f in $files) { $to = Join-Path $clean $f; $d = Split-Path $to -Parent; if (-not (Test-Path $d)) { New-Item -ItemType Directory -Force $d | Out-Null }; if (Test-Path "$root\$f") { Copy-Item -LiteralPath "$root\$f" $to } }
    $sdk = if ($env:REXSDK) { Split-Path (Split-Path $env:REXSDK -Parent) -Parent } else { (Get-Item "$root\..\..\sdk").FullName }
    New-Item -ItemType Junction -Path $links[0] -Target (Get-Item "$root\game_fa").FullName | Out-Null
    New-Item -ItemType Junction -Path $links[1] -Target $sdk | Out-Null
    Remove-Item Env:REXSDK -ErrorAction SilentlyContinue   # (found in sdk\, as the README has it)
    Result 'the clean folder has the repository''s files, the game and the SDK, and nothing built' ($files.Count -gt 100 -and -not (Test-Path "$clean\acfa\out") -and -not (Test-Path "$clean\acfa\generated\default")) "$($files.Count) files"
    # The programs a step starts, with the time it took.
    function Build-Step([string]$name, [string]$cmd, [string]$dir, [string]$made) {
        $t = [Diagnostics.Stopwatch]::StartNew()
        $p = Start-Process cmd -PassThru -WindowStyle Hidden -WorkingDirectory $dir -RedirectStandardOutput "$clean\step.txt" -RedirectStandardError "$clean\step.err" -ArgumentList "/c $cmd"
        $null = $p.Handle; try { $p.PriorityClass = 'Idle' } catch {}   # (all processors, but every game that runs goes first; the compilers it starts take this over)
        $p.WaitForExit()
        "  $name took $([math]::Round($t.Elapsed.TotalMinutes, 1)) min"
        $say = (@(Get-Content "$clean\step.txt", "$clean\step.err" -ErrorAction SilentlyContinue) + @(Get-Content "$clean\acfa\build_release.log" -ErrorAction SilentlyContinue | Select-String 'error')) | Select-Object -Last 3
        Result $name ($p.ExitCode -eq 0 -and (Test-Path "$clean\$made")) "exit code $($p.ExitCode): $($say -join ' | ')"
    }
    Build-Step 'the code is generated from the player''s default.xex' '..\sdk\rexglue-0.10.1\win-amd64\bin\rexglue.exe codegen acfa_manifest.toml' "$clean\acfa" 'acfa\generated\default'
    Build-Step 'tools\configure.bat release' 'tools\configure.bat release' $clean 'acfa\out\build\win-amd64-release\build.ninja'
    Build-Step 'tools\build.bat release' 'tools\build.bat release' $clean 'acfa\out\build\win-amd64-release\acfa.exe'
    if (Test-Path "$built\acfa.exe") {
        Nav-PadsStart 1 | Out-Null
        $script:Build = $built
        $p = Fa-LaunchTest -Copy 'clean' -Pad 1; $null = $p.Handle
        Result 'it is this build that runs' ($p.Path -eq "$(Test-Build $built)\acfa.exe" -and (Get-FileHash $p.Path).Hash -eq (Get-FileHash "$built\acfa.exe").Hash) $p.Path
        $r = Fa-PadBoot; Result 'LOAD GAME reaches the mission menu' ($r -eq 'at the mission menu') $r
        if ($r -ne 'at the mission menu') { throw $r }
        Result 'SYSTEM opens, and the port''s own VIDEO OPTIONS from it' (Fa-Goto 'VIDEO OPTIONS') $script:FaWhy
        if (-not (Fa-Goto 'MISSION') -or -not (Fa-MoveTo '02BC')) { throw "the first mission: $script:FaWhy" }
        Start-Sleep -Seconds 1; $f = Fa-LogCount; Nav-Keys 'space'; if (-not (Fa-WaitLog 'movie open: .*brf_' 15 $f)) { throw "no briefing (highlight on $(Fa-Focus))" }
        Start-Sleep -Seconds 1; Nav-Keys 'space'; if (-not (Fa-WaitFocus @('0001') 20)) { throw "no question before the mission (highlight on $(Fa-Focus))" }
        Start-Sleep -Milliseconds 2500; Nav-Keys 'space'
        Result 'a mission starts' ((Fa-WaitLog 'picture: gameplay' 60 $f) -and (Fa-WaitLog 'state: mission AP [1-9]\d* ' 30 $f)) "highlight on $(Fa-Focus)"
        # (handed over without Nav-Input's wait for an answer: the game closes on F10, and answers nothing any more)
        Start-Sleep -Seconds 5; $d = Nav-InputDir; Set-Content "$d\input.cmd.new" @('focus', 'key F10'); Move-Item "$d\input.cmd.new" "$d\input.cmd" -Force
        $code = if ($p.WaitForExit(15000)) { $p.ExitCode } else { 'still running after 15 s' }
        Result 'F10 quits it (exit code 0)' ("$code" -eq '0') "exit code: $code"
        Result 'nothing crashed' (-not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
        Copy-Item $script:FaLog "$root\work\clean_build.log"
    }
} catch { "stopped: $_" } finally { Fa-StopTests 'clean'; Nav-PadsStop; Start-Sleep -Milliseconds 500; if (-not $script:fails) { Clear-Clean } else { "(kept: $clean)" } }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
