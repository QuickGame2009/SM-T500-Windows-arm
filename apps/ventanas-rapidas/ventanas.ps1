# Pone T500Display (y lo que haya en la carpeta), reinicia, mira que servicios gastan procesador recien encendida y mide cambiar una ventana de tamano.
# Con -Compara, ademas, sin y con cache en las ventanas de Windows.
param([switch]$Sigue, [switch]$Guarda, [switch]$Compara)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $tarea = 'T500Ventanas-terminar'; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters'; $vale = "$env:TEMP\t500-ventanas-vale.txt"
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
function Cache($v) { Set-ItemProperty $par GdiCache $v -Type DWord; Start-Sleep 3 }
if ($Guarda) {      # por si no se ve nada: a los 3 minutos, como antes
  for ($i = 0; $i -lt 180 -and -not (Test-Path $vale); $i++) { Start-Sleep 1 }
  if (-not (Test-Path $vale)) { Set-ItemProperty $par GdiCache 0 -Type DWord; Start-Sleep 3; Stop-Process -Name dwm -Force; Start-Sleep 3; Stop-Process -Name explorer -Force }
  exit
}
$arranque = (Get-CimInstance Win32_OperatingSystem).LastBootUpTime; $este = (Get-FileHash "$aqui\T500Display\T500Display.sys").Hash.Substring(0, 16); $marca = 'HKLM:\SOFTWARE\T500'
function Puesto($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status) $($v.Problem)" } else { 'no esta' } }
function Acaba($t, $c) {
  Di '######## registros'
  foreach ($f in 'T500Gpu.log', 'T500Completa.log', 'T500Display.log') { Add-Content $sal "== $f" -Encoding UTF8; $l = @(Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue); @($l | Where-Object { $_ -match 'cache|MEMORIA' } | Select-Object -Last 60) + '--' + @($l | Select-Object -Last 120) | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
  Get-WinEvent -FilterHashtable @{ LogName = 'Application', 'System'; StartTime = $arranque; Level = 1, 2 } -ErrorAction SilentlyContinue | Where-Object { $_.Id -in 1000, 1002, 4101 -or $_.ProviderName -match 'Dwm|Display' } | Select-Object -First 15 | ForEach-Object { $m = $_.Message -replace '\s+', ' '; Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $($m.Substring(0, [Math]::Min(300, $m.Length)))" }
  Write-Host ''; Write-Host $t -ForegroundColor $c; Add-Content $sal $t -Encoding UTF8; Write-Host "Mandame resultado.txt (en $aqui)." -ForegroundColor Green
  if ($Sigue) { Read-Host 'Pulsa Intro para cerrar' | Out-Null }; exit
}
Unregister-ScheduledTask $tarea -Confirm:$false -ErrorAction SilentlyContinue
$m = "$((Get-ItemProperty $marca -ErrorAction SilentlyContinue).Ventanas)" -split ' '
if ($m[0] -eq $este -and $m[1] -eq $arranque.ToString('yyyyMMddHHmmss')) { Write-Host 'Falta reiniciar.  Guarda tus cosas.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
if ($m[0] -ne $este) {
  Set-Content $sal "VENTANAS, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $($arranque.ToString('HH:mm'))" -Encoding UTF8; Di '######## INSTALAR'
  $com = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Completa; Di "  tarjeta entera: $com"
  if (-not ($com -ge 1)) { Acaba 'Hace falta la pantalla con GPU.  No se ha cambiado nada.' Red }
  Write-Host 'Al acabar hay que reiniciar.  Guarda tus cosas y cierra los programas.  La pantalla puede parpadear.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para empezar' | Out-Null
  $gdi = (Get-ItemProperty $par).GdiCache; $hayDll = Test-Path "$aqui\System32"
  if ($hayDll) { Set-ItemProperty $par GdiCache 0 -Type DWord }
  foreach ($f in Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll" -ErrorAction SilentlyContinue) {
    $dll = "$env:windir\$($f.Directory.Name)\$($f.Name)"; $h = (Get-FileHash $f.FullName).Hash
    if ((Get-FileHash $dll -ErrorAction SilentlyContinue).Hash -eq $h) { Di "$($f.Directory.Name)\$($f.Name): ya estaba"; continue }
    Copy-Item $f.FullName "$dll.nuevo" -Force -ErrorAction SilentlyContinue
    if ((Get-FileHash "$dll.nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Di "$($f.Name): NO SE HA COPIADO: $($Error[0])"; Acaba 'No reinicies.' Red }
    Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; $v = "$dll.viejo$(Get-Random)"
    if (Test-Path $dll) { Move-Item $dll $v -ErrorAction SilentlyContinue }
    Move-Item "$dll.nuevo" $dll -Force -ErrorAction SilentlyContinue
    if (-not (Test-Path $dll)) { Move-Item $v $dll }
    icacls $dll /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
    $ok = (Get-FileHash $dll).Hash -eq $h; Di "$($f.Directory.Name)\$($f.Name): $(if ($ok) { 'puesta' } else { 'SE QUEDA LA DE ANTES' })"; if (-not $ok) { Acaba 'Alguna DLL no se ha podido poner.  Reinicia y abre otra vez VENTANAS.cmd.' Red }
  }
  $clase = { 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\' + (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007\0').Driver }; $c = & $clase
  $nom = 'UserModeDriverName', 'UserModeDriverNameWow', 'InstalledDisplayDrivers', 'OpenGLDriverName', 'OpenGLVersion', 'OpenGLFlags', 'OpenGLDriverNameWow', 'OpenGLVersionWow', 'OpenGLFlagsWow'; $val = @{}
  foreach ($n in $nom) { $val[$n] = (Get-ItemProperty $c).$n }; $era = Get-ItemProperty $par
  foreach ($d in 'T500Gpu', 'T500Display') {
    if (-not (Test-Path "$aqui\$d")) { continue }
    Di "$d $(Puesto $d)"
    foreach ($f in Get-ChildItem "$aqui\$d\*.cer") { certutil -f -addstore Root $f.FullName | Out-Null; certutil -f -addstore TrustedPublisher $f.FullName | Out-Null }
    pnputil /add-driver "$aqui\$d\$d.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }
    if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Di "  FALLO $LASTEXITCODE"; Acaba 'No se ha instalado un driver.' Red }
  }
  Start-Sleep 4; $c = & $clase
  foreach ($n in $nom) { if ($null -ne $val[$n] -and $null -eq (Get-ItemProperty $c).$n) { New-ItemProperty $c $n -PropertyType $(if ($val[$n] -is [int]) { 'DWord' } else { 'MultiString' }) -Value $val[$n] -Force | Out-Null; Di "repuesto $n" } }
  foreach ($n in 'Completa', 'Arranque') { if ($null -ne $era.$n) { Set-ItemProperty $par $n $era.$n -Type DWord } }; if ($null -ne $gdi) { Set-ItemProperty $par GdiCache $gdi -Type DWord }
  if (-not (Test-Path $marca)) { New-Item $marca | Out-Null }; Set-ItemProperty $marca Ventanas "$este $($arranque.ToString('yyyyMMddHHmmss'))"
  $q = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Sigue"
  $aj = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable; $yo = [Security.Principal.WindowsIdentity]::GetCurrent().Name
  Register-ScheduledTask $tarea -Action $q -Settings $aj -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $yo) -Principal (New-ScheduledTaskPrincipal -UserId $yo -LogonType Interactive -RunLevel Highest) -Force -ErrorAction SilentlyContinue | Out-Null
  Write-Host 'INSTALADO.  Al volver a entrar en Windows sigue solo (si no, abre otra vez VENTANAS.cmd).' -ForegroundColor Yellow
  Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit
}

Add-Type -TypeDefinition @'
using System; using System.Text; using System.Threading; using System.Diagnostics; using System.Runtime.InteropServices;
public static class T500Red {
  [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
  [StructLayout(LayoutKind.Sequential)] struct PWR { public byte ac, bat, pct, ahorro; public int a, b; }
  [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW")] static extern bool Lee(int a, int b, ref int v, int f);
  [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW")] static extern bool Pone(int a, int b, IntPtr v, int f);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageTimeoutW(IntPtr h, int m, IntPtr w, string l, int f, int t, out IntPtr r);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr h, out int p);
  [DllImport("kernel32.dll")] static extern bool GetSystemPowerStatus(out PWR p);
  public static int Vivo() { int v = -1; Lee(0x26, 0, ref v, 0); return v; }
  public static void PonVivo(int v) { Pone(0x25, v, IntPtr.Zero, 3); }
  public static void Avisa() { IntPtr r; SendMessageTimeoutW((IntPtr)0xFFFF, 0x1A, IntPtr.Zero, "ImmersiveColorSet", 2, 2000, out r); }
  public static string Luz() { PWR p; GetSystemPowerStatus(out p); return (p.ac == 1 ? "enchufada" : "con bateria") + ", " + p.pct + " %, ahorro " + (p.ahorro == 1 ? "ENCENDIDO" : "apagado"); }
  // tamanos distintos de la ventana de delante; los ratos de mas de 400 ms sin cambios no cuentan (el dedo esta quieto)
  public static string Mide(int seg) {
    var c = Stopwatch.StartNew(); int n = 0, pid = 0, largos = 0; double util = 0, peor = 0, ult = -1; IntPtr hw = IntPtr.Zero; int w = 0, h = 0;
    while (c.Elapsed.TotalSeconds < seg) {
      IntPtr f = GetForegroundWindow(); RECT r; if (GetWindowRect(f, out r)) { int a = r.r - r.l, b = r.b - r.t; double t = c.Elapsed.TotalMilliseconds;
        if (f != hw) { hw = f; w = a; h = b; ult = -1; }
        else if (a != w || b != h) { w = a; h = b; GetWindowThreadProcessId(f, out pid); if (ult >= 0 && t - ult < 400) { double d = t - ult; n++; util += d; if (d > peor) peor = d; if (d > 100) largos++; } ult = t; } }
      Thread.Sleep(1); }
    string q = "?"; try { q = Process.GetProcessById(pid).ProcessName; } catch { }
    return n == 0 ? "no se ha cambiado el tamano" : string.Format("{0}: {1:0} tamanos por segundo ({2} en {3:0.0} s moviendo), el paron mas largo {4:0} ms, {5} de mas de 100 ms", q, n * 1000 / util, n, util / 1000, peor, largos);
  }
}
'@

function Gasto { $g = @{}; foreach ($p in Get-Process) { try { $g[$p.Id] = @($p.ProcessName, $p.TotalProcessorTime.TotalMilliseconds) } catch { } }; return $g }
function Prueba($titulo) {
  Write-Host ''; Write-Host $titulo -ForegroundColor Yellow
  Write-Host 'Se abre el Explorador.  Cambiale el tamano con el DEDO desde una esquina, sin parar, hasta que pite (12 segundos).' -ForegroundColor Green
  Read-Host 'Pulsa Intro' | Out-Null
  Start-Process explorer "$env:windir"; Start-Sleep 5
  $a = Gasto; $t = [Diagnostics.Stopwatch]::StartNew(); $r = [T500Red]::Mide(12); $ms = $t.Elapsed.TotalMilliseconds; $b = Gasto
  Di "  $titulo $r"
  Di "    $(($b.Keys | ForEach-Object { $x = if ($a[$_]) { $a[$_][1] } else { 0 }; [pscustomobject]@{ N = $b[$_][0]; P = 100 * ($b[$_][1] - $x) / $ms } } | Sort-Object P -Descending | Select-Object -First 6 | ForEach-Object { '{0} {1:0}' -f $_.N, $_.P }) -join ', ')"
  [Console]::Beep(700, 300); Write-Host 'Ya: sueltala y cierra esa ventana.' -ForegroundColor Green; Start-Sleep 3
}
Di "######## PROBAR, $(Get-Date -Format 'HH:mm'), encendida desde $($arranque.ToString('HH:mm')); T500Display $(Puesto T500Display), T500Gpu $(Puesto T500Gpu)"
if ((Puesto T500Display) -notmatch ' OK ') { Write-Host 'Esperando a la pantalla (hasta 2 minutos)...'; for ($i = 0; $i -lt 120 -and (Puesto T500Display) -notmatch ' OK '; $i += 5) { Start-Sleep 5 }; Di "  T500Display $(Puesto T500Display)" }
Di "  en vivo $([T500Red]::Vivo()); $([T500Red]::Luz())"
Di "  GdiCache $((Get-ItemProperty $par).GdiCache)"
# quien gasta recien encendida
Write-Host 'Mirando que gasta procesador recien encendida.  NO toques nada durante 1 minuto...' -ForegroundColor Yellow
$srv = Get-CimInstance Win32_Service -ErrorAction SilentlyContinue | Where-Object ProcessId
foreach ($v in 1..4) {
  $a = Gasto; $t = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep 15; $ms = $t.Elapsed.TotalMilliseconds; $b = Gasto
  Di "  minuto $([int]((Get-Date) - $arranque).TotalSeconds) s: $(($b.Keys | ForEach-Object { $x = if ($a[$_]) { $a[$_][1] } else { 0 }; [pscustomobject]@{ I = $_; N = $b[$_][0]; P = 100 * ($b[$_][1] - $x) / $ms } } | Sort-Object P -Descending | Select-Object -First 5 | ForEach-Object { $id = $_.I; $q = @($srv | Where-Object ProcessId -eq $id | ForEach-Object Name) -join '+'; '{0} {1:0} {2}' -f $_.N, $_.P, $(if ($q) { "[$q]" }) }) -join ', ')"
}
if ($Compara) {
  Cache 0; Prueba 'Sin cache:'
  Remove-Item $vale -Force -ErrorAction SilentlyContinue
  Start-Process powershell -WindowStyle Hidden -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Guarda"
  Cache 1
}
Prueba 'Cambiar de tamano:'
$r = Read-Host 'Como se ve?  1 = bien, 2 = con rayas, trozos viejos o parpadeos'
Set-Content $vale 'si'
$q = Read-Host 'Y como va?  1 = mejor que antes, 2 = igual, 3 = peor'
if ($r -ne '1') { Cache 0 }
Di "  se ve: $r; va: $q; GdiCache queda en $((Get-ItemProperty $par).GdiCache)"
if ($r -eq '1') { Acaba 'LISTO.' Green } else { Acaba 'Lo he dejado como antes (cierra las ventanas que se vean mal).' Yellow }
