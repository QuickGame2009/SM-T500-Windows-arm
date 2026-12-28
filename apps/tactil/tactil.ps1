# Pone el driver del tactil arreglado
$aqui = Split-Path -Parent $MyInvocation.MyCommand.Path; $sal = "$aqui\resultado.txt"; $d = "$aqui\HimaxSpiTouch"
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 }
function Estado { $x = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq 'HimaxSpiTouch' | Select-Object -First 1; if ($x) { "$((Get-PnpDeviceProperty -InstanceId $x.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($x.Status) $($x.Problem)" } else { 'no esta' } }
Remove-Item $sal -ErrorAction SilentlyContinue
Di "TACTIL, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"; Di "antes: $(Estado)"
Get-ChildItem "$d\*.cer" | ForEach-Object { certutil -f -addstore Root $_.FullName | Out-Null; certutil -f -addstore TrustedPublisher $_.FullName | Out-Null }
$r = pnputil /add-driver "$d\HimaxSpiTouch.inf" /install; $cod = $LASTEXITCODE; $r | Where-Object { $_.Trim() } | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 }; Di "codigo: $cod"
Start-Sleep 5; Di "despues: $(Estado)"
$q = ((Get-Content "$d\HimaxSpiTouch.inf" | Where-Object { $_ -match '^DriverVer' }) -split ',')[1].Trim()
if ($cod -eq 3010 -or (Estado) -notlike "$q OK*") { Write-Host 'Hace falta reiniciar para que quede puesto.' -ForegroundColor Yellow; $b = Read-Host 'Reiniciar ahora?  1 = si, 2 = luego'; Di "reiniciar: $b"; if ($b -eq '1') { shutdown /r /t 3 }; exit }
Write-Host 'Prueba con el dedo: abre una carpeta, el menu Inicio, y manten pulsado el escritorio.' -ForegroundColor Green
$b = Read-Host 'Como va?  1 = todo bien, 2 = sigue sin abrir, 3 = abre dos veces o va raro'; Di "tactil: $b"
Get-Content "$env:windir\HimaxSpiTouch.log" -ErrorAction SilentlyContinue | Select-Object -Last 80 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 }
Write-Host "Listo.  Mandame $sal" -ForegroundColor Green
