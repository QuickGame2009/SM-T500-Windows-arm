# Sensor de luz y brillo automatico: pone T500Rpm (su alimentacion) y T500Dsp, reinicia, mira que gasta procesador recien encendida y prueba el sensor.
param([switch]$Sigue)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'; $log = "$env:windir\T500Dsp.log"; $tarea = 'T500Luz-terminar'; $marca = 'HKLM:\SOFTWARE\T500'; $etl = "$aqui\perfil.etl"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Aparato($s) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $s | Select-Object -First 1 }
function Version($s) { $v = Aparato $s; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status) $($v.Problem)" } else { 'no esta' } }
function Pon($n, $v) { Set-ItemProperty $par $n $v -Type DWord -ErrorAction SilentlyContinue }
function Dame($n) { (Get-ItemProperty $par -ErrorAction SilentlyContinue).$n }
function Gasto { $g = @{}; foreach ($p in Get-Process) { try { $g[$p.Id] = @($p.ProcessName, $p.TotalProcessorTime.TotalMilliseconds) } catch { } }; return $g }
function Acaba($t, $c) {
  Pon Medir 0; Di '######## estado'
  Di "  parametros: $((Get-ItemProperty $par | Select-Object * -ExcludeProperty PS* | Out-String) -replace '\s+', ' ')"
  Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -match 'HID_DEVICE_SYSTEM_VHF|VID_0C62' -or $_.Class -eq 'Sensor' -or $_.Service -in 'T500Dsp', 'T500Audio', 'T500Rpm' } | ForEach-Object { Di "  $($_.Status) $($_.Problem) $($_.Class) $($_.FriendlyName) [$($_.InstanceId)] $($_.Service)" }
  foreach ($f in 'T500Dsp.log', 'T500Rpm.log') { Di "######## $f"; Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 260 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
  Write-Host ''; Write-Host $t -ForegroundColor $c; Add-Content $sal $t -Encoding UTF8
  Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-Item $sal, $etl -ErrorAction SilentlyContinue | ForEach-Object FullName); Remove-Item $etl -Force -ErrorAction SilentlyContinue
  Write-Host "Mandame resultado.zip (en $aqui)." -ForegroundColor Green
  if ($Sigue) { Read-Host 'Pulsa Intro para cerrar' | Out-Null }; exit
}
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
$nueva = (Get-FileHash "$aqui\T500Dsp\T500Dsp.sys").Hash
if ((Get-ItemProperty $marca -ErrorAction SilentlyContinue).Luz -ne $nueva) {
  Remove-Item "$aqui\resultado.*", $etl -Force -ErrorAction SilentlyContinue
  Set-Content $sal "LUZ, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8; Di '######## INSTALAR'
  if (-not (Aparato T500Dsp) -or -not (Aparato T500Rpm) -or -not (Test-Path "$env:windir\T500Dsp\sensores\persist\sns_reg_config")) { Acaba 'Falta el giro automatico: instalalo antes (giro-2).  No se ha cambiado nada.' Red }
  Write-Host 'Al acabar hay que reiniciar una vez.  Guarda tus cosas y cierra lo que use sonido.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para empezar' | Out-Null
  foreach ($c in Get-ChildItem "$aqui\T500Dsp\*.cer", "$aqui\T500Rpm\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
  Di "  antes: T500Dsp $(Version T500Dsp), T500Rpm $(Version T500Rpm)"
  $au = Aparato T500Audio
  if ($au) { Disable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
  & "$aqui\T500Instalar.exe" instalar "$aqui\T500Dsp\T500Dsp.inf" ROOT\T500Dsp | ForEach-Object { Di "  $_" }; $bien = $LASTEXITCODE -eq 0
  if ($au) { Enable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
  foreach ($n in 'Paso', 'FallosSens', 'CaidasSens', 'Medir') { Pon $n 0 }; Pon Sensores 1; Pon Luz 1
  if ($bien) { pnputil /add-driver "$aqui\T500Rpm\T500Rpm.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }; $bien = $LASTEXITCODE -in 0, 259, 3010, 1641 }
  if (-not $bien) { Acaba 'No se ha instalado bien.  Reinicia: sigue lo que habia.' Red }
  if (-not (Test-Path $marca)) { New-Item $marca | Out-Null }; Set-ItemProperty $marca Luz $nueva
  Remove-Item $log -Force -ErrorAction SilentlyContinue
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable; $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Write-Host 'INSTALADO.  Al volver a entrar en Windows sigue solo (si no, abre otra vez LUZ.cmd).  No borres esta carpeta.' -ForegroundColor Yellow
  Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}

$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime
Di "######## PROBAR, $(Get-Date -Format 'HH:mm'), encendida desde las $($arranque.ToString('HH:mm')); T500Dsp $(Version T500Dsp), T500Rpm $(Version T500Rpm)"
# el servicio que gasta un nucleo recien encendida
Write-Host '1 de 2.  Mirando que gasta procesador recien encendida.  No toques nada (hasta 2 minutos)...' -ForegroundColor Yellow
$srv = Get-CimInstance Win32_Service -ErrorAction SilentlyContinue | Where-Object ProcessId; $visto = $false
for ($v = 0; $v -lt 12 -and -not $visto; $v++) {
  $a = Gasto; $t = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep 8; $ms = $t.Elapsed.TotalMilliseconds; $b = Gasto
  $top = @($b.Keys | ForEach-Object { $x = if ($a[$_]) { $a[$_][1] } else { 0 }; [pscustomobject]@{ I = $_; N = $b[$_][0]; P = 100 * ($b[$_][1] - $x) / $ms } } | Sort-Object P -Descending | Select-Object -First 4)
  Di "  a los $([int]((Get-Date) - $arranque).TotalSeconds) s: $(($top | ForEach-Object { $id = $_.I; $q = @($srv | Where-Object ProcessId -eq $id | ForEach-Object Name) -join '+'; '{0} {1:0} {2}' -f $_.N, $_.P, $(if ($q) { "[$q]" }) }) -join ', ')"
  if ($top[0].N -eq 'svchost' -and $top[0].P -gt 60) {
    $visto = $true; Di "  se graba: svchost $($top[0].I)"
    wpr.exe -cancel 2>&1 | Out-Null; wpr.exe -start "$aqui\t500.wprp!T500" -filemode 2>&1 | Out-Null; Start-Sleep 5; $o = wpr.exe -stop $etl -skipPdbGen 2>&1; Di "  grabado: $LASTEXITCODE, $([int]((Get-Item $etl -ErrorAction SilentlyContinue).Length / 1MB)) MB"
  }
}

Write-Host ''; Write-Host '2 de 2.  Buscando el sensor de luz (hasta 1 minuto)...' -ForegroundColor Yellow
Pon Medir 1; $t = [Diagnostics.Stopwatch]::StartNew()
while ($t.Elapsed.TotalSeconds -lt 60 -and -not (Dame LuzMedidas)) { Start-Sleep 2; if (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'luz: no aparece|luz: el sensor esta, pero') { break } }
Di "  medidas del acelerometro $(Dame Medidas), de luz $(Dame LuzMedidas), lux $((Dame LuzLux) / 10); caidas del ADSP $(Dame CaidasSens)"
if (-not (Dame LuzMedidas)) { Acaba 'El sensor de luz no contesta.  Lo demas sigue igual.' Yellow }
$ls = $null; for ($i = 0; $i -lt 10 -and -not $ls; $i++) { try { $ls = [Windows.Devices.Sensors.LightSensor, Windows.Devices.Sensors, ContentType = WindowsRuntime]::GetDefault() } catch { }; if (-not $ls) { Start-Sleep 1 } }
Di "  Windows ve el sensor de luz: $([bool]$ls)"
foreach ($x in '/setacvalueindex', '/setdcvalueindex') { powercfg $x scheme_current 7516b95f-f776-4464-8c53-06167f40cc99 fbd9aa66-9553-4097-ba44-ed6e9d65eab8 1 2>&1 | Out-Null }; powercfg /setactive scheme_current 2>&1 | Out-Null
function Brillo { try { (Get-CimInstance -Namespace root/wmi -ClassName WmiMonitorBrightness -ErrorAction Stop | Select-Object -First 1).CurrentBrightness } catch { '?' } }
Write-Host ''; Write-Host 'El sensor esta en el borde de la pantalla, cerca de la camara de delante.  Durante 45 segundos:' -ForegroundColor Green
Write-Host '   primero dejalo libre, luego TAPA esa zona con la mano 10 segundos, y luego acerca la LINTERNA del movil 10 segundos.' -ForegroundColor Green
Read-Host 'Pulsa Intro para empezar' | Out-Null
$t.Restart(); $ult = ''
while ($t.Elapsed.TotalSeconds -lt 45) {
  $w = '-'; if ($ls) { $l = $ls.GetCurrentReading(); if ($l) { $w = '{0:0}' -f $l.IlluminanceInLux } }
  $n = "$w $((Dame LuzLux) / 10) $(Brillo)"; if ($n -ne $ult) { $ult = $n; Di ('  {0,4:0.0} s: Windows {1} lux, driver {2} lux, brillo {3} %' -f $t.Elapsed.TotalSeconds, $w, ((Dame LuzLux) / 10), (Brillo)) }
  Start-Sleep -Milliseconds 700
}
$r = "$(Read-Host 'Ha cambiado solo el brillo de la pantalla?  1 = si, 2 = no, 3 = si, pero mal (parpadea o se queda muy oscura)')".Trim()
Di "  brillo automatico: $r"
if ($r -eq '3') { foreach ($x in '/setacvalueindex', '/setdcvalueindex') { powercfg $x scheme_current 7516b95f-f776-4464-8c53-06167f40cc99 fbd9aa66-9553-4097-ba44-ed6e9d65eab8 0 2>&1 | Out-Null }; powercfg /setactive scheme_current 2>&1 | Out-Null; Di '  brillo automatico apagado' }
Di "  sonido y giro: $(Read-Host 'Gira la pantalla y pon algo con sonido.  1 = las dos cosas van, 2 = falla el giro, 3 = falla el sonido')"
if ($r -eq '1') { Acaba 'BRILLO AUTOMATICO LISTO.' Green } else { Acaba 'Hecho.' Yellow }
