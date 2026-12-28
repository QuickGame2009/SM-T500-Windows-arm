# Instala o actualiza el Wi-Fi.  Lo llama instalar.cmd; tambien se puede abrir solo, como administrador.
# El firmware sale de la propia tablet (particiones modem, vendor y efs de Android): del disco solo se lee.
# Si ya habia uno en marcha hace falta reiniciar en medio, y entonces termina solo al entrar en Windows (-Sigue).
param([switch]$Sigue, [string]$Disco = '', [string]$Destino = "$env:windir\T500Wifi")
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $inst = Join-Path (Split-Path $aqui) 'T500Instalar.exe'; $rpm = Join-Path (Split-Path $aqui) 'T500Rpm'
$srv = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $par = "$srv\T500Wifi\Parameters"; $log = "$env:windir\T500Wifi.log"; $tarea = 'T500Wifi-terminar'
function Di($t) { Write-Host $t }
function Aparato($s) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $s | Select-Object -First 1 }
function Acaba($t, $c, $n) { if ($n) { sc.exe config T500Wifi start= demand | Out-Null }       # si falla, que el que hubiera vuelva al reiniciar
  Write-Host $t -ForegroundColor $c; if ($Sigue) { Read-Host 'Pulsa Intro para cerrar' | Out-Null }; exit $n }
function DirDeFabrica { if ($script:mac -and (Test-Path $par)) { $m = $script:mac; Set-ItemProperty $par Mac1 ($m[0] + $m[1] * 256 + $m[2] * 65536) -Type DWord; Set-ItemProperty $par Mac2 ($m[3] + $m[4] * 256 + $m[5] * 65536) -Type DWord } }
function Despues($porque) {       # dejar el Wi-Fi sin arrancar en el siguiente encendido y terminar entonces
  if ($Sigue) { sc.exe config T500Wifi start= demand | Out-Null; Acaba "No se ha podido: $porque  Reinicia y ejecuta otra vez instalar.cmd T500Wifi." Red 1 }
  if (Test-Path "$srv\T500Wifi") { sc.exe config T500Wifi start= disabled | Out-Null }
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable
  $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  if (Get-ScheduledTask $tarea -ErrorAction SilentlyContinue) { Acaba "$porque  REINICIA la tablet: al entrar en Windows termina solo.  No borres esta carpeta hasta entonces." Yellow 0 }
  Acaba "$porque  REINICIA la tablet y ejecuta otra vez instalar.cmd T500Wifi." Yellow 0
}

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

# ---- FAT16: la particion "modem" ----
function Abre-Fat {
  $b = Read-At 0 512
  $script:spc = [int]$b[13]; $res = [int][BitConverter]::ToUInt16($b, 14); $nf = [int]$b[16]; $script:raiz = [int][BitConverter]::ToUInt16($b, 17); $tf = [int][BitConverter]::ToUInt16($b, 22)
  if ([BitConverter]::ToUInt16($b, 11) -ne 512 -or [Text.Encoding]::ASCII.GetString($b, 54, 5) -ne 'FAT16' -or -not $script:spc) { throw 'la particion modem no es FAT16' }
  $script:fat = Read-At ($res * 512) ($tf * 512); $script:dir0 = ($res + $nf * $tf) * 512; $script:datos = $script:dir0 + $script:raiz * 32
}
function Fat-Contenido([int]$C, [int]$Tam) {      # Tam -1: una carpeta, hasta el final de la cadena
  $tr = $script:spc * 512; $cad = @(); while ($C -ge 2 -and $C -lt 0xFFF0) { $cad += $C; $C = [int][BitConverter]::ToUInt16($script:fat, $C * 2); if ($cad.Count -gt 20000) { throw 'cadena rota' } }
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
function Fat-Recorre($D, [string]$A, [string]$Solo) {
  for ($p = 0; $p + 32 -le $D.Length -and $D[$p]; $p += 32) {
    if ($D[$p] -eq 0xE5 -or $D[$p] -eq 0x2E -or ($D[$p + 11] -band 8)) { continue }
    $n = [Text.Encoding]::ASCII.GetString($D, $p, 8).Trim().ToLower(); $e = [Text.Encoding]::ASCII.GetString($D, $p + 8, 3).Trim().ToLower(); if ($e) { $n = "$n.$e" }
    if ($Solo -and $n -ne $Solo) { continue }
    $c = [int][BitConverter]::ToUInt16($D, $p + 26)
    if ($D[$p + 11] -band 16) { $ruta = $A; if (-not $Solo) { $ruta = Join-Path $A $n }; New-Item -ItemType Directory $ruta -Force | Out-Null; Fat-Recorre (Fat-Contenido $c (-1)) $ruta ''; continue }
    $b = Fat-Contenido $c ([int][BitConverter]::ToUInt32($D, $p + 28))
    [IO.File]::WriteAllBytes((Join-Path $A $n), $b); $script:nFat++; $script:bFat += $b.Length
  }
}
function Ext4-Busca([long]$Dir, [string]$N) { foreach ($e in (Lista $Dir)) { if ($e.N -ceq $N) { return $e.I } }; return 0 }

function Ficheros {
  New-Item -ItemType Directory $Destino -Force | Out-Null
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  foreach ($x in $discos) {
    $mo = $null
    try { $script:base = [long]0; $script:fs = Abre $x; $mo = Busca-Parte 'modem'; $su = Busca-Parte 'super'; $ef = Busca-Parte 'efs' } catch { Di "  $x`: $($_.Exception.Message)" }
    if ($mo -and $su) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $mo -or -not $su) { throw 'no encuentro las particiones de Android' }
  try {
    $script:base = $mo; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:raiz * 32)) $Destino 'image'
    Di "  modem: $($script:nFat) archivos, $([int]($script:bFat / 1MB)) MB"
    $script:base = $su; $v = Get-VendorExtent (Read-At 0 262144); $script:base = $su + $v.Inicio * 512; Open-Ext4
    $f = Ext4-Busca 2 'firmware'; $b = $null
    foreach ($n in 'wlanmdsp_SM-T500.mbn', 'wlanmdsp.mbn') { $i = Ext4-Busca $f $n; if ($i) { $b = Get-Contenido $i; if ($b.Length -gt 1MB) { Di "  Wi-Fi: $n, $($b.Length) bytes"; break } } }
    if (-not $b -or $b.Length -le 1MB) { throw 'no encuentro el firmware del Wi-Fi' }
    [IO.File]::WriteAllBytes((Join-Path $Destino 'wlanmdsp.mbn'), $b)
    $w = Ext4-Busca (Ext4-Busca $f 'wlan') 'qca_cld'; foreach ($n in 'bdwlan.bin', 'regdb.bin') { $i = Ext4-Busca $w $n; if (-not $i) { throw "no encuentro $n" }; $k = Get-Contenido $i; [IO.File]::WriteAllBytes((Join-Path $Destino $n), $k); Di "  calibracion: $n, $($k.Length) bytes" }
    # la direccion de fabrica del Wi-Fi: esta en la particion efs de esta misma tablet.  Solo se lee, y no se escribe en el resultado
    if ($ef) { try {
      $script:base = $ef; Open-Ext4; $i = Ext4-Busca (Ext4-Busca 2 'wifi') '.mac.info'
      if ($i) { $m = [Text.Encoding]::ASCII.GetString((Get-Contenido $i)).Trim(); if ($m -match '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$') { $m = @($m -split ':' | ForEach-Object { [Convert]::ToInt32($_, 16) }); if (-not ($m[0] -band 1) -and ($m | Measure-Object -Sum).Sum) { $script:mac = $m } } }
    } catch { Di "  direccion de fabrica: $($_.Exception.Message)" } }
    Di "  direccion de fabrica: $(if ($script:mac) { 'encontrada' } else { 'no esta; se usa la inventada' })"
  } finally { $script:fs.Dispose() }
  $tam = (Get-Item (Join-Path $Destino 'modem.mdt') -ErrorAction SilentlyContinue).Length
  if ($tam -lt 1000 -or (Get-Item (Join-Path $Destino 'wlanmdsp.mbn')).Length -ne $b.Length) { throw 'los archivos no se han copiado bien' }
}

if ($Sigue) { Write-Host 'Terminando de instalar el Wi-Fi...  No cierres esta ventana.' -ForegroundColor Yellow }
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
if ([Environment]::OSVersion.Version.Build -lt 22000) { Acaba 'El Wi-Fi necesita Windows 11.' Red 1 }

# el firmware
try { $ErrorActionPreference = 'Stop'; Ficheros } catch {
  $f = $_.Exception.Message
  if (-not (Test-Path "$Destino\modem.mdt") -or -not (Test-Path "$Destino\wlanmdsp.mbn")) { Acaba "No se ha podido sacar el firmware de la tablet: $f" Red 1 }
  Di "  firmware: se usa el que ya estaba ($f)"
} finally { $ErrorActionPreference = 'Continue' }

# el modem solo se puede arrancar una vez por encendido, y Windows guarda las contrasenas por tarjeta: no se quita, se actualiza encima
if (Test-Path "$srv\T500Wifi\Sesion") { Despues 'El Wi-Fi esta en marcha y no se puede cambiar sin reiniciar.' }

foreach ($c in Get-ChildItem "$rpm\*.cer", "$aqui\*.cer" -ErrorAction SilentlyContinue) { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
if (-not (Aparato T500Rpm)) { pnputil /add-driver "$rpm\T500Rpm.inf" /install | Out-Null; Start-Sleep 2 }
if (-not (Aparato T500Rpm)) { Acaba 'Falta T500Rpm (alimentacion).  Hace falta la UEFI del 22-12-2026 o posterior.' Red 1 }

Remove-Item $log -Force -ErrorAction SilentlyContinue
if (Test-Path $par) {
  foreach ($n in 'Fallos', 'Paso') { Set-ItemProperty $par $n 0 -Type DWord }
  Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue
  DirDeFabrica
}
Set-Service WlanSvc -StartupType Automatic -ErrorAction SilentlyContinue; Start-Service WlanSvc -ErrorAction SilentlyContinue
Di '  instalando; la primera vez tarda uno o dos minutos'
& $inst instalar "$aqui\T500Wifi.inf" ROOT\T500Wifi | ForEach-Object { Di "  $_" }
sc.exe config T500Wifi start= demand | Out-Null
$v = Aparato T500Wifi; if ($v -and "$($v.Problem)" -match 'DISABLED') { Disable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue; Enable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
if (-not (Test-Path $par)) { Acaba 'El driver del Wi-Fi no se ha instalado.' Red 1 }
$t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = (Get-ItemProperty $par).Hecho) -and $t.Elapsed.TotalSeconds -lt 150) { Start-Sleep 1 }
DirDeFabrica       # la primera vez no habia donde apuntarla: vale desde el siguiente encendido
if ($h -eq 4) { Acaba 'WI-FI INSTALADO.  Conectate desde el icono de red de Windows.' Green 0 }
if (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'sin memoria para compartir') { Despues 'Windows no tenia memoria seguida para la radio: hay que hacerlo recien encendida.' }
Acaba "La radio no ha arrancado (resultado $h).  Mira $log" Red 1
