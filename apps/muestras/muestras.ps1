# De donde salen las rayas con 4 muestras (antialiasing): imagenes sueltas y pantalla completa, por los dos caminos de la GPU.  No instala nada.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $reg = "$env:windir\T500Completa.log"; $mira = 'C:\T500Mira'; $lista = "$mira\gpu.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\resultado.*", "$aqui\*.raw" -ErrorAction SilentlyContinue
New-Item $mira -ItemType Directory -Force | Out-Null
$antes = @(Get-Content $reg -ErrorAction SilentlyContinue).Count
Di "MUESTRAS, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida hace $([int]((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalMinutes) min, DLL $((Get-FileHash "$env:windir\SysWOW64\T500D3D.dll").Hash.Substring(0, 12))"
function Corre($o, $s, $seg) {
    $p = Start-Process "$aqui\T500Nueve-x86.exe" $o -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardError "$aqui\e.txt"; $null = $p.Handle
    $bien = $p.WaitForExit($seg * 1000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
    Di "==== $s, $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })"; Get-Content "$aqui\e.txt" | ForEach-Object { Di $_ }
}
foreach ($k in 'gmem', 'sysmem') { Set-Content $lista $k -Encoding ASCII; Corre "/grande /sal $k" "imagenes sueltas, $k" 60 }
foreach ($k in 'gmem', 'sysmem') {
    Set-Content $lista $k -Encoding ASCII; Write-Host ''; Write-Host "Pantalla completa, 12 segundos.  HAZLE UNA FOTO.  Empieza en 5 s..." -ForegroundColor Cyan; Start-Sleep 5
    Corre '/muestras' "pantalla completa, $k" 40
    Di "respuesta ${k}: $(Read-Host 'Como se ha visto? 1 = triangulo y cubo en la esquina, bien; 2 = rayas; 3 = todo negro')"
}
Remove-Item $lista, "$aqui\e.txt" -Force -ErrorAction SilentlyContinue
@(Get-Content $reg -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Select-Object -Last 700) | Set-Content "$aqui\registro.txt"
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path $sal, "$aqui\registro.txt", "$aqui\*.raw"
Write-Host ''; Write-Host 'LISTO.  Mandame resultado.zip y las dos fotos.' -ForegroundColor Green
