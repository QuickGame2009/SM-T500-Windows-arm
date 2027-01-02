@echo off
title Resetear el panel
set "AQUI=%~dp0"
set "YO=%~f0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t = [IO.File]::ReadAllText($env:YO); Invoke-Expression $t.Substring($t.LastIndexOf('#INICIO#'))"
exit /b
#INICIO#
# Apaga el panel de verdad, espera y lo vuelve a encender mandandole toda su configuracion, como hace Android.
# Lo hace T500Plataforma al despertar si HKLM\SOFTWARE\T500Brillo\PanelEntero = 1 (drivers\T500Plataforma\src\brillo.c).
$k = 'HKLM:\SOFTWARE\T500Brillo'; $reg = "$env:SystemRoot\T500Plataforma.log"
Add-Type -Namespace T500 -Name Pan -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
[DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint e);
'@
function Lineas { if (Test-Path $reg) { @(Get-Content $reg -ErrorAction SilentlyContinue | Where-Object { $_ -match 'PANEL: ' }) } }
function Pon($v) {
  try { New-ItemProperty $k PanelEntero -Value $v -PropertyType DWord -Force -ErrorAction Stop | Out-Null; $true }
  catch { Write-Host "No se ha podido guardar el ajuste: $($_.Exception.Message)" -ForegroundColor Yellow; $false }
}
$n = @(Lineas).Count
$null = Pon 1
function Espera($que, $s) { $t = [Diagnostics.Stopwatch]::StartNew(); while ($t.Elapsed.TotalSeconds -lt $s) { if (@(Lineas | Select-Object -Skip $n) -match $que) { return $true }; Start-Sleep -Milliseconds 300 }; $false }
function Enciende { $null = [T500.Pan]::SetThreadExecutionState(3); foreach ($d in 5, -5, 5, -5) { [T500.Pan]::mouse_event(1, $d, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 100 } }
Write-Host ''
Write-Host 'La pantalla se apaga unos segundos y vuelve sola.  No la toques.'
Start-Sleep 2
$null = [T500.Pan]::PostMessage([IntPtr]0xFFFF, 0x0112, [IntPtr]0xF170, [IntPtr]2)
if (Espera 'dormido' 4) { Start-Sleep 4; Enciende; $null = Espera 'despierto' 4 } else { Enciende }
if (!(Espera 'despierto' 1)) {
  Write-Host ''
  Write-Host 'Windows no la ha apagado.  Hazlo tu con el BOTON DE ENCENDIDO de la tablet:' -ForegroundColor Yellow
  Write-Host '  1. Pulsalo una vez, corto: se apaga la pantalla.'
  Write-Host '  2. Espera 5 segundos.'
  Write-Host '  3. Pulsalo otra vez y vuelve a esta ventana.'
  Write-Host 'Espero 2 minutos...'
  $null = Espera 'despierto' 120
}
Start-Sleep 1
$nuevas = @(Lineas | Select-Object -Skip $n)
Write-Host ''
if (!($nuevas -match 'despierto')) { Write-Host 'El panel no se ha apagado.  Mandame panel.txt.' -ForegroundColor Yellow }
elseif (!($nuevas -match 'configuracion completa')) { Write-Host 'Solo se ha apagado y encendido: el driver nuevo no esta en marcha.' -ForegroundColor Yellow }
else { Write-Host 'Panel reiniciado con su configuracion completa.' -ForegroundColor Green }
Write-Host ''
Write-Host 'S = se ve bien: hacerlo siempre al encender la pantalla.   N = no hacerlo siempre.'
& "$env:SystemRoot\System32\choice.exe" /c SN /t 30 /d N /m 'Se ve bien'
$bien = $LASTEXITCODE -eq 1
if ($bien) { $null = Pon 1 } else { $null = Pon 0 }
$txt = @("$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')  se ve bien: $(if ($bien) {'SI'} else {'NO o sin respuesta'}); siempre: $(if ($bien) {1} else {0})") + $nuevas + @(Get-Content $reg -Tail 15 -ErrorAction SilentlyContinue | ForEach-Object { "    $_" })
Add-Content "${env:AQUI}panel.txt" $txt -Encoding UTF8
Start-Sleep 2
