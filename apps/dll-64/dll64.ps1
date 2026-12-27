# Direct3D de 64 bits (ARM64 y x64) con las mejoras.  1: las pone y reinicia.  2: las prueba.  Si en 10 minutos no se confirma, al encender se vuelve solo a las de antes.
param([switch]$Volver)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $sis = "$env:windir\System32"; $g = "$env:windir\T500Gpu"; $marca = "$g\instalado-dll64.txt"; $tarea = 'T500 volver a las DLL de antes'
$cuales = 'T500D3D_arm64.dll', 'T500D3D_x64.dll'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Hash($f) { (Get-FileHash $f -ErrorAction SilentlyContinue).Hash }
function Pon($de, $n) {
    $dll = "$sis\$n"; $h = Hash $de; if ((Hash $dll) -eq $h) { return $true }
    Copy-Item $de "$dll.nuevo" -Force -ErrorAction SilentlyContinue; if ((Hash "$dll.nuevo") -ne $h) { return $false }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v -ErrorAction SilentlyContinue; Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    (Hash $dll) -eq $h
}
if ($Volver) {
    $bien = $true; foreach ($n in $cuales) { if (Test-Path "$g\antes\$n") { $bien = (Pon "$g\antes\$n" $n) -and $bien } else { $bien = $false } }
    Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue; Remove-Item $marca -Force -ErrorAction SilentlyContinue
    if ($bien) { Write-Host 'Vuelven a estar las de antes.  Reinicia la tablet.' -ForegroundColor Green } else { Write-Host 'No se han podido poner las de antes.  Dimelo.' -ForegroundColor Red }; exit
}
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = (Hash "$aqui\System32\T500D3D_arm64.dll").Substring(0, 16)
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -ge 2 -and $m[0] -eq $este -and $m[1] -eq $arranque) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Remove-Item "$aqui\resultado.*", "$aqui\prueba-*" -Force -ErrorAction SilentlyContinue
    Di "DLL DE 64 BITS, $(Get-Date -Format 'yyyy-MM-dd HH:mm'): INSTALAR"
    while (Get-Process hl2, limbo, hl, steam, MiniMetro -ErrorAction SilentlyContinue) { Write-Host 'Cierra los juegos y Steam del todo (icono junto al reloj, Salir) y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
    New-Item "$g\antes" -ItemType Directory -Force | Out-Null
    foreach ($n in $cuales) { Copy-Item "$sis\$n" "$g\antes\$n" -Force; if ((Hash "$sis\$n") -ne (Hash "$g\antes\$n")) { Di "NO SE PUEDE GUARDAR $n"; Write-Host 'No he cambiado nada.  Mandame resultado.txt.' -ForegroundColor Red; exit } }
    # lo de volver atras, sin contar con esta carpeta ni con la pantalla
    $vuelve = @'
Start-Sleep 600
if (Test-Path "$env:windir\T500Gpu\dll64-bien.txt") { exit }
foreach ($n in 'T500D3D_arm64.dll', 'T500D3D_x64.dll') {
    $dll = "$env:windir\System32\$n"; Copy-Item "$env:windir\T500Gpu\antes\$n" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo").Hash -ne (Get-FileHash "$env:windir\T500Gpu\antes\$n").Hash) { continue }
    $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v; Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
Remove-Item "$env:windir\T500Gpu\instalado-dll64.txt" -Force
Set-Content "$env:windir\T500Gpu\dll64-vuelto.txt" (Get-Date)
Unregister-ScheduledTask 'T500 volver a las DLL de antes' -Confirm:$false
shutdown /r /t 5
'@
    Set-Content "$g\volver-dll64.ps1" $vuelve -Encoding UTF8; Remove-Item "$g\dll64-bien.txt", "$g\dll64-vuelto.txt" -Force -ErrorAction SilentlyContinue
    $a = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$g\volver-dll64.ps1`""
    $s = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit (New-TimeSpan -Minutes 30)
    Register-ScheduledTask $tarea -Action $a -Trigger (New-ScheduledTaskTrigger -AtStartup) -Settings $s -User 'SYSTEM' -RunLevel Highest -Force | Out-Null
    if (-not (Get-ScheduledTask $tarea -ErrorAction SilentlyContinue)) { Di 'NO SE HA PODIDO PREPARAR LA VUELTA ATRAS'; Write-Host 'No he cambiado nada.  Mandame resultado.txt.' -ForegroundColor Red; exit }
    $bien = $true; foreach ($n in $cuales) { $r = Pon "$aqui\System32\$n" $n; $bien = $bien -and $r; Di "$n`: $(if ($r) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })" }
    if (-not $bien) { foreach ($n in $cuales) { Pon "$g\antes\$n" $n | Out-Null }; Unregister-ScheduledTask $tarea -Confirm:$false; Di 'No se han podido poner: todo como estaba'; Write-Host 'No reinicies y mandame resultado.txt.' -ForegroundColor Red; exit }
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTAS.  Guarda tus cosas: hay que reiniciar.  Despues abre OTRA VEZ este archivo ANTES DE 10 MINUTOS.' -ForegroundColor Green
    Write-Host 'Si al encender la pantalla se queda negra o rara, no toques nada: a los 10 minutos vuelve sola a lo de antes y reinicia.' -ForegroundColor Yellow
    Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}
Set-Content "$g\dll64-bien.txt" 'si'; Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue       # se ve la pantalla: ya no hace falta volver solo
Di "######## PRUEBA, $(Get-Date -Format 'HH:mm')"; foreach ($n in $cuales) { Di "$n`: $(if ((Hash "$sis\$n") -eq (Hash "$aqui\System32\$n")) { 'la nueva' } else { 'OTRA' })" }
Write-Host 'Prueba de un minuto: se abriran varias ventanas pequenas.  No toques nada.' -ForegroundColor Yellow
foreach ($a in 'arm64', 'x64') {
    Di "---- Direct3D 9, $a"; $p = Start-Process "$aqui\T500Nueve-$a.exe" -ArgumentList "/sal prueba-$a /compara microsoft.raw" -WorkingDirectory $aqui -PassThru; $null = $p.Handle
    if (-not $p.WaitForExit(60000)) { $p.Kill(); Di 'NO ACABA' }; Get-Content "$aqui\prueba-$a.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    Di "---- Direct3D 11, $a"; $p = Start-Process "$aqui\$a\T500CuboD3D.exe" -ArgumentList "/tarjeta /prueba prueba-11-$a.txt" -WorkingDirectory $aqui -PassThru; $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); Di 'NO ACABA' }; Get-Content "$aqui\prueba-11-$a.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
}
Remove-Item "$aqui\prueba-*" -Force -ErrorAction SilentlyContinue
Write-Host ''; Write-Host 'Ahora usa el escritorio un par de minutos: mueve ventanas, abre Edge, el menu Inicio y un video.' -ForegroundColor Green
$r = Read-Host 'Como va?  1 = igual o mejor, 2 = mas lento, 3 = se ve algo mal, 4 = se cierra algo'; Di "escritorio: $r"
@(Get-Content "$env:windir\T500Completa.log" -Tail 4000 | Where-Object { $_ -match 'fluidez|sin memoria|no se puede|NO SE' } | Select-Object -Last 40) | Add-Content $sal -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
Write-Host ''; Write-Host 'LISTO, se quedan puestas.  Mandame resultado.txt.  (VOLVER-ATRAS.cmd pone las de antes.)' -ForegroundColor Green
