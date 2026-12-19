# parchear-sistema.ps1 - parchea partmgr.sys y volmgr.sys de una instalacion de Windows (o de una imagen montada)
# para que arranque en el SM-T500.  No descarga nada: modifica los ficheros que ya tiene esa instalacion.
#
#   partmgr.sys: la GPT del eMMC tiene GUID repetidos y Windows pondria el disco "offline" (0x7B INACCESSIBLE_BOOT_DEVICE).
#   volmgr.sys:  reconoce el tipo de particion userdata de Samsung (1b81e7e6-...) para que se monte el volumen de Windows.
#
# Solo admite las versiones probadas (22631.7714 y 22621.1), reconocidas por su huella SHA256.  Guarda los originales como
# partmgr.sys.orig / volmgr.sys.orig y firma los parcheados con un certificado de prueba creado en el momento
# (hace falta "testsigning on" en el BCD; apply-windows.cmd ya lo pone).
#
# Uso (PowerShell como administrador):
#   .\parchear-sistema.ps1 -Windows K:\Windows                     (tablet en modo disco)
#   .\parchear-sistema.ps1 -Windows C:\montaje\Windows             (imagen montada con DISM)
#   .\parchear-sistema.ps1 -Windows K:\Windows -Restaurar          (vuelve a poner los originales)
param([Parameter(Mandatory = $true)][string]$Windows, [switch]$Restaurar)
$ErrorActionPreference = 'Stop'

$drv = Join-Path $Windows 'System32\drivers'
if (-not (Test-Path (Join-Path $drv 'partmgr.sys'))) { throw "No encuentro $drv\partmgr.sys; -Windows debe ser la carpeta Windows (p. ej. K:\Windows)" }
if (-not ('T500Parche' -as [type])) { Add-Type -Path (Join-Path $PSScriptRoot 'T500Parche.cs') }

function Permiso($f) {
    & takeown.exe /f $f /a | Out-Null
    & icacls.exe $f /grant '*S-1-5-32-544:F' | Out-Null
}

foreach ($n in 'partmgr.sys', 'volmgr.sys') {
    $f = Join-Path $drv $n; $o = "$f.orig"
    Permiso $f
    if ($Restaurar) {
        if (Test-Path $o) { Copy-Item $o $f -Force; Write-Host "$n original restaurado" } else { Write-Host "$n no tiene copia .orig" -ForegroundColor Yellow }
        continue
    }
    if (-not (Test-Path $o)) { Copy-Item $f $o -Force; Write-Host "Copia del original: $o" }
    try {
        Write-Host ([T500Parche]::Parchear($o, $f)) -ForegroundColor Green
    } catch {
        $e = $_.Exception; if ($e.InnerException) { $e = $e.InnerException }
        Write-Host ("{0}: {1}" -f $n, $e.Message) -ForegroundColor Red
        Write-Host '  Este parcheador solo conoce Windows 11 22631.7714 (y 22621.1).  Usa esa compilacion.' -ForegroundColor Red
        exit 1
    }
}
