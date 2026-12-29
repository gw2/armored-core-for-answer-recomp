# Armored Core: For Answer: the saves of an Xbox 360 in the port. The console's own packages (GAMEDAT0000, ASSMBLY0000, PAINT0000, copied off its disk) are
# put into an empty player folder with tools\fa_console_save.py, a second time they are left alone, and the game is started with them: LOAD GAME loads the
# progress, SYSTEM shows the AC's name and the money the package has, DESIGN and PAINT open with the console's data. The names and numbers it is
# checked against are read from the packages; nothing of them is in this file.
#
#   powershell -File tools\run_tests.ps1 -ConsoleSaves        (this file is run by it; without the packages in downloads\fa_console_saves it is skipped)
#   ... -Count   prints how many results it gives, and runs nothing
param([switch]$Count)
$Declared = 8
if ($Count) { $Declared; exit 0 }
$root = Split-Path $PSScriptRoot -Parent
. "$root\tools\fa_nav.ps1"
$script:n = 0; $script:fails = 0
function Result([string]$name, [bool]$ok, [string]$why = '') { $script:n++; if ($ok) { "PASS  $name" } else { $script:fails++; "FAIL  $name$(if ($why) { " : $why" })" } }
function Said([int]$From, [string]$Pattern) { Get-Content $script:FaLog | Select-Object -Skip $From | Select-String $Pattern | Select-Object -Last 1 | ForEach-Object { $_.Matches[0] } }
$from = "$(Split-Path (Split-Path $root -Parent) -Parent)\downloads\fa_console_saves"; $names = 'GAMEDAT0000', 'ASSMBLY0000', 'PAINT0000'
$packages = @($names | ForEach-Object { "$from\$_" }); $dir = Fa-TestFolder 'console'; $me = 'B13EBABEBABEBABE'; $into = "$dir\$me\465307DA\00000001"
function Hashes([string[]]$Files) { @($Files | ForEach-Object { (Get-FileHash -LiteralPath $_).Hash }) -join ' ' }
function Put { @(& python -I "$root\tools\fa_console_save.py" $me @packages --root $dir) }
function Text([byte[]]$d, [int]$At) { ([Text.Encoding]::BigEndianUnicode.GetString($d, $At, 64) -split "`0")[0] }
try {
    $was = Hashes $packages
    Fa-StopTests 'console'; Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $dir | Out-Null
    $said = Put; $files = @(foreach ($p in @('GAMEDAT0000', 'APGD.DAT'), @('ASSMBLY0000', 'DESDOC.DAT'), @('PAINT0000', 'PAINT.DAT')) { "$into\$($p[0])\$($p[1])" })
    $there = -not @($files + @($names | ForEach-Object { "$dir\$me\465307DA\Headers\00000001\$_.header" }) | Where-Object { -not (Test-Path -LiteralPath $_) }).Count
    Result 'the script puts the console''s three saves into an empty player folder' ($LASTEXITCODE -eq 0 -and $there) ($said -join '; '); if (-not $there) { throw 'no saves to play with' }
    $put = Hashes $files; $said = Put
    Result 'run again it leaves the saves that are there alone' ($LASTEXITCODE -eq 0 -and @($said -match 'left alone').Count -eq 3 -and (Hashes $files) -eq $put) ($said -join '; ')
    # (progress: the AC's name at 0x8, two bytes a letter; the money at 0x7B50. Both the console's way round, the high byte first)
    $d = [IO.File]::ReadAllBytes($files[0]); $craft = Text $d 8; $money = [BitConverter]::ToInt32([byte[]]($d[0x7B53], $d[0x7B52], $d[0x7B51], $d[0x7B50]), 0)
    Nav-PadsStart 1 | Out-Null; Fa-LaunchTest -Copy 'console' -Pad 1 -KeepData -GameArgs '--acfa_log_users=true' | Out-Null
    $r = Fa-PadBoot
    Result 'LOAD GAME loads the console''s progress' ($r -eq 'at the mission menu' -and [bool](Said 0 "ContentOpen\(user 0, 'GAMEDAT0000'.* -> 0 ")) $r; if ($r -ne 'at the mission menu') { throw 'no way on' }
    $f = Fa-LogCount; if (-not (Fa-Goto 'SYSTEM') -or -not (Fa-WaitLog 'state: money -?\d+' 8 $f)) { throw "SYSTEM: $script:FaWhy" }
    $ac = (Said $f "state: AC '(.*)'").Groups[1].Value; $has = [int](Said $f 'state: money (-?\d+)').Groups[1].Value
    Result 'SYSTEM shows the AC and the money the console had' ($craft -and $ac -ceq $craft -and $has -eq $money) "the same name: $($ac -ceq $craft), the same money: $($has -eq $money)"
    $f = Fa-LogCount; if (-not (Fa-Goto 'DESIGN')) { throw "DESIGN: $script:FaWhy" }; Start-Sleep -Seconds 2
    Result 'DESIGN reads the console''s schematics' ([bool](Said $f "ContentOpen\(user 0, 'ASSMBLY0000'.* -> 0 ") -and -not (Said $f 'design: no schematic data yet')) "$(Said $f 'ContentOpen.*'), $(Said $f 'design: no.*')"
    $f = Fa-LogCount; if (-not (Fa-Goto 'PAINT')) { throw "PAINT: $script:FaWhy" }; Start-Sleep -Seconds 2
    Result 'PAINT reads the console''s paint data' ([bool](Said $f "ContentOpen\(user 0, 'PAINT0000'.* -> 0 ") -and -not (Said $f 'paint: no paint data yet')) "$(Said $f 'ContentOpen.*'), $(Said $f 'paint: no.*')"
    Result 'the packages and the saves made of them are as they were' ((Hashes $packages) -eq $was -and (Hashes $files) -eq $put) "packages: $((Hashes $packages) -eq $was), saves: $((Hashes $files) -eq $put)"
    Result 'nothing crashed' ((Nav-Game) -and -not (Select-String -LiteralPath $script:FaLog -Pattern '\[acfa\] crash:|\[critical\]' -Quiet))
} catch { "stopped: $_"; Nav-Shot 'fa_console_saves_stuck' | Out-Null } finally { Copy-Item $script:FaLog "$root\work\fa_console_saves.log" -ErrorAction SilentlyContinue; Fa-StopTests 'console'; Nav-PadsStop }
if ($script:n -ne $Declared) { "this run gave $($script:n) results, but the script declares $Declared"; exit 1000 }
exit $script:fails
