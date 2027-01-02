# preparar-imagen.ps1 - crea una imagen de Windows 11 ARM64 lista para el SM-T500 a partir de TU propia ISO.
# El repositorio no distribuye Windows: este script coge la ISO que descargas tu y le anade lo necesario.
#
# Lo que hace (todo dentro de una copia de la imagen; la ISO no se toca):
#   1. Exporta la edicion elegida (por defecto Pro) a imagen\install.wim.
#   2. Parchea partmgr.sys y volmgr.sys (parchear-sistema.ps1).
#   3. (Solo con -QuitarSpecializeBcd) quita las 3 tareas Sysprep_Online_Specialize_Bcd de Specialize.xml.
#   4. Anade los drivers del tactil (HimaxSpiTouch, con su firmware si se lo das), bateria/carga (T500Pmic),
#      CPU/brillo (T500Plataforma) y USB-C (T500UsbC): con la UEFI del 20-dic en adelante Windows los instala
#      solo durante la instalacion (dispositivos ACPI\SMTA0001-3).  Copia de todo en C:\T500.
#      Si el paquete los trae, tambien alimentacion, Bluetooth y microSD (T500Rpm, T500Bt, T500Sd; UEFI del 22-dic),
#      y el firmware del Bluetooth que saca 6-bluetooth.cmd.
#   5. Instala el PEP (T500Pep, Modo 11).
#   6. Control\Syspart\SystemPartition = \Device\HarddiskVolume76 (si no, Windows no encuentra la ESP y el BCD
#      no se abre: bcdedit, specialize y WinRE fallan con 0xC0000452).
#   7. Con -BypassNRO, el asistente inicial no exige Internet.  Windows Update se deja como viene.
#   8. SetupComplete.cmd: al terminar la instalacion, antes del asistente, ejecuta C:\T500\primer-inicio.cmd
#      (certificados, drivers con UEFI antiguas, energia) y activar-winre.cmd.
#   Tambien deja en C:\T500\drivers los que SetupComplete.cmd instala al final, antes del asistente: Wi-Fi, sonido con giro y brillo
#      automaticos, grafica, pantalla y video.  Lo que no salga se reintenta al entrar en Windows (terminar-drivers.cmd).
#   9. WinRE con tactil, USB y disco (preparar-winre.ps1 -Imagen).
#
# Uso (PowerShell como administrador, o con preparar-imagen.cmd):
#   .\preparar-imagen.ps1 -Origen D:\Descargas\22631.7714...ARM64...ISO -Firmware C:\sm-t500\Himax_firmware_lide_hsd.bin
# Opciones: -FirmwareBt carpeta (por defecto bluetooth-microsd\firmware, donde lo deja 6-bluetooth.cmd)
#           -Edicion Pro | -Salida carpeta | -Drivers carpeta (por defecto descomprime binarios\SM-T500-drivers-*.zip)
#           -SinPep (no instala T500Pep) | -SinWinRE (no prepara WinRE)
#           -BypassNRO: quita la exigencia de Internet del asistente inicial ("No tengo Internet", cuenta local).  Conviene ponerla:
#                       si el Wi-Fi no se instalara a la primera, el asistente no dejaria seguir
param(
    [Parameter(Mandatory = $true)][string]$Origen,
    [string]$Firmware = '',
    [string]$FirmwareBt = '',
    [string]$Edicion = 'Pro',
    [string]$Salida = '',
    [string]$Drivers = '',
    [switch]$SinPep,
    [switch]$SinWinRE,
    [switch]$BypassNRO,
    [switch]$QuitarSpecializeBcd
)
$ErrorActionPreference = 'Stop'
$kit = Split-Path -Parent $PSScriptRoot
if (-not $Salida) { $Salida = Join-Path $kit 'imagen' }

$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Ejecuta como administrador.'
}
New-Item -ItemType Directory -Force $Salida | Out-Null
Start-Transcript -Path (Join-Path $Salida 'preparar-imagen.log') -Force | Out-Null
$wim = Join-Path $Salida 'install.wim'
$mnt = Join-Path $Salida 'montaje'
$tmp = Join-Path $Salida 'tmp'
$iso = $null
$montada = $false

function Paso($t) { Write-Host ''; Write-Host "== $t" -ForegroundColor Cyan }
function Permiso($f) { & takeown.exe /f $f /a | Out-Null; & icacls.exe $f /grant '*S-1-5-32-544:F' | Out-Null }
# Las carpetas de la imagen son de TrustedInstaller: para crear ficheros en ellas hay que darse permiso
function Escribible($d) { if (-not (Test-Path $d)) { Permiso (Split-Path $d); New-Item -ItemType Directory -Force $d | Out-Null }; Permiso $d }

try {
    # ---------- 0. Drivers ----------
    Paso 'Drivers'
    if (-not $Drivers) {
        $zip = Get-ChildItem (Join-Path $kit 'binarios') -Filter 'SM-T500-drivers-*.zip' | Sort-Object Name | Select-Object -Last 1
        if (-not $zip) { throw 'No encuentro binarios\SM-T500-drivers-*.zip; indica la carpeta con -Drivers' }
        Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
        Expand-Archive $zip.FullName $tmp -Force
        $Drivers = Join-Path $tmp 'drivers'
        Write-Host "Usando $($zip.Name)"
    }
    foreach ($d in 'HimaxSpiTouch', 'T500Pmic', 'T500Plataforma', 'T500Pep', 'T500UsbC') {
        if (-not (Test-Path (Join-Path $Drivers $d))) { throw "Falta la carpeta $Drivers\$d" }
    }
    $extra = @('T500Rpm', 'T500Bt', 'T500Sd' | Where-Object { Test-Path (Join-Path $Drivers "$_\$_.inf") })
    if ($extra.Count -and $extra -notcontains 'T500Rpm') { throw 'T500Bt y T500Sd necesitan T500Rpm' }
    $btPedido = [bool]$FirmwareBt
    if (-not $FirmwareBt) { $FirmwareBt = Join-Path $kit 'bluetooth-microsd\firmware' }
    $hayBt = $true
    foreach ($f in 'apbtfw11.tlv', 'apnv11.bin') { if (-not (Test-Path (Join-Path $FirmwareBt $f))) { $hayBt = $false } }
    if ($btPedido -and -not $hayBt) { throw "Faltan apbtfw11.tlv o apnv11.bin en $FirmwareBt" }
    if ($extra -contains 'T500Bt' -and -not $hayBt) { Write-Host 'AVISO: sin el firmware del Bluetooth (6-bluetooth.cmd, con la tablet en TWRP) el Bluetooth no funcionara; lo demas si' -ForegroundColor Yellow }
    if ($Firmware -and -not (Test-Path $Firmware)) { throw "No existe $Firmware" }
    if (-not $Firmware) { Write-Host 'AVISO: sin -Firmware el tactil no funcionara hasta copiar Himax_firmware_lide_hsd.bin a C:\Windows\System32\drivers' -ForegroundColor Yellow }

    # ---------- 1. Imagen de origen ----------
    Paso 'Imagen de origen'
    $src = $Origen
    if ($Origen -match '\.iso$') {
        $iso = Mount-DiskImage -ImagePath (Resolve-Path $Origen).Path -PassThru
        $letra = ($iso | Get-Volume).DriveLetter
        $src = @("${letra}:\sources\install.wim", "${letra}:\sources\install.esd") | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $src) { throw 'La ISO no tiene sources\install.wim ni install.esd' }
    }
    $imgs = Get-WindowsImage -ImagePath $src
    $imgs | ForEach-Object { Write-Host ("  {0}: {1}" -f $_.ImageIndex, $_.ImageName) }
    $sel = $imgs | Where-Object { $_.ImageName -match ("\b" + [regex]::Escape($Edicion) + "$") } | Select-Object -First 1
    if (-not $sel) { throw "No hay ninguna edicion '$Edicion' en la imagen" }
    $info = Get-WindowsImage -ImagePath $src -Index $sel.ImageIndex
    Write-Host ("Elegida: {0} (indice {1}), version {2}, {3}" -f $info.ImageName, $info.ImageIndex, $info.Version, $info.Architecture)
    if ($info.Architecture -ne 12 -and "$($info.Architecture)" -notmatch 'ARM64') { throw 'La imagen no es ARM64' }
    if ("$($info.Version)" -notin '10.0.22631.7714', '10.0.22621.1') {
        Write-Host "AVISO: probado con 22631.7714.  Con $($info.Version) el parche de partmgr/volmgr fallara casi seguro." -ForegroundColor Yellow
    }

    Paso 'Exportando la edicion a install.wim (unos minutos)'
    Remove-Item $wim -Force -ErrorAction SilentlyContinue
    Export-WindowsImage -SourceImagePath $src -SourceIndex $sel.ImageIndex -DestinationImagePath $wim -CompressionType max | Out-Null
    if ($iso) { Dismount-DiskImage -ImagePath $iso.ImagePath | Out-Null; $iso = $null }

    Paso 'Montando la imagen'
    if (Test-Path $mnt) { & dism.exe /Unmount-Image /MountDir:$mnt /Discard | Out-Null; Remove-Item $mnt -Recurse -Force -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force $mnt | Out-Null
    Mount-WindowsImage -ImagePath $wim -Index 1 -Path $mnt | Out-Null
    $montada = $true
    $W = Join-Path $mnt 'Windows'

    # ---------- 2. partmgr / volmgr ----------
    Paso 'Parcheando partmgr.sys y volmgr.sys'
    $global:LASTEXITCODE = 0
    & (Join-Path $PSScriptRoot 'parchear-sistema.ps1') -Windows $W
    if ($LASTEXITCODE -eq 1) { throw 'No se pudo parchear' }

    # ---------- 3. Specialize.xml ----------
    # Antes se quitaban las 3 tareas Sysprep_Online_Specialize_Bcd porque fallaban sin encontrar la ESP.  Con
    # Control\Syspart (paso 6) ya funcionan (probado el 20-dic: primer inicio en menos de 10 min), asi que solo se
    # quitan con -QuitarSpecializeBcd, por si alguna vez vuelve a fallar.
    if ($QuitarSpecializeBcd) {
        Paso 'Specialize.xml'
        $sx = Join-Path $W 'System32\Sysprep\ActionFiles\Specialize.xml'
        Permiso $sx
        $t = [IO.File]::ReadAllText($sx)
        $re = '\r?\n<sysprepModule methodName="Sysprep_Online_Specialize_Bcd"[^>]*></sysprepModule>'
        $n = [regex]::Matches($t, $re).Count
        if ($n -gt 0) {
            Copy-Item $sx (Join-Path $Salida 'Specialize.xml.orig') -Force
            [IO.File]::WriteAllText($sx, [regex]::Replace($t, $re, ''), (New-Object Text.UTF8Encoding($false)))
        }
        Write-Host "Quitadas $n entradas Sysprep_Online_Specialize_Bcd"
    }

    # ---------- 4. Drivers ----------
    Paso 'Drivers (tactil, bateria/carga, CPU/brillo, USB-C, Bluetooth, microSD)'
    foreach ($d in @('HimaxSpiTouch', 'T500Pmic', 'T500Plataforma', 'T500UsbC') + $extra) {
        Add-WindowsDriver -Path $mnt -Driver (Join-Path $Drivers $d) -Recurse -ForceUnsigned | ForEach-Object { Write-Host "  $d -> $($_.Driver)" }
    }
    Escribible (Join-Path $W 'System32\drivers')
    if ($Firmware) { Copy-Item $Firmware (Join-Path $W 'System32\drivers\Himax_firmware_lide_hsd.bin') -Force; Write-Host 'Firmware del tactil copiado' }
    if ($extra -contains 'T500Bt' -and $hayBt) {
        $bt = Join-Path $W 'T500Bt'
        Escribible $bt
        foreach ($f in 'apbtfw11.tlv', 'apnv11.bin') { Copy-Item (Join-Path $FirmwareBt $f) $bt -Force }
        Write-Host 'Firmware del Bluetooth copiado'
    }

    # ---------- 5. Resto de drivers y primer inicio ----------
    Paso 'C:\T500 (copia de los drivers y scripts)'
    $t500 = Join-Path $mnt 'T500'
    New-Item -ItemType Directory -Force $t500 | Out-Null
    foreach ($d in @('T500Pmic', 'T500Plataforma', 'T500UsbC') + $extra) { Copy-Item (Join-Path $Drivers $d) $t500 -Recurse -Force }
    Copy-Item (Join-Path $Drivers 'T500Instalar.exe') $t500 -Force
    if (Test-Path (Join-Path $Drivers 'T500Brillo.exe')) { Copy-Item (Join-Path $Drivers 'T500Brillo.exe') $t500 -Force }   # regulador de brillo
    Copy-Item (Join-Path $PSScriptRoot 'primer-inicio.cmd') $t500 -Force
    Copy-Item (Join-Path $PSScriptRoot 'activar-winre.cmd') $t500 -Force
    Copy-Item (Join-Path $PSScriptRoot 'cpu-modo.cmd') $t500 -Force
    Copy-Item (Join-Path $PSScriptRoot 'bcd-testsigning.cmd') $t500 -Force
    # el resto lo instala SetupComplete.cmd antes del asistente: saca su firmware de las particiones de Android de la propia tablet
    if (Test-Path (Join-Path $Drivers 'android.ps1')) {
        $mas = Join-Path $t500 'drivers'
        New-Item -ItemType Directory -Force $mas | Out-Null
        foreach ($d in 'T500Rpm', 'T500Bt', 'T500Sd', 'T500Dsp', 'T500Audio', 'T500Wifi', 'T500Gpu', 'T500Venus', 'T500Display') { if (Test-Path (Join-Path $Drivers $d)) { Copy-Item (Join-Path $Drivers $d) $mas -Recurse -Force; Write-Host "  $d (antes del asistente)" } }
        foreach ($f in 'instalar.cmd', 'android.ps1', 'T500Instalar.exe') { Copy-Item (Join-Path $Drivers $f) $mas -Force }
        $rep = Join-Path (Split-Path $Drivers) 'apps\T500Video.exe'; if (Test-Path $rep) { Copy-Item $rep $mas -Force }
        Copy-Item (Join-Path $PSScriptRoot 'terminar-drivers.cmd') $t500 -Force
        Copy-Item (Join-Path $PSScriptRoot 'instalar-antes.ps1') $t500 -Force
        Set-Content (Join-Path $t500 'fecha.txt') ([DateTime]::UtcNow.ToString("yyyy-MM-dd'T'HH:mm:ss'Z'")) -Encoding ASCII       # la tablet arranca con la fecha de la UEFI
    } else { Write-Host '  Paquete de drivers antiguo: sonido y Wi-Fi no van incluidos' }
    $sc = Join-Path $W 'Setup\Scripts'
    Escribible (Split-Path $sc)
    Escribible $sc
    Copy-Item (Join-Path $PSScriptRoot 'SetupComplete.cmd') (Join-Path $sc 'SetupComplete.cmd') -Force
    Write-Host "SetupComplete.cmd: primer-inicio.cmd y activar-winre.cmd al terminar la instalacion"
    Get-ChildItem $Drivers -Recurse -Filter *.cer | Copy-Item -Destination $t500 -Force

    Paso 'Registro (PEP, USB)'
    if (-not $SinPep) { Copy-Item (Join-Path $Drivers 'T500Pep\T500Pep.sys') (Join-Path $W 'System32\drivers\T500Pep.sys') -Force }
    & reg.exe load HKLM\T500IMG (Join-Path $W 'System32\config\SYSTEM') | Out-Null
    try {
        $S = 'HKLM\T500IMG\ControlSet001'
        & reg.exe add "$S\Control\USB" /v OsDefaultRoleSwitchMode /t REG_DWORD /d 1 /f | Out-Null
        if (-not $SinPep) {
            & reg.exe add "$S\Services\T500Pep" /v Type /t REG_DWORD /d 1 /f | Out-Null
            & reg.exe add "$S\Services\T500Pep" /v Start /t REG_DWORD /d 0 /f | Out-Null
            & reg.exe add "$S\Services\T500Pep" /v ErrorControl /t REG_DWORD /d 0 /f | Out-Null
            & reg.exe add "$S\Services\T500Pep" /v Group /t REG_SZ /d 'Boot Bus Extender' /f | Out-Null
            & reg.exe add "$S\Services\T500Pep" /v ImagePath /t REG_EXPAND_SZ /d 'System32\drivers\T500Pep.sys' /f | Out-Null
            & reg.exe add "$S\Services\T500Pep\Parameters" /v Modo /t REG_DWORD /d 11 /f | Out-Null
            Write-Host 'T500Pep instalado (Modo 11)'
        }
        & reg.exe add "$S\Services\T500Plataforma\Parameters" /v CpuModo /t REG_DWORD /d 3 /f | Out-Null   # maximo durante la instalacion; SetupComplete lo deja en 1
        & reg.exe add "$S\Control\Power" /v HibernateEnabledDefault /t REG_DWORD /d 0 /f | Out-Null
        & reg.exe add "$S\Control\Syspart" /v SystemPartition /t REG_SZ /d '\Device\HarddiskVolume76' /f | Out-Null
        Write-Host 'BCD: Control\Syspart\SystemPartition = \Device\HarddiskVolume76'
        # Pantalla en horizontal desde el primer inicio (asistente y WinRE incluidos): la configuracion de pantalla
        # de una tablet ya instalada (windows\guardar-orientacion.cmd), que es la misma en todas las SM-T500.
        $hz = Join-Path $PSScriptRoot 'pantalla-horizontal.reg'
        if (Test-Path $hz) {
            $txt = [IO.File]::ReadAllText($hz) -replace '(?i)HKEY_LOCAL_MACHINE\\SYSTEM\\(CurrentControlSet|ControlSet00\d)\\', 'HKEY_LOCAL_MACHINE\T500IMG\ControlSet001\'
            $tmpReg = Join-Path $Salida 'pantalla-horizontal.tmp.reg'
            [IO.File]::WriteAllText($tmpReg, $txt, [Text.Encoding]::Unicode)
            & cmd.exe /c "reg import `"$tmpReg`" >nul 2>&1"
            if ($LASTEXITCODE -eq 0) { Write-Host 'Pantalla: horizontal desde el primer inicio' } else { Write-Host 'AVISO: no se pudo importar pantalla-horizontal.reg (saldra en vertical)' -ForegroundColor Yellow }
            Remove-Item $tmpReg -Force -ErrorAction SilentlyContinue
        } else { Write-Host 'Pantalla: sin windows\pantalla-horizontal.reg, el primer inicio saldra en vertical' }
    } finally {
        [gc]::Collect(); Start-Sleep 1
        & reg.exe unload HKLM\T500IMG | Out-Null
    }

    Paso 'Asistente inicial'
    if ($BypassNRO) {
        & reg.exe load HKLM\T500SW (Join-Path $W 'System32\config\SOFTWARE') | Out-Null
        try {
            & reg.exe add 'HKLM\T500SW\Microsoft\Windows\CurrentVersion\OOBE' /v BypassNRO /t REG_DWORD /d 1 /f | Out-Null
            if ($LASTEXITCODE) { throw 'No se pudo poner BypassNRO' }
            Write-Host 'BypassNRO: el asistente ofrece "No tengo Internet" y deja crear una cuenta local'
        } finally {
            [gc]::Collect(); Start-Sleep 1
            & reg.exe unload HKLM\T500SW | Out-Null
        }
    } else {
        Write-Host 'AVISO: sin -BypassNRO el asistente exige Internet.  El Wi-Fi se instala justo antes; si fallara, hara falta un adaptador USB a Ethernet o el movil por USB' -ForegroundColor Yellow
    }

    # ---------- 6. WinRE ----------
    if (-not $SinWinRE) {
        Paso 'WinRE (tactil, USB y disco)'
        $global:LASTEXITCODE = 0
        & (Join-Path $PSScriptRoot 'preparar-winre.ps1') -Imagen $mnt -Drivers $Drivers -Salida (Join-Path $Salida 'winre')
        if ($LASTEXITCODE -eq 1) { throw 'No se pudo preparar WinRE (ver imagen\winre\preparar-winre.log; o usa -SinWinRE)' }
    }

    Paso 'Guardando la imagen'
    Dismount-WindowsImage -Path $mnt -Save | Out-Null
    $montada = $false
    Remove-Item $mnt, $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host ''
    Write-Host "LISTO: $wim" -ForegroundColor Green
    Write-Host 'Siguiente paso: tablet en modo disco, 5-montar.cmd y  windows\apply-windows.cmd imagen\install.wim <letra_win> <letra_esp>'
} catch {
    Write-Host ''
    Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
    if ($montada) { Write-Host 'Descartando la imagen montada...'; Dismount-WindowsImage -Path $mnt -Discard -ErrorAction SilentlyContinue | Out-Null }
    if ($iso) { Dismount-DiskImage -ImagePath $iso.ImagePath -ErrorAction SilentlyContinue | Out-Null }
    Stop-Transcript | Out-Null
    exit 1
}
Stop-Transcript | Out-Null
