# instalador-tareas.ps1 - el trabajo de verdad de INSTALADOR.cmd (la ventana es instalador.ps1).  Lo abre ella en otro proceso y va leyendo
# lo que escribe.  Solo encadena los scripts de siempre; cada uno se puede seguir usando a mano.
#   -Tarea mirar     estado de la tablet en TWRP (una linea, en el fichero -Estado)
#   -Tarea preparar  copia de seguridad (opcional), firmware del tactil e imagen de Windows.  No cambia nada en la tablet
#   -Tarea instalar  pone la UEFI, formatea y aplica Windows.  BORRA la tablet; la confirmacion la pide la ventana
param([Parameter(Mandatory = $true)][ValidateSet('mirar', 'preparar', 'instalar')][string]$Tarea,
  [string]$Origen = '', [string]$Copia = '', [string]$Uefi = '', [switch]$ExigeInternet, [string]$Confirmado = '', [string]$Estado = '')
. (Join-Path $PSScriptRoot 'common.ps1')
Set-StrictMode -Off; $ProgressPreference = 'SilentlyContinue'      # los demas scripts no estan escritos para el modo estricto
$kit = Split-Path -Parent $PSScriptRoot
[Console]::OutputEncoding = [Text.Encoding]::UTF8
function Paso([int]$P, [string]$T) { Write-Host "@@$P $T" }       # la ventana los convierte en avance
function Panel { $c = (Invoke-Adb @('shell', 'cat /proc/cmdline') 20).Out; if ($c -match 'mdss_dsi_([a-z0-9]+)_([a-z0-9_]+?)_video') { return @($Matches[1], $Matches[2]) }; return @('', '') }
# la de 32 GB no vale: a Windows le quedarian unos 20 GB, y montar-tablet.ps1 no la reconoce
function Capacidad { $c = (Invoke-Adb @('shell', 'cat /sys/block/mmcblk0/size') 20).Out.Trim(); if ($c -match '^\d+$' -and [int64]$c * 512 -lt 50GB) { throw "Esta tablet es la de $([math]::Round([int64]$c * 512 / 1e9)) GB, y hace falta la de 64 GB.  No se ha cambiado nada." } }
function Modelo { return (Invoke-Adb @('shell', 'getprop ro.product.device; getprop ro.boot.em.model; getprop ro.product.model; cat /proc/cmdline') 20).Out }
function Es-Nuestra { $t = Modelo; return $t -match 'gta4lwifi|SM-T500' }
function Bateria { $b = (Invoke-Adb @('shell', 'cat /sys/class/power_supply/battery/capacity') 20).Out.Trim(); if ($b -match '^\d+$') { return [int]$b }; return -1 }
function Lanza([string]$Que, [scriptblock]$Hacer) { $global:LASTEXITCODE = 0; & $Hacer; if ($LASTEXITCODE) { throw "$Que ha fallado (codigo $LASTEXITCODE).  Mira las lineas de arriba." } }

if ($Tarea -eq 'mirar') {
  function Dice([string]$T) { Set-Content $Estado $T -Encoding UTF8; exit 0 }     # a un fichero: adb se queda en marcha y retendria una tuberia
  try {
    $s = (Invoke-Adb @('get-state') 10); $e = $s.Out.Trim()
    if ($s.Code -ne 0 -or -not $e) { if ($s.Err -match 'unauthorized') { Dice 'NO|Acepta el permiso de depuracion en la tablet' } else { Dice 'NO|No veo la tablet.  Entra en TWRP y conecta el cable' } }
    if ($e -ne 'recovery') { Dice "NO|La tablet esta en modo $e.  Entra en TWRP" }
    if (-not (Es-Nuestra)) { Dice 'NO|Este dispositivo no es una SM-T500' }
    $p = Panel; $b = Bateria
    Dice "SI|SM-T500 en TWRP; panel $($p -join ' '); bateria $(if ($b -ge 0) { "$b %" } else { 'sin saber' })|$($p[0])|$b"
  } catch { Dice "NO|$($_.Exception.Message -replace '\s+', ' ')" }
}

try {
  if ($Tarea -eq 'preparar') {
    Assert-Device
    if (-not (Es-Nuestra)) { throw 'Este dispositivo no es una SM-T500.' }
    Capacidad
    $p = Panel
    if ($p[0] -and $p[0] -ne 'hx83102e') { throw "El panel es $($p -join ' '): el driver del tactil solo vale para los Himax hx83102e." }
    if ($Copia) { Paso 5 'Copia de seguridad de la tablet (varios minutos)'
      & (Join-Path $PSScriptRoot '02-backup.ps1') -Out $Copia
      foreach ($n in 'boot', 'efs', 'persist', 'modemst1', 'modemst2', 'fsg') { if (-not (Test-Path (Join-Path $Copia "$n.img"))) { throw "La copia de seguridad no tiene $n.img" } } }
    Paso 25 'Firmware del tactil, de la propia tablet'
    $fw = Join-Path $kit 'Himax_firmware_lide_hsd.bin'; $n = if ($p[1]) { $p[1] } else { 'lide_hsd' }
    Invoke-Adb @('shell', 'mount -o ro /vendor') 30 | Out-Null; $ok = $false
    foreach ($r in "/vendor/firmware/Himax_firmware_$n.bin", "/vendor/vendor/firmware/Himax_firmware_$n.bin") {
      $c = Copy-FromDevice $r "$fw.nuevo" 60; if ($c.Ok -and (Get-Item "$fw.nuevo").Length -gt 60000) { Move-Item "$fw.nuevo" $fw -Force; $ok = $true; break } }
    if ($ok) { Write-Host "Copiado: Himax_firmware_$n.bin, $((Get-Item $fw).Length) bytes" }
    elseif (Test-Path $fw) { Write-Host 'No se ha podido copiar; se usa el que ya estaba en la carpeta.' -ForegroundColor Yellow }
    else { throw 'No se ha podido copiar el firmware del tactil.  En TWRP: Montar, marca Vendor, y repite.' }
    if ($Origen) {
      Paso 30 'Imagen de Windows (de 10 a 25 minutos)'
      $o = @{ Origen = $Origen; Firmware = $fw }; if (-not $ExigeInternet) { $o.BypassNRO = $true }
      Lanza 'Preparar la imagen' { & (Join-Path $kit 'windows\preparar-imagen.ps1') @o }
    }
    if (-not (Test-Path (Join-Path $kit 'imagen\install.wim'))) { throw 'No hay imagen\install.wim.' }
    Paso 100 'PREPARADO.  Todavia no se ha cambiado nada en la tablet.'
    exit 0
  }

  # ---- instalar ----
  if ($Confirmado -ne 'BORRAR') { throw 'Falta la confirmacion.' }
  $wim = Join-Path $kit 'imagen\install.wim'; if (-not (Test-Path $wim)) { throw 'Falta imagen\install.wim: pulsa antes Preparar.' }
  if (-not $Uefi -or -not (Test-Path $Uefi)) { throw 'Falta la UEFI.' }
  Assert-Device
  if (-not (Es-Nuestra)) { throw 'Este dispositivo no es una SM-T500.' }
  Capacidad
  $b = Bateria; if ($b -ge 0 -and $b -lt 30) { throw "La bateria esta al $b %.  Cargala al menos hasta el 30 %." }
  $lay = Get-DeviceLayout
  $boot = $lay.Parts | Where-Object Name -eq 'boot'; $cache = $lay.Parts | Where-Object Name -eq 'cache'; $user = $lay.Parts | Where-Object Name -eq 'userdata'
  if (-not $boot -or -not $cache -or -not $user -or $cache.Node -notmatch 'p76$' -or $user.Node -notmatch 'p80$') { throw 'La tabla de particiones no es la de una SM-T500 sin modificar (cache = 76, userdata = 80).' }
  $tam = (Get-Item $Uefi).Length; if ($tam -lt 3MB -or $tam -gt $boot.Size * 512) { throw 'La UEFI no mide lo que deberia.' }

  Paso 5 'UEFI'
  $h = (Get-FileHash -Algorithm SHA256 $Uefi).Hash.ToLower()
  $r = Invoke-Adb @('push', $Uefi, '/tmp/uefi.img') 120; if ($r.Code) { throw "adb push: $($r.Err)" }
  $x = (Invoke-DeviceScript 'sha256sum /tmp/uefi.img' 'suma.sh' 60).Out.Trim().Split(' ')[0]; if ($x -ne $h) { throw 'La UEFI no ha llegado bien a la tablet.  No se ha cambiado nada.' }
  $x = (Invoke-DeviceScript "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches; head -c $tam /dev/block/by-name/boot | sha256sum" 'uefi.sh' 120).Out
  if ($x -notmatch $h) { throw "La UEFI no ha quedado bien escrita: repite antes de reiniciar la tablet.  $x" }
  Write-Host 'UEFI escrita y comprobada.'

  Paso 12 'La tablet como disco USB'
  & (Join-Path $PSScriptRoot '03-massstorage.ps1') -Si
  $d = $null; for ($i = 0; $i -lt 20 -and -not $d; $i++) { $d = Get-Disk | Where-Object FriendlyName -like '*Linux File-Stor*' | Select-Object -First 1; if (-not $d) { Start-Sleep 3 } }
  if (-not $d) { throw 'El PC no ve el disco de la tablet.  Prueba otro puerto USB, reinicia la tablet a TWRP y pulsa otra vez Instalar.' }
  Paso 20 'Formatear'
  $l = Join-Path $kit 'imagen\letras.txt'; Remove-Item $l -Force -ErrorAction SilentlyContinue
  Lanza 'Formatear' { & (Join-Path $PSScriptRoot 'montar-tablet.ps1') -Formatear -Si -Letras $l }
  $w, $s = (Get-Content $l).Trim().Split(' ')
  if ($w -notmatch '^[A-Z]$' -or $s -notmatch '^[A-Z]$') { throw "No hay letras de unidad ($w, $s)." }
  foreach ($u in $w, $s) { $n = (Get-Partition -DriveLetter $u | Get-Disk).FriendlyName; if ($n -notlike '*Linux File-Stor*') { throw "La unidad $u no es de la tablet ($n).  No se sigue." } }
  Paso 25 'Copiar Windows (de 10 a 20 minutos)'
  $env:T500_SI = '1'
  Lanza 'Aplicar Windows' { & cmd.exe /c "`"$(Join-Path $kit 'windows\apply-windows.cmd')`" `"$wim`" $w $s 2>&1" | Out-Host }
  Paso 95 'Terminar de escribir'
  foreach ($u in $w, $s) { Write-VolumeCache -DriveLetter $u -ErrorAction SilentlyContinue }
  Start-Sleep 5; Set-Disk -Number $d.Number -IsOffline $true -ErrorAction SilentlyContinue
  & (Join-Path $PSScriptRoot 'montar-tablet.ps1') -Reparar
  Paso 100 'LISTO.  En la tablet: Reiniciar, Sistema.  El primer arranque tarda unos 15 minutos; no la apagues.'
  exit 0
} catch {
  Write-Host ''; Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
  exit 1
}
