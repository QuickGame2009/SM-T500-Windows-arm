# Junta las piezas de Windows que deciden si hay Wi-Fi Direct y como estan puestas en la tablet.  Solo lee: no cambia nada ni reinicia.
# El zip lleva archivos de Microsoft: es para analizarlo en privado, no para publicarlo.
$ErrorActionPreference = 'SilentlyContinue'; $aqui = $PSScriptRoot; $t = "$aqui\t"; $zip = "$aqui\piezas.zip"; $sal = "$t\piezas.txt"
Remove-Item $t, $zip -Recurse -Force; New-Item -ItemType Directory $t -Force | Out-Null
function Di($x) { Add-Content $sal $x -Encoding UTF8 }
Write-Host 'Recogiendo...  menos de un minuto' -ForegroundColor Yellow
$d = "$env:windir\System32\drivers"; $s = "$env:windir\System32"
$lista = @("$d\WiFiCx.sys", "$d\wdiwifi.sys", "$d\NetAdapterCx.sys", "$d\nwifi.sys", "$d\vwifibus.sys", "$d\vwififlt.sys", "$d\vwifimp.sys", "$s\wfdsconmgrsvc.dll", "$s\wlansvc.dll", "$s\wlanapi.dll")
foreach ($n in 'WiFiCx', 'NetAdapterCx') { $r = (Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$n").ImagePath -replace '^\\\?\?\\', '' -replace '^\\?SystemRoot', $env:windir -replace '^System32', $s; if ($r) { $lista += $r } }
foreach ($f in ($lista | Select-Object -Unique)) { $i = Get-Item $f; Di "$f  $(if ($i) { "$($i.Length) $($i.VersionInfo.FileVersion)" } else { 'NO ESTA' })"; if ($i) { Copy-Item $f $t } }
Di '#### servicios'
foreach ($n in 'WlanSvc', 'NativeWifiP', 'vwifibus', 'vwififlt', 'vwifimp', 'WFDSConMgrSvc', 'wdiwifi', 'WiFiCx', 'NetAdapterCx', 'DevQueryBroker', 'DeviceAssociationService', 'NetSetupSvc', 'icssvc') { $k = Get-ItemProperty "HKLM:\SYSTEM\CurrentControlSet\Services\$n"; Di "$n  inicio $($k.Start)  estado $((sc.exe query $n | Select-String 'STATE|ESTADO') -replace '\s+', ' ')  $($k.ImagePath)" }
Di '#### que va unido a la tarjeta'; Get-NetAdapterBinding -Name 'Wi-Fi' -AllBindings | ForEach-Object { Di "  $($_.ComponentID) $($_.Enabled) $($_.DisplayName)" }
Di '#### tarjetas'; Get-NetAdapter -IncludeHidden | ForEach-Object { Di "  $($_.Name) | $($_.InterfaceDescription) | $($_.Status) | $($_.InterfaceType) | $($_.ComponentID) | $($_.InterfaceGuid)" }
Di '#### clave de la tarjeta'
$q = Get-PnpDevice -PresentOnly | Where-Object Service -eq T500Wifi | Select-Object -First 1; $cl = (Get-PnpDeviceProperty -InstanceId $q.InstanceId -KeyName DEVPKEY_Device_Driver).Data
if ($cl) { (reg.exe query "HKLM\SYSTEM\CurrentControlSet\Control\Class\$cl" /s) | Where-Object { $_ -notmatch 'NetworkAddress' } | ForEach-Object { Di $_ } }
Di '#### registros de Windows'; (logman.exe query providers) | Where-Object { $_ -match 'wi-?fi|wlan|ndis|netadapter|wfd|miracast' } | ForEach-Object { Di $_ }
(wevtutil.exe el) | Where-Object { $_ -match 'wi-?fi|wlan|ndis|netadapter|wfd|miracast' } | ForEach-Object { Di "  $_" }
Di '#### politicas'; foreach ($k in 'HKLM\SOFTWARE\Policies\Microsoft\Windows\WcmSvc', 'HKLM\SOFTWARE\Policies\Microsoft\Windows\Connect', 'HKLM\SYSTEM\CurrentControlSet\Services\WlanSvc\Parameters', 'HKLM\SYSTEM\CurrentControlSet\Services\WiFiCx') { (reg.exe query $k /s 2>$null) | ForEach-Object { Di $_ } }
Compress-Archive "$t\*" $zip -Force; Remove-Item $t -Recurse -Force
Write-Host ''; Write-Host 'LISTO.  Mandame piezas.zip, de esta misma carpeta.' -ForegroundColor Green
