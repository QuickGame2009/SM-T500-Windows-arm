# android.ps1 - lo comun de los instaladores: leer ficheros de las particiones de Android de la propia tablet (del disco solo se lee) y
# saber que hay instalado.  Lo cargan T500Wifi\instalar-wifi.ps1 y T500Dsp\instalar-sonido.ps1.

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
function Busca-Parte([string]$Nombre) {       # en la tabla GPT del disco
  $h = Read-At 512 512
  if ([Text.Encoding]::ASCII.GetString($h, 0, 8) -ne 'EFI PART') { return $null }
  $ent = [long][BitConverter]::ToUInt64($h, 72); $num = [int][BitConverter]::ToUInt32($h, 80); $tam = [int][BitConverter]::ToUInt32($h, 84)
  if ($num -gt 256 -or $tam -ne 128) { return $null }
  $d = Read-At ($ent * 512) ($num * $tam)
  for ($i = 0; $i -lt $num; $i++) { if ([Text.Encoding]::Unicode.GetString($d, $i * $tam + 56, 72).TrimEnd([char]0) -ceq $Nombre) { return [long][BitConverter]::ToUInt64($d, $i * $tam + 32) * 512 } }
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
  if ([BitConverter]::ToUInt16($s, 56) -ne 0xEF53) { throw 'la particion no es ext4.' }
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

# ---- FAT16: las particiones "modem", "apnhlos" y "bluetooth" ----
function Abre-Fat {
  $b = Read-At 0 512; $ss = [int][BitConverter]::ToUInt16($b, 11)      # sectores de 512 (modem, apnhlos) o de 4096 (bluetooth)
  $script:spc = [int]$b[13]; $res = [int][BitConverter]::ToUInt16($b, 14); $nf = [int]$b[16]; $script:fatRaiz = [int][BitConverter]::ToUInt16($b, 17); $tf = [int][BitConverter]::ToUInt16($b, 22)
  if ($ss -notin 512, 4096 -or [Text.Encoding]::ASCII.GetString($b, 54, 5) -ne 'FAT16' -or -not $script:spc) { throw 'la particion no es FAT16' }
  $script:fat = Read-At ($res * $ss) ($tf * $ss); $script:trozo = $script:spc * $ss; $script:dir0 = ($res + $nf * $tf) * $ss; $script:datos = $script:dir0 + $script:fatRaiz * 32
}
function Fat-Contenido([int]$C, [int]$Tam) {      # Tam -1: una carpeta, hasta el final de la cadena
  $tr = $script:trozo; $cad = @(); while ($C -ge 2 -and $C -lt 0xFFF0) { $cad += $C; $C = [int][BitConverter]::ToUInt16($script:fat, $C * 2); if ($cad.Count -gt 20000) { throw 'cadena rota' } }
  if ($Tam -lt 0) { $Tam = $cad.Count * $tr }
  $d = New-Object byte[] $Tam; $i = 0
  while ($i -lt $cad.Count) {                     # los trozos seguidos, de una vez
    $n = 1; while ($i + $n -lt $cad.Count -and $cad[$i + $n] -eq $cad[$i] + $n -and $n -lt 256) { $n++ }
    $k = [Math]::Min($n * $tr, $Tam - $i * $tr); if ($k -le 0) { break }
    [Array]::Copy((Read-At ($script:datos + ([long]$cad[$i] - 2) * $tr) $k), 0, $d, $i * $tr, $k); $i += $n
  }
  return ,$d
}
$script:nFat = 0; $script:bFat = 0
function Fat-Recorre($D, [string]$A, [string]$Solo, [string]$Patron = '') {       # $Solo: esa carpeta nada mas; $Patron: solo los ficheros que casen
  for ($p = 0; $p + 32 -le $D.Length -and $D[$p]; $p += 32) {
    if ($D[$p] -eq 0xE5 -or $D[$p] -eq 0x2E -or ($D[$p + 11] -band 8)) { continue }
    $n = [Text.Encoding]::ASCII.GetString($D, $p, 8).Trim().ToLower(); $e = [Text.Encoding]::ASCII.GetString($D, $p + 8, 3).Trim().ToLower(); if ($e) { $n = "$n.$e" }
    if ($Solo -and $n -ne $Solo) { continue }
    $c = [int][BitConverter]::ToUInt16($D, $p + 26)
    if ($D[$p + 11] -band 16) { $ruta = $A; if (-not $Solo) { $ruta = Join-Path $A $n }; New-Item -ItemType Directory $ruta -Force | Out-Null; Fat-Recorre (Fat-Contenido $c (-1)) $ruta '' $Patron; continue }
    if ($Patron -and $n -notmatch $Patron) { continue }
    $b = Fat-Contenido $c ([int][BitConverter]::ToUInt32($D, $p + 28))
    [IO.File]::WriteAllBytes((Join-Path $A $n), $b); $script:nFat++; $script:bFat += $b.Length
  }
}
function Ext4-Busca([long]$Dir, [string]$N) { foreach ($e in (Lista $Dir)) { if ($e.N -ceq $N) { return $e.I } }; return 0 }

# ---- drivers ----
# Instala un driver en su dispositivo ACPI si la UEFI lo tiene (29-dic en adelante) y quita el dispositivo raiz antiguo; si no, lo crea como raiz.
# Deja $LASTEXITCODE a 0 si ha ido bien.
$script:acpi = @{ T500Dsp = 'SMTA0008'; T500Audio = 'SMTA0009'; T500Wifi = 'SMTA0010'; T500Venus = 'SMTA0011'; T500Gpu = 'T5000610' }
function En-Acpi([string]$N) { return [bool]($script:acpi[$N] -and @(Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object InstanceId -like "ACPI\$($script:acpi[$N])\*").Count) }
function Instala-Driver([string]$N, [string]$Inf, [string]$Inst) {
  if (-not (En-Acpi $N)) { & $Inst instalar $Inf "ROOT\$N"; return }
  if (@(Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object InstanceId -like "ROOT\*" | Where-Object { @($_.HardwareID) -contains "ROOT\$N" }).Count) { & $Inst quitar "ROOT\$N" | Out-Null; "se quita el dispositivo raiz antiguo" }
  pnputil.exe /add-driver $Inf /install | Where-Object { $_ -match 'ACPI|rror|instalad' } | ForEach-Object { $_.Trim() }
  if ($LASTEXITCODE -in 0, 259, 3010, 1641) { $global:LASTEXITCODE = 0 }
}
function Mismo-Driver([string]$S, [string]$Sys) {       # lo que usa Windows es justo este fichero?
  $r = "$((Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$S" -ErrorAction SilentlyContinue).ImagePath)" -replace '^\\\?\?\\', '' -replace '^\\?SystemRoot', $env:windir -replace '^System32', "$env:windir\System32"
  return [bool]($r -and (Test-Path $r) -and (Test-Path $Sys) -and (Get-FileHash $r).Hash -eq (Get-FileHash $Sys).Hash)
}
function Fw-Entero([string]$A, [string]$Nom) {       # estan todos los trozos que dice la cabecera de un firmware de Qualcomm (.mdt y .bNN), y enteros?
  $m = Join-Path $A "$Nom.mdt"; if (-not (Test-Path $m)) { return $false }
  $b = [IO.File]::ReadAllBytes($m); if ($b.Length -lt 52 -or [BitConverter]::ToUInt32($b, 0) -ne 0x464C457F) { return $false }
  $o = [int][BitConverter]::ToUInt32($b, 28); $n = [int][BitConverter]::ToUInt16($b, 44)
  for ($i = 0; $i -lt $n; $i++) {
    $p = $o + $i * 32; $t = [long][BitConverter]::ToUInt32($b, $p + 16)
    if ([BitConverter]::ToUInt32($b, $p) -ne 1 -or (([BitConverter]::ToUInt32($b, $p + 24) -shr 24) -band 7) -eq 2 -or -not $t) { continue }
    $f = Get-Item (Join-Path $A ("$Nom.b{0:00}" -f $i)) -ErrorAction SilentlyContinue; if (-not $f -or $f.Length -ne $t) { return $false }
  }
  return $true
}
# de uno en uno: tras reiniciar, el Wi-Fi y el sonido pueden querer terminar a la vez
function Coge-Turno { $script:turno = New-Object Threading.Mutex $false, 'Global\T500Instalar'; try { [void]$script:turno.WaitOne() } catch { } }
function Suelta-Turno { if ($script:turno) { try { $script:turno.ReleaseMutex() } catch { }; $script:turno = $null } }
