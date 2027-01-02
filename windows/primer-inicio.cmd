@echo off
rem primer-inicio.cmd - lo ejecuta Windows al terminar la instalacion, antes del asistente (SetupComplete.cmd,
rem que pone preparar-imagen).  Certificados de los drivers, energia y actualizaciones.  Los drivers de
rem bateria, CPU y USB-C los instala Windows solo si la UEFI tiene sus dispositivos (ACPI\SMTA0001-3, UEFI
rem del 20-dic en adelante); con una UEFI anterior los crea aqui como dispositivos raiz (T500Instalar).
rem Se puede repetir sin problema: clic derecho > Ejecutar como administrador.  Registro en C:\T500\primer-inicio.log
cd /d "%~dp0"
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador> "%~dp0primer-inicio.log" & echo Hay que ejecutarlo como administrador: clic derecho ^> Ejecutar como administrador & timeout /t 10 & exit /b 1)
call :todo > "%~dp0primer-inicio.log" 2>&1
exit /b 0

:todo
echo %date% %time%
echo --- Certificados de prueba de los drivers
for /r "%~dp0" %%f in (*.cer) do (
  certutil -f -addstore Root "%%f"
  certutil -f -addstore TrustedPublisher "%%f"
)
echo --- Drivers de bateria/carga/botones/hora, CPU/brillo, USB-C, Bluetooth y microSD
for %%d in (T500Pmic T500Plataforma T500UsbC T500Rpm T500Bt T500Sd) do if exist "%~dp0%%d\%%d.inf" pnputil /add-driver "%~dp0%%d\%%d.inf" /install
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0001 >nul 2>&1 && (
  echo La UEFI tiene los dispositivos ACPI\SMTA000x: Windows los instala solo
) || (
  echo UEFI sin dispositivos ACPI\SMTA000x: se crean como dispositivos raiz
  T500Instalar.exe instalar "%~dp0T500Pmic\T500Pmic.inf" ROOT\T500Pmic
  T500Instalar.exe instalar "%~dp0T500Plataforma\T500Plataforma.inf" ROOT\T500Plataforma
  T500Instalar.exe instalar "%~dp0T500UsbC\T500UsbC.inf" ROOT\T500UsbC
)
pnputil /enum-devices /class Battery
pnputil /enum-devices /problem
echo --- Energia: sin hibernacion (el boton de apagar se quedaba en negro) y sin suspension selectiva de USB
powercfg /h off
powercfg /setacvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0
powercfg /setdcvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0
powercfg /setactive scheme_current
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-CimInstance -Namespace root/wmi -ClassName MSPower_DeviceEnable | Where-Object InstanceName -match 'USB|URS' | ForEach-Object { Set-CimInstance -InputObject $_ -Property @{Enable=$false}; $_.InstanceName }"
echo --- Regulador de brillo (icono del sol junto al reloj)
if exist C:\T500\T500Brillo.exe (
  if not exist "%ProgramFiles%\T500Brillo" md "%ProgramFiles%\T500Brillo"
  copy /y C:\T500\T500Brillo.exe "%ProgramFiles%\T500Brillo\" >nul
  powershell -NoProfile -Command "$k='HKLM:\SOFTWARE\T500Brillo'; if(!(Test-Path $k)){New-Item $k | Out-Null}; if((Get-ItemProperty $k).Brillo -eq $null){New-ItemProperty $k -Name Brillo -PropertyType DWord -Value 50 | Out-Null}; $a=Get-Acl $k; $sid=New-Object System.Security.Principal.SecurityIdentifier('S-1-5-32-545'); $a.AddAccessRule((New-Object System.Security.AccessControl.RegistryAccessRule($sid,'FullControl','Allow'))); Set-Acl $k $a"
  reg add HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Run /v T500Brillo /t REG_SZ /d "\"%ProgramFiles%\T500Brillo\T500Brillo.exe\"" /f
)
rem Windows Update se deja como viene (21-dic): la 23H2 ya no recibe actualizaciones acumulativas, solo Defender.
echo --- Fin %date% %time%
exit /b 0
