# LIMBO mas rapido: cambia la DLL de 32 bits (sin reiniciar), mide la GPU con y sin las cuentas en 16 bits, mira que los colores salgan bien y apunta a cuanto va el juego.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $juego = 'limbo'; $reg = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue
Remove-Item "$env:windir\T500Gpu\captura.txt", 'C:\T500Mira\gpu.txt' -Force -ErrorAction SilentlyContinue
while (Get-Process $juego -ErrorAction SilentlyContinue) { Write-Host 'Cierra LIMBO y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
Di "LIMBO RAPIDO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
$dll = "$env:windir\SysWOW64\T500D3D.dll"; $h = (Get-FileHash "$aqui\SysWOW64\T500D3D.dll").Hash
if ((Get-FileHash $dll).Hash -ne $h) {
    Copy-Item "$aqui\SysWOW64\T500D3D.dll" "$dll.nuevo" -Force
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Write-Host 'No se ha podido copiar la DLL.  Dimelo.' -ForegroundColor Red; exit }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"; Move-Item $dll $v
    Move-Item "$dll.nuevo" $dll -Force; if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
}
Di "DLL de 32 bits: $(if ((Get-FileHash $dll).Hash -eq $h) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"
foreach ($m in '0', '1') {
    $env:T500_MEDIA = $m
    foreach ($q in @('T500Mide9-x86.exe', ''), @('T500Nueve-x86.exe', "/sal nueve$m")) {
        Write-Host "Midiendo ($($q[0]), 16 bits: $m)..."
        $a = @{ FilePath = "$aqui\$($q[0])"; WorkingDirectory = $aqui; PassThru = $true; NoNewWindow = $true; RedirectStandardOutput = "$aqui\s.txt"; RedirectStandardError = "$aqui\e.txt" }; if ($q[1]) { $a.ArgumentList = $q[1] }
        $p = Start-Process @a; $null = $p.Handle; $bien = $p.WaitForExit(90000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
        Add-Content $sal (@("==== $($q[0]), 16 bits: $m, $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })") + @(Get-Content "$aqui\s.txt") + @(Get-Content "$aqui\e.txt" | Select-Object -First 200)) -Encoding UTF8
    }
}
Di "16 bits activos: $(if (Select-String -Path $sal -Pattern '^16 bits: .* [1-9]\d* cuentas' -Quiet) { 'si' } else { 'NO' })"
$env:T500_MEDIA = $null; Remove-Item "$aqui\s.txt", "$aqui\e.txt" -Force -ErrorAction SilentlyContinue
try { $x = [IO.File]::ReadAllBytes("$aqui\nueve0.raw"); $y = [IO.File]::ReadAllBytes("$aqui\nueve1.raw"); $n = 320 * 240 * 4
    for ($i = 0; ($i + 1) * $n -le [Math]::Min($x.Length, $y.Length); $i++) { $d = 0; $mx = 0; for ($k = $i * $n; $k -lt ($i + 1) * $n; $k += 7) { $z = [Math]::Abs([int]$x[$k] - $y[$k]); if ($z -gt 2) { $d++ }; if ($z -gt $mx) { $mx = $z } }; Di "escena ${i}: $d de 43886 distintos, como mucho $mx" }
} catch { Di "comparar: $($_.Exception.Message)" }
Write-Host ''; Write-Host 'Ahora abre LIMBO y juega un par de minutos, a poder ser en el mismo sitio que antes.  Fijate en si los colores se ven bien.  Al terminar, cierralo.' -ForegroundColor Green
$t0 = Get-Date; while (-not (Get-Process $juego -ErrorAction SilentlyContinue)) { Start-Sleep 1; if (((Get-Date) - $t0).TotalMinutes -gt 15) { break } }
$t0 = Get-Date; while (Get-Process $juego -ErrorAction SilentlyContinue) { Start-Sleep 1 }
Di "LIMBO abierto $([int]((Get-Date) - $t0).TotalSeconds) s"
@(Get-Content $reg -Tail 6000 -ErrorAction SilentlyContinue | Where-Object { $_ -match 'limbo|fluidez' } | Select-Object -Last 120) | Add-Content $sal -Encoding UTF8
@(Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue | ForEach-Object { "CIERRE: $($_.Message -replace '\s+', ' ')" }) | Add-Content $sal -Encoding UTF8
$r = Read-Host 'LIMBO: 1 = mas rapido y se ve bien, 2 = igual de lento, 3 = se ve mal, 4 = no abre.  Escribe el numero'
Di "respuesta: $r"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
