# Expone la memoria interna de la tablet al PC como un disco USB (desde TWRP).
# Úsalo solo en la fase de instalación, después de particionar y formatear.
# Uso:  .\3-massstorage.cmd
param([switch]$Si)       # -Si: sin preguntar (lo usa INSTALADOR.cmd, que ya ha preguntado)
. (Join-Path $PSScriptRoot 'common.ps1')

Assert-Device

$src = Join-Path $PSScriptRoot 'MassStorage-emmc.sh'
if (-not (Test-Path $src)) { throw "Falta $src" }

Write-Host 'Antes de seguir, en TWRP: Montar (Mount) y DESMARCA todas las particiones.'
Write-Host 'Esto expone TODA la memoria interna al PC con permiso de escritura.'
Write-Host 'Windows puede ofrecer "inicializar" o "formatear" discos/particiones: cancela siempre,'
Write-Host 'salvo cuando formatees a propósito win y esp.'
if (-not $Si) { $ans = Read-Host 'Escribe SI para continuar'; if ($ans -ne 'SI') { Write-Host 'Cancelado.'; return } }
# por si alguna particion se quedo montada en TWRP: con ella montada, la tablet y el PC escribirian a la vez
Invoke-DeviceScript 'cd /; sync; for m in $(grep "^/dev/block/" /proc/mounts | cut -d" " -f2 | sort -r); do umount $m; done; grep "^/dev/block/" /proc/mounts' 'desmontar.sh' 30 | ForEach-Object { if ($_.Out.Trim()) { Write-Host ('Siguen montadas: ' + $_.Out.Trim()) -ForegroundColor Yellow } }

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

# Esperar al disco (y pedir a Windows que vuelva a buscar dispositivos, por si no lo ve solo)
Write-Host 'Esperando a que el PC vea el disco de la tablet...'
$disco = $null
for ($i = 0; $i -lt 12 -and -not $disco; $i++) {
    Start-Sleep 3
    if ($i -eq 2 -or $i -eq 6) { & pnputil.exe /scan-devices | Out-Null }
    Update-HostStorageCache -ErrorAction SilentlyContinue
    $disco = Get-Disk | Where-Object { $_.BusType -eq 'USB' -and $_.Size -gt 50GB -and $_.Size -lt 70GB } | Select-Object -First 1
}
Write-Host ''
if ($disco) {
    Write-Host ("Disco de la tablet visto: disco {0} ({1:N1} GB)" -f $disco.Number, ($disco.Size / 1GB)) -ForegroundColor Green
    Write-Host 'Si Windows ofrece inicializar o formatear algun disco, CANCELA.'
    Write-Host 'Siguiente:  5-montar.cmd   (o  5-montar.cmd -Formatear  la primera vez)'
} else {
    Write-Host 'El PC no ve el disco todavia.  Desconecta y conecta el cable, o prueba otro puerto USB.' -ForegroundColor Yellow
    Write-Host 'Si sigue sin verse: reinicia la tablet a TWRP y ejecuta  adb shell cat /cache/ms.log'
}
