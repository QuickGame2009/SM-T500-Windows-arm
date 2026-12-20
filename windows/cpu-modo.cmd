@echo off
rem cpu-modo.cmd - cambia el modo del gobernador de la CPU (T500Plataforma).  Como administrador.
rem   cpu-modo 0   ahorro de bateria        cpu-modo 3   maximo rendimiento
rem   cpu-modo 1   normal (por defecto)     cpu-modo 4   personalizado (CpuMargen, CpuSatur, CpuBajada,
rem   cpu-modo 2   rendimiento                            CpuMin0/1, CpuMax0/1, CpuSalto, CpuArrastre, CpuHotC)
rem Se aplica en 2 s, sin reiniciar.  En todos los modos actua el limite de temperatura.
set K=HKLM\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters
if "%~1"=="" (
  reg query %K% /v CpuModo 2>nul || echo CpuModo no puesto: modo normal ^(o rendimiento si CpuPerfil=1^)
  echo Uso: cpu-modo 0^|1^|2^|3^|4
  exit /b 0
)
reg add %K% /v CpuModo /t REG_DWORD /d %1 /f >nul && echo Modo %1 puesto.
