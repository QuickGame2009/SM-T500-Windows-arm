# Captura de un juego de Direct3D 9: que le pide a la GPU en cuatro imagenes, y cuanto tarda cada dibujo.  Sin reiniciar.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'limbo'; $car = 'C:\Users\Public\T500Captura'; $lista = "$env:windir\T500Gpu\captura.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
while (Get-Process $juego -ErrorAction SilentlyContinue) { Write-Host 'Cierra LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
Di "CAPTURA, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
Di "DLL de 32 bits: $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
New-Item $car -ItemType Directory -Force | Out-Null; Remove-Item "$car\*.txt", "$car\*.raw", "$car\*.bin" -ErrorAction SilentlyContinue
icacls $car /grant '*S-1-5-32-545:(OI)(CI)(M)' /q | Out-Null
Set-Content $lista "$juego.exe" -Encoding ASCII
Write-Host ''; Write-Host 'Abre LIMBO y no toques nada.  Se quedara en negro; se cerrara SOLO en un par de minutos.' -ForegroundColor Green
$t0 = Get-Date
while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 10) { break } }
$t0 = Get-Date; $fin = $null
while (Get-Process $juego -ErrorAction SilentlyContinue) {
    Start-Sleep 2; $f = Get-Item "$car\imagen-260.txt" -ErrorAction SilentlyContinue
    if ($f -and -not $fin -and (Select-String -Path $f.FullName -Pattern 'presentada:' -Quiet -ErrorAction SilentlyContinue)) { $fin = Get-Date }
    if (($fin -and ((Get-Date) - $fin).TotalSeconds -gt 4) -or ((Get-Date) - $t0).TotalSeconds -gt 180) { Stop-Process -Name $juego -Force -ErrorAction SilentlyContinue; Start-Sleep 2 }
}
Remove-Item $lista -ErrorAction SilentlyContinue
Di "captura completa: $([bool]$fin), $([int]((Get-Date) - $t0).TotalSeconds) s"
Get-ChildItem $car | ForEach-Object { Di "  $($_.Name) $($_.Length)" }
@(Get-Content "$env:windir\T500Completa.log" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'limbo|fluidez' } | Select-Object -Last 300) | Set-Content "$aqui\registro.txt"
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(@(Get-ChildItem $car | ForEach-Object FullName) + "$aqui\resultado.txt" + "$aqui\registro.txt")
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip.' -ForegroundColor Green
