# Direct3D 11_0 en la Adreno, con la DLL de esta carpeta: no instala ni cambia nada.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; Set-Location $aqui; $sal = "$aqui\resultado.txt"
Remove-Item resultado.txt, resultado.zip, *.err, r-*.txt, *.bmp, *.png -ErrorAction SilentlyContinue
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 }
Di "Direct3D 11_0, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
if ((Get-Service T500Gpu -ErrorAction SilentlyContinue).Status -ne 'Running') { Di 'T500Gpu no esta en marcha.'; Read-Host 'Pulsa Intro'; exit 1 }
$n0 = @(Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue).Count; $env:T500_DICE = '1'
$pruebas = @(@('calculo', 2, '/calculo'), @('teselado', 2, '/teselado'), @('escenas-11', 2, '/compara'), @('escenas-10', 1, '/compara'))
$i = 0
foreach ($p in $pruebas) {
    $i++; Write-Host "Prueba $i de $($pruebas.Count): $($p[0])..." -ForegroundColor Cyan; $env:T500_DDI11 = "$($p[1])"
    $t = [Diagnostics.Stopwatch]::StartNew()
    $q = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "$($p[2]) 3 /prueba r-$($p[0]).txt" -WorkingDirectory $aqui -PassThru -RedirectStandardError "$aqui\$($p[0]).err"; $null = $q.Handle
    $bien = $q.WaitForExit(150000); if (-not $bien) { $q.Kill(); Start-Sleep 2 }
    Di "---- $($p[0]): $(if ($bien) { "salida $($q.ExitCode)" } else { 'NO ACABA' }), $([int]$t.Elapsed.TotalSeconds) s"
    Get-Content "$aqui\r-$($p[0]).txt" -ErrorAction SilentlyContinue | ForEach-Object { Di $_ }
    Add-Type -AssemblyName System.Drawing
    foreach ($b in Get-ChildItem "$aqui\r-*.bmp" -ErrorAction SilentlyContinue) { $g = [Drawing.Image]::FromFile($b.FullName); $g.Save("$aqui\$($p[0]).png", [Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); Remove-Item $b.FullName }
}
Add-Content $sal '---- T500Gpu.log'; Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue | Select-Object -Skip $n0 | Select-Object -Last 60 | Add-Content $sal -Encoding UTF8
Compress-Archive -Force -Path (Get-ChildItem resultado.txt, *.err, *.png).FullName -DestinationPath resultado.zip
Write-Host ''; Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green; Read-Host 'Pulsa Intro para cerrar'
