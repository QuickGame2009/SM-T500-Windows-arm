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
$antes = (Get-ItemProperty $k -ErrorAction SilentlyContinue).PanelEntero
if ($null -eq $antes) { $antes = 0 }
$n = @(Lineas).Count
$null = Pon 1
Write-Host ''
Write-Host 'La pantalla se apaga 5 segundos y vuelve sola.  No la toques.'
Write-Host 'Si no vuelve, pulsa el boton de encendido.'
Start-Sleep 2
$null = [T500.Pan]::PostMessage([IntPtr]0xFFFF, 0x0112, [IntPtr]0xF170, [IntPtr]2)
Start-Sleep 5
$null = [T500.Pan]::SetThreadExecutionState(3)
foreach ($d in 5, -5, 5, -5) { [T500.Pan]::mouse_event(1, $d, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 100 }
Start-Sleep 3
$nuevas = @(Lineas | Select-Object -Skip $n)
Write-Host ''
if (!$nuevas.Count) { Write-Host 'El panel no se ha llegado a apagar: prueba con el boton de encendido.' -ForegroundColor Yellow }
elseif (!($nuevas -match 'configuracion completa')) { Write-Host 'Apagado y encendido simple (falta instalar el driver nuevo).' -ForegroundColor Yellow }
else { Write-Host 'Panel reiniciado con su configuracion completa.' -ForegroundColor Green }
Write-Host ''
Write-Host 'S = se ve bien: hacerlo siempre al encender la pantalla.   N = no, o dejarlo como estaba.'
& "$env:SystemRoot\System32\choice.exe" /c SN /t 30 /d N /m 'Se ve bien'
$bien = $LASTEXITCODE -eq 1
if ($bien) { $null = Pon 1 } else { $null = Pon $antes }
$txt = @("$(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')  se ve bien: $(if ($bien) {'SI'} else {'NO o sin respuesta'}); siempre: $(if ($bien) {1} else {$antes})") + $nuevas
Add-Content "$PSScriptRoot\panel.txt" $txt -Encoding UTF8
Start-Sleep 2
