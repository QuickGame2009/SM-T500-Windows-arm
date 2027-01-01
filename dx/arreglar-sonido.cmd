@echo off
rem arreglar-sonido.cmd - en la TABLET: mira si el sonido esta apagado por la proteccion (un encendido que se corto), la quita, guarda los registros y ofrece reiniciar.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText('%~f0'); & ([ScriptBlock]::Create($t.Substring($t.LastIndexOf('#PS#')+4)))"
pause
exit /b
#PS#
$ErrorActionPreference='SilentlyContinue'; $t="$env:TEMP\sonido"; $z=Join-Path ([Environment]::GetFolderPath('Desktop')) 'sonido.zip'
Remove-Item $t,$z -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
$k='HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'; $p=Get-ItemProperty $k
if(-not $p){Write-Host 'No encuentro el driver del sonido (T500Dsp).' -ForegroundColor Red; return}
$paso=[int]$p.Paso; $sens=[int]$p.FallosSens; $caidas=[int]$p.CaidasSens
$r=@("$(Get-Date)   encendida $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime)"; "Paso $paso  Hecho $($p.Hecho)  FallosSens $sens  CaidasSens $caidas"; Get-PnpDevice|Where-Object Service -like 'T500*'|ForEach-Object{"$($_.Status)  $($_.Problem)  $($_.Service)"}; Get-Service Audiosrv,AudioEndpointBuilder|ForEach-Object{"$($_.Name) $($_.Status)"})
$r+=Get-WinEvent -FilterHashtable @{LogName='System';Id=41,1001,6005,6006,6008,1074;StartTime=(Get-Date).AddHours(-24)}|Sort-Object RecordId|ForEach-Object{"$($_.TimeCreated.ToString('dd HH:mm:ss'))  $($_.Id)  $(($_.Message -replace '\s+',' '))"}
$r|Out-File "$t\resumen.txt" -Encoding UTF8 -Width 300
foreach($n in 'T500Dsp','T500Audio','T500Rpm'){Copy-Item "C:\Windows\$n.log" $t}
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
Write-Host ''
if($paso){Write-Host "SI: un encendido se corto en el paso $paso y la proteccion dejo apagado el sonido (y con el, el giro y el brillo automatico).  La quito." -ForegroundColor Yellow}
elseif($sens -ge 2 -or $caidas -ge 3){Write-Host 'La proteccion del sonido no ha saltado; la del giro y el brillo, si.  La quito.' -ForegroundColor Yellow}
else{Write-Host 'NO es la proteccion: no ha saltado.  Mandame sonido.zip, del Escritorio, y miro que ha pasado.' -ForegroundColor Yellow; return}
foreach($n in 'Paso','FallosSens','CaidasSens'){Set-ItemProperty $k $n 0 -Type DWord}
$p=Get-ItemProperty $k
if($p.Paso -or $p.FallosSens -or $p.CaidasSens){Write-Host 'No se ha podido cambiar.  Mandame sonido.zip, del Escritorio.' -ForegroundColor Red; return}
Write-Host 'HECHO.  Falta reiniciar.  Los registros quedan en sonido.zip, en el Escritorio.' -ForegroundColor Green
if((Read-Host 'Cierra lo que tengas abierto.  Reinicio ahora? (S/N)') -match '^\s*s'){shutdown /r /t 3}
