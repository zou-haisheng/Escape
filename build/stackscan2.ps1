param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o){[BitConverter]::ToUInt32($b,$o)}
function U64([int]$o){[BitConverter]::ToUInt64($b,$o)}
function U16([int]$o){[BitConverter]::ToUInt16($b,$o)}
$n=U32 8; $dir=U32 12
$excRva=-1;$modRva=-1;$threadRva=-1
for($i=0;$i -lt $n;$i++){ $o=$dir+$i*12; $t=U32 $o; $rv=U32 ($o+8); if($t -eq 6){$excRva=$rv}; if($t -eq 4){$modRva=$rv}; if($t -eq 3){$threadRva=$rv} }
$mods=@(); $nm=U32 $modRva
for($i=0;$i -lt $nm;$i++){ $mo=$modRva+4+$i*108; $base=[uint64](U64 $mo); $size=[uint32](U32 ($mo+8)); $nr=U32 ($mo+20); $s='';$p=$nr+4; while($p+1 -lt $b.Length){$c=U16 $p;if($c -eq 0){break};$s+=[char]$c;$p+=2}; $mods += [pscustomobject]@{base=$base;size=$size;name=[IO.Path]::GetFileName($s)} }
$want = $mods | Where-Object { $_.name -match 'Escape.exe|vcruntime|msvcp|ucrtbase|msvcr' }
$excTid = U32 $excRva; $nt=U32 $threadRva
$ss=0;$sz=0;$srv=0
for($i=0;$i -lt $nt;$i++){ $to=$threadRva+4+$i*48; if((U32 $to) -eq $excTid){ $ss=[uint64](U64 ($to+24)); $sz=[uint32](U32 ($to+32)); $srv=U32 ($to+36) } }
"stack 0x{0:X} +0x{1:X} rva={2}" -f $ss,$sz,$srv
$cnt=[int]($sz/4)
$hits=@()
for($i=0;$i -lt $cnt;$i++){
  $off=$srv+$i*4
  if($off+4 -gt $b.Length){break}
  $val=[uint64]([BitConverter]::ToUInt32($b,$off))
  foreach($m in $want){
    if($val -ge $m.base -and $val -lt ($m.base+$m.size)){
      $hits += ("0x{0:X8}  ->  {1}+0x{2:X}" -f ($ss + $i*4), $m.name, ($val-$m.base))
      break
    }
  }
}
"--- candidate code addresses (bottom-up) ---"
$hits | Select-Object -First 60
