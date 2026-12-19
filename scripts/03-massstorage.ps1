# Expone la memoria interna de la tablet al PC como un disco USB (desde TWRP).
# Úsalo solo en la fase de instalación, después de particionar y formatear.
# Uso:  .\3-massstorage.cmd             (como administrador: espera al disco y pone las letras)
#       .\3-massstorage.cmd -Formatear  (la primera vez: ademas formatea ESP y Windows)
#       .\3-massstorage.cmd -SoloDisco  (solo expone el disco, sin poner letras)
#       .\3-massstorage.cmd -Montar     (la tablet ya esta en modo disco: solo pone las letras, p. ej. tras reconectar)
#       .\3-massstorage.cmd -Cerrar     (al terminar, opcional: devuelve a la particion 76 el tipo ESP)
param([switch]$Formatear, [switch]$SoloDisco, [switch]$Montar, [switch]$Cerrar)
. (Join-Path $PSScriptRoot 'common.ps1')

if ($Montar -or $Cerrar) {
    $m = @{}; if ($Formatear) { $m.Formatear = $true }; if ($Cerrar) { $m.Cerrar = $true }
    & (Join-Path $PSScriptRoot 'montar-tablet.ps1') @m
    return
}

Assert-Device

$src = Join-Path $PSScriptRoot 'MassStorage-emmc.sh'
if (-not (Test-Path $src)) { throw "Falta $src" }

Write-Host 'Antes de seguir, en TWRP: Montar (Mount) y DESMARCA todas las particiones.'
Write-Host 'Esto expone TODA la memoria interna al PC con permiso de escritura.'
Write-Host 'Windows puede ofrecer "inicializar" o "formatear" discos/particiones: cancela siempre,'
Write-Host 'salvo cuando formatees a propósito win y esp.'
$ans = Read-Host 'Escribe SI para continuar'
if ($ans -ne 'SI') { Write-Host 'Cancelado.'; return }

# Copia temporal con saltos de línea Unix (con CRLF el script falla en la tablet).
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) 'MassStorage-emmc.sh'
$text = [System.IO.File]::ReadAllText($src) -replace "`r`n", "`n"
[System.IO.File]::WriteAllText($tmp, $text, (New-Object System.Text.UTF8Encoding($false)))

$r = Invoke-Adb @('push', $tmp, '/cache/MassStorage-emmc.sh') 60
if ($r.Code -ne 0) { throw "adb push falló: $($r.Err) $($r.Out)" }
Invoke-Adb @('shell', 'chmod 744 /cache/MassStorage-emmc.sh') 30 | Out-Null

Write-Host 'Lanzando almacenamiento masivo (la conexión adb se cortará en unos segundos, es normal)...'
$run = Invoke-Adb @('shell', 'sh /cache/MassStorage-emmc.sh') 30
if ($run.Out.Trim() -ne '') { Write-Host $run.Out.Trim() }
if ($run.Err.Trim() -ne '') { Write-Host $run.Err.Trim() }

Write-Host ''
$admin = (New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $SoloDisco -and $admin) {
    Write-Host 'Esperando a que el PC vea el disco de la tablet (hasta 60 s)...'
    $disk = $null
    for ($i = 0; $i -lt 30 -and -not $disk; $i++) {
        Start-Sleep 2
        $disk = Get-Disk -ErrorAction SilentlyContinue | Where-Object FriendlyName -like '*Linux File-Stor*' | Select-Object -First 1
    }
    if ($disk) {
        Start-Sleep 3
        $m = @{}; if ($Formatear) { $m.Formatear = $true }
        & (Join-Path $PSScriptRoot 'montar-tablet.ps1') @m
        return
    }
    Write-Host 'No aparece el disco.  Si Windows muestra "Android ADB Interface": Administrador de dispositivos >'
    Write-Host 'desinstalarlo, desconectar y conectar el cable, y luego 3-massstorage.cmd -Montar.'
    Write-Host 'Si sigue sin verse: reinicia la tablet a TWRP y ejecuta  adb shell cat /cache/ms.log'
    return
}
if (-not $admin) { Write-Host 'Para que ponga las letras solo, ejecuta 3-massstorage.cmd como administrador.' }
Write-Host 'Cuando aparezca el disco de unos 60 GB, ejecuta 3-massstorage.cmd -Montar como administrador para poner las letras.'
Write-Host 'Si no aparece: reinicia la tablet a TWRP y ejecuta  adb shell cat /cache/ms.log  y envíame el resultado.'
