@echo off
title Escritorio remoto
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set "YO=%~f0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t = [IO.File]::ReadAllText($env:YO); Invoke-Expression $t.Substring($t.LastIndexOf('#INICIO#'))"
pause
exit /b
#INICIO#
$ErrorActionPreference = 'Stop'
$u = $env:USERNAME
Add-Type -Namespace T500 -Name Clave -MemberDefinition @'
[DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] public static extern bool LogonUser(string u, string d, string p, int t, int v, out IntPtr h);
'@
function SinClave { $h = [IntPtr]::Zero; $ok = [T500.Clave]::LogonUser($u, '.', '', 3, 0, [ref]$h); $e = [Runtime.InteropServices.Marshal]::GetLastWin32Error(); $script:cod = $e; $ok -or $e -in 1327, 1907 }
function Texto($s) { [Net.NetworkCredential]::new('', $s).Password }
$datos = @()
try {
  $l = Get-LocalUser $u -ErrorAction SilentlyContinue
  $ms = $l -and "$($l.PrincipalSource)" -eq 'MicrosoftAccount'
  if (!$ms -and (SinClave)) {
    Write-Host "Tu usuario ($u) no tiene contrasena, y el Escritorio remoto la necesita." -ForegroundColor Yellow
    Write-Host 'Desde ahora la tablet tambien la pedira al encender.  Cierra la ventana si no quieres ponerla.'
    while ($true) {
      $a = Read-Host 'Escribe una contrasena (no se ve)' -AsSecureString; $b = Read-Host 'Repitela' -AsSecureString
      if (!(Texto $a)) { Write-Host 'No puede estar vacia.' -ForegroundColor Yellow; continue }
      if ((Texto $a) -ceq (Texto $b)) { break }
      Write-Host 'No son iguales.  Otra vez.' -ForegroundColor Yellow
    }
    Set-LocalUser $u -Password $a
  }
  # solo con identificacion previa (NLA), y solo desde la red de casa
  Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Terminal Server' fDenyTSConnections 0 -Type DWord
  Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations\RDP-Tcp' UserAuthentication 1 -Type DWord
  Get-NetFirewallRule -Group '@FirewallAPI.dll,-28752' | Where-Object Direction -eq Inbound | Set-NetFirewallRule -Enabled True -RemoteAddress LocalSubnet
  Set-Service TermService -StartupType Manual; Start-Service TermService
  # que no se duerma mientras se usa desde fuera; la pantalla si puede apagarse
  powercfg /change standby-timeout-ac 0; powercfg /change standby-timeout-dc 0
  $ip = @(Get-NetIPConfiguration | Where-Object { $_.IPv4DefaultGateway } | ForEach-Object { $_.IPv4Address.IPAddress })
  $t = [Diagnostics.Stopwatch]::StartNew()
  while (!(Get-NetTCPConnection -LocalPort 3389 -State Listen -ErrorAction SilentlyContinue) -and $t.Elapsed.TotalSeconds -lt 20) { Start-Sleep 1 }
  $oye = [bool](Get-NetTCPConnection -LocalPort 3389 -State Listen -ErrorAction SilentlyContinue)
  Write-Host ''
  if ($oye) { Write-Host 'LISTO.  Hazle una foto a esto:' -ForegroundColor Green } else { Write-Host 'Activado, pero aun no contesta: reinicia la tablet.  Hazle una foto a esto:' -ForegroundColor Yellow }
  $datos = @('', "   Equipo:   $($ip -join '  o  ')", "   o bien:   $env:COMPUTERNAME", "   Usuario:  $(if ($ms) { 'el correo de tu cuenta de Microsoft' } else { "$env:COMPUTERNAME\$u" })", "   Clave:    $(if ($ms) { 'la de tu cuenta de Microsoft (no el PIN)' } else { 'la contrasena de la tablet (no el PIN)' })", '')
  $datos | ForEach-Object { Write-Host $_ }
} catch { Write-Host "No se ha podido: $($_.Exception.Message)" -ForegroundColor Red }
