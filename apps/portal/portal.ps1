# Portal a pantalla completa con 4 muestras: cambia la DLL de 32 bits (sin reiniciar), una prueba corta y a jugar.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'hl2'; $reg = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
while (Get-Process $juego, limbo -ErrorAction SilentlyContinue) { Write-Host 'Cierra Portal y LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$ini = Get-Date; $antes = @(Get-Content $reg -ErrorAction SilentlyContinue).Count
Di "PORTAL, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
Di "DLL de 32 bits: $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
Write-Host 'Saldran 12 segundos un triangulo y un cubo en una esquina, con el resto negro: es lo correcto.'; Start-Sleep 3
$p = Start-Process "$aqui\T500Nueve-x86.exe" '/muestras' -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardError "$aqui\e.txt"; $null = $p.Handle
$bien = $p.WaitForExit(40000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
Add-Content $sal (@("==== prueba con 4 muestras, $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })") + @(Get-Content "$aqui\e.txt")) -Encoding UTF8; Remove-Item "$aqui\e.txt" -ErrorAction SilentlyContinue
$r = Read-Host 'Como se ha visto? 1 = triangulo y cubo bien, 2 = rayas, 3 = todo negro'; Di "prueba: $r"
Write-Host ''; Write-Host 'En Steam, BORRA los parametros de lanzamiento de Portal (los de -windowed) y abrelo.  Juega un par de minutos y cierralo.' -ForegroundColor Green
$t0 = Get-Date; while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 20) { break } }
$t0 = Get-Date; while (Get-Process $juego -ErrorAction SilentlyContinue) { Start-Sleep 1 }
Di "Portal abierto $([int]((Get-Date) - $t0).TotalSeconds) s"
@(Get-Content $reg -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match '(hl2|limbo).*(ritmo|muestras [1-9]|modo|no se puede|sin memoria|presentar)|fluidez|sin memoria|NO SE|hl2.*(2000x|1280x|formato 4b)|programa .*2000x' } | Select-Object -Last 300) | Add-Content $sal -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $ini } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
$r = Read-Host 'Portal: 1 = se ve bien, 2 = rayas, 3 = negro, 4 = se cierra.  Escribe el numero'; Di "Portal: $r"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
