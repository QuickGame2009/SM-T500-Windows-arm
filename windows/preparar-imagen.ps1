# preparar-imagen.ps1 - crea una imagen de Windows 11 ARM64 lista para el SM-T500 a partir de TU propia ISO.
# El repositorio no distribuye Windows: este script coge la ISO que descargas tu y le anade lo necesario.
#
# Lo que hace (todo dentro de una copia de la imagen; la ISO no se toca):
#   1. Exporta la edicion elegida (por defecto Pro) a imagen\install.wim.
#   2. Parchea partmgr.sys y volmgr.sys (parchear-sistema.ps1).
#   3. Quita las 3 tareas Sysprep_Online_Specialize_Bcd de Specialize.xml (si no, la instalacion no termina).
#   4. Anade el driver del tactil (HimaxSpiTouch) y, si se lo das, su firmware.
#   5. Instala el PEP (T500Pep, Modo 11) y deja en C:\T500 el resto de drivers con primer-inicio.cmd,
#      que los instala solo al iniciar sesion por primera vez.
#   6. Control\Syspart\SystemPartition = \Device\HarddiskVolume76 (si no, Windows no encuentra la ESP y el BCD
#      no se abre: bcdedit, specialize y WinRE fallan con 0xC0000452).
#   7. Copia unattend.xml (usuario "tablet", contrasena "Cambiar123", equipo TABLET-T500) y el arreglo del USB.
#
# Uso (PowerShell como administrador, o con preparar-imagen.cmd):
#   .\preparar-imagen.ps1 -Origen D:\Descargas\22631.7714...ARM64...ISO -Firmware C:\sm-t500\Himax_firmware_lide_hsd.bin
# Opciones: -Edicion Pro | -Salida carpeta | -Drivers carpeta (por defecto descomprime binarios\SM-T500-drivers-*.zip)
#           -SinPep (no instala T500Pep) | -SinUnattend (asistente normal de Windows)
param(
    [Parameter(Mandatory = $true)][string]$Origen,
    [string]$Firmware = '',
    [string]$Edicion = 'Pro',
    [string]$Salida = '',
    [string]$Drivers = '',
    [switch]$SinPep,
    [switch]$SinUnattend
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
    Paso 'Specialize.xml'
    $sx = Join-Path $W 'System32\Sysprep\ActionFiles\Specialize.xml'
    Permiso $sx
    $t = [IO.File]::ReadAllText($sx)
    $re = '\r?\n<sysprepModule methodName="Sysprep_Online_Specialize_Bcd"[^>]*></sysprepModule>'
    $n = [regex]::Matches($t, $re).Count
    if ($n -gt 0) {
        if (-not (Test-Path "$sx.orig")) { Copy-Item $sx "$sx.orig" }
        [IO.File]::WriteAllText($sx, [regex]::Replace($t, $re, ''), (New-Object Text.UTF8Encoding($false)))
    }
    Write-Host "Quitadas $n entradas Sysprep_Online_Specialize_Bcd"

    # ---------- 4. Tactil ----------
    Paso 'Driver del tactil'
    Add-WindowsDriver -Path $mnt -Driver (Join-Path $Drivers 'HimaxSpiTouch') -Recurse -ForceUnsigned | ForEach-Object { Write-Host "  $($_.OriginalFileName)" }
    if ($Firmware) { Copy-Item $Firmware (Join-Path $W 'System32\drivers\Himax_firmware_lide_hsd.bin') -Force; Write-Host 'Firmware del tactil copiado' }

    # ---------- 5. Resto de drivers y primer inicio ----------
    Paso 'C:\T500 (drivers que se instalan al iniciar sesion)'
    $t500 = Join-Path $mnt 'T500'
    New-Item -ItemType Directory -Force $t500 | Out-Null
    foreach ($d in 'T500Pmic', 'T500Plataforma', 'T500UsbC') { Copy-Item (Join-Path $Drivers $d) $t500 -Recurse -Force }
    Copy-Item (Join-Path $Drivers 'T500Instalar.exe') $t500 -Force
    Copy-Item (Join-Path $PSScriptRoot 'primer-inicio.cmd') $t500 -Force
    Copy-Item (Join-Path $PSScriptRoot 'activar-winre.cmd') $t500 -Force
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
        & reg.exe add "$S\Services\T500Plataforma\Parameters" /v CpuPerfil /t REG_DWORD /d 1 /f | Out-Null
        & reg.exe add "$S\Control\Syspart" /v SystemPartition /t REG_SZ /d '\Device\HarddiskVolume76' /f | Out-Null
        Write-Host 'BCD: Control\Syspart\SystemPartition = \Device\HarddiskVolume76'
    } finally {
        [gc]::Collect(); Start-Sleep 1
        & reg.exe unload HKLM\T500IMG | Out-Null
    }

    # ---------- 6. Respuesta desatendida ----------
    if (-not $SinUnattend) {
        Paso 'unattend.xml'
        New-Item -ItemType Directory -Force (Join-Path $W 'Panther') | Out-Null
        Copy-Item (Join-Path $PSScriptRoot 'unattend.xml') (Join-Path $W 'Panther\unattend.xml') -Force
        Write-Host 'Usuario: tablet   Contrasena: Cambiar123   (cambiala despues)'
    }

    Paso 'Guardando la imagen'
    Dismount-WindowsImage -Path $mnt -Save | Out-Null
    $montada = $false
    Remove-Item $mnt, $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host ''
    Write-Host "LISTO: $wim" -ForegroundColor Green
    Write-Host 'Siguiente paso: tablet en modo disco (3-massstorage.cmd como administrador) y  windows\apply-windows.cmd imagen\install.wim <letra_win> <letra_esp>'
} catch {
    Write-Host ''
    Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
    if ($montada) { Write-Host 'Descartando la imagen montada...'; Dismount-WindowsImage -Path $mnt -Discard -ErrorAction SilentlyContinue | Out-Null }
    if ($iso) { Dismount-DiskImage -ImagePath $iso.ImagePath -ErrorAction SilentlyContinue | Out-Null }
    Stop-Transcript | Out-Null
    exit 1
}
Stop-Transcript | Out-Null
