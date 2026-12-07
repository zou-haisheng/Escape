param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o) { return [BitConverter]::ToUInt32($b, $o) }
function U64([int]$o) { return [BitConverter]::ToUInt64($b, $o) }
function U16([int]$o) { return [BitConverter]::ToUInt16($b, $o) }
$nStreams = U32 8; $dirRva = U32 12
$excRva=-1; $modRva=-1; $threadRva=-1
for ($i=0; $i -lt $nStreams; $i++) { $o=$dirRva+$i*12; $t=U32 $o; $rv=U32 ($o+8); if($t -eq 6){$excRva=$rv}; if($t -eq 4){$modRva=$rv}; if($t -eq 3){$threadRva=$rv} }
$mods=@(); $nMod=U32 $modRva
for($i=0;$i -lt $nMod;$i++){ $mo=$modRva+4+$i*108; $base=[uint64](U64 $mo); $size=[uint32](U32 ($mo+8)); $nameRva=U32 ($mo+20); $name='';$p=$nameRva+4; while($p+1 -lt $b.Length){$c=U16 $p;if($c -eq 0){break};$name+=[char]$c;$p+=2}; $mods += [pscustomobject]@{base=$base;size=$size;name=$name} }
function ModOf([uint64]$a){ foreach($m in $mods){ if($a -ge $m.base -and $a -lt ($m.base+$m.size)){ return $m } }; return $null }

$excThreadId = U32 $excRva
$nThreads = U32 $threadRva
for ($i=0; $i -lt $nThreads; $i++) {
  $to = $threadRva + 4 + $i*48
  if ((U32 $to) -eq $excThreadId) {
    $stackStart=[uint64](U64 ($to+24)); $stackSize=[uint32](U32 ($to+32)); $stackRva=U32 ($to+36)
  }
}
"stack [0x{0:X}, +0x{1:X}]" -f $stackStart, $stackSize
$interesting = $mods | Where-Object { $_.name -match 'Escape|vcruntime|msvcp|ucrtbase|KeygenSDK|KERNELBASE' }
$hits = @()
$count = [int]($stackSize / 4)
for ($i=0; $i -lt $count; $i++) {
  $addr = $stackStart + [uint64]($i*4)
  $off = $stackRva + $i*4
  if ($off+4 -gt $b.Length) { break }
  $val = [BitConverter]::ToUInt32($b, $off)
  $m = ModOf ([uint64]$val)
  if ($m) {
    $hits += [pscustomobject]@{ stack=("0x{0:X}" -f $addr); val=("0x{0:X}" -f $val); mod=$m.name; off=("+0x{0:X}" -f ($val - $m.base)) }
  }
}
"candidate code addresses on stack (bottom-up):"
$hits | ForEach-Object { "{0}  {1}  {2}{3}" -f $_.stack, $_.val, $_.mod, $_.off }
