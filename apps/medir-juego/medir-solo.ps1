# medir-solo.ps1 - enciende el medidor de la DLL de OpenGL que ya esta puesta (drivers/mesa-t500: t500_mide.c) y apunta quien usa el procesador.  No cambia ni reinicia nada.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $t = 'C:\T500Traza'; $sal = "$aqui\resultado.txt"
Remove-Item "$aqui\resultado*" -Force -ErrorAction SilentlyContinue
function Di($x) { $l = '{0:HH:mm:ss} {1}' -f (Get-Date), $x; Write-Host $l; Add-Content $sal $l }
if (Get-Process hl -ErrorAction SilentlyContinue) { Write-Host 'Half-Life esta abierto: cierralo y pulsa Intro.' -ForegroundColor Yellow; Read-Host | Out-Null }
Di "T500GL de 32 bits: $((Get-FileHash "$env:windir\SysWOW64\T500GL.dll").Hash.Substring(0, 16))"
Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $t -Force | Out-Null
icacls $t /grant '*S-1-1-0:(OI)(CI)F' | Out-Null
Set-Content "$t\mide.txt" 'si'
try {
    Write-Host ''
    Write-Host 'AHORA: abre Half-Life y juega MINUTO Y MEDIO en una partida, no en el menu. Luego cierra el juego.' -ForegroundColor Green
    Write-Host 'Cada 10 segundos cambia de forma de dibujar: es normal que a ratos vaya mejor o peor.'
    Write-Host 'Esta ventana sigue sola cuando cierres el juego.'
    $fin = (Get-Date).AddMinutes(15); while (-not ($p = Get-Process hl -ErrorAction SilentlyContinue | Select-Object -First 1) -and (Get-Date) -lt $fin) { Start-Sleep 1 }
    if (-not $p) { Di 'no se ha abierto hl.exe' }
    while (Get-Process hl -ErrorAction SilentlyContinue) {
        $a = @{}; Get-Process | ForEach-Object { $a[$_.Id] = $_.CPU }; $r = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep 10; $s = $r.Elapsed.TotalSeconds
        $q = Get-Process | Where-Object { $a.ContainsKey($_.Id) -and $_.CPU } | ForEach-Object { [pscustomobject]@{ N = $_.Name; V = 100 * ($_.CPU - $a[$_.Id]) / $s } } | Sort-Object V -Descending
        Di ('procesador (100 = un nucleo, hay {0}): {1}; total {2:N0}' -f [Environment]::ProcessorCount, (($q | Select-Object -First 6 | ForEach-Object { '{0} {1:N0}' -f $_.N, $_.V }) -join ', '), ($q | Measure-Object V -Sum).Sum)
    }
    Start-Sleep 2
    $m = @(Get-ChildItem "$t\mide-*.txt"); Di "medidos: $($m.Count)"
    foreach ($f in $m) { Di "$($f.Name): $($f.Length) bytes"; Get-Content $f.FullName | Where-Object { $_ -match '^====' } | ForEach-Object { Di "  $_" }; Copy-Item $f.FullName "$aqui\resultado-$($f.Name)" }
} finally { Remove-Item $t -Recurse -Force -ErrorAction SilentlyContinue }
Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue | Select-Object -Last 40 | ForEach-Object { Add-Content $sal "  $_" }
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-ChildItem "$aqui\resultado*.txt" | ForEach-Object FullName)
Write-Host 'LISTO. Mandame resultado.zip.' -ForegroundColor Green
