@echo off
rem arreglar-sensores.cmd - en la TABLET: si Windows no ha podido arrancar los sensores de giro y luz, apunta el motivo y los reinicia.  No hace falta reiniciar la tablet.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText('%~f0'); & ([ScriptBlock]::Create($t.Substring($t.LastIndexOf('#PS#')+4)))"
pause
exit /b
#PS#
$ErrorActionPreference='SilentlyContinue'; $s=Join-Path ([Environment]::GetFolderPath('Desktop')) 'sensores.txt'
function Di($t){Write-Host $t; Add-Content $s $t -Encoding UTF8}
function Solo($t){Add-Content $s ($t|Out-String -Width 300) -Encoding UTF8}
function Los{@(Get-PnpDevice -PresentOnly|Where-Object{$_.Service -eq 'SensorsHIDClassDriver'})}
function Mira($q){Solo "---- $q, $(Get-Date -Format HH:mm:ss)"; foreach($d in Los){Solo "$($d.Status) $($d.Problem) $($d.InstanceId)"; foreach($k in 'DEVPKEY_Device_ProblemStatus','DEVPKEY_Device_DriverProblemDesc','DEVPKEY_Device_Parent','DEVPKEY_Device_DriverVersion','DEVPKEY_Device_LastArrivalDate','DEVPKEY_Device_InstallDate'){$v=(Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName $k).Data; if($k -match 'ProblemStatus' -and $null -ne $v){$v='{0:X8}' -f [int]$v}; Solo "    $($k.Substring(15)): $v"}}}
Set-Content $s "SENSORES, $(Get-Date)   encendida: $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)" -Encoding UTF8
Mira 'antes'; $mal=@(Los|Where-Object Status -ne 'OK'); $n=(Los).Count
Di "Sensores que ve Windows: $n; con fallo: $($mal.Count)"
if($mal.Count){
  for($i=1;$i -le 3 -and $mal.Count;$i++){Di "Reiniciando los sensores (intento $i)..."; foreach($d in $mal){Solo (pnputil /restart-device $d.InstanceId)}; Start-Sleep 6; Mira "intento $i"; $mal=@(Los|Where-Object Status -ne 'OK')}
  Restart-Service SensorService -Force; Start-Sleep 3
}
Solo '---- avisos de PnP'; Get-WinEvent -FilterHashtable @{LogName='Microsoft-Windows-Kernel-PnP/Configuration';StartTime=(Get-Date).AddDays(-2)}|Where-Object{$_.Message -match 'HID_DEVICE_SYSTEM_VHF'}|Sort-Object TimeCreated|Select-Object -Last 40|ForEach-Object{Solo "$($_.TimeCreated.ToString('dd HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+',' '))"}
Solo '---- UMDF y sensores'; foreach($l in 'Microsoft-Windows-DriverFrameworks-UserMode/Operational','System'){Get-WinEvent -FilterHashtable @{LogName=$l;StartTime=(Get-Date).AddHours(-4)}|Where-Object{$_.ProviderName -match 'DriverFrameworks|Sensor|Kernel-PnP'}|Select-Object -First 40|ForEach-Object{Solo "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+',' '))"}}
Get-WinEvent -FilterHashtable @{LogName='Application';StartTime=(Get-Date).AddHours(-4)}|Where-Object{$_.Message -match 'WUDFHost|Sensor'}|Select-Object -First 10|ForEach-Object{Solo "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+',' '))"}
Solo '---- setupapi'; $x=Get-Content C:\Windows\INF\setupapi.dev.log; $p=@($x|Select-String 'HID_DEVICE_SYSTEM_VHF'); if($p.Count){Solo ($x[([Math]::Max(0,$p[-1].LineNumber-120))..([Math]::Min($x.Count-1,$p[-1].LineNumber+80))])}
Solo '---- T500Dsp.log'; Solo (Get-Content C:\Windows\T500Dsp.log -Tail 60)
if(-not $n){Write-Host 'Windows no ve los sensores.' -ForegroundColor Red}elseif($mal.Count){Write-Host 'Siguen sin arrancar.' -ForegroundColor Red}else{Write-Host 'LISTO: los sensores estan en marcha.  Prueba a girar la tablet.' -ForegroundColor Green}
Write-Host 'El resultado esta en el Escritorio: sensores.txt'
