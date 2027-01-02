# Giro automatico: saca de la propia tablet los ajustes de los sensores (particiones persist y vendor de Android; solo se leen), pone el
# T500Dsp nuevo y, despues de reiniciar, mide como esta puesta la tablet (solo la primera vez) y prueba el giro y los altavoces.
param([switch]$Sigue, [string]$Disco = '', [string]$Destino = "$env:windir\T500Dsp\sensores", [switch]$SoloFicheros)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $srv = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp'; $par = "$srv\Parameters"; $log = "$env:windir\T500Dsp.log"; $tarea = 'T500Giro-terminar'
$auto = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AutoRotation'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Aparato($s) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $s | Select-Object -First 1 }
function Pon($n, $v) { Set-ItemProperty $par $n $v -Type DWord -ErrorAction SilentlyContinue }
function Dame($n) { (Get-ItemProperty $par -ErrorAction SilentlyContinue).$n }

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
function Ext4-Busca([long]$Dir, [string]$N) { foreach ($e in (Lista $Dir)) { if ($e.N -ceq $N) { return $e.I } }; return 0 }

$script:nFi = 0; $script:mal = 0
function Saca-Carpeta([long]$Dir, [string]$A, [bool]$Dentro) {      # con las fechas de los originales: el ADSP las compara
  New-Item -ItemType Directory $A -Force | Out-Null
  foreach ($e in (Lista $Dir)) {
    $ruta = Join-Path $A $e.N
    if ($e.T -eq 2) { if ($Dentro) { Saca-Carpeta $e.I $ruta $true }; continue }
    if ($e.T -ne 1) { continue }
    try {
      $i = Get-Inodo $e.I; [IO.File]::WriteAllBytes($ruta, (Get-Contenido $e.I))
      [IO.File]::SetLastWriteTimeUtc($ruta, ([DateTime]'1970-01-01').AddSeconds([BitConverter]::ToUInt32($i, 16))); $script:nFi++
    } catch { $script:mal++; Di "  no se puede sacar $($e.N): $($_.Exception.Message)" }
  }
}
function Ficheros {
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  foreach ($x in $discos) {
    $pe = $null
    try { $script:base = [long]0; $script:fs = Abre $x; $pe = Busca-Parte 'persist'; $su = Busca-Parte 'super' } catch { Di "  $x`: $($_.Exception.Message)" }
    if ($pe -and $su) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $pe -or -not $su) { throw 'no encuentro las particiones de Android (persist y super)' }
  if (Test-Path $Destino) { Remove-Item $Destino -Recurse -Force }
  try {
    $script:base = $pe; Open-Ext4
    $d = Ext4-Busca 2 'sensors'; if ($d) { $d = Ext4-Busca $d 'registry' }; if (-not $d) { throw 'persist no tiene el registro de los sensores' }
    Saca-Carpeta $d "$Destino\persist" $true; $n1 = $script:nFi
    $script:base = $su; $v = Get-VendorExtent (Read-At 0 262144); $script:base = $su + $v.Inicio * 512; Open-Ext4
    $d = Ext4-Busca (Ext4-Busca 2 'etc') 'sensors'; if (-not $d) { throw 'vendor no tiene la configuracion de los sensores' }
    Saca-Carpeta $d "$Destino\vendor" $true
    Di "  ajustes de los sensores: $n1 archivos de persist y $($script:nFi - $n1) de vendor$(if ($script:mal) { "; $($script:mal) MAL" })"
  } finally { $script:fs.Dispose() }
  if ($script:mal -or -not (Test-Path "$Destino\persist\sns_reg_config") -or -not (Test-Path "$Destino\vendor\config") -or @(Get-ChildItem "$Destino\persist\registry" -File).Count -lt 50) { Remove-Item $Destino -Recurse -Force -ErrorAction SilentlyContinue; throw 'faltan archivos: no se sigue, porque sin ellos el ADSP se cae' }
}

if ($SoloFicheros) { Ficheros; exit }

Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class T500Pant {
  [DllImport("user32.dll")] public static extern bool GetAutoRotationState(out int e);
  [DllImport("user32.dll", EntryPoint = "#2507")] static extern bool PonGiro(bool si);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern bool EnumDisplaySettingsW(string d, int n, IntPtr m);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int ChangeDisplaySettingsExW(string d, IntPtr m, IntPtr h, int f, IntPtr p);
  static IntPtr Modo() { IntPtr p = Marshal.AllocHGlobal(512); for (int i = 0; i < 512; i++) Marshal.WriteByte(p, i, 0); Marshal.WriteInt16(p, 68, 220); EnumDisplaySettingsW(null, -1, p); return p; }
  public static int Estado() { int e; return GetAutoRotationState(out e) ? e : -1; }
  public static string Giro(bool si) { try { return PonGiro(si).ToString(); } catch (Exception e) { return e.Message; } }
  public static int Orienta() { IntPtr p = Modo(); int o = Marshal.ReadInt32(p, 84); Marshal.FreeHGlobal(p); return o; }
  public static string Tam() { IntPtr p = Modo(); string s = Marshal.ReadInt32(p, 172) + "x" + Marshal.ReadInt32(p, 176); Marshal.FreeHGlobal(p); return s; }
  public static int Derecha() { IntPtr p = Modo(); int o = Marshal.ReadInt32(p, 84), a = Marshal.ReadInt32(p, 172), b = Marshal.ReadInt32(p, 176); if (o == 0) return 0;
    if ((o & 1) == 1) { Marshal.WriteInt32(p, 172, b); Marshal.WriteInt32(p, 176, a); } Marshal.WriteInt32(p, 84, 0); Marshal.WriteInt32(p, 72, 0x80 | 0x80000 | 0x100000); return ChangeDisplaySettingsExW(null, p, IntPtr.Zero, 1, IntPtr.Zero); }
}
'@
function Con-Nombre($e) { if ($e -eq 0) { return 'activado' }; $n = @(); $t = @{ 1 = 'desactivado'; 2 = 'suspendido'; 4 = 'escritorio remoto'; 8 = 'varias pantallas'; 16 = 'sin sensor'; 32 = 'pantalla o equipo no admitidos'; 64 = 'en una base'; 128 = 'modo portatil' }; foreach ($k in $t.Keys) { if ($e -band $k) { $n += $t[$k] } }; return $n -join ', ' }
function Acaba($t, $c) {
  Pon Medir 0
  Di '######## estado'
  Di "  giro de Windows: $([T500Pant]::Estado()) ($(Con-Nombre ([T500Pant]::Estado()))); pantalla $([T500Pant]::Tam()), orientacion $([T500Pant]::Orienta())"
  Di "  AutoRotation: $((Get-ItemProperty $auto -ErrorAction SilentlyContinue | Out-String) -replace '\s+', ' ')"
  Di "  ConvertibleSlateMode: $((Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\PriorityControl' -ErrorAction SilentlyContinue).ConvertibleSlateMode)"
  Di "  servicios: $((Get-Service SensorService, SensrSvc, SensorDataService -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Name) $($_.Status) $($_.StartType)" }) -join '; ')"
  Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'VID_0C62' -or $_.Class -eq 'Sensor' -or $_.Service -in 'T500Dsp', 'T500Audio', 'vhf' } | ForEach-Object { Di "  $($_.Status) $($_.Problem) $($_.Class) $($_.FriendlyName) [$($_.InstanceId)] $($_.Service)" }
  Di "  parametros: $((Get-ItemProperty $par | Select-Object * -ExcludeProperty PS* | Out-String) -replace '\s+', ' ')"
  Di '######## T500Dsp.log'; Get-Content $log -ErrorAction SilentlyContinue | Select-Object -Last 400 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 }
  Write-Host ''; Write-Host $t -ForegroundColor $c; Add-Content $sal $t -Encoding UTF8; Write-Host "Mandame resultado.txt (en $aqui)." -ForegroundColor Green
  if ($Sigue) { Read-Host 'Pulsa Intro para cerrar' | Out-Null }
  exit
}

Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
$nueva = (Get-FileHash "$aqui\T500Dsp\T500Dsp.sys").Hash; $marca = 'HKLM:\SOFTWARE\T500'
if ((Get-ItemProperty $marca -ErrorAction SilentlyContinue).Giro -ne $nueva) {
  Set-Content $sal "GIRO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
  Di '######## INSTALAR'
  if (-not (Aparato T500Dsp)) { Acaba 'Falta el sonido (T500Dsp): instalalo antes.' Red }
  Write-Host 'Al acabar hay que reiniciar una vez.  Guarda tus cosas y cierra lo que use sonido.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para empezar' | Out-Null
  $m = Get-ItemProperty $marca -ErrorAction SilentlyContinue; $ya = $m.Giro -and $m.GiroMedido -ne 0 -and $null -ne (Dame Ejes)        # ya medida: se conserva
  if (Test-Path "$Destino\persist\sns_reg_config") { Di '  los ajustes de los sensores ya estaban' }
  else { try { $ErrorActionPreference = 'Stop'; Ficheros } catch { $ErrorActionPreference = 'Continue'; Acaba "No se ha cambiado nada: $($_.Exception.Message)" Red } finally { $ErrorActionPreference = 'Continue' } }
  foreach ($c in Get-ChildItem "$aqui\T500Dsp\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
  $au = Aparato T500Audio                                    # la tarjeta de sonido habla directamente con T500Dsp: apagada mientras se cambia
  if ($au) { Disable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
  & "$aqui\T500Instalar.exe" instalar "$aqui\T500Dsp\T500Dsp.inf" ROOT\T500Dsp | ForEach-Object { Di "  $_" }; $bien = $LASTEXITCODE -eq 0
  if ($au) { Enable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
  foreach ($n in 'Paso', 'FallosSens', 'CaidasSens', 'Medir', 'Medidas') { Pon $n 0 }; Pon Sensores 1; if (-not $ya) { Pon Ejes 1 }
  if (-not $bien) { Acaba 'El driver no se ha instalado.  Reinicia: sigue el que habia.' Red }
  if (-not (Test-Path $marca)) { New-Item $marca | Out-Null }; Set-ItemProperty $marca Giro $nueva; Set-ItemProperty $marca GiroMedido $([int][bool]$ya)
  Remove-Item $log -Force -ErrorAction SilentlyContinue
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable; $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Write-Host 'INSTALADO.  Al volver a entrar en Windows sigue solo (si no, abre otra vez GIRO.cmd).  No borres esta carpeta.' -ForegroundColor Yellow
  Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}

Di "######## PROBAR, $(Get-Date -Format 'HH:mm'), encendida desde las $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))"
if (-not (Test-Path "$Destino\persist\sns_reg_config")) { Remove-ItemProperty $marca Giro; Acaba 'Faltan los ajustes de los sensores: abre otra vez GIRO.cmd.' Red }
Write-Host 'Esperando a los sensores (hasta 2 minutos)...  No hace falta tocar nada.'
$medido = (Get-ItemProperty $marca).GiroMedido -eq 1
if (-not $medido) { [void][T500Pant]::Giro($false) }          # que no gire hasta saber como va puesta
Pon Medir 1; Pon Medidas 0; $t = [Diagnostics.Stopwatch]::StartNew()
while ($t.Elapsed.TotalSeconds -lt 180) {
  Start-Sleep 2
  if ((Dame Medidas) -gt 0) { break }
  if ((Dame CaidasSens) -gt 0 -or (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'no aparece el acelerometro|sensores: faltan|sensores: sin sensores|sensores: no se abren|==== sin sonido')) { Start-Sleep 5; break }
}
Di "  medidas: $(Dame Medidas) a los $([int]$t.Elapsed.TotalSeconds) s; ADSP $(Dame Hecho); caidas $(Dame CaidasSens)"
if ((Dame CaidasSens) -gt 0) { Pon Sensores 0; Acaba 'El ADSP se ha caido al encender los sensores.  Los he dejado apagados: REINICIA y vuelve el sonido como antes.' Red }
if (-not (Dame Medidas)) { [void][T500Pant]::Giro($true); Acaba 'El acelerometro no ha dado medidas.' Red }

$ejes = [int](Dame Ejes)
if (-not $medido) {
$r = [T500Pant]::Derecha(); if ($r) { Di "  poner la pantalla apaisada: $r" }; Start-Sleep 2
Write-Host ''; Write-Host 'Coge la tablet APAISADA y DE PIE (como un cuadro), con la imagen DERECHA, y no la muevas hasta que avise.' -ForegroundColor Green
$antes = -1; $veces = 0; $ejes = -1; $t.Restart()
while ($t.Elapsed.TotalSeconds -lt 150) {
  Start-Sleep -Milliseconds 3500
  $m = [int](Dame Medida); $x = (($m -band 0x3FF) - 512) * 4; $y = ((($m -shr 10) -band 0x3FF) - 512) * 4; $z = ((($m -shr 20) -band 0x3FF) - 512) * 4
  $e = -1       # hacia donde esta arriba, visto por el sensor: con esos cuartos de vuelta queda en +Y
  if ([Math]::Abs($x) -gt 650 -and [Math]::Abs($y) -lt 400) { $e = if ($x -gt 0) { 1 } else { 3 } } elseif ([Math]::Abs($y) -gt 650 -and [Math]::Abs($x) -lt 400) { $e = if ($y -gt 0) { 0 } else { 2 } }
  Di "  x $x  y $y  z $z  -> $e"
  if ($e -ge 0 -and $e -eq $antes) { $veces++ } else { $veces = 0 }; $antes = $e
  if ($e -lt 0) { Write-Host '   mas de pie, por favor' }
  if ($veces -ge 2) { $ejes = $e; break }
}
if ($ejes -lt 0) { [void][T500Pant]::Giro($true); Acaba 'No he podido medir como esta puesta: abre otra vez GIRO.cmd.' Yellow }
Pon Ejes $ejes; Pon Medir 0; Di "  Ejes = $ejes"; Start-Sleep 4
}
Pon Medir 0

if (-not (Test-Path $auto)) { New-Item $auto -Force | Out-Null }; Set-ItemProperty $auto Enable 1 -Type DWord
Set-Service SensorService -StartupType Automatic -ErrorAction SilentlyContinue; Start-Service SensorService -ErrorAction SilentlyContinue
Di "  activar el giro: $([T500Pant]::Giro($true)); estado $([T500Pant]::Estado()) ($(Con-Nombre ([T500Pant]::Estado())))"
if ([T500Pant]::Estado() -band 128) { Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\PriorityControl' ConvertibleSlateMode 0 -Type DWord; Start-Sleep 2; Di "  puesta como tableta; estado $([T500Pant]::Estado())" }
$ac = $null; $so = $null
try { $ac = [Windows.Devices.Sensors.Accelerometer, Windows.Devices.Sensors, ContentType = WindowsRuntime]::GetDefault(); $so = [Windows.Devices.Sensors.SimpleOrientationSensor, Windows.Devices.Sensors, ContentType = WindowsRuntime]::GetDefault() } catch { Di "  sensores de Windows: $($_.Exception.Message)" }
Di "  Windows ve el acelerometro: $([bool]$ac); la orientacion: $([bool]$so)"
function Probar-Giro {
  Write-Host ''; Write-Host 'Ahora GIRALA despacio, un cuarto de vuelta cada vez y parando 4 segundos en cada lado, hasta dar la vuelta entera (45 segundos).' -ForegroundColor Green
  $t.Restart(); $ult = ''
  while ($t.Elapsed.TotalSeconds -lt 45) {
    $o = [T500Pant]::Orienta(); $a = ''; $s = ''
    if ($ac) { $l = $ac.GetCurrentReading(); if ($l) { $a = '{0:0.0} {1:0.0} {2:0.0}' -f $l.AccelerationX, $l.AccelerationY, $l.AccelerationZ } }
    if ($so) { $s = "$($so.GetCurrentOrientation())" }
    if ("$o $s" -ne $ult) { $ult = "$o $s"; Di ('  {0,4:0.0} s: pantalla {1}, sensor {2} ({3})' -f $t.Elapsed.TotalSeconds, $o, $s, $a) }
    Start-Sleep -Milliseconds 300
  }
  Write-Host 'Dejala otra vez apaisada.'; Start-Sleep 3
  $r = Read-Host 'Que ha pasado?  1 = gira y siempre queda derecha, 2 = gira pero en vertical queda del reves, 3 = no gira, 4 = otra cosa'
  Di "  giro: $r"; return $r
}
if (-not $medido) {
  $r = @(Probar-Giro)[-1]
  if ($r -eq '2') { $ejes += 4; Pon Ejes $ejes; Di "  en espejo: Ejes = $ejes"; Start-Sleep 5; $r = @(Probar-Giro)[-1] }
  if ($r -ne '1') { Acaba 'Hecho.' Yellow }
  Set-ItemProperty $marca GiroMedido 1
}

Di '######## ALTAVOCES'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { [PreserveSig] int Todas(int f, int e, out IntPtr c); [PreserveSig] int Defecto(int f, int r, out IDisp d); }
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDisp { [PreserveSig] int Activa(ref Guid i, int c, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IVol { [PreserveSig] int a(IntPtr p); [PreserveSig] int b(IntPtr p); [PreserveSig] int c(out uint n); [PreserveSig] int d(float f, ref Guid g); [PreserveSig] int Pon(float f, ref Guid g); [PreserveSig] int e(out float f); [PreserveSig] int Da(out float f);
  [PreserveSig] int h(uint n, float f, ref Guid g); [PreserveSig] int i(uint n, float f, ref Guid g); [PreserveSig] int j(uint n, out float f); [PreserveSig] int k(uint n, out float f); [PreserveSig] int Calla([MarshalAs(UnmanagedType.Bool)] bool s, ref Guid g); [PreserveSig] int Callado([MarshalAs(UnmanagedType.Bool)] out bool s); }
public static class T500Vol {
  static IVol V() { var e = (IEnum)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("BCDE0395-E52F-467C-8E3D-C4579291692E"))); IDisp d; if (e.Defecto(0, 0, out d) != 0) return null; Guid i = new Guid("5CDF2C82-841E-4546-9722-0CF74078229A"); object o; return d.Activa(ref i, 23, IntPtr.Zero, out o) == 0 ? (IVol)o : null; }
  public static float Da() { try { float f; bool c; var v = V(); v.Da(out f); v.Callado(out c); return c ? 0 : f; } catch { return -1; } }
  public static void Pon(float f) { try { Guid g = Guid.Empty; var v = V(); v.Pon(f, ref g); v.Calla(false, ref g); } catch { } }
}
'@
function Hacer-Wav($ruta) {        # cada 2 s: una nota grave por la izquierda y otra aguda por la derecha
  $m = New-Object IO.MemoryStream; $b = New-Object IO.BinaryWriter $m
  foreach ($n in @(330, 0, 38400), @(0, 0, 9600), @(0, 880, 38400), @(0, 0, 9600)) { for ($i = 0; $i -lt $n[2]; $i++) { $e = [Math]::Min(1, [Math]::Min($i, $n[2] - $i) / 2400.0) * 7000
    foreach ($f in $n[0], $n[1]) { $b.Write([int16]$(if ($f) { $e * [Math]::Sin(6.283185307 * $f * $i / 48000) } else { 0 })) } } }
  $d = $m.ToArray(); $w = New-Object IO.BinaryWriter ([IO.File]::Create($ruta)); $w.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $w.Write([int](36 + $d.Length)); $w.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt ')); $w.Write(16)
  $w.Write([int16]1); $w.Write([int16]2); $w.Write(48000); $w.Write(192000); $w.Write([int16]4); $w.Write([int16]16); $w.Write([Text.Encoding]::ASCII.GetBytes('data')); $w.Write([int]$d.Length); $w.Write($d); $w.Close()
}
$w = "$env:TEMP\t500giro.wav"; Hacer-Wav $w; $vol = [T500Vol]::Da(); Di ('  volumen: {0:0.00}' -f $vol)
if ($vol -lt 0.2) { [T500Vol]::Pon(0.25) }
do {
  Write-Host ''; Write-Host 'Va a sonar una nota GRAVE por la IZQUIERDA y otra AGUDA por la DERECHA, todo el rato (45 segundos).' -ForegroundColor Green
  Write-Host 'Gira la tablet como quieras: la grave tiene que salir siempre por TU izquierda.' -ForegroundColor Green
  Read-Host 'Pulsa Intro para empezar' | Out-Null
  $so1 = New-Object Media.SoundPlayer $w
  try { $so1.PlayLooping() } catch { Di "  no suena: $($_.Exception.Message)" }
  $t.Restart(); $ult = -1; while ($t.Elapsed.TotalSeconds -lt 45) { $o = [T500Pant]::Orienta(); if ($o -ne $ult) { $ult = $o; Di ('  {0,4:0.0} s: pantalla {1}' -f $t.Elapsed.TotalSeconds, $o) }; Start-Sleep -Milliseconds 300 }
  $so1.Stop()
  $r = Read-Host 'Que has oido?  1 = la grave siempre a la izquierda, 2 = apaisada bien pero en vertical al reves, 3 = no cambia al girar, 4 = no se oye, 5 = repetir'
} while ($r -eq '5')
Di "  altavoces: $r"
if ($vol -ge 0 -and $vol -lt 0.2) { [T500Vol]::Pon($vol) }
Start-Sleep 10                      # que se apaguen los altavoces y quede apuntado
if ($r -eq '1') { Acaba 'GIRO Y ALTAVOCES LISTOS.' Green } else { Acaba 'Hecho.' Yellow }
