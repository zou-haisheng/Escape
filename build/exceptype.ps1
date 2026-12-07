param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o){[BitConverter]::ToUInt32($b,$o)}
function U64([int]$o){[BitConverter]::ToUInt64($b,$o)}
function U16([int]$o){[BitConverter]::ToUInt16($b,$o)}
$n=U32 8; $dir=U32 12
$excRva=-1;$memRva=-1;$modRva=-1
for($i=0;$i -lt $n;$i++){ $o=$dir+$i*12; $t=U32 $o; $rv=U32 ($o+8); if($t -eq 6){$excRva=$rv}; if($t -eq 5){$memRva=$rv}; if($t -eq 4){$modRva=$rv} }

# memory ranges
$mem=@(); $nm=U32 $memRva
for($i=0;$i -lt $nm;$i++){ $mo=$memRva+4+$i*16; $mem += [pscustomobject]@{ start=[uint64](U64 $mo); size=[uint32](U32 ($mo+8)); rva=U32 ($mo+12) } }
# modules
$mods=@(); $nmod=U32 $modRva
for($i=0;$i -lt $nmod;$i++){ $mo=$modRva+4+$i*108; $base=[uint64](U64 $mo); $size=[uint32](U32 ($mo+8)); $nr=U32 ($mo+20); $s='';$p=$nr+4; while($p+1 -lt $b.Length){$c=U16 $p;if($c -eq 0){break};$s+=[char]$c;$p+=2}; $mods += [pscustomobject]@{base=$base;size=$size;name=[IO.Path]::GetFileName($s)} }
function ModOf([uint64]$a){ foreach($m in $mods){ if($a -ge $m.base -and $a -lt ($m.base+$m.size)){ return $m } }; return $null }
function ReadU32Mem([uint64]$a){ foreach($m in $mem){ if($a -ge $m.start -and $a -lt ($m.start+$m.size)){ $off=$m.rva+($a-$m.start); if($off+4 -le $b.Length){ return [BitConverter]::ToUInt32($b,[int]$off) } } }; return $null }
function ReadStrMem([uint64]$a,[int]$max=256){ $s=''; for($k=0;$k -lt $max;$k++){ $ch=[byte]0; foreach($m in $mem){ if(($a+$k) -ge $m.start -and ($a+$k) -lt ($m.start+$m.size)){ $off=$m.rva+(($a+$k)-$m.start); if($off -lt $b.Length){ $ch=$b[$off] }; break } }; if($ch -eq 0){break}; $s+=[char]$ch }; return $s }

$arg0=[uint64](U64 ($excRva+40))
$arg1=[uint64](U64 ($excRva+48))
$arg2=[uint64](U64 ($excRva+56))
$arg3=[uint64](U64 ($excRva+64))
"magic=0x{0:X8}  object=0x{1:X8}  throwInfo=0x{2:X8}  imageBase=0x{3:X8}" -f $arg0,$arg1,$arg2,$arg3
$tiMod = ModOf $arg2; if($tiMod){ "throwInfo in: {0}+0x{1:X}" -f $tiMod.name, ($arg2 - $tiMod.base) }

# follow ThrowInfo -> CatchableTypeArray -> CatchableType -> TypeDescriptor -> name
$cta = ReadU32Mem ($arg2 + 12)   # pCatchableTypeArray (relative? absolute?)
if($cta -ne $null){
  $ct0 = ReadU32Mem ([uint64]($cta + 4))   # arrayOfCatchableTypes[0]
  if($ct0 -ne $null){
    $td = ReadU32Mem ([uint64]($ct0 + 4))  # pType (TypeDescriptor*)
    if($td -ne $null){
      $name = ReadStrMem ([uint64]($td + 8))
      "EXCEPTION TYPE: $name"
    }
  }
}
