@echo off
rem guardar-registros.cmd - en la TABLET: junta los registros de la instalacion en registros-tablet.zip, en el Escritorio.  No cambia nada.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
echo Juntando los registros, un momento...
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText('%~f0'); & ([ScriptBlock]::Create($t.Substring($t.LastIndexOf('#PS#')+4)))"
pause
exit /b
#PS#
$ErrorActionPreference='SilentlyContinue'; $t="$env:TEMP\registros-tablet"; $z=Join-Path ([Environment]::GetFolderPath('Desktop')) 'registros-tablet.zip'
Remove-Item $t,$z -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
foreach($f in Get-ChildItem 'C:\T500\*.log','C:\T500\drivers\*.txt','C:\Windows\T500*.log','C:\Windows\HimaxSpiTouch.log','C:\Windows\Panther\UnattendGC\*.log','C:\Windows\Minidump\*.dmp' -Force){
  $a=Join-Path $t ($f.FullName.Substring(3) -replace '\\','__')
  if($f.Length -gt 5MB -and $f.Extension -eq '.log'){Get-Content $f.FullName -Tail 20000|Set-Content $a -Encoding UTF8}else{Copy-Item $f.FullName $a -Force}}
$s=& {
  "Ahora: $(Get-Date)   UTC $([DateTime]::UtcNow)"; "Encendida: $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"
  '--- WinRE'; reagentc /info
  '--- Drivers'; Get-PnpDevice -PresentOnly|Where-Object{$_.InstanceId -match 'SMTA|T5000610|T500|HIMX' -or $_.Status -ne 'OK'}|Sort-Object InstanceId|Format-Table Status,Problem,Service,FriendlyName,InstanceId -AutoSize|Out-String -Width 220
  '--- Pantalla'; Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters|Format-List Arranque,Completa,Paso,Fallos,CompletaCortes,EsperaMin,GdiCache|Out-String
  Get-CimInstance Win32_VideoController|Format-List Name,DriverVersion,CurrentHorizontalResolution,CurrentVerticalResolution,CurrentRefreshRate|Out-String
  '--- Bateria, sonido, discos'; Get-CimInstance Win32_Battery|Format-List EstimatedChargeRemaining,BatteryStatus|Out-String; Get-CimInstance Win32_SoundDevice|Format-List Name,Status|Out-String; Get-Disk|Format-Table Number,FriendlyName,BusType,Size|Out-String
  '--- Tareas'; schtasks /query /tn '\T500\' /fo list
  '--- Encendidos y errores'; Get-WinEvent -FilterHashtable @{LogName='System';Id=41,1001,6005,6006,6008,1074,7000,7023,7031,7034;StartTime=(Get-Date).AddHours(-6)}|Sort-Object TimeCreated|ForEach-Object{"$($_.TimeCreated.ToString('HH:mm:ss'))  $($_.Id)  $(($_.Message -replace '\s+',' '))"}
  '--- Programas cerrados'; Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000,1002;StartTime=(Get-Date).AddHours(-6)}|ForEach-Object{"$($_.TimeCreated.ToString('HH:mm:ss'))  $(($_.Message -replace '\s+',' '))"}
}
$s|Out-File "$t\resumen.txt" -Encoding UTF8 -Width 400
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
if(Test-Path $z){Write-Host "LISTO: registros-tablet.zip esta en el Escritorio ($([int]((Get-Item $z).Length/1KB)) KB)" -ForegroundColor Green}else{Write-Host 'No se ha podido crear el zip' -ForegroundColor Red}
