# Captura de un juego de Direct3D 9: que le pide a la GPU en cuatro imagenes, y cuanto tarda cada dibujo.  Sin reiniciar.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'limbo'; $car = 'C:\Users\Public\T500Captura'; $lista = "$env:windir\T500Gpu\captura.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
while (Get-Process $juego -ErrorAction SilentlyContinue) { Write-Host 'Cierra LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
Di "CAPTURA, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll") {
    $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"; $h = (Get-FileHash $f.FullName).Hash
    if ((Get-FileHash $dll).Hash -ne $h) {
        Copy-Item $f.FullName "$dll.nuevo" -Force
        if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
        Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
        Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
        icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    }
    Di "$($f.Directory.Name)\$($f.Name): $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
}
New-Item $car -ItemType Directory -Force | Out-Null; Remove-Item "$car\*.txt", "$car\*.raw", "$car\*.bin" -ErrorAction SilentlyContinue
icacls $car /grant '*S-1-5-32-545:(OI)(CI)(M)' /q | Out-Null
Set-Content $lista "$juego.exe" -Encoding ASCII
Write-Host ''; Write-Host 'Abre LIMBO, empieza una partida y juega 2 minutos.  Despues cierra el juego y vuelve aqui.' -ForegroundColor Green
Write-Host '(A los 3, 30, 60 y 90 segundos el juego se parara un momento: es la captura.)'
$t0 = Get-Date
while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 15) { break } }
$t0 = Get-Date
$caido = $null
while (Get-Process $juego -ErrorAction SilentlyContinue) {
    Start-Sleep 2       # si el juego falla se queda delante, con la imagen parada: se cierra
    $caido = Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $t0 } -MaxEvents 5 -ErrorAction SilentlyContinue | Where-Object { $_.Message -match $juego } | Select-Object -First 1
    if ($caido) { Start-Sleep 3; Stop-Process -Name $juego -Force -ErrorAction SilentlyContinue }
}
if (-not $caido) { Start-Sleep 3; $caido = Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $t0 } -MaxEvents 5 -ErrorAction SilentlyContinue | Where-Object { $_.Message -match $juego } | Select-Object -First 1 }
if ($caido) { $m = $caido.Message -replace '\s+', ' '; Di "FALLO: $m" }
$fin = Test-Path "$car\imagen-90.txt"
Remove-Item $lista -ErrorAction SilentlyContinue
Di "captura completa: $([bool]$fin), $([int]((Get-Date) - $t0).TotalSeconds) s"
Di "va: $(Read-Host 'Como ha ido?  1 = bien, 2 = se ve pero lento, 3 = negro, 4 = se ve mal, 5 = se cierra')"
Get-ChildItem $car | ForEach-Object { Di "  $($_.Name) $($_.Length)" }
@(Get-Content "$env:windir\T500Completa.log" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'limbo.*(ritmo|captura|presentar|shader|falla|destino|copia|sin memoria)|fluidez' } | Select-Object -Last 300) | Set-Content "$aqui\registro.txt"
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(@(Get-ChildItem $car | ForEach-Object FullName) + "$aqui\resultado.txt" + "$aqui\registro.txt")
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green
