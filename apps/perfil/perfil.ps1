# En que se le va el tiempo a una ventana al cambiarla de tamano: graba 10 segundos lo que hace el procesador.  No instala nada ni reinicia.
param([switch]$Auto)      # Auto: sin dedo, para probarlo en GitHub
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $etl = "$aqui\perfil.etl"
function Di($x) { Write-Host $x; Add-Content $sal $x -Encoding UTF8 }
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

if ($Auto) { Add-Type -TypeDefinition 'using System; using System.Threading; using System.Runtime.InteropServices; public static class T500Auto { [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow(); [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int t, int f); public static void Va(int ms) { var t = new Thread(() => { var c = System.Diagnostics.Stopwatch.StartNew(); int i = 0; while (c.ElapsedMilliseconds < ms) { i++; SetWindowPos(GetForegroundWindow(), IntPtr.Zero, 0, 0, 600 + i * 7 % 400, 400 + i * 5 % 300, 0x16); Thread.Sleep(16); } }); t.IsBackground = true; t.Start(); } }' }
Remove-Item "$aqui\resultado.*", $etl -Force -ErrorAction SilentlyContinue
Set-Content $sal "PERFIL, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), $([Environment]::OSVersion.Version)" -Encoding UTF8
Di "  en vivo $([T500Red]::Vivo()); $([T500Red]::Luz())"
foreach ($f in 'T500D3D.dll', 'T500D3D_arm64.dll', 'T500D3D_x64.dll') { $p = Get-Item "$env:windir\System32\$f" -ErrorAction SilentlyContinue; if ($p) { Di "  $f`: $($p.Length) bytes, $($p.LastWriteTime.ToString('yyyy-MM-dd HH:mm')), $((Get-FileHash $p.FullName).Hash.Substring(0, 16))" } }
foreach ($n in 'T500Gpu', 'T500Display') { $d = Get-Item "$env:windir\System32\drivers\$n.sys" -ErrorAction SilentlyContinue; if ($d) { Di "  $n`: $($d.Length) bytes, $($d.LastWriteTime.ToString('yyyy-MM-dd HH:mm'))" } }
if (-not $Auto) {
  Write-Host 'Cierra el Administrador de tareas y lo demas que tengas abierto.' -ForegroundColor Yellow
  Write-Host 'Al pulsar Intro se abre el Explorador.  Cuando PITE, cambiale el tamano con el DEDO desde una esquina, sin parar, 10 segundos, hasta el segundo pitido.' -ForegroundColor Green
  Read-Host 'Pulsa Intro' | Out-Null
}
# quien gasta procesador antes de empezar, con el nombre de sus servicios
Write-Host 'Mirando quien gasta procesador (8 segundos)...'
Di "  encendida desde hace $([int]((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalMinutes) minutos; GdiCache $((Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Display\Parameters' -ErrorAction SilentlyContinue).GdiCache)"
$g0 = @{}; Get-Process | ForEach-Object { try { $g0[$_.Id] = $_.TotalProcessorTime.TotalMilliseconds } catch { } }; $t0 = [Diagnostics.Stopwatch]::StartNew(); Start-Sleep 8
$srv = Get-CimInstance Win32_Service -ErrorAction SilentlyContinue | Where-Object ProcessId; $ms = $t0.Elapsed.TotalMilliseconds
Get-Process | ForEach-Object { try { if ($null -ne $g0[$_.Id]) { [pscustomobject]@{ I = $_.Id; N = $_.ProcessName; P = 100 * ($_.TotalProcessorTime.TotalMilliseconds - $g0[$_.Id]) / $ms } } } catch { } } | Sort-Object P -Descending | Select-Object -First 8 | ForEach-Object { $id = $_.I; Di ('    {0,5:0.0} %  {1} ({2}) {3}' -f $_.P, $_.N, $id, (@($srv | Where-Object ProcessId -eq $id | ForEach-Object Name) -join '+')) }
wpr.exe -cancel 2>&1 | Out-Null
Start-Process explorer "$env:windir"; Start-Sleep 5
$o = wpr.exe -start "$aqui\t500.wprp!T500" -filemode 2>&1; $c = $LASTEXITCODE
if ($c) { Di "  no se puede grabar: $c $o" }
if ($Auto) { [T500Auto]::Va(10000) } else { [Console]::Beep(1000, 300) }
Di "  $([T500Red]::Mide(10))"
if (-not $Auto) { [Console]::Beep(600, 300); Write-Host 'Ya esta: puedes soltarla.  Guardando, tarda un poco...' -ForegroundColor Green }
$o = wpr.exe -stop $etl -skipPdbGen 2>&1; Di "  guardar: $LASTEXITCODE $(($o | Out-String) -replace '\s+', ' ')"
Get-Content "$env:windir\T500Gpu.log" -Tail 40 -ErrorAction SilentlyContinue | ForEach-Object { Add-Content $sal "    $_" -Encoding UTF8 }
Di "  grabacion: $([int]((Get-Item $etl -ErrorAction SilentlyContinue).Length / 1MB)) MB"
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path @(Get-Item $sal, $etl -ErrorAction SilentlyContinue | ForEach-Object FullName)
Remove-Item $etl -Force -ErrorAction SilentlyContinue
Write-Host "LISTO.  Mandame resultado.zip ($([int]((Get-Item "$aqui\resultado.zip").Length / 1MB)) MB, en $aqui)." -ForegroundColor Green
