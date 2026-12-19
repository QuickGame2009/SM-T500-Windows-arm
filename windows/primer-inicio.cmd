@echo off
rem primer-inicio.cmd - se ejecuta solo al iniciar sesion por primera vez (unattend.xml, FirstLogonCommands).
rem Instala los drivers del SM-T500 que son dispositivos raiz y ajusta la energia.  Se puede repetir sin
rem problema: clic derecho > Ejecutar como administrador.  Registro en C:\T500\primer-inicio.log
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
echo --- Bateria, carga, botones y hora
T500Instalar.exe instalar "%~dp0T500Pmic\T500Pmic.inf" ROOT\T500Pmic
echo --- Gobernador de CPU y brillo
T500Instalar.exe instalar "%~dp0T500Plataforma\T500Plataforma.inf" ROOT\T500Plataforma
echo --- Conector USB-C
T500Instalar.exe instalar "%~dp0T500UsbC\T500UsbC.inf" ROOT\T500UsbC
T500Instalar.exe ver ROOT\T500Pmic
T500Instalar.exe ver ROOT\T500Plataforma
T500Instalar.exe ver ROOT\T500UsbC
echo --- Energia: sin hibernacion (el boton de apagar se quedaba en negro) y sin suspension selectiva de USB
powercfg /h off
powercfg /setacvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0
powercfg /setdcvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0
powercfg /setactive scheme_current
powershell -NoProfile -ExecutionPolicy Bypass -Command "Get-CimInstance -Namespace root/wmi -ClassName MSPower_DeviceEnable | Where-Object InstanceName -match 'USB|URS' | ForEach-Object { Set-CimInstance -InputObject $_ -Property @{Enable=$false}; $_.InstanceName }"
echo --- Windows Update automatico desactivado: una actualizacion sustituiria partmgr.sys/volmgr.sys y Windows no arrancaria
reg add "HKLM\SOFTWARE\Policies\Microsoft\Windows\WindowsUpdate\AU" /v NoAutoUpdate /t REG_DWORD /d 1 /f
echo --- Fin %date% %time%
exit /b 0
