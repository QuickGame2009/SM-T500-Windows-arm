@echo off
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters /v Directa /t REG_DWORD /d 0 /f
echo.
echo Reinicia: queda solo el Wi-Fi normal.  Restart: only normal Wi-Fi stays on.
pause
