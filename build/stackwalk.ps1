param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o) { return [BitConverter]::ToUInt32($b, $o) }
function U64([int]$o) { return [BitConverter]::ToUInt64($b, $o) }
function U16([int]$o) { return [BitConverter]::ToUInt16($b, $o) }

$nStreams = U32 8; $dirRva = U32 12
$excRva=-1; $modRva=-1; $memRva=-1
for ($i=0; $i -lt $nStreams; $i++) {
  $o = $dirRva + $i*12
  $t = U32 $o; $rv = U32 ($o+8)
  if ($t -eq 6) { $excRva = $rv }
  if ($t -eq 4) { $modRva = $rv }
  if ($t -eq 5) { $memRva = $rv }
}

# --- modules ---
$mods = @()
$nMod = U32 $modRva
for ($i=0; $i -lt $nMod; $i++) {
  $mo = $modRva + 4 + $i*108
  $base = [uint64](U64 $mo); $size = [uint32](U32 ($mo+8)); $nameRva = U32 ($mo+20)
  $name=''; $p=$nameRva
  while ($p+1 -lt $b.Length) { $c = U16 $p; if ($c -eq 0) { break }; $name += [char]$c; $p += 2 }
  $mods += [pscustomobject]@{ base=$base; size=$size; name=$name }
}
function ModOf([uint64]$a) {
  foreach ($m in $mods) { if ($a -ge $m.base -and $a -lt ($m.base + $m.size)) { return $m } }
  return $null
}

# --- memory ranges ---
$mem = @()
$nMem = U32 $memRva
for ($i=0; $i -lt $nMem; $i++) {
  $mo = $memRva + 4 + $i*16
  $start = [uint64](U64 $mo); $dsz = [uint32](U32 ($mo+8)); $drv = U32 ($mo+12)
  $mem += [pscustomobject]@{ start=$start; size=$dsz; rva=$drv }
}
function ReadU32At([uint64]$addr) {
  foreach ($m in $mem) {
    if ($addr -ge $m.start -and $addr -lt ($m.start + $m.size)) {
      $off = $m.rva + ($addr - $m.start)
      if ($off + 4 -le $b.Length) { return [BitConverter]::ToUInt32($b, [int]$off) }
    }
  }
  return $null
}

# --- exception thread context ---
$threadCtx = $excRva + 8 + 152   # after MINIDUMP_EXCEPTION (152 bytes)
$eip = [uint64](U32 ($threadCtx + 184))
$ebp = [uint64](U32 ($threadCtx + 180))
$esp = [uint64](U32 ($threadCtx + 196))

function Fmt([uint64]$a) {
  $m = ModOf $a
  if ($m) { return "{0}+0x{1:X}" -f $m.name, ($a - $m.base) }
  return "0x{0:X8}" -f $a
}

"EIP = " + (Fmt $eip)
"EBP = " + (Fmt $ebp)
"ESP = " + (Fmt $esp)
"--- stack walk (EBP chain) ---"
$cur = $ebp
for ($frame=0; $frame -lt 40; $frame++) {
  $nextEbp = ReadU32At $cur
  $ret = ReadU32At ($cur + 4)
  if ($ret -eq $null) { break }
  "[{0,2}] ret={1}" -f $frame, (Fmt ([uint64]$ret))
  if ($nextEbp -eq $null -or $nextEbp -eq 0 -or $nextEbp -le $cur) { break }
  $cur = [uint64]$nextEbp
}
