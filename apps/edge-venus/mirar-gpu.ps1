# En que se va la GPU al mover ventanas y cambiarlas de tamano.  Primer doble clic: pone la DLL y reinicia.  Segundo: mide.  Las opciones se cambian en vivo con C:\T500Mira\gpu.txt.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $dib = "$env:windir\T500Completa.log"; $mira = 'C:\T500Mira'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$cambia = $false
foreach ($d in 'System32', 'SysWOW64') {
    foreach ($f in Get-ChildItem "$aqui\$d\*.dll" -ErrorAction SilentlyContinue | Sort-Object { $_.Name -notmatch '_' }, Name) {
        $dll = "$env:windir\$d\$($f.Name)"
        if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
        if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
        Copy-Item $f.FullName $dll -Force; $cambia = $true
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { "No puedo copiar $($f.Name): reinicia y prueba otra vez."; exit 1 }
    }
}
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $marca = "$env:windir\T500Gpu\instalado-mirar.txt"
if ($cambia) { Set-Content $marca $arranque -Encoding ASCII }
if ((Get-Content $marca -ErrorAction SilentlyContinue) -eq $arranque) {
    Write-Host 'PUESTO. Ahora hay que reiniciar. Despues, abre OTRA VEZ este mismo archivo.' -ForegroundColor Green
    Write-Host 'Guarda lo que tengas abierto y pulsa Intro para reiniciar.'; Read-Host | Out-Null; shutdown /r /t 3; exit
}
Write-Host 'No toques la pantalla: las ventanas se mueven solas (unos 4 minutos).' -ForegroundColor Yellow
Remove-Item "$aqui\foto*.jpg", "$aqui\resultado.zip", $mira -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory $mira -Force | Out-Null; icacls $mira /grant '*S-1-1-0:(OI)(CI)F' | Out-Null
Set-Content -Path $sal -Value "Mirar la GPU, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Di "transparencia: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').EnableTransparency)"
function Modo($o) { Set-Content "$mira\gpu.txt" $o -Encoding ASCII; Start-Sleep 1 }
function Fluidez($antes) { Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez|sin memoria' } | ForEach-Object { Di "  $_" } }
function Vez($que, $o, $seg, $traza) {
    Di ''; Di "==== $que"; $antes = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
    $p = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "/arrastra $o" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt"
    if ($traza) { Start-Sleep 6; Set-Content "$mira\gpu.txt" 'traza' -Encoding ASCII; Start-Sleep -Milliseconds 1200; Set-Content "$mira\gpu.txt" 'normal' -Encoding ASCII }
    [void]$p.WaitForExit(40000); Start-Sleep 1
    Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }; Fluidez $antes
}
function Guarda($n) { Start-Sleep 1; foreach ($f in Get-ChildItem "$mira\*-tandas.txt", "$mira\*-dibujos.txt" -ErrorAction SilentlyContinue) { Copy-Item $f.FullName "$aqui\traza-$n-$($f.Name)" -ErrorAction SilentlyContinue } }
Remove-Item "$aqui\traza-*" -ErrorAction SilentlyContinue
Start-Process notepad; Start-Sleep 4; $b = '"Bloc de notas"'
foreach ($o in 'normal', 'sysmem', 'gmem', 'nobin', 'noblit') { Modo $o; Vez "Bloc de notas, dedo, $o" "$b 11 dedo" 11 $false }
Modo 'normal'; Vez 'Bloc de notas, dedo, con traza' "$b 11 dedo" 11 $true; Guarda 'dedo'
Vez 'Bloc de notas, raton, con traza' "$b 11 raton" 11 $true; Guarda 'raton'
Get-Process notepad -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt (Get-Date).AddSeconds(-240) } | Stop-Process -Force -ErrorAction SilentlyContinue
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
$script:normal = $true
foreach ($x in @('Edge con VP9, cambiar de tamano, raton', 'raton esquina'), @('Edge con VP9, cambiar de tamano, dedo', 'dedo esquina'), @('Edge con VP9, mover, dedo', 'dedo')) {
    $script:mueve = "/arrastra `"Edge y Venus`" 10 $($x[1])"; $antes = @(Get-Content $dib).Count; $Error.Clear()
    Prueba $x[0] 'vp9.webm' @()
    Fluidez $antes; $Error | Select-Object -First 5 | ForEach-Object { Di "  fallo del guion: $_ $($_.InvocationInfo.PositionMessage -replace '\s+', ' ')" }
}
Remove-Item $perfil, $mira -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg", "$aqui\traza-*" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
