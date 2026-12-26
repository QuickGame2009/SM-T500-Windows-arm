# Primer doble clic: pone las DLL de Direct3D y OpenGL y reinicia.  Segundo, despues de jugar: recoge los registros.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
function Fin($t, $color) {
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado.txt", "$aqui\juego-*" -ErrorAction SilentlyContinue | ForEach-Object FullName)
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
$pares = Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll" | ForEach-Object { [pscustomobject]@{ Nueva = $_.FullName; Dll = "$env:windir\$($_.Directory.Name)\$($_.Name)"; Nombre = "$($_.Directory.Name)\$($_.Name)" } }
$faltan = @($pares | Where-Object { (Get-FileHash $_.Dll -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $_.Nueva).Hash })
if (-not $faltan) {
    $j = Read-Host 'Que has jugado?  1 = Mini Metro, 2 = otro juego, 3 = todavia nada'
    if ($j -eq '3') { exit }
    Di "######## DESPUES DE JUGAR, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm')), $j"
    Di "minutos: $(Read-Host 'Cuantos minutos has jugado mas o menos?')"
    Di "va: $(Read-Host 'Como va?  1 = bien todo el rato, 2 = a golpes desde el principio, 3 = se ralentiza con el tiempo, 4 = se cierra, 5 = se ve mal, 6 = se bloquea')"
    Remove-Item "$aqui\juego-*" -Force -ErrorAction SilentlyContinue; $n = 0
    Get-ChildItem 'C:\Users\*\AppData\LocalLow\*\*\Player*.log' -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $arranque | ForEach-Object { $n++; Copy-Item $_.FullName "$aqui\juego-$n-$($_.Name)" }
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000, 1002; StartTime = $arranque } -ErrorAction SilentlyContinue | Select-Object -First 20 | ForEach-Object { $m = $_.Message -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $($m.Substring(0, [Math]::Min(500, $m.Length)))" }
    foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log', 'T500Dsp.log') { Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 900 | Set-Content "$aqui\juego-$f" }
    Fin 'LISTO.' Green
}
Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
Di "DIRECT3D, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm'))"
while (Get-Process hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
$mal = 0
foreach ($p in $faltan) {
    $dll = $p.Dll
    Copy-Item $p.Nueva "$dll.nuevo" -Force -ErrorAction SilentlyContinue
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $p.Nueva).Hash) { Di "$($p.Nombre): NO SE HA COPIADO: $($Error[0])"; Fin 'No reinicies.' Red }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
    if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
    Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    $ok = (Get-FileHash $dll).Hash -eq (Get-FileHash $p.Nueva).Hash; if (-not $ok) { $mal++ }
    Di "$($p.Nombre): $(if ($ok) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
}
if ($mal) { Fin 'Alguna no se ha podido poner.' Red }
Write-Host ''; Write-Host 'PUESTAS.  Guarda tus cosas: hay que reiniciar.' -ForegroundColor Green
Write-Host 'Despues juega a Mini Metro 10 minutos o mas y abre OTRA VEZ este archivo.' -ForegroundColor Green
Read-Host 'Pulsa Intro para reiniciar' | Out-Null
shutdown /r /t 3
