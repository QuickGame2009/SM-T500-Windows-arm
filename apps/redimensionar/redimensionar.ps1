# Redimensionar ventanas: dibujandose en vivo y sin el marco transparente.  Mide como iba y como va, y se queda como se elija.  No instala nada ni reinicia.
$ErrorActionPreference = 'Continue'
$sal = "$PSScriptRoot\resultado.txt"; $tema = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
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
function Transp { $v = (Get-ItemProperty $tema -ErrorAction SilentlyContinue).EnableTransparency; if ($null -eq $v) { 1 } else { [int]$v } }
function Pon-Todo($vivo, $transp) { [T500Red]::PonVivo($vivo); Set-ItemProperty $tema EnableTransparency $transp -Type DWord; [T500Red]::Avisa(); Start-Sleep 2 }
function Gasto { $g = @{}; foreach ($p in Get-Process) { try { $g[$p.Id] = @($p.ProcessName, $p.TotalProcessorTime.TotalMilliseconds) } catch { } }; return $g }
function Prueba($titulo) {
  Write-Host ''; Write-Host "$titulo" -ForegroundColor Yellow
  Write-Host 'Al pulsar Intro se abre el Explorador.  Cambiale el tamano con el DEDO, cogiendolo de una esquina, sin parar, 15 segundos.' -ForegroundColor Green
  Read-Host 'Pulsa Intro' | Out-Null
  Start-Process explorer "$env:windir"; Start-Sleep 3
  $a = Gasto; $t = [Diagnostics.Stopwatch]::StartNew(); $m = [T500Red]::Mide(15); $ms = $t.Elapsed.TotalMilliseconds; $b = Gasto
  Di "  $titulo $m"
  $srv = Get-CimInstance Win32_Service -ErrorAction SilentlyContinue | Where-Object ProcessId
  $b.Keys | ForEach-Object { $x = if ($a[$_]) { $a[$_][1] } else { 0 }; [pscustomobject]@{ Id = $_; N = $b[$_][0]; P = 100 * ($b[$_][1] - $x) / $ms } } | Sort-Object P -Descending | Select-Object -First 9 | ForEach-Object {
    $id = $_.Id; $q = @($srv | Where-Object ProcessId -eq $id | ForEach-Object Name) -join '+'; Di ('    {0,5:0.0} % de un nucleo  {1} {2}' -f $_.P, $_.N, $q) }
  [Console]::Beep(800, 200); Write-Host 'Ya esta: puedes soltarla.' -ForegroundColor Green
}

Set-Content $sal "REDIMENSIONAR, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
$v0 = [T500Red]::Vivo(); $t0 = Transp
Di "  al empezar: dibujar el contenido al arrastrar $v0, transparencia $t0; $([T500Red]::Luz())"
Di "  acoplar ventanas: $((Get-ItemProperty 'HKCU:\Control Panel\Desktop').WindowArrangementActive); efectos: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\VisualEffects' -ErrorAction SilentlyContinue).VisualFXSetting)"
Prueba '1 de 2, como la tienes ahora:'
Pon-Todo 1 0
Prueba '2 de 2, dibujada en vivo y sin transparencia:'
$r = Read-Host 'Como la quieres?  1 = la nueva (la segunda), 2 = como estaba, 3 = en vivo pero CON transparencia'
if ($r -eq '2') { Pon-Todo $v0 $t0 } elseif ($r -eq '3') { Pon-Todo 1 1 }
Di "  elegido: $r; queda: en vivo $([T500Red]::Vivo()), transparencia $(Transp)"
Write-Host "LISTO.  Mandame resultado.txt (en $PSScriptRoot)." -ForegroundColor Green
