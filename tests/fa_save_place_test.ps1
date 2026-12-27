# Armored Core: For Answer: where the player's files go when nothing is said about it: "Armored Core For Answer" in Windows' Saved Games. The game is
# started without a folder, as a player starts it, with none of its files there: it makes the folder and its settings file, a NEW GAME is saved, and
# after a restart that save is found and loaded. Nothing is written to the player's own Saved Games: the copy is told to take a folder of the test for
# it (--acfa_test_saved_games), and the log says which one Windows names. What happened comes from the log and the files.
#
#   powershell -File tools\run_tests.ps1 -SavePlace        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 6
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"; . "$root\tools\fa_new_pilot.ps1"
$script:n = 0; $script:fails = 0; $script:who = 'the copy'
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Go([string]$Id, [string[]]$Then = @(), [int]$Seconds = 20, [string]$Key = 's') {
    if ($Id -and -not (Fa-FocusTo $Id $Key)) { throw "could not reach $Id (highlight on $(Fa-Focus))" }
    Nav-Keys 'space'; if ($Then -and -not (Fa-WaitFocus $Then $Seconds)) { throw "after $Id the highlight is on $(Fa-Focus), not on $($Then -join ' or ')" }; Start-Sleep -Milliseconds 700
}
Add-Type -Namespace SavePlace -Name Shell -MemberDefinition '[DllImport("shell32.dll", CharSet = CharSet.Unicode)] public static extern int SHGetKnownFolderPath([MarshalAs(UnmanagedType.LPStruct)] Guid id, uint flags, IntPtr token, out IntPtr path);'
$p = [IntPtr]::Zero; [void][SavePlace.Shell]::SHGetKnownFolderPath([guid]'4C5C32FF-BB9D-43B0-B5B4-2D72E54EAAA4', 0, [IntPtr]::Zero, [ref]$p); $windows = [Runtime.InteropServices.Marshal]::PtrToStringUni($p); [Runtime.InteropServices.Marshal]::FreeCoTaskMem($p)
# The player's own files (names, sizes and times only: nothing of them is read).
function Own { @('Armored Core For Answer', 'Armored Core 4' | ForEach-Object { Get-ChildItem -LiteralPath "$windows\$_" -Recurse -File -Force -ErrorAction SilentlyContinue } | ForEach-Object { "$($_.FullName) $($_.Length) $($_.LastWriteTimeUtc.Ticks)" }) }
$own = @(Own); $place = "$(Fa-TestFolder 'saveplace')\Armored Core For Answer"; $saves = "$place\B13EBABEBABEBABE\465307DA\00000001"
try {
    Nav-PadsStart 1 | Out-Null
    Fa-LaunchTest -Copy 'saveplace' -Pad 1 -DefaultPlace | Out-Null
    $why = Fa-PassTitle { Nav-Keys 'enter' }; if ($why) { throw $why }
    if (-not (Fa-WaitFocus @('01F4', '01F5', '01F6') 20)) { throw "no title menu (highlight on $(Fa-Focus))" }
    $log = Get-Content $script:FaLog -Raw
    Result 'without a folder given, the player''s folder is "Armored Core For Answer" in Saved Games' ($log.Contains("player data folder: $place") -and (Test-Path $place)) "the log says: $([regex]::Match($log, 'player data folder: .*').Value.Trim())"
    Result 'Saved Games is the folder Windows names, wherever the player has it' ($windows -and $log.Contains("stands in for Windows' Saved Games, $windows")) "Windows says $windows; the log: $([regex]::Match($log, 'test: .* stands in .*').Value.Trim())"
    Result 'the settings file is made there' (Test-Path "$place\acfa.toml") "there: $(@(Get-ChildItem $place -ErrorAction SilentlyContinue | ForEach-Object Name) -join ', ')"
    New-Game; Save-Pilot
    $made = @(Get-ChildItem $saves -Recurse -Filter 'APGD.DAT' -ErrorAction SilentlyContinue)
    Result 'a NEW GAME is saved there' ($made.Count -eq 1) "saves there: $($made.FullName -join ', ')"
    Copy-Item $script:FaLog "$root\work\save_place_1.log"
    Fa-StopTests 'saveplace'; Fa-LaunchTest -Copy 'saveplace' -Pad 1 -DefaultPlace -KeepData | Out-Null
    $r = Fa-PadBoot; Result 'started again, the game finds that save and loads it' ($r -eq 'at the mission menu') $r
    Fa-StopTests 'saveplace'
    $now = @(Own); $new = @(Compare-Object $own $now | ForEach-Object { $_.InputObject })
    Result 'the player''s own files are as they were' ($own.Count -and -not $new.Count) "$($own.Count) files before, $($now.Count) after; different (was the game played meanwhile?): $(($new | Select-Object -First 4) -join '; ')"
} catch { "stopped: $_"; Nav-Shot 'fa_save_place_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\save_place_2.log" -ErrorAction SilentlyContinue; Fa-StopTests 'saveplace'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
