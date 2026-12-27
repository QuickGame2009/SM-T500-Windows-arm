# Direct3D 9 mas rapido: pone la DLL de 32 bits (sin reiniciar) y apunta el ritmo de lo que se juegue despues.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $reg = "$env:windir\T500Completa.log"; $juegos = 'hl2', 'limbo'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Lineas($f) { try { $s = New-Object IO.FileStream $f, 'Open', 'Read', 'ReadWrite, Delete'; $r = New-Object IO.StreamReader $s; $l = $r.ReadToEnd() -split "`r?`n"; $r.Close(); $l } catch { "NO SE PUEDE LEER $f`: $_" } }
Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
while (Get-Process $juegos -ErrorAction SilentlyContinue) { Write-Host 'Cierra Portal y LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$ini = Get-Date; $antes = @(Lineas $reg).Count
Di "DX9 RAPIDO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
Remove-Item 'C:\T500Mira\hilo.txt', 'C:\T500Mira\sinhilo.txt', 'C:\T500Mira\gpu.txt', 'C:\T500Traza\mide.txt' -Force -ErrorAction SilentlyContinue
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
if ((Get-FileHash $dll).Hash -ne $h) { Di 'DLL de 32 bits: SE QUEDA LA DE ANTES'; Write-Host 'No se ha podido cambiar: reinicia y abrelo otra vez.' -ForegroundColor Red; exit }
Di 'DLL de 32 bits: puesta'
Write-Host ''; Write-Host 'PUESTA.  Deja esta ventana abierta y juega:' -ForegroundColor Green
Write-Host '  1. Portal, unos 2 minutos en una partida, con   -fullscreen -w 1600 -h 960 +mat_vsync 0'
Write-Host '  2. LIMBO, un minuto en una partida.'
Read-Host 'Cuando hayas cerrado los dos, pulsa Intro' | Out-Null
@(Lineas $reg | Select-Object -Skip $antes | Where-Object { $_ -match '(hl2|limbo).*(ritmo|sin memoria|no se puede|sitio 3)|fluidez|NO SE|sin memoria' } | Select-Object -Last 400) | Add-Content $sal -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $ini } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
foreach ($j in 'Portal', 'LIMBO') { $r = Read-Host "$j`: 1 = bien, 2 = se ve mal, 3 = se cierra o se cuelga, 4 = no lo he probado"; Di "$j`: $r" }
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
