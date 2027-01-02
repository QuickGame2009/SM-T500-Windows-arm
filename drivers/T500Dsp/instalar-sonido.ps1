# Instala o actualiza el sonido, el giro automatico y el brillo automatico (T500Dsp y T500Audio).  Lo llama instalar.cmd T500Dsp.
# Todo lo que necesitan sale de la propia tablet (particiones apnhlos, vendor y persist de Android): del disco solo se lee.
# El ADSP solo puede arrancar una vez por encendido: si ya esta en marcha se dejan los drivers apagados, se reinicia y termina solo al
# entrar en Windows (-Sigue).  Asi, ademas, Windows no se cierra con un driver a medio cambiar.
param([switch]$Sigue, [string]$Disco = '', [string]$Destino = "$env:windir\T500Dsp", [switch]$SoloFicheros)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $raiz = Split-Path $aqui; $inst = Join-Path $raiz 'T500Instalar.exe'; $aud = Join-Path $raiz 'T500Audio'; $sal = Join-Path $raiz 'instalar-sonido.txt'
$srv = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $par = "$srv\T500Dsp\Parameters"; $log = "$env:windir\T500Dsp.log"; $tarea = 'T500Sonido-terminar'
. (Join-Path $raiz 'android.ps1')
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 -ErrorAction SilentlyContinue }
function Aparato($s) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $s | Select-Object -First 1 }
function Pon($n, $v) { Set-ItemProperty $par $n $v -Type DWord -ErrorAction SilentlyContinue }
function Dame($n) { (Get-ItemProperty $par -ErrorAction SilentlyContinue).$n }
function Arranque($como) { foreach ($s in 'T500Dsp', 'T500Audio') { if (Test-Path "$srv\$s") { sc.exe config $s start= $como | Out-Null } } }
function Acaba($t, $c, $n) {
  if ($n) { Arranque demand }                  # si falla, que lo que hubiera vuelva al reiniciar
  if (Test-Path $log) { Add-Content $sal '---- T500Dsp.log' -Encoding UTF8; Get-Content $log -Tail 200 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
  Suelta-Turno; Add-Content $sal $t -Encoding UTF8; Write-Host $t -ForegroundColor $c
  if ($Sigue) { [void](Read-Host 'Pulsa Intro para cerrar') }; exit $n
}
function Despues($porque) {
  if ($Sigue) { Acaba "No se ha podido: $porque  Reinicia y ejecuta otra vez instalar.cmd T500Dsp." Red 1 }
  if ($env:T500_CALLADO) { Acaba "$porque  Se termina al entrar en Windows." Yellow 1 }       # durante la instalacion de Windows no hay nadie: lo hace terminar-drivers.cmd
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable
  $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Arranque disabled
  if (Get-ScheduledTask $tarea -ErrorAction SilentlyContinue) { Acaba "$porque  REINICIA la tablet: al entrar en Windows termina solo.  Hasta entonces no hay sonido; no borres esta carpeta." Yellow 0 }
  Acaba "$porque  REINICIA la tablet y ejecuta otra vez instalar.cmd T500Dsp." Yellow 0
}

# ---- lo que hace falta de Android ----
function Fsm-Vale($b) { return $b -and $b.Length -ge 28 -and [BitConverter]::ToUInt16($b, 22) -eq $b.Length }
function Busca-Fsm([long]$Dir, [int]$Hondo) {       # fs1801.fsm: los ajustes de los altavoces
  $l = Lista $Dir
  foreach ($e in $l) { if ($e.T -eq 1 -and $e.N -eq 'fs1801.fsm') { $b = Get-Contenido $e.I; if (Fsm-Vale $b) { return ,$b } } }
  if ($Hondo -gt 0) { foreach ($e in $l) { if ($e.T -eq 2) { $b = Busca-Fsm $e.I ($Hondo - 1); if ($b) { return ,$b } } } }
  return $null
}
function Adsp-Entero([string]$A) {                  # estan todos los trozos que dice la cabecera, y enteros?
  $m = "$A\adsp.mdt"; if (-not (Test-Path $m)) { return $false }
  $b = [IO.File]::ReadAllBytes($m); if ($b.Length -lt 52 -or [BitConverter]::ToUInt32($b, 0) -ne 0x464C457F) { return $false }
  $o = [int][BitConverter]::ToUInt32($b, 28); $n = [int][BitConverter]::ToUInt16($b, 44)
  for ($i = 0; $i -lt $n; $i++) {
    $p = $o + $i * 32; $t = [long][BitConverter]::ToUInt32($b, $p + 16)
    if ([BitConverter]::ToUInt32($b, $p) -ne 1 -or (([BitConverter]::ToUInt32($b, $p + 24) -shr 24) -band 7) -eq 2 -or -not $t) { continue }
    $f = Get-Item ("$A\adsp.b{0:00}" -f $i) -ErrorAction SilentlyContinue; if (-not $f -or $f.Length -ne $t) { return $false }
  }
  return $true
}
$script:nFi = 0; $script:mal = 0
function Saca-Carpeta([long]$Dir, [string]$A) {     # con las fechas de los originales: el ADSP las compara
  New-Item -ItemType Directory $A -Force | Out-Null
  foreach ($e in (Lista $Dir)) {
    $ruta = Join-Path $A $e.N
    if ($e.T -eq 2) { Saca-Carpeta $e.I $ruta; continue }
    if ($e.T -ne 1) { continue }
    try {
      $i = Get-Inodo $e.I; [IO.File]::WriteAllBytes($ruta, (Get-Contenido $e.I))
      [IO.File]::SetLastWriteTimeUtc($ruta, ([DateTime]'1970-01-01').AddSeconds([BitConverter]::ToUInt32($i, 16))); $script:nFi++
    } catch { $script:mal++; Di "  no se puede sacar $($e.N): $($_.Exception.Message)" }
  }
}
function Hay-Sonido { return (Adsp-Entero $Destino) -and (Test-Path "$Destino\fs1801.fsm") -and (Fsm-Vale ([IO.File]::ReadAllBytes("$Destino\fs1801.fsm"))) }
function Hay-Sensores([string]$A) { return (Test-Path "$A\persist\sns_reg_config") -and (Test-Path "$A\vendor\config") -and @(Get-ChildItem "$A\persist\registry" -File -ErrorAction SilentlyContinue).Count -ge 50 }
function Ficheros {
  $son = Hay-Sonido; $sen = Hay-Sensores "$Destino\sensores"
  if ($son -and $sen) { Di '  el firmware del ADSP y los ajustes de altavoces y sensores ya estaban'; return }
  New-Item -ItemType Directory $Destino -Force | Out-Null
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  $ap = $null; $su = $null
  foreach ($x in $discos) {
    $ap = $null
    try { $script:base = [long]0; $script:fs = Abre $x; $ap = Busca-Parte 'apnhlos'; $su = Busca-Parte 'super'; $pe = Busca-Parte 'persist' } catch { Di "  $x`: $($_.Exception.Message)" }
    if ($ap -and $su) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $ap -or -not $su) { throw 'no encuentro las particiones de Android' }
  $tmp = "$Destino\nuevo"; if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; New-Item -ItemType Directory $tmp -Force | Out-Null
  try {
    if (-not $son) {
      $script:base = $ap; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:fatRaiz * 32)) $tmp 'image' '^adsp\.(mdt|b\d\d)$'
      if (-not (Adsp-Entero $tmp)) { throw 'el firmware del ADSP no esta entero' }
      Di "  ADSP: $($script:nFat) archivos, $([int]($script:bFat / 1MB)) MB"
    }
    $script:base = $su; $v = Get-VendorExtent (Read-At 0 262144); $script:base = $su + $v.Inicio * 512; Open-Ext4
    if (-not $son) {
      $f = Ext4-Busca 2 'firmware'; $b = if ($f) { Busca-Fsm $f 0 }; if (-not $b) { $b = Busca-Fsm 2 4 }
      if (-not $b) { throw 'no encuentro los ajustes de los altavoces (fs1801.fsm)' }
      [IO.File]::WriteAllBytes("$tmp\fs1801.fsm", $b); Di "  altavoces: fs1801.fsm, $($b.Length) bytes"
      Move-Item "$tmp\adsp.*", "$tmp\fs1801.fsm" $Destino -Force -ErrorAction Stop
    }
    if (-not $sen) { try {
      $d = Ext4-Busca 2 'etc'; if ($d) { $d = Ext4-Busca $d 'sensors' }; if (-not $d) { throw 'vendor no tiene la configuracion' }
      Saca-Carpeta $d "$tmp\sensores\vendor"; $n1 = $script:nFi
      if (-not $pe) { throw 'no hay particion persist' }
      $script:base = $pe; Open-Ext4; $d = Ext4-Busca 2 'sensors'; if ($d) { $d = Ext4-Busca $d 'registry' }; if (-not $d) { throw 'persist no tiene el registro' }
      Saca-Carpeta $d "$tmp\sensores\persist"
      if ($script:mal -or -not (Hay-Sensores "$tmp\sensores")) { throw 'faltan archivos' }
      if (Test-Path "$Destino\sensores") { Remove-Item "$Destino\sensores" -Recurse -Force }
      Move-Item "$tmp\sensores" $Destino -Force -ErrorAction Stop; Di "  sensores: $($script:nFi - $n1) archivos de persist y $n1 de vendor"
    } catch { Di "  AVISO: sin giro ni brillo automatico, solo sonido: $($_.Exception.Message)" } }
  } finally { $script:fs.Dispose(); Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}
if ($SoloFicheros) { $ErrorActionPreference = 'Stop'; Ficheros; exit }

if ($Sigue) { Write-Host 'Terminando de instalar el sonido...  No cierres esta ventana.' -ForegroundColor Yellow } else { Set-Content $sal "SONIDO, GIRO Y BRILLO AUTOMATICO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8 }
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
Coge-Turno
Di "######## $(Get-Date -Format 'HH:mm'), encendida desde las $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))$(if ($Sigue) { '; despues de reiniciar' })"
if ([Environment]::OSVersion.Version.Build -lt 22000) { Acaba 'El sonido necesita Windows 11.' Red 1 }
if (-not (Aparato T500Rpm)) { Acaba 'Falta T500Rpm (alimentacion): instala antes instalar.cmd T500Rpm.  Necesita la UEFI del 22-12-2026 o posterior.' Red 1 }
try { $ErrorActionPreference = 'Stop'; Ficheros } catch { $f = $_.Exception.Message; $ErrorActionPreference = 'Continue'
  if (-not (Hay-Sonido)) { Acaba "No se ha podido sacar de la tablet lo que hace falta: $f  No se ha cambiado nada." Red 1 }
  Di "  se usa lo que ya habia ($f)"
} finally { $ErrorActionPreference = 'Continue' }
if ((Dame Hecho) -eq 1 -and (Aparato T500Audio) -and (Mismo-Driver T500Dsp "$aqui\T500Dsp.sys") -and (Mismo-Driver T500Audio "$aud\T500Audio.sys")) { Acaba 'El sonido, el giro y el sensor de luz ya estan al dia.' Green 0 }
if (Test-Path "$srv\T500Dsp\Sesion") { Despues 'El ADSP esta en marcha y no se puede cambiar sin reiniciar.' }

foreach ($c in Get-ChildItem "$aqui\*.cer", "$aud\*.cer" -ErrorAction SilentlyContinue) { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
# con el inicio rapido Windows no se apaga del todo y el ADSP no volveria a arrancar
Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Power' HiberbootEnabled 0 -Type DWord -ErrorAction SilentlyContinue
$estreno = -not (Test-Path $par)
Remove-Item $log -Force -ErrorAction SilentlyContinue
if (-not $estreno) { foreach ($n in 'Paso', 'Cortes', 'FallosSens', 'CaidasSens', 'Medir', 'Medidas', 'LuzMedidas', 'Hecho') { Pon $n 0 } }
foreach ($d in @('T500Dsp', $aqui), @('T500Audio', $aud)) {
  Instala-Driver $d[0] "$($d[1])\$($d[0]).inf" $inst | ForEach-Object { Di "  $($d[0]): $_" }
  sc.exe config $d[0] start= demand | Out-Null
  $v = Aparato $d[0]
  if ($v -and "$($v.Problem)" -match 'DISABLED') { Disable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue; Enable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
  if (-not (Aparato $d[0])) { Acaba "$($d[0]) no se ha instalado." Red 1 }
  if ($d[0] -eq 'T500Dsp') {
    $t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = Dame Hecho) -and $t.Elapsed.TotalSeconds -lt 120) { Start-Sleep 1 }
    Di "  ADSP: $h a los $([int]$t.Elapsed.TotalSeconds) s"
    if ($h -ne 1) { Acaba "El ADSP no ha arrancado (resultado $h).  Mira $log" Red 1 }
  }
}
Get-ScheduledTask 'T500Giro-terminar', 'T500Luz-terminar' -ErrorAction SilentlyContinue | Unregister-ScheduledTask -Confirm:$false -ErrorAction SilentlyContinue       # restos de las pruebas

# esperar a los sensores: se ensenan a Windows con la primera medida
function Sale($q) { return [bool](Select-String -Path $log -Pattern "$q`: sensor para Windows: 00000000" -Quiet -ErrorAction SilentlyContinue) }
$t = [Diagnostics.Stopwatch]::StartNew(); while ($t.Elapsed.TotalSeconds -lt 60 -and -not ((Sale 'giro') -and (Sale 'luz'))) { Start-Sleep 2 }
$gi = Sale 'giro'; $lu = Sale 'luz'
# visto el 30-dic: nuestro driver bien y el de sensores de Windows sin arrancar (FAILED_START) justo despues de instalar.  Se reinician esos dos
function Sensores-Mal { @(Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.Service -eq 'SensorsHIDClassDriver' -and $_.Status -ne 'OK' }) }
if ($gi -or $lu) {
  Start-Sleep 5
  for ($i = 1; $i -le 3 -and ($ma = Sensores-Mal).Count; $i++) { foreach ($d in $ma) { Di "  Windows no ha arrancado $($d.InstanceId) ($($d.Problem), $((Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName DEVPKEY_Device_ProblemStatus -ErrorAction SilentlyContinue).Data)): intento $i"; pnputil /restart-device $d.InstanceId | Out-Null }; Start-Sleep 5 }
  $ma = Sensores-Mal; if ($ma.Count) { Di '  siguen sin arrancar: prueba a reiniciar la tablet' }
}
Di "  acelerometro: $(if ($gi) { 'si' } else { 'NO' }); sensor de luz: $(if ($lu) { 'si' } else { 'NO' }); a los $([int]$t.Elapsed.TotalSeconds) s"
if (-not $lu -and (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'L21' | Where-Object { $_ -notmatch ': 00000000' })) { Di '  el sensor de luz necesita un T500Rpm mas nuevo: instalar.cmd T500Rpm, y reinicia' }
Start-Service Audiosrv -ErrorAction SilentlyContinue
if ($estreno) {       # la primera vez: volumen prudente y las dos cosas encendidas.  Al actualizar se respeta como lo tengas
  try {
    Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { [PreserveSig] int Todas(int f, int e, out IntPtr c); [PreserveSig] int Defecto(int f, int r, out IDisp d); }
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDisp { [PreserveSig] int Activa(ref Guid i, int c, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IVol { [PreserveSig] int a(IntPtr p); [PreserveSig] int b(IntPtr p); [PreserveSig] int c(out uint n); [PreserveSig] int d(float f, ref Guid g); [PreserveSig] int Pon(float f, ref Guid g); }
public static class T500Estreno {
  [DllImport("user32.dll", EntryPoint = "#2507")] public static extern bool Giro(bool si);
  public static int Volumen(float v) { var e = (IEnum)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("BCDE0395-E52F-467C-8E3D-C4579291692E"))); IDisp d; int h = e.Defecto(0, 0, out d); if (h != 0) return h; Guid i = new Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), g = Guid.Empty; object o; h = d.Activa(ref i, 23, IntPtr.Zero, out o); return h != 0 ? h : ((IVol)o).Pon(v, ref g); }
}
'@
    $h = -1; for ($i = 0; $i -lt 15 -and $h; $i++) { Start-Sleep 1; $h = [T500Estreno]::Volumen(0.3) }; Di "  volumen al 30 %: $(if ($h) { 'no se ha podido' } else { 'bien' })"
    if ($gi) {
      $k = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AutoRotation'; if (-not (Test-Path $k)) { New-Item $k -Force | Out-Null }; Set-ItemProperty $k Enable 1 -Type DWord
      Set-Service SensorService -StartupType Automatic -ErrorAction SilentlyContinue; Start-Service SensorService -ErrorAction SilentlyContinue; [void][T500Estreno]::Giro($true)
    }
  } catch { Di "  ajustes: $($_.Exception.Message)" }
  if ($lu) { foreach ($x in '/setacvalueindex', '/setdcvalueindex') { powercfg $x scheme_current 7516b95f-f776-4464-8c53-06167f40cc99 fbd9aa66-9553-4097-ba44-ed6e9d65eab8 1 2>&1 | Out-Null }; powercfg /setactive scheme_current 2>&1 | Out-Null }
}
if ($gi -and $lu) { Acaba 'SONIDO, GIRO AUTOMATICO Y BRILLO AUTOMATICO INSTALADOS.' Green 0 }
Acaba "SONIDO INSTALADO$(if ($gi) { ', con giro automatico' })$(if ($lu) { ', con brillo automatico' }).  Lo que falta no ha contestado: prueba a reiniciar." Yellow 0
