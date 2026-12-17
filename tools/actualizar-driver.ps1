# actualizar-driver.ps1 — descarga un driver compilado en GitHub Actions y lo copia a la tablet en modo disco.
#
#   .\tools\actualizar-driver.ps1 -Run 50077364312 -Driver T500Pmic
#   .\tools\actualizar-driver.ps1 -Run 50077364312 -Driver T500Pmic,T500UsbC
#
# Drivers: HimaxSpiTouch, T500Pmic, T500Plataforma, T500UsbC.
# Necesita GitHub CLI con sesión iniciada (solo la primera vez):
#   winget install GitHub.cli     y luego     gh auth login
# Ejecutar en PowerShell de ADMINISTRADOR, con la tablet en TWRP + 3-massstorage.cmd.

param(
    [Parameter(Mandatory)] [string] $Run,
    [Parameter(Mandatory)] [string[]] $Driver,
    [string] $Repo = "QuickGame2009/SM-T500-Windows-arm",
    [switch] $SoloDescargar
)
$ErrorActionPreference = "Stop"
$kit = Split-Path $PSScriptRoot -Parent
if (-not (Test-Path "$kit\3-massstorage.cmd")) { $kit = $PSScriptRoot }

$artefacto = @{
    HimaxSpiTouch  = "HimaxSpiTouch-ARM64"
    T500Pmic       = "T500-Pmic-Plataforma-ARM64"
    T500Plataforma = "T500-Pmic-Plataforma-ARM64"
    T500UsbC       = "T500UsbC-ARM64"
}

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    Write-Host "Falta GitHub CLI. Instálalo con:  winget install GitHub.cli   y luego:  gh auth login" -ForegroundColor Red
    exit 1
}

# 1. Descargar cada artefacto una sola vez
$dest = Join-Path $kit "artefactos\$Run"
foreach ($nombre in ($Driver | ForEach-Object { $artefacto[$_] } | Sort-Object -Unique)) {
    if (-not $nombre) { throw "Driver desconocido. Usa: $($artefacto.Keys -join ', ')" }
    $carpeta = Join-Path $dest $nombre
    if (Test-Path $carpeta) { Write-Host "Ya descargado: $nombre"; continue }
    Write-Host "Descargando $nombre del run $Run..."
    gh run download $Run -R $Repo -n $nombre -D $carpeta
    if ($LASTEXITCODE) { throw "No se pudo descargar $nombre (¿run correcto? ¿gh auth login?)" }
}
if ($SoloDescargar) { Write-Host "Descargado en $dest"; exit 0 }

# 2. Buscar el Windows de la tablet: la unidad (que no sea C:) con los logs de nuestros drivers
$win = Get-PSDrive -PSProvider FileSystem | Where-Object {
    $_.Name -ne $env:SystemDrive.TrimEnd(':') -and
    (Test-Path "$($_.Root)Windows\System32\DriverStore\FileRepository") -and
    ((Test-Path "$($_.Root)Windows\HimaxSpiTouch.log") -or (Test-Path "$($_.Root)Windows\T500Pmic.log"))
} | Select-Object -First 1
if (-not $win) { throw "No encuentro el Windows de la tablet. ¿Está en modo disco (3-massstorage.cmd)?" }
Write-Host "Windows de la tablet en $($win.Root)" -ForegroundColor Cyan

# 3. Copiar cada .sys sobre el del DriverStore
foreach ($d in $Driver) {
    $nuevo = Get-ChildItem (Join-Path $dest $artefacto[$d]) -Recurse -Filter "$d.sys" | Select-Object -First 1
    if (-not $nuevo) { throw "El artefacto no trae $d.sys" }
    $destinos = Get-ChildItem "$($win.Root)Windows\System32\DriverStore\FileRepository" -Directory -Filter "$($d.ToLower()).inf_*" |
                ForEach-Object { Join-Path $_.FullName "$d.sys" } | Where-Object { Test-Path $_ }
    if (-not $destinos) { throw "$d no está instalado en la tablet (no hay carpeta $($d.ToLower()).inf_* en el DriverStore)" }
    foreach ($f in $destinos) {
        takeown /f "$f" /a | Out-Null
        icacls "$f" /grant "*S-1-5-32-544:F" | Out-Null
        Copy-Item $nuevo.FullName $f -Force
        $ok = (Get-Item $f).Length -eq $nuevo.Length
        Write-Host ("{0,-15} {1} bytes -> {2}  {3}" -f $d, $nuevo.Length, $f, $(if ($ok) { "OK" } else { "¡TAMAÑO DISTINTO!" })) `
            -ForegroundColor $(if ($ok) { "Green" } else { "Red" })
    }
}
Write-Host "Hecho. Sal del modo disco y arranca Windows."
