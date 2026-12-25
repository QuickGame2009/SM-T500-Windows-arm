$aqui = $PSScriptRoot; $dib = "$aqui\nada.log"; function Di($t) { Write-Host $t }; Copy-Item cubo-arm.exe T500CuboD3D.exe
# quien tarda al cambiar de tamano una ventana normal: el programa, el escritorio (dwm), la GPU o el procesador
function Mide($que, $titulo, $modo, $nombre) {
    Di ''; Di "==== $que, $(if ($modo) { 'dedo' } else { 'raton' })"; $n0 = @(Get-Content $dib -ErrorAction SilentlyContinue).Count; $c0 = @{}; Get-Process | ForEach-Object { $c0[$_.Id] = $_.CPU }
    $t = Get-Date; $p = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "/arrastra `"$titulo`" 6 $modo esquina" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt"; if (-not $p.WaitForExit(30000)) { $p.Kill() }; $s = ((Get-Date) - $t).TotalSeconds
    Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    Get-Process | Where-Object { $_.Id -ne $p.Id -and $_.CPU -and $c0.ContainsKey($_.Id) -and $_.CPU - $c0[$_.Id] -gt .3 } | Sort-Object { $c0[$_.Id] - $_.CPU } | Select-Object -First 6 | ForEach-Object { Di ('  procesador: {0} {1:N0} % de un nucleo' -f $_.Name, (100 * ($_.CPU - $c0[$_.Id]) / $s)) }
    Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $n0 | Where-Object { $_ -match 'fluidez' } | Select-Object -Last 5 | ForEach-Object { Di "  $_" }
}
$libro = "$aqui\medir-t500.txt"; Set-Content $libro ((1..400 | ForEach-Object { "linea $_ de una prueba" }) -join "`r`n"); New-Item -ItemType Directory "$aqui\carpeta-t500" -Force | Out-Null; 1..60 | ForEach-Object { Set-Content "$aqui\carpeta-t500\archivo $_.txt" 'x' }
Write-Host 'Primero mido solo, 1 minuto. No toques la pantalla ni el raton.' -ForegroundColor Yellow
Di "transparencia: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').EnableTransparency)"; Start-Process notepad "`"$libro`""; Start-Process explorer "`"$aqui\carpeta-t500`""; Start-Sleep 6
foreach ($q in 'medir-t500', 'carpeta-t500') { foreach ($d in 'dedo', '') { Mide $q $q $d } }
