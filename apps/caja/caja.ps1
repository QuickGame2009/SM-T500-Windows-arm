# T500Caja: guarda en la RAM reservada los datos de un pantallazo azul y, al volver a encender, los pasa a C:\Windows\T500Caja.log
param([switch]$Sigue)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $log = "$env:windir\T500Caja.log"; $tarea = 'T500 caja negra'; $marca = 'HKLM:\SOFTWARE\T500'
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
function Acaba($x, $c) { Write-Host $x -ForegroundColor $c; Add-Content $sal $x -Encoding UTF8; if ($Sigue) { [void](Read-Host 'Pulsa Intro para cerrar') }; exit }
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss')
$puesta = (Get-ItemProperty $marca -ErrorAction SilentlyContinue).Caja
if (-not $puesta) {
  Set-Content $sal "CAJA NEGRA, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
  Write-Host 'Al acabar se reinicia una vez.  Guarda tus cosas.' -ForegroundColor Yellow; [void](Read-Host 'Pulsa Intro para empezar')
  foreach ($c in Get-ChildItem "$aqui\T500Caja\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
  $d = "$env:windir\System32\drivers\T500Caja.sys"
  Copy-Item "$aqui\T500Caja\T500Caja.sys" $d -Force
  if (-not (Get-Service T500Caja -ErrorAction SilentlyContinue)) { sc.exe create T500Caja type= kernel start= system error= ignore binPath= System32\drivers\T500Caja.sys | Out-Null }
  $r = (sc.exe start T500Caja) -join ' '
  if ((sc.exe query T500Caja) -join ' ' -notmatch 'RUNNING') { sc.exe delete T500Caja | Out-Null; Acaba "No arranca: $r.  Lo he quitado: todo sigue como antes." Red }
  Start-Sleep 5; if (Test-Path $log) { Get-Content $log | ForEach-Object { Di "  $_" } }
  if (-not (Test-Path $marca)) { New-Item $marca | Out-Null }; Set-ItemProperty $marca Caja $arranque
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable; $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Write-Host 'INSTALADA.  Al volver a entrar en Windows sigue sola.  No borres esta carpeta.' -ForegroundColor Yellow
  [void](Read-Host 'Pulsa Intro para reiniciar'); shutdown /r /t 3; exit
}
if ($puesta -eq $arranque) { Acaba 'Falta reiniciar.' Yellow }
Di "######## $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $arranque"
for ($i = 0; $i -lt 60 -and -not (Select-String -Path $log -Pattern '==== vigilando' -Quiet -ErrorAction SilentlyContinue); $i++) { Start-Sleep 1 }
Start-Sleep 2
if (Test-Path $log) { Get-Content $log -Tail 700 | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
Get-WinEvent -FilterHashtable @{ LogName = 'System'; ProviderName = 'Microsoft-Windows-Kernel-Power'; Id = 41 } -MaxEvents 5 -ErrorAction SilentlyContinue | ForEach-Object { Di "  mal apagada antes de las $($_.TimeCreated.ToString('dd HH:mm:ss'))" }
$u = @(Get-Content $log -ErrorAction SilentlyContinue | Select-String 'PANTALLAZO|se apago bien|a medias|se corto|no trae nada')[-1]
Acaba "LISTO: $u`r`nMandame resultado.txt.  Si sale otro pantallazo, abre otra vez CAJA.cmd al volver y mandamelo." Green
