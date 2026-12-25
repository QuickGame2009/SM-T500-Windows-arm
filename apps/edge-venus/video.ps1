# Dos pasos con el mismo doble clic: 1) pone los drivers y las DLL y reinicia; 2) despues de reiniciar, prueba el video (H.264, HEVC y VP9; solo, dos a la vez, en Edge y moviendo ventanas).
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $marca = "$env:windir\T500Gpu\instalado.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
$todos = 'T500Rpm', 'T500Gpu', 'T500Venus'
function Trae($d) { [regex]::Match((Get-Content "$aqui\$d\$d.inf" -Raw), 'DriverVer\s*=\s*[\d/]+\s*,\s*([\d.]+)').Groups[1].Value }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = ($todos | ForEach-Object { (Get-FileHash "$aqui\$_\$_.sys").Hash.Substring(0, 12) }) -join ' '
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Set-Content -Path $sal -Value "Instalar, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
    New-Item -ItemType Directory "$env:windir\T500Gpu" -Force | Out-Null
    foreach ($d in 'System32', 'SysWOW64') {
        foreach ($f in Get-ChildItem "$aqui\$d\*.dll" -ErrorAction SilentlyContinue | Sort-Object { $_.Name -notmatch '_' }, Name) {
            $dll = "$env:windir\$d\$($f.Name)"
            if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
            if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
            Copy-Item $f.FullName $dll -Force
            if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { Di "No puedo copiar $d\$($f.Name): reinicia y prueba otra vez."; exit 1 }
        }
    }
    Di 'DLL nuevas puestas'
    foreach ($d in $todos) {
        Di "$d ($(Puesto $d) -> $(Trae $d))"
        foreach ($c in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
        pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
        if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE. No reinicies: mandame resultado.txt"; exit 1 }
    }
    Remove-Item "$env:windir\T500Gpu\once.txt" -ErrorAction SilentlyContinue      # ya no hace falta lista
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO. Ahora hay que reiniciar. Despues, abre OTRA VEZ este mismo archivo para la prueba.' -ForegroundColor Green
    Write-Host 'Guarda lo que tengas abierto y pulsa Intro para reiniciar.'; Read-Host | Out-Null
    shutdown /r /t 3; exit
}
if ($m[1] -eq $arranque) { Write-Host 'Falta reiniciar. Guarda lo que tengas abierto y pulsa Intro para reiniciar.' -ForegroundColor Yellow; Read-Host | Out-Null; shutdown /r /t 3; exit }

Remove-Item "$aqui\foto*.jpg", "$aqui\registro*.txt", "$aqui\tarjeta*.json", "$aqui\gpu*.txt", "$aqui\resultado.zip" -ErrorAction SilentlyContinue
Add-Content -Path $sal -Value "`r`nPrueba, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
foreach ($d in $todos) { Di "$d $(Puesto $d) (aqui $(Trae $d))" }
Di "lista de programas: $(Test-Path "$env:windir\T500Gpu\once.txt")"
Di '==== T500Gpu.log'; Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'RAM|error|mal|no ' } | Select-Object -First 15 | ForEach-Object { Di "  $_" }
function Lee1($n, $max) { Get-Content "$aqui\$n.sal.txt", "$aqui\$n.err.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'FormatTranslate|GUIDs|^\[.*\{|GetCaps' } | Select-Object -First $max | ForEach-Object { Di "  $_" } }
function Abre1($exe, $o, $n) { $p = Start-Process "$aqui\$exe" -ArgumentList $o -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\$n.sal.txt" -RedirectStandardError "$aqui\$n.err.txt"; $null = $p.Handle; $p }
function Espera1($p, $seg) { if (-not $p.WaitForExit($seg * 1000)) { $p.Kill(); Di 'NO ACABA' } else { Di ('salida {0:X8}, procesador {1:N1} s' -f $p.ExitCode, $p.TotalProcessorTime.TotalSeconds) } }
function Lanza($que, $exe, $o, $n, $seg, $max) { Di ''; Di "==== $que"; Espera1 (Abre1 $exe $o $n) $seg; Lee1 $n $max }
Lanza 'mover una ventana, sin video' 'T500CuboD3D.exe' '/mueve 8' 'gpu0' 30 5
Lanza 'H.264, comparado con el procesador' 'T500Dxva.exe' 'h.mp4 /adreno' 'gpu1' 60 12
Lanza 'HEVC, comparado con el procesador' 'T500Dxva.exe' 'x.mp4 /adreno' 'gpu2' 60 12
Lanza 'HEVC 1080p' 'T500Dxva.exe' 'hevc.mp4 /adreno /n 150' 'gpu3' 90 12
Di ''; Di '==== H.264, HEVC y VP9 a la vez'
$p = @((Abre1 'T500Dxva.exe' 'h.mp4 /adreno' 'gpu4'), (Abre1 'T500Dxva.exe' 'x.mp4 /adreno' 'gpu5'), (Abre1 'T500Dxva.exe' 'v.webm /adreno' 'gpu6')); $p | ForEach-Object { Espera1 $_ 90 }; 4..6 | ForEach-Object { Lee1 "gpu$_" 8 }
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $edge) { Di 'No encuentro Edge.' } else {
    Di "Edge $((Get-Item $edge).VersionInfo.ProductVersion)"
    icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
    $dib = 'T500Completa.log', 'T500Dibujo.log' | ForEach-Object { "$env:windir\$_" } | Where-Object { Test-Path $_ } | Sort-Object { (Get-Item $_).LastWriteTime } | Select-Object -Last 1; $antes = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
    Prueba '1. H.264' 'h264.mp4' @()
    Prueba '2. HEVC' 'hevc.mp4' @()
    $script:mueve = '/mueve 10'
    Prueba '3. VP9, moviendo una ventana encima' 'vp9.webm' @()
    Di ''; Di "==== $dib"; Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -notmatch 'imagen \d|CreateResource|unsupported format|^.{8} .{0,30}(memoria de|memoria est)' } | Select-Object -First 150 | ForEach-Object { Di "  $_" }
}
Di ''; Di '==== T500Venus.log'; Get-Content "$env:SystemRoot\T500Venus.log" -Tail 80 -ErrorAction SilentlyContinue | ForEach-Object { Di $_ }
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ''; Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg", "$aqui\registro*.txt", "$aqui\tarjeta*.json" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
