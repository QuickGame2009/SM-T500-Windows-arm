# preparar-winre.ps1 - prepara el Entorno de recuperacion (WinRE) de la tablet para que sirva de algo:
#   - partmgr.sys y volmgr.sys parcheados (sin ellos WinRE arranca pero no ve el disco C:)
#   - driver del tactil (HimaxSpiTouch) y su firmware (el de la propia tablet)
# Se hace desde el PC con la tablet en modo disco (3-massstorage.cmd como administrador).  Despues, en la tablet,
# windows\activar-winre.cmd lo activa.
#
# Uso (PowerShell como administrador, o preparar-winre.cmd):
#   .\preparar-winre.ps1 -Windows K:
# Opciones: -Drivers carpeta (por defecto descomprime binarios\SM-T500-drivers-*.zip) | -Salida carpeta de trabajo
param(
    [Parameter(Mandatory = $true)][string]$Windows,
    [string]$Drivers = '',
    [string]$Salida = ''
)
$ErrorActionPreference = 'Stop'
$kit = Split-Path -Parent $PSScriptRoot
if (-not $Salida) { $Salida = Join-Path $kit 'winre' }
$W = $Windows.TrimEnd('\', ':') + ':'
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Ejecuta como administrador.' }
if (-not (Test-Path "$W\Windows\System32\config\SYSTEM")) { throw "En $W no esta Windows (pon la letra de la tablet en modo disco)" }
New-Item -ItemType Directory -Force $Salida | Out-Null
Start-Transcript -Path (Join-Path $Salida 'preparar-winre.log') -Force | Out-Null
$mnt = Join-Path $Salida 'montaje'; $tmp = Join-Path $Salida 'tmp'; $wim = Join-Path $Salida 'Winre.wim'
$montada = $false
function Paso($t) { Write-Host ''; Write-Host "== $t" -ForegroundColor Cyan }
try {
    Paso 'Imagen de WinRE de la tablet'
    $dst = "$W\Recovery\WindowsRE\Winre.wim"
    $src = @($dst, "$W\Windows\System32\Recovery\Winre.wim") | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $src) { throw "No encuentro Winre.wim ni en $W\Recovery\WindowsRE ni en $W\Windows\System32\Recovery" }
    Write-Host "Origen: $src"
    $orig = Join-Path $Salida 'Winre-original.wim'
    if (-not (Test-Path $orig)) { Copy-Item $src $orig -Force; Write-Host "Copia de seguridad: $orig" }
    Copy-Item $orig $wim -Force
    attrib -r -h -s $wim
    $info = Get-WindowsImage -ImagePath $wim -Index 1
    Write-Host ("{0}, version {1}" -f $info.ImageName, $info.Version)

    Paso 'Drivers'
    if (-not $Drivers) {
        $zip = Get-ChildItem (Join-Path $kit 'binarios') -Filter 'SM-T500-drivers-*.zip' | Sort-Object Name | Select-Object -Last 1
        if (-not $zip) { throw 'No encuentro binarios\SM-T500-drivers-*.zip; indica la carpeta con -Drivers' }
        Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue
        Expand-Archive $zip.FullName $tmp -Force
        $Drivers = Join-Path $tmp 'drivers'
    }
    $fw = "$W\Windows\System32\drivers\Himax_firmware_lide_hsd.bin"
    if (-not (Test-Path $fw)) { Write-Host "AVISO: no hay $fw; WinRE no tendra tactil" -ForegroundColor Yellow; $fw = $null }

    Paso 'Montando'
    if (Test-Path $mnt) { & dism.exe /Unmount-Image /MountDir:$mnt /Discard | Out-Null; Remove-Item $mnt -Recurse -Force -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force $mnt | Out-Null
    Mount-WindowsImage -ImagePath $wim -Index 1 -Path $mnt | Out-Null
    $montada = $true

    Paso 'partmgr.sys y volmgr.sys'
    $global:LASTEXITCODE = 0
    & (Join-Path $PSScriptRoot 'parchear-sistema.ps1') -Windows (Join-Path $mnt 'Windows')
    if ($LASTEXITCODE -eq 1) {
        Write-Host 'AVISO: la version de WinRE no es una de las conocidas; se sigue sin parchear (WinRE no vera C:)' -ForegroundColor Yellow
    }

    Paso 'Tactil'
    Add-WindowsDriver -Path $mnt -Driver (Join-Path $Drivers 'HimaxSpiTouch') -Recurse -ForceUnsigned | ForEach-Object { Write-Host "  $($_.OriginalFileName)" }
    if ($fw) { Copy-Item $fw (Join-Path $mnt 'Windows\System32\drivers\Himax_firmware_lide_hsd.bin') -Force; Write-Host 'Firmware copiado' }

    Paso 'Guardando'
    Dismount-WindowsImage -Path $mnt -Save | Out-Null
    $montada = $false
    Export-WindowsImage -SourceImagePath $wim -SourceIndex 1 -DestinationImagePath "$wim.nuevo" -CompressionType max | Out-Null
    Move-Item "$wim.nuevo" $wim -Force

    Paso 'Copiando a la tablet'
    New-Item -ItemType Directory -Force "$W\Recovery\WindowsRE" | Out-Null
    if (Test-Path $dst) { attrib -r -h -s $dst }
    Copy-Item $wim $dst -Force
    attrib +h +s $dst
    Remove-Item $mnt, $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host ''
    Write-Host "LISTO: $dst" -ForegroundColor Green
    Write-Host 'Ahora, en la tablet (CMD de administrador): C:\T500\activar-winre.cmd  (o windows\activar-winre.cmd del kit)'
} catch {
    Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red
    if ($montada) { Dismount-WindowsImage -Path $mnt -Discard -ErrorAction SilentlyContinue | Out-Null }
    Stop-Transcript | Out-Null
    exit 1
}
Stop-Transcript | Out-Null
