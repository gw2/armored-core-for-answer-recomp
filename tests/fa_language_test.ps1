# Armored Core: For Answer: French and Spanish. The game takes its language from the console's, which is the setting user_language here (4 French, 5 Spanish).
# For each, one copy with that line in its settings file: it starts in that language, the save loads, and the port's own pages are there: the game's own
# menus reach SYSTEM, VIDEO OPTIONS opens from it with its rows, changes a value and closes with B, and QUIT TO DESKTOP is a row.
#
#   powershell -File tools\run_tests.ps1 -Language        (this file is run by it)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 10
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
try {
    Nav-PadsStart 1 | Out-Null
    foreach ($l in @(@{ Name = 'French'; Id = 4; Short = 'fr' }, @{ Name = 'Spanish'; Id = 5; Short = 'es' })) {
        $dir = Fa-TestFolder 'language'; Remove-Item "$dir\B13EBABEBABEBABE", "$dir\acfa.toml" -Recurse -Force -ErrorAction SilentlyContinue
        Fa-LaunchTest -Copy 'language' -Pad 1 -GameArgs "--user_language=$($l.Id)" | Out-Null
        $r = Fa-PadBoot
        Result "$($l.Name): the game starts and loads the save" ($r -eq 'at the mission menu') $r
        $menu = @(Select-String -LiteralPath $script:FaLog -Pattern "bind\\lang\\(\w+)\\menu\.bnd" -AllMatches | ForEach-Object { $_.Matches } | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
        "      menu archives named in the log: $($menu -join ', ')"
        Result "$($l.Name): SYSTEM opens" (Fa-Goto 'SYSTEM') $script:FaWhy
        $f = Fa-LogCount; $there = (Fa-Goto 'VIDEO OPTIONS') -and (Fa-MoveTo '2413'); if ($there) { Nav-Keys 'right' }
        Result "$($l.Name): VIDEO OPTIONS opens from it, and a value changes" ($there -and (Fa-WaitLog "state: page '[^']+' row 3 value 110%" 3 $f)) $script:FaWhy
        Result "$($l.Name): it closes, and QUIT TO DESKTOP is a row of SYSTEM" ((Fa-Goto 'SYSTEM') -and (Fa-MoveTo '2400')) $script:FaWhy
        Result "$($l.Name): nothing crashed" ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
        Copy-Item $script:FaLog "$root\work\language_$($l.Short).log"; Fa-StopTests 'language'
    }
} catch { "stopped: $_"; Nav-Shot 'fa_language_stuck' | Out-Null } finally { Fa-StopTests 'language'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
