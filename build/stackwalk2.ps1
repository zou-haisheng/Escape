param([string]$Dump = 'C:\Users\19697\AppData\Local\Temp\Escape\EscapeCrashDump20261206-001920.dmp')
$ErrorActionPreference = 'Stop'
$b = [IO.File]::ReadAllBytes($Dump)
function U32([int]$o) { return [BitConverter]::ToUInt32($b, $o) }
function U64([int]$o) { return [BitConverter]::ToUInt64($b, $o) }
function U16([int]$o) { return [BitConverter]::ToUInt16($b, $o) }

$nStreams = U32 8; $dirRva = U32 12
$excRva=-1; $modRva=-1; $threadRva=-1
for ($i=0; $i -lt $nStreams; $i++) {
  $o = $dirRva + $i*12
  $t = U32 $o; $rv = U32 ($o+8)
  if ($t -eq 6) { $excRva = $rv }
  if ($t -eq 4) { $modRva = $rv }
  if ($t -eq 3) { $threadRva = $rv }
}

# modules
$mods = @()
$nMod = U32 $modRva
for ($i=0; $i -lt $nMod; $i++) {
  $mo = $modRva + 4 + $i*108
  $base = [uint64](U64 $mo); $size = [uint32](U32 ($mo+8)); $nameRva = U32 ($mo+20)
  $name=''; $p=$nameRva
  while ($p+1 -lt $b.Length) { $c = U16 $p; if ($c -eq 0) { break }; $name += [char]$c; $p += 2 }
  $mods += [pscustomobject]@{ base=$base; size=$size; name=$name }
}
function ModOf([uint64]$a) { foreach ($m in $mods) { if ($a -ge $m.base -and $a -lt ($m.base + $m.size)) { return $m } }; return $null }
function Fmt([uint64]$a) { $m = ModOf $a; if ($m) { return "{0}+0x{1:X}" -f $m.name, ($a - $m.base) }; return "0x{0:X8}" -f $a }

# read memory at an RVA-in-file
function ReadU32File([int]$rva) { if ($rva+4 -le $b.Length) { return [BitConverter]::ToUInt32($b, $rva) }; return $null }

# exception thread id
$excThreadId = U32 $excRva

# thread list
$nThreads = U32 $threadRva
"threads=$nThreads excThreadId=$excThreadId"
$faultCtxRva = -1; $faultStackStart = 0; $faultStackSize = 0
for ($i=0; $i -lt $nThreads; $i++) {
  $to = $threadRva + 4 + $i*48
  $tid = U32 $to
  $stackStart = [uint64](U64 ($to+24)); $stackSize = [uint32](U32 ($to+32)); $stackRva = U32 ($to+36)
  $ctxSize = U32 ($to+40); $ctxRva = U32 ($to+44)
  if ($tid -eq $excThreadId) {
    $faultCtxRva = $ctxRva; $faultStackStart = $stackStart; $faultStackSize = $stackSize
    "fault thread $tid ctxSize=$ctxSize stack=[0x{0:X}, +0x{1:X}]" -f $stackStart, $stackSize
  }
}

if ($faultCtxRva -lt 0) { throw 'fault thread not found' }
$ctx = $faultCtxRva
$eip = [uint64](U32 ($ctx + 184))
$ebp = [uint64](U32 ($ctx + 180))
$esp = [uint64](U32 ($ctx + 196))
"EIP=" + (Fmt $eip) + "  EBP=0x{0:X8} ESP=0x{1:X8}" -f $ebp, $esp

# memory read: check stack descriptor then nothing else (use stack only)
function ReadStackU32([uint64]$addr) {
  if ($addr -ge $faultStackStart -and $addr -lt ($faultStackStart + $faultStackSize)) {
    $off = ($addr - $faultStackStart)
    # stack data rva: need it. store it
    return $null
  }
  return $null
}

# We need the stack data RVA. Re-find it.
for ($i=0; $i -lt $nThreads; $i++) {
  $to = $threadRva + 4 + $i*48
  if ((U32 $to) -eq $excThreadId) {
    $script:stackRva = U32 ($to+36)
  }
}
function RdU32([uint64]$addr) {
  if ($addr -ge $faultStackStart -and $addr -lt ($faultStackStart + $faultStackSize)) {
    $off = $script:stackRva + ($addr - $faultStackStart)
    if ($off+4 -le $b.Length) { return [BitConverter]::ToUInt32($b, [int]$off) }
  }
  return $null
}

"--- EBP chain ---"
$cur = $ebp
for ($frame=0; $frame -lt 50; $frame++) {
  $nextEbp = RdU32 $cur
  $ret = RdU32 ($cur + 4)
  if ($ret -eq $null -or $ret -eq 0) { break }
  "[{0,2}] {1}" -f $frame, (Fmt ([uint64]$ret))
  if ($nextEbp -eq $null -or $nextEbp -eq 0 -or $nextEbp -le $cur) { break }
  $cur = [uint64]$nextEbp
}
