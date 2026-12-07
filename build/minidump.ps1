param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o) { return [BitConverter]::ToUInt32($b, $o) }
function U64([int]$o) { return [BitConverter]::ToUInt64($b, $o) }
function S16([int]$o) { return [BitConverter]::ToUInt16($b, $o) }

$sig = U32 0
if ($sig -ne 0x504D444D) { throw "not a minidump (sig=0x{0:X8})" -f $sig }
$nStreams = U32 8
$dirRva = U32 12
"streams=$nStreams dirRva=$dirRva"

$excRva = -1; $modRva = -1
for ($i=0; $i -lt $nStreams; $i++) {
  $o = $dirRva + $i*12
  $t = U32 $o; $sz = U32 ($o+4); $rv = U32 ($o+8)
  if ($t -eq 6) { $excRva = $rv }
  if ($t -eq 4) { $modRva = $rv }
  "  stream $i type=$t size=$sz rva=$rv"
}

if ($excRva -ge 0) {
  $code = U32 ($excRva + 8)
  $addr = U64 ($excRva + 24)
  "EXCEPTION code=0x{0:X8} addr=0x{1:X16}" -f $code, $addr
}

if ($modRva -ge 0) {
  $nMod = U32 $modRva
  "modules=$nMod"
  $target = U64 ($excRva + 24)  # exception address
  for ($i=0; $i -lt $nMod; $i++) {
    $mo = $modRva + 4 + $i*108
    $base = U64 $mo
    $size = U32 ($mo+8)
    $nameRva = U32 ($mo+20)
    # read UTF-16 name
    $name = ''; $p = $nameRva
    while ($p+1 -lt $b.Length) { $c = S16 $p; if ($c -eq 0) { break }; $name += [char]$c; $p += 2 }
    $hit = ''
    if ($target -ge $base -and $target -lt ($base + $size)) { $hit = '  <== EXCEPTION ADDRESS HERE' }
    if ($hit -or $name -match 'Escape|KeygenSDK|ucrt|msvcp|kernel|ntdll') {
      "{0,-32} base=0x{1:X} size=0x{2:X}{3}" -f $name, $base, $size, $hit
    }
  }
}
