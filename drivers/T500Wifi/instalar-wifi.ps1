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
  Suelta-Turno; Write-Host $t -ForegroundColor $c; if ($Sigue) { Read-Host 'Pulsa Intro para cerrar' | Out-Null }; exit $n }
function DirDeFabrica { if ($script:mac -and (Test-Path $par)) { $m = $script:mac; Set-ItemProperty $par Mac1 ($m[0] + $m[1] * 256 + $m[2] * 65536) -Type DWord; Set-ItemProperty $par Mac2 ($m[3] + $m[4] * 256 + $m[5] * 65536) -Type DWord } }
function Despues($porque) {       # dejar el Wi-Fi sin arrancar en el siguiente encendido y terminar entonces
  if ($Sigue) { sc.exe config T500Wifi start= demand | Out-Null; Acaba "No se ha podido: $porque  Reinicia y ejecuta otra vez instalar.cmd T500Wifi." Red 1 }
  if ($env:T500_CALLADO) { Acaba "$porque  Se termina al entrar en Windows." Yellow 1 }       # durante la instalacion de Windows no hay nadie: lo hace terminar-drivers.cmd
  if (Test-Path "$srv\T500Wifi") { sc.exe config T500Wifi start= disabled | Out-Null }
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable
  $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  if (Get-ScheduledTask $tarea -ErrorAction SilentlyContinue) { Acaba "$porque  REINICIA la tablet: al entrar en Windows termina solo.  No borres esta carpeta hasta entonces." Yellow 0 }
  Acaba "$porque  REINICIA la tablet y ejecuta otra vez instalar.cmd T500Wifi." Yellow 0
}

# Parameters\Relevo = 1 (solo para pruebas): al parar el driver, la radio se queda en marcha para el siguiente y no hace falta reiniciar
function Relevo {
  if ((Get-ItemProperty $par -ErrorAction SilentlyContinue).Relevo -ne 1) { return $false }
  $v = Aparato T500Wifi; if (-not $v) { return $false }
  $dice = "$env:windir\T500Wifi-relevo.log"; "RELEVO $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')" | Out-File $dice -Encoding utf8
  $va = $false
  # si Windows no deja parar el driver a la primera, otra vez sin el servicio de Wi-Fi, que es quien lo usa
  . { foreach ($como in 'normal', 'sin el servicio de Wi-Fi') {
    if ($como -ne 'normal') { Stop-Service WlanSvc -Force -ErrorAction SilentlyContinue }
    "== $como"; pnputil /disable-device "$($v.InstanceId)" 2>&1; "codigo $LASTEXITCODE"
    for ($i = 0; $i -lt 30 -and -not $va; $i++) { if ((Get-ItemProperty "$srv\T500Wifi\Sesion" -ErrorAction SilentlyContinue).Relevo) { $va = $true } else { Start-Sleep -Milliseconds 500 } }
    $w = Get-PnpDevice -InstanceId $v.InstanceId -ErrorAction SilentlyContinue; "estado $($w.Status) $($w.Problem), la radio $(if ($va) { 'queda en marcha' } else { 'no se ha dejado' })"
    if ($va) { break }
    pnputil /enable-device "$($v.InstanceId)" 2>&1       # al reiniciar tiene que estar puesto
    if ($w.Problem -match 'DISABLED') { break }           # se ha parado, pero sin dejar la radio: ya no hay nada que repetir
  } } *>&1 | Out-File $dice -Append -Encoding utf8
  Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddMinutes(-3) } -ErrorAction SilentlyContinue | Where-Object ProviderName -match 'PnP' | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $($_.Message)" } | Out-File $dice -Append -Encoding utf8
  Copy-Item $log "$env:windir\T500Wifi-antes.log" -Force -ErrorAction SilentlyContinue
  if ($va) { Di '  la radio sigue en marcha: se cambia el driver sin reiniciar' } else { Start-Service WlanSvc -ErrorAction SilentlyContinue }
  $va
}
. (Join-Path (Split-Path $aqui) 'android.ps1')       # leer las particiones de Android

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
    $script:base = $mo; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:fatRaiz * 32)) $Destino 'image'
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
Coge-Turno
if ((Get-ItemProperty $par -ErrorAction SilentlyContinue).Hecho -eq 4 -and (Aparato T500Wifi) -and (Mismo-Driver T500Wifi "$aqui\T500Wifi.sys")) { Acaba 'El Wi-Fi ya esta al dia.' Green 0 }
if ([Environment]::OSVersion.Version.Build -lt 22000) { Acaba 'El Wi-Fi necesita Windows 11.' Red 1 }

# el firmware
try { $ErrorActionPreference = 'Stop'; Ficheros } catch {
  $f = $_.Exception.Message
  if (-not (Test-Path "$Destino\modem.mdt") -or -not (Test-Path "$Destino\wlanmdsp.mbn")) { Acaba "No se ha podido sacar el firmware de la tablet: $f" Red 1 }
  Di "  firmware: se usa el que ya estaba ($f)"
} finally { $ErrorActionPreference = 'Continue' }

# el modem solo se puede arrancar una vez por encendido, y Windows guarda las contrasenas por tarjeta: no se quita, se actualiza encima
if ((Test-Path "$srv\T500Wifi\Sesion") -and -not (Relevo)) { Despues 'El Wi-Fi esta en marcha y no se puede cambiar sin reiniciar.' }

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
$ens = Test-Path "$aqui\ensayo.ps1"      # paquete de pruebas: antes de encender la radio se mira que Wi-Fi Direct acepta Windows
if ($ens) { if (-not (Test-Path $par)) { New-Item $par -Force | Out-Null }; Set-ItemProperty $par Ensayo 1 -Type DWord }
Di '  instalando; la primera vez tarda uno o dos minutos'
Instala-Driver T500Wifi "$aqui\T500Wifi.inf" $inst | ForEach-Object { Di "  $_" }
sc.exe config T500Wifi start= demand | Out-Null
$v = Aparato T500Wifi; if ($v -and "$($v.Problem)" -match 'DISABLED') { Disable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue; Enable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
if (-not (Test-Path $par)) { Acaba 'El driver del Wi-Fi no se ha instalado.' Red 1 }
if ($ens) { . "$aqui\ensayo.ps1" }
$t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = (Get-ItemProperty $par).Hecho) -and $t.Elapsed.TotalSeconds -lt 150) { Start-Sleep 1 }
DirDeFabrica       # la primera vez no habia donde apuntarla: vale desde el siguiente encendido
if ($h -eq 4) { Acaba 'WI-FI INSTALADO.  Conectate desde el icono de red de Windows.' Green 0 }
if (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'sin memoria para compartir') { Despues 'Windows no tenia memoria seguida para la radio: hay que hacerlo recien encendida.' }
Acaba "La radio no ha arrancado (resultado $h).  Mira $log" Red 1
