# Que las ventanas no se queden atras del dedo.  Primer doble clic: pone el tactil, T500Ventanas y la DLL, y reinicia.  Segundo: prueba.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $dib = "$env:windir\T500Completa.log"; $mira = 'C:\T500Mira'; $marca = "$env:windir\T500Gpu\instalado-dedo.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status)" } else { 'no esta' } }
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss'); $este = (Get-FileHash "$aqui\HimaxSpiTouch\HimaxSpiTouch.sys").Hash.Substring(0, 12)
$m = @(Get-Content $marca -ErrorAction SilentlyContinue)
if ($m.Count -lt 2 -or $m[0] -ne $este) {
    Set-Content -Path $sal -Value "Instalar, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
    Di '==== caidas del escritorio y la GPU, hoy'
    Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = (Get-Date).AddHours(-4); Level = 1, 2, 3 } -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'dwm|T500|Display' -or $_.ProviderName -match 'Display|Dwm|Desktop Window' } | Select-Object -First 15 | ForEach-Object { Di ('  {0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, ($_.Message -replace '\s+', ' ').Substring(0, [Math]::Min(500, ($_.Message -replace '\s+', ' ').Length))) }
    Di '==== T500Completa.log'; Get-Content $dib -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'fluidez|imagen de Windows|fuera la memoria' } | Select-Object -Last 60 | ForEach-Object { Di "  $_" }
    Di "T500Ventanas al empezar: $((Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run').T500Ventanas); bloqueado: $([bool](Get-Item "$env:windir\T500Gpu\T500Ventanas.exe" -Stream Zone.Identifier -ErrorAction SilentlyContinue))"
    foreach ($f in Get-ChildItem "$aqui\System32\*.dll") {
        $dll = "$env:windir\System32\$($f.Name)"
        if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
        if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
        Copy-Item $f.FullName $dll -Force
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { Di "No puedo copiar $($f.Name): reinicia y prueba otra vez."; exit 1 }
    }
    $exe = "$env:windir\T500Gpu\T500Ventanas.exe"
    if (Test-Path $exe) { & $exe /fuera; Start-Sleep 1 }
    Copy-Item "$aqui\T500Ventanas.exe" $exe -Force; Unblock-File $exe
    Set-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run' T500Ventanas "`"$exe`""
    Di "tactil: $(Puesto 'HimaxSpiTouch')"
    foreach ($c in Get-ChildItem "$aqui\HimaxSpiTouch\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    $r = pnputil /add-driver "$aqui\HimaxSpiTouch\HimaxSpiTouch.inf" /install; $cod = $LASTEXITCODE; $r | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
    if ($cod -notin 0, 259, 3010, 1641) { Di "  FALLO $cod. No reinicies: mandame resultado.txt"; exit 1 }
    if ("$r" -match '(oem\d+\.inf)') { Set-Content "$env:windir\T500Gpu\tactil-nuevo.txt" $Matches[1] -Encoding ASCII }
    Set-Content $marca $este, $arranque -Encoding ASCII
    Write-Host ''; Write-Host 'PUESTO. Ahora hay que reiniciar. Despues, abre OTRA VEZ este mismo archivo.' -ForegroundColor Green
    Write-Host 'Guarda lo que tengas abierto y pulsa Intro para reiniciar.'; Read-Host | Out-Null; shutdown /r /t 3; exit
}
if ($m[1] -eq $arranque) { Write-Host 'Falta reiniciar. Pulsa Intro para reiniciar.' -ForegroundColor Yellow; Read-Host | Out-Null; shutdown /r /t 3; exit }
Remove-Item "$aqui\foto*.jpg", "$aqui\resultado.zip", "$aqui\traza-*", $mira -Recurse -Force -ErrorAction SilentlyContinue
Add-Content -Path $sal -Value "`r`nPrueba, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Di "tactil: $(Puesto 'HimaxSpiTouch'); T500Ventanas: $(@(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count)"
if (-not (Get-Process T500Ventanas -ErrorAction SilentlyContinue)) { explorer.exe "$env:windir\T500Gpu\T500Ventanas.exe"; Start-Sleep 4; Di "T500Ventanas no se habia abierto solo; ahora: $(@(Get-Process T500Ventanas -ErrorAction SilentlyContinue).Count)" }
Write-Host 'No toques la pantalla: las ventanas se mueven solas (unos 2 minutos).' -ForegroundColor Yellow
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
$script:normal = $true
$script:mueve = '/arrastra "Edge y Venus" 10 dedo esquina'; Prueba '1. tamano, dedo, todos los toques' 'vp9.webm' @()
$script:mueve = '/arrastra "Edge y Venus" 10 dedo turno esquina'; Prueba '2. tamano, dedo, de uno en uno' 'vp9.webm' @()
$desde = Get-Date
# ahora, a mano: es el tactil de verdad
$t = "$env:LOCALAPPDATA\T500Ventanas.txt"; Di '==== T500Ventanas.txt, hasta ahora'; Get-Content $t -ErrorAction SilentlyContinue | Select-Object -Last 8 | ForEach-Object { Di "  $_" }; Remove-Item $t -ErrorAction SilentlyContinue
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
$pag = ([Uri]"$aqui\prueba.html").AbsoluteUri
Start-Process $edge -ArgumentList "--user-data-dir=`"$perfil`"", '--no-first-run', '--no-default-browser-check', '--autoplay-policy=no-user-gesture-required', "`"$pag#vp9.webm`""
Write-Host ''; Write-Host 'AHORA TU, con el dedo: en la ventana de Edge que se ha abierto, cambia el tamano por una esquina (5 o 6 veces).' -ForegroundColor Green
Read-Host 'Cuando acabes, vuelve aqui y pulsa Intro' | Out-Null
$r = Read-Host 'Como va ahora con el dedo? 1 = bien, 2 = mejor pero no del todo, 3 = igual, 4 = peor'; Di "a mano: $r"
Di '==== T500Ventanas.txt'; Get-Content $t -ErrorAction SilentlyContinue | Select-Object -Last 40 | ForEach-Object { Di "  $_" }
Cierra; Remove-Item $perfil, $mira -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg", "$aqui\traza-*" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
