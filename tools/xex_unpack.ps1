# Decrypts and decompresses a retail XEX2 (basic compression) into a flat
# memory image that starts at the XEX load address.
param([string]$Xex, [string]$Out, [string]$RetailKey = $env:XEX_RETAIL_KEY)
# (An encrypted retail XEX is opened with the Xbox 360 retail XEX key, 16 bytes as 32 hex digits. The key is not part of this
# repository: pass it as -RetailKey or set XEX_RETAIL_KEY. It is published in the community's Xbox 360 documentation.)

$d = [IO.File]::ReadAllBytes($Xex)
function BE32([int]$o) { [uint32]((([uint32]$d[$o]) -shl 24) -bor (([uint32]$d[$o+1]) -shl 16) -bor (([uint32]$d[$o+2]) -shl 8) -bor $d[$o+3]) }

$peOff = BE32 8
$secOff = BE32 16
$count = BE32 20
$fmtOff = 0
for ($i = 0; $i -lt $count; $i++) {
    if ((BE32 (24 + $i*8)) -eq 0x3FF) { $fmtOff = BE32 (28 + $i*8) }
}
$infoSize = BE32 $fmtOff
$enc = ($d[$fmtOff+4] -shl 8) -bor $d[$fmtOff+5]
$comp = ($d[$fmtOff+6] -shl 8) -bor $d[$fmtOff+7]
if ($comp -ne 1) { throw "Only basic compression is supported (got $comp)" }

$payload = New-Object byte[] ($d.Length - $peOff)
[Array]::Copy($d, $peOff, $payload, 0, $payload.Length)

if ($enc -eq 1) {
    if ($RetailKey -notmatch '^[0-9A-Fa-f]{32}$') { throw "This XEX is encrypted: give the retail XEX key (32 hex digits) as -RetailKey or in XEX_RETAIL_KEY" }
    $retail = [byte[]](0..15 | ForEach-Object { [Convert]::ToByte($RetailKey.Substring($_ * 2, 2), 16) })
    $aes = [Security.Cryptography.Aes]::Create()
    $aes.Mode = 'CBC'; $aes.Padding = 'None'; $aes.IV = New-Object byte[] 16
    $aes.Key = $retail
    $fileKey = New-Object byte[] 16
    [Array]::Copy($d, $secOff + 0x150, $fileKey, 0, 16)
    $sessionKey = $aes.CreateDecryptor().TransformFinalBlock($fileKey, 0, 16)
    $aes.Key = $sessionKey
    $len = $payload.Length - ($payload.Length % 16)
    $payload = $aes.CreateDecryptor().TransformFinalBlock($payload, 0, $len)
}

$ms = New-Object IO.MemoryStream
$pos = 0
for ($o = $fmtOff + 8; $o -lt $fmtOff + $infoSize; $o += 8) {
    $dataSize = BE32 $o
    $zeroSize = BE32 ($o + 4)
    $ms.Write($payload, $pos, $dataSize)
    $pos += $dataSize
    if ($zeroSize -gt 0) { $z = New-Object byte[] $zeroSize; $ms.Write($z, 0, $zeroSize) }
}
[IO.File]::WriteAllBytes($Out, $ms.ToArray())
"wrote $Out ($($ms.Length) bytes), first bytes: $([BitConverter]::ToString($ms.ToArray(), 0, 4))"
