# Instala el sonido (T500Dsp: el ADSP; T500Audio: la tarjeta de sonido de Windows) y lo prueba.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Aparato($d) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1 }
function Version($d) { $v = Aparato $d; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status) $($v.Problem)" } else { 'no esta' } }
function Fin($t, $color) {
    foreach ($f in 'T500Dsp.log', 'T500Audio.log') { Di "######## $f"; Get-Content "$env:windir\$f" -ErrorAction SilentlyContinue | Select-Object -Last 300 | ForEach-Object { Add-Content $sal "  $_" } }
    Di '######## tarjetas y salidas de sonido'; Get-PnpDevice -PresentOnly -Class MEDIA, AudioEndpoint -ErrorAction SilentlyContinue | ForEach-Object { Di "  $($_.Status) $($_.Problem) $($_.FriendlyName) [$($_.InstanceId)]" }
    foreach ($r in 'Microsoft-Windows-Audio/Operational', 'Microsoft-Windows-Audio/PlaybackManager') { Di "######## $r"; Get-WinEvent -FilterHashtable @{ LogName = $r; StartTime = (Get-Date).AddMinutes(-20) } -MaxEvents 40 -ErrorAction SilentlyContinue | ForEach-Object { Add-Content $sal "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $($_.Message -replace '\s+', ' ')" } }
    Di "  servicios: $((Get-Service Audiosrv, AudioEndpointBuilder | ForEach-Object { "$($_.Name) $($_.Status)" }) -join ', ')"
    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = (Get-Date).AddHours(-1) } -ErrorAction SilentlyContinue | Where-Object Message -match 'audiodg|audiosrv' | Select-Object -First 5 | ForEach-Object { Di "  $($_.TimeCreated.ToString('HH:mm:ss')) $($_.Message -replace '\s+', ' ')" }
    Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path $sal
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.zip.' -ForegroundColor Green; exit
}
function Reinicia($t) { Write-Host $t -ForegroundColor Yellow; Write-Host 'Guarda tus cosas.  Despues abre OTRA VEZ este archivo.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
Add-Type -TypeDefinition @'
using System; using System.Text; using System.Threading; using System.Runtime.InteropServices;
[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IEnum { [PreserveSig] int Todas(int f, int e, out IntPtr c); [PreserveSig] int Defecto(int f, int r, out IDisp d); }
[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IDisp { [PreserveSig] int Activa(ref Guid i, int c, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); [PreserveSig] int Prop(int a, out IntPtr p); [PreserveSig] int Id([MarshalAs(UnmanagedType.LPWStr)] out string s); [PreserveSig] int Estado(out int e); }
[ComImport, Guid("1CB9AD4C-DBFA-4c32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface ICli {
  [PreserveSig] int Initialize(int modo, int marcas, long dur, long per, IntPtr f, IntPtr g); [PreserveSig] int GetBufferSize(out uint n); [PreserveSig] int GetStreamLatency(out long n); [PreserveSig] int GetCurrentPadding(out uint n); [PreserveSig] int IsFormatSupported(int m, IntPtr f, out IntPtr c);
  [PreserveSig] int GetMixFormat(out IntPtr f); [PreserveSig] int GetDevicePeriod(out long a, out long b); [PreserveSig] int Start(); [PreserveSig] int Stop(); [PreserveSig] int Reset(); [PreserveSig] int SetEventHandle(IntPtr h); [PreserveSig] int GetService(ref Guid i, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[ComImport, Guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IPone { [PreserveSig] int GetBuffer(uint n, out IntPtr p); [PreserveSig] int ReleaseBuffer(uint n, uint m); }
[ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)] interface IVol { [PreserveSig] int a(IntPtr p); [PreserveSig] int b(IntPtr p); [PreserveSig] int c(out uint n); [PreserveSig] int d(float f, ref Guid g); [PreserveSig] int Pon(float f, ref Guid g); [PreserveSig] int e(out float f); [PreserveSig] int Da(out float f); }
public static class Son {
  static IDisp Dis() { var e = (IEnum)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("BCDE0395-E52F-467C-8E3D-C4579291692E"))); IDisp d; return e.Defecto(0, 0, out d) == 0 ? d : null; }
  static object Da(IDisp d, string g) { Guid i = new Guid(g); object o; return d.Activa(ref i, 23, IntPtr.Zero, out o) == 0 ? o : null; }
  public static string Cual() { var d = Dis(); if (d == null) return ""; string s; d.Id(out s); return s; }
  public static string Volumen(float v) { try { var d = Dis(); if (d == null) return "sin salida"; var o = (IVol)Da(d, "5CDF2C82-841E-4546-9722-0CF74078229A"); Guid g = Guid.Empty; float antes, luego; o.Da(out antes); int h = o.Pon(v, ref g); o.Da(out luego); return string.Format("volumen {0:0.00} -> {1:0.00} ({2:X8})", antes, luego, h); } catch (Exception e) { return e.Message; } }
  // abre la salida y manda silencio 1 segundo.  modo 0: compartido (lo normal); 1: solo para nosotros
  public static bool Bien;
  public static string Prueba(int modo) {
    var s = new StringBuilder(); Bien = false;
    try {
      var d = Dis(); if (d == null) return "no hay salida por defecto"; var c = (ICli)Da(d, "1CB9AD4C-DBFA-4c32-B178-C2F568A703B2"); if (c == null) return "no se activa"; IntPtr f; int h; long a = 0, b = 0;
      h = c.GetMixFormat(out f); s.AppendFormat("formato {0:X8}", h);
      if (h == 0) s.AppendFormat(" (etiqueta {0:X}, {1} canales, {2} Hz, {3} bits)", (ushort)Marshal.ReadInt16(f), Marshal.ReadInt16(f, 2), Marshal.ReadInt32(f, 4), Marshal.ReadInt16(f, 14));
      h = c.GetDevicePeriod(out a, out b); s.AppendFormat("; periodo {0:X8} {1}/{2}", h, a, b);
      if (modo == 1) { f = Marshal.AllocHGlobal(18); short[] w = { 1, 2 }; Marshal.Copy(w, 0, f, 2); Marshal.WriteInt32(f, 4, 48000); Marshal.WriteInt32(f, 8, 192000); Marshal.WriteInt16(f, 12, 4); Marshal.WriteInt16(f, 14, 16); Marshal.WriteInt16(f, 16, 0); }
      h = c.Initialize(modo, 0, modo == 1 ? 1000000 : 2000000, 0, f, IntPtr.Zero); s.AppendFormat("; abrir {0:X8}", h); if (h != 0) return s.ToString();
      uint n = 0, q = 0; h = c.GetBufferSize(out n); s.AppendFormat("; memoria {0}", n); Guid i = new Guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"); object o; h = c.GetService(ref i, out o); var p = (IPone)o; IntPtr z; h = p.GetBuffer(n, out z); if (h == 0) p.ReleaseBuffer(n, 2);
      h = c.Start(); s.AppendFormat("; empezar {0:X8}", h); long hechos = 0; if (h == 0) { for (int k = 0; k < 100; k++) { Thread.Sleep(10); if (c.GetCurrentPadding(out q) != 0) break; if (n > q) { hechos += n - q; if (p.GetBuffer(n - q, out z) == 0) p.ReleaseBuffer(n - q, 2); } } }
      c.Stop(); Bien = hechos > 24000; s.AppendFormat("; gastadas {0} muestras en 1 s: {1}", hechos, Bien ? "BIEN" : "MAL"); Marshal.ReleaseComObject(c);
    } catch (Exception e) { s.Append("; " + e.Message); }
    return s.ToString();
  }
}
'@
function Wav($ruta, $notas) {   # notas: frecuencia izquierda, frecuencia derecha, segundos
    $m = New-Object IO.MemoryStream; $b = New-Object IO.BinaryWriter $m
    foreach ($n in $notas) { $t = [int](48000 * $n[2]); for ($i = 0; $i -lt $t; $i++) { $e = [Math]::Min(1, [Math]::Min($i, $t - $i) / 2400.0) * 8000
        foreach ($f in $n[0], $n[1]) { $b.Write([int16]$(if ($f) { $e * [Math]::Sin(6.283185307 * $f * $i / 48000) } else { 0 })) } } }
    $d = $m.ToArray(); $s = New-Object IO.BinaryWriter ([IO.File]::Create($ruta)); $s.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $s.Write([int](36 + $d.Length)); $s.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt ')); $s.Write(16)
    $s.Write([int16]1); $s.Write([int16]2); $s.Write(48000); $s.Write(192000); $s.Write([int16]4); $s.Write([int16]16); $s.Write([Text.Encoding]::ASCII.GetBytes('data')); $s.Write([int]$d.Length); $s.Write($d); $s.Close()
}
Set-Content $sal "SONIDO, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))" -Encoding UTF8

$nueva = (Get-FileHash "$aqui\T500Dsp\T500Dsp.sys").Hash; $puesta = (Get-ItemProperty 'HKLM:\SOFTWARE\T500' -ErrorAction SilentlyContinue).Sonido
if ($puesta -ne $nueva) {
    Di '######## INSTALAR'
    Write-Host 'Cierra lo que use sonido.  Al acabar hay que reiniciar una vez.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para instalar' | Out-Null
    foreach ($c in Get-ChildItem "$aqui\T500Dsp\*.cer", "$aqui\T500Audio\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    $fw = "$env:windir\T500Dsp"; New-Item -ItemType Directory $fw -Force | Out-Null; Copy-Item "$aqui\firmware\*" $fw -Force
    Set-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Power' HiberbootEnabled 0 -Type DWord -ErrorAction SilentlyContinue
    Di "  $([Son]::Volumen(0.1))"      # antes de reiniciar: el tope de los amplificadores sube 12 dB
    Stop-Service Audiosrv -Force -ErrorAction SilentlyContinue
    foreach ($d in 'T500Audio', 'T500Dsp') { & "$aqui\T500Instalar.exe" quitar "ROOT\$d" | Out-Null }
    if (Test-Path $par) { Set-ItemProperty $par Paso 0 -Type DWord; Remove-ItemProperty $par Hecho, Probar, Volumen -ErrorAction SilentlyContinue }
    $pa = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Audio\Parameters'; if (Test-Path $pa) { Remove-Item $pa -Recurse -Force }
    foreach ($d in 'T500Dsp', 'T500Audio') { & "$aqui\T500Instalar.exe" instalar "$aqui\$d\$d.inf" "ROOT\$d" | ForEach-Object { Di "  $_" }; Di "  $d $(Version $d)" }
    Start-Service Audiosrv -ErrorAction SilentlyContinue
    if (-not (Aparato T500Dsp) -or -not (Aparato T500Audio)) { Fin 'No se ha instalado bien.' Red }
    if (-not (Test-Path 'HKLM:\SOFTWARE\T500')) { New-Item 'HKLM:\SOFTWARE\T500' | Out-Null }; Set-ItemProperty 'HKLM:\SOFTWARE\T500' Sonido $nueva
    Remove-Item "$env:windir\T500Dsp.log", "$env:windir\T500Audio.log" -Force -ErrorAction SilentlyContinue
    Reinicia 'INSTALADO.  Ahora hay que reiniciar, para ver que el sonido arranca solo.'
}
$recien = $false
Di "T500Dsp $(Version T500Dsp); T500Audio $(Version T500Audio)"
$paso = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Paso
Write-Host 'Esperando a que arranque el ADSP...'; $t = [Diagnostics.Stopwatch]::StartNew()
while (-not ($h = (Get-ItemProperty $par -ErrorAction SilentlyContinue).Hecho) -and $t.Elapsed.TotalSeconds -lt 120) { Start-Sleep 1 }
Di "ADSP: $h a los $([int]$t.Elapsed.TotalSeconds) s"
$ultimo = (Get-Content "$env:windir\T500Dsp.log" -ErrorAction SilentlyContinue | Select-Object -Last 12) -join ' '
if ($h -ne 1) {
    if ($ultimo -match 'reiniciala') { Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue; Reinicia 'El ADSP ya se habia usado desde que encendiste la tablet: hay que reiniciar una vez.' }
    if ($ultimo -match 'se corto en el paso') { Set-ItemProperty $par Paso 0 -Type DWord }
    Fin 'El ADSP no ha quedado listo.' Red
}
function Salida { for ($i = 0; $i -lt 15 -and -not [Son]::Cual(); $i++) { Start-Sleep 1 }; Start-Sleep 1; Di "  $([Son]::Volumen(0.1))" }
Di '######## PROBAR'
Di "arranque solo: $(if ($recien) { 'no, recien instalado' } else { 'si' })"
Salida; [void][Son]::Volumen(0.1); Di "  $([Son]::Volumen(0.1))"
Di "  compartido: $([Son]::Prueba(0))"; if (-not [Son]::Bien) { Fin 'Windows no consigue reproducir.' Red }
$w = "$env:TEMP\t500sonido.wav"; Wav $w @(@(523, 0, 2.5), @(0, 0, 0.7), @(0, 523, 2.5), @(0, 0, 0.7), @(523, 659, 0.4), @(659, 784, 0.4), @(784, 1047, 0.9))
Write-Host 'Pon la tablet apaisada, con la pantalla derecha.  Va a sonar, con el volumen al 10 %: una nota larga SOLO a la izquierda, otra SOLO a la derecha, y tres con todos.' -ForegroundColor Green
Write-Host 'Para notarlo, tapa con la mano los altavoces de un lado y luego los del otro.' -ForegroundColor Green
do {
    Read-Host 'Pulsa Intro para empezar' | Out-Null
    try { (New-Object Media.SoundPlayer $w).PlaySync() } catch { Di "NO SE REPRODUCE: $_" }
    $r = Read-Host 'Los lados?  1 = primero izquierda y luego derecha, 2 = al reves, 3 = sonaba por los dos a la vez, 4 = no se oye, 5 = repetir'
} while ($r -eq '5')
Di "lados: $r"
Write-Host 'Ahora un video en Edge, subiendo el volumen poco a poco: ahora puede sonar bastante mas fuerte.  Deja esta ventana abierta.' -ForegroundColor Green
Di "maximo: $(Read-Host 'Al maximo?  1 = bien de fuerza y limpio, 2 = fuerte pero distorsiona, 3 = sigue flojo, 4 = demasiado, 5 = no lo he probado')"
Fin 'LISTO.' Green
