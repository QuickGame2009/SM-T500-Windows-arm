@echo off
rem arreglar-wifi.cmd - en la TABLET: guarda los registros, quita la proteccion que deja el Wi-Fi apagado tras dos arranques a medias y pide reiniciar.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText('%~f0'); & ([ScriptBlock]::Create($t.Substring($t.LastIndexOf('#PS#')+4)))"
pause
exit /b
#PS#
$ErrorActionPreference='SilentlyContinue'; $t="$env:TEMP\wifi-carga"; $z=Join-Path ([Environment]::GetFolderPath('Desktop')) 'wifi-carga.zip'
Remove-Item $t,$z -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
$k='HKLM:\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters'; $p=Get-ItemProperty $k
if(-not $p){Write-Host 'No encuentro el driver del Wi-Fi (T500Wifi).' -ForegroundColor Red; return}
$r=@("$(Get-Date)   encendida $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"; "Fallos $($p.Fallos)  Paso $($p.Paso)  Hecho $($p.Hecho)"; Get-PnpDevice|Where-Object Service -like 'T500*'|ForEach-Object{"$($_.Status)  $($_.Problem)  $($_.Service)"})
$r+=Get-WinEvent -FilterHashtable @{LogName='System';Id=41,1001,6005,6006,6008,1074;StartTime=(Get-Date).AddHours(-4)}|Sort-Object TimeCreated|ForEach-Object{"$($_.TimeCreated.ToString('HH:mm:ss'))  $($_.Id)  $(($_.Message -replace '\s+',' '))"}
foreach($n in 'T500Wifi','T500Dsp','T500Rpm','T500Display'){Copy-Item "C:\Windows\$n.log" $t}
# el registro de la carga apagada, en la particion de arranque: solo se lee
$m="$env:TEMP\t500esp"; New-Item -ItemType Directory $m -Force|Out-Null
Get-Partition -PartitionNumber 76|Select-Object -First 1|ForEach-Object{$d=$_.DiskNumber
  try{Add-PartitionAccessPath -DiskNumber $d -PartitionNumber 76 -AccessPath $m -ErrorAction Stop; Copy-Item "$m\T500-carga.txt" $t; Remove-PartitionAccessPath -DiskNumber $d -PartitionNumber 76 -AccessPath $m}catch{$r+="ESP: $($_.Exception.Message)"}}
$r|Out-File "$t\resumen.txt" -Encoding UTF8 -Width 300
if(Test-Path "$t\T500-carga.txt"){Write-Host '--- Carga con la tablet apagada' -ForegroundColor Cyan; Get-Content "$t\T500-carga.txt"|Where-Object{$_ -like '#*'}|ForEach-Object{$_.Trim()}}
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
Write-Host ''; Write-Host "Wi-Fi: Fallos $($p.Fallos), Hecho $($p.Hecho)"
if($p.Fallos -ge 2){Write-Host 'SI, ha saltado la proteccion del Wi-Fi.  La quito ahora.' -ForegroundColor Yellow}else{Write-Host 'No parece la proteccion: se deja a cero igualmente, y con el zip se mira que ha pasado.' -ForegroundColor Yellow}
foreach($n in 'Fallos','Paso'){Set-ItemProperty $k $n 0 -Type DWord -ErrorAction Continue}
if((Get-ItemProperty $k).Fallos -eq 0){Write-Host 'HECHO.  Guarda el zip del Escritorio (wifi-carga.zip) y REINICIA la tablet.' -ForegroundColor Green}else{Write-Host 'No se ha podido cambiar.' -ForegroundColor Red}
