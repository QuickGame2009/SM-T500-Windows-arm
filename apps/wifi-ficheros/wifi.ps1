# Saca de la propia tablet los ficheros del Wi-Fi que hay en la particion vendor de Android.  SOLO LEE: abre el disco sin permiso para escribir.
# Son de Qualcomm y Samsung: no se publican, cada uno usa los de su tablet.
param([string]$Disco = '', [string]$Destino = "$env:windir\T500Wifi")
$ErrorActionPreference = 'Stop'
$aqui = $PSScriptRoot; $t = Join-Path $aqui 't'; $sal = Join-Path $t 'resultado.txt'
Remove-Item (Join-Path $aqui 'resultado.zip'), $t -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Write-Host $x; Add-Content -Path $sal -Value $x -Encoding UTF8 }

Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; using Microsoft.Win32.SafeHandles;
public static class T500Disco { [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern SafeFileHandle CreateFileW(string n, uint acceso, uint comparte, IntPtr seg, uint modo, uint marcas, IntPtr plantilla); }'
function Abre($x) {       # 0x80000000 = solo leer
  if ($x -notlike '\\.\*') { return [IO.File]::OpenRead($x) }
  $h = [T500Disco]::CreateFileW($x, [uint32]2147483648, 3, [IntPtr]::Zero, 3, 0, [IntPtr]::Zero)
  if ($h.IsInvalid) { throw "no se abre: error $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
  return New-Object IO.FileStream $h, ([IO.FileAccess]::Read), 4096
}
# leer del disco: Windows solo deja de sector en sector, asi que se piden bloques enteros de 4 KB
$script:base = [long]0
function Read-At([long]$Pos, [int]$N) {
  $p = $Pos + $script:base; $a = $p - ($p % 4096); $sobra = [int]($p - $a); $n2 = [int]([Math]::Ceiling(($sobra + $N) / 4096.0) * 4096)
  $c = New-Object byte[] $n2; [void]$script:fs.Seek($a, [IO.SeekOrigin]::Begin); $k = 0
  while ($k -lt $n2) { $r = $script:fs.Read($c, $k, $n2 - $k); if ($r -le 0) { break }; $k += $r }
  if ($k -lt $sobra + $N) { throw "lectura cortada en $p" }
  $b = New-Object byte[] $N; [Array]::Copy($c, $sobra, $b, 0, $N); return ,$b
}
function Busca-Super {       # en la tabla GPT del disco
  $h = Read-At 512 512
  if ([Text.Encoding]::ASCII.GetString($h, 0, 8) -ne 'EFI PART') { return $null }
  $ent = [long][BitConverter]::ToUInt64($h, 72); $num = [int][BitConverter]::ToUInt32($h, 80); $tam = [int][BitConverter]::ToUInt32($h, 84)
  if ($num -gt 256 -or $tam -ne 128) { return $null }
  $d = Read-At ($ent * 512) ($num * $tam)
  for ($i = 0; $i -lt $num; $i++) { if ([Text.Encoding]::Unicode.GetString($d, $i * $tam + 56, 72).TrimEnd([char]0) -ceq 'super') { return [long][BitConverter]::ToUInt64($d, $i * $tam + 32) * 512 } }
  return $null
}
function Get-VendorExtent([byte[]]$d) {
  if ($d.Length -lt 0x4000 -or [BitConverter]::ToUInt32($d, 0x1000) -ne 0x616C4467) { throw 'super no tiene metadatos LP: se ha borrado Android de esta tablet?' }
  $h = 0x3000
  if ([BitConverter]::ToUInt32($d, $h) -ne 0x414C5030) { throw 'No encuentro la cabecera LP en super.' }
  $t = $h + [int][BitConverter]::ToUInt32($d, $h + 8)
  $pOff = [int][BitConverter]::ToUInt32($d, $h + 80); $pNum = [int][BitConverter]::ToUInt32($d, $h + 84); $pTam = [int][BitConverter]::ToUInt32($d, $h + 88)
  $eOff = [int][BitConverter]::ToUInt32($d, $h + 92); $eTam = [int][BitConverter]::ToUInt32($d, $h + 100)
  for ($i = 0; $i -lt $pNum; $i++) {
    $p = $t + $pOff + $i * $pTam
    $n = [Text.Encoding]::ASCII.GetString($d, $p, 36).TrimEnd([char]0)
    if ($n -ne 'vendor' -and $n -ne 'vendor_a') { continue }
    $prim = [int][BitConverter]::ToUInt32($d, $p + 40); $num = [int][BitConverter]::ToUInt32($d, $p + 44)
    if ($num -ne 1) { throw "vendor esta en $num trozos y este script solo sabe con uno." }
    $e = $t + $eOff + $prim * $eTam
    if ([BitConverter]::ToUInt32($d, $e + 8) -ne 0) { throw 'vendor no es un trozo lineal de super.' }
    return [pscustomobject]@{ Inicio = [long][BitConverter]::ToUInt64($d, $e + 12); Sectores = [long][BitConverter]::ToUInt64($d, $e) }
  }
  throw 'No encuentro la particion vendor dentro de super.'
}
function Open-Ext4 {
  $s = Read-At 1024 1024
  if ([BitConverter]::ToUInt16($s, 56) -ne 0xEF53) { throw 'vendor no es ext4.' }
  $script:bs = [int](1024 -shl [int][BitConverter]::ToUInt32($s, 24))
  $script:ipg = [long][BitConverter]::ToUInt32($s, 40)
  $script:its = [int][BitConverter]::ToUInt16($s, 88)
  $script:gds = 32
  if ([BitConverter]::ToUInt32($s, 96) -band 0x80) { $script:gds = [int][BitConverter]::ToUInt16($s, 254) }
  $script:gdt = [long]([BitConverter]::ToUInt32($s, 20) + 1) * $script:bs
}
function Get-Inodo([long]$N) {
  $g = [long][Math]::Floor(($N - 1) / $script:ipg)
  $d = Read-At ($script:gdt + $g * $script:gds) $script:gds
  $tabla = [long][BitConverter]::ToUInt32($d, 8)
  if ($script:gds -ge 64) { $tabla += [long][BitConverter]::ToUInt32($d, 40) * 4294967296 }
  return ,(Read-At ($tabla * $script:bs + (($N - 1) % $script:ipg) * $script:its) $script:its)
}
function Copy-Extents([byte[]]$n, [int]$o, [byte[]]$dst) {
  if ([BitConverter]::ToUInt16($n, $o) -ne 0xF30A) { throw 'Fichero sin extents: formato no esperado.' }
  $num = [int][BitConverter]::ToUInt16($n, $o + 2); $prof = [int][BitConverter]::ToUInt16($n, $o + 6)
  for ($i = 1; $i -le $num; $i++) {
    $e = $o + 12 * $i
    if ($prof -gt 0) {
      $hijo = [long][BitConverter]::ToUInt32($n, $e + 4) + [long][BitConverter]::ToUInt16($n, $e + 8) * 4294967296
      Copy-Extents (Read-At ($hijo * $script:bs) $script:bs) 0 $dst
      continue
    }
    $len = [int][BitConverter]::ToUInt16($n, $e + 4)
    if ($len -gt 32768) { continue }                       # reservado sin escribir: ceros
    $pos = [long][BitConverter]::ToUInt32($n, $e) * $script:bs
    $fis = [long][BitConverter]::ToUInt32($n, $e + 8) + [long][BitConverter]::ToUInt16($n, $e + 6) * 4294967296
    $c = [Math]::Min([long]$len * $script:bs, $dst.Length - $pos)
    if ($c -le 0) { continue }
    [Array]::Copy((Read-At ($fis * $script:bs) ([int]$c)), 0, $dst, $pos, $c)
  }
}
function Get-Contenido([long]$N) {
  $i = Get-Inodo $N
  $dst = New-Object byte[] ([int][BitConverter]::ToUInt32($i, 4))
  if ($dst.Length) { Copy-Extents $i 40 $dst }
  return ,$dst
}
function Lista([long]$Dir) {       # nombre, inodo y tipo (1 fichero, 2 carpeta, 7 enlace)
  $d = Get-Contenido $Dir; $p = 0; $r = @()
  while ($p + 8 -le $d.Length) {
    $ino = [long][BitConverter]::ToUInt32($d, $p); $rl = [int][BitConverter]::ToUInt16($d, $p + 4); if ($rl -lt 8) { break }
    if ($ino) { $n = [Text.Encoding]::UTF8.GetString($d, $p + 8, $d[$p + 6]); if ($n -ne '.' -and $n -ne '..') { $r += [pscustomobject]@{ N = $n; I = $ino; T = [int]$d[$p + 7] } } }
    $p += $rl
  }
  return ,$r
}
function Enlace([long]$N) { $i = Get-Inodo $N; $l = [int][BitConverter]::ToUInt32($i, 4); if ($l -lt 60) { return [Text.Encoding]::UTF8.GetString($i, 40, $l) }; return [Text.Encoding]::UTF8.GetString((Get-Contenido $N)) }
$script:sacados = 0
function Recorre([long]$Dir, [string]$Ruta, [int]$Hondo) {
  foreach ($e in (Lista $Dir)) {
    $r = "$Ruta/$($e.N)"
    if ($e.T -eq 2) { if ($Hondo -lt 5) { Recorre $e.I $r ($Hondo + 1) }; continue }
    if ($r -notmatch 'wlan|WCNSS|cnss|/wifi|grippower') { continue }
    if ($e.T -eq 7) { Di "  $r -> $(Enlace $e.I)"; continue }
    if ($e.T -ne 1) { continue }
    $tam = [BitConverter]::ToUInt32((Get-Inodo $e.I), 4)
    # los programas y modulos de Android no hacen falta: solo se apunta que estan
    if ($tam -gt 12MB -or $r -match '^/(bin|lib|lib64)/|\.ko$|\.so$') { Di "  $r  $tam bytes (no se copia)"; continue }
    $b = Get-Contenido $e.I; $n = $r.TrimStart('/') -replace '/', '__'
    [IO.File]::WriteAllBytes((Join-Path $t $n), $b); $script:sacados++
    if ($e.N -match '^(wlanmdsp\.mbn|bdwlan)') { [IO.File]::WriteAllBytes((Join-Path $Destino $e.N), $b) }
    Di "  $r  $tam bytes"
  }
}

Di "FICHEROS DEL WI-FI, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$sitio = $null
try {
  New-Item -ItemType Directory $Destino -Force | Out-Null
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  foreach ($x in $discos) {
    try { $script:fs = Abre $x; $script:base = [long]0; $sitio = Busca-Super } catch { Di "$x`: $($_.Exception.Message)"; $sitio = $null }
    if ($sitio) { Di "$x`: super en $sitio"; break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $sitio) { throw 'No encuentro la particion super en ningun disco.' }
  $script:base = $sitio; $v = Get-VendorExtent (Read-At 0 262144)
  Di "vendor: sector $($v.Inicio), $([int]($v.Sectores / 2048)) MB"
  $script:base = $sitio + $v.Inicio * 512; Open-Ext4
  Recorre 2 '' 0
  Di "sacados: $($script:sacados)"
  Di "firmware del Wi-Fi: $(if (Test-Path (Join-Path $Destino 'wlanmdsp.mbn')) { 'SI, guardado' } else { 'NO ESTA' })"
} catch { Di "FALLO: $($_.Exception.Message)" } finally { if ($script:fs) { $script:fs.Dispose() } }
Compress-Archive (Join-Path $t '*') (Join-Path $aqui 'resultado.zip') -Force
if (Test-Path (Join-Path $aqui 'resultado.zip')) { Remove-Item $t -Recurse -Force; Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip (no lo publiques: son ficheros de Qualcomm y Samsung).' -ForegroundColor Green }
