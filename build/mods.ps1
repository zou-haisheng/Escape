param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o) { return [BitConverter]::ToUInt32($b, $o) }
function U64([int]$o) { return [BitConverter]::ToUInt64($b, $o) }
function U16([int]$o) { return [BitConverter]::ToUInt16($b, $o) }
$nStreams = U32 8; $dirRva = U32 12
$excRva=-1; $modRva=-1; $threadRva=-1
for ($i=0; $i -lt $nStreams; $i++) { $o=$dirRva+$i*12; $t=U32 $o; $rv=U32 ($o+8); if($t -eq 6){$excRva=$rv}; if($t -eq 4){$modRva=$rv}; if($t -eq 3){$threadRva=$rv} }

$mods = @()
$nMod = U32 $modRva
for ($i=0; $i -lt $nMod; $i++) {
  $mo = $modRva + 4 + $i*108
  $base=[uint64](U64 $mo); $size=[uint32](U32 ($mo+8)); $nameRva=U32 ($mo+20)
  $name=''; $p=$nameRva+4  # skip MINIDUMP_STRING Length(u32)
  while ($p+1 -lt $b.Length) { $c=U16 $p; if($c -eq 0){break}; $name += [char]$c; $p += 2 }
  $mods += [pscustomobject]@{ base=$base; size=$size; name=$name }
}
function ModOf([uint64]$a) { foreach($m in $mods){ if($a -ge $m.base -and $a -lt ($m.base+$m.size)){ return $m } }; return $null }
function Fmt([uint64]$a) { $m=ModOf $a; if($m){ return "{0}+0x{1:X}" -f $m.name, ($a-$m.base) }; return "0x{0:X8}" -f $a }

# exception address
$excAddr = [uint64](U64 ($excRva + 24))
"exception addr 0x{0:X} -> {1}" -f $excAddr, (Fmt $excAddr)

# fault thread context
$excThreadId = U32 $excRva
$nThreads = U32 $threadRva
for ($i=0; $i -lt $nThreads; $i++) {
  $to = $threadRva + 4 + $i*48
  if ((U32 $to) -eq $excThreadId) {
    $ctxRva = U32 ($to+44)
    $eip=[uint64](U32 ($ctxRva+184)); $ebp=[uint64](U32 ($ctxRva+180)); $esp=[uint64](U32 ($ctxRva+196))
    "fault thread ctx EIP -> " + (Fmt $eip)
    "fault thread EBP=0x{0:X8} ESP=0x{1:X8}" -f $ebp,$esp
  }
}
"--- first 12 modules ---"
$mods | Select-Object -First 12 | ForEach-Object { "{0,-28} base=0x{1:X} size=0x{2:X}" -f $_.name, $_.base, $_.size }
