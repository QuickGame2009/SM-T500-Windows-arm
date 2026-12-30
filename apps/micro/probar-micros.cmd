@echo off
rem probar-micros.cmd - grabar y oir cada microfono por separado.  No hay que reiniciar, y al salir lo deja todo como estaba.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "iex (([IO.File]::ReadAllText('%~f0') -split ('#P'+'S#'))[1])"
pause
exit /b
#PS#
$ErrorActionPreference = 'SilentlyContinue'; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'
Add-Type -TypeDefinition @'
using System; using System.IO; using System.Text; using System.Runtime.InteropServices;
public static class Mic {
  [DllImport("winmm.dll", CharSet = CharSet.Unicode)] static extern int mciSendStringW(string c, StringBuilder r, int n, IntPtr h);
  [DllImport("winmm.dll")] public static extern int waveInGetNumDevs();
  public static int M(string c) { return mciSendStringW(c, null, 0, IntPtr.Zero); }
  public static int Nivel, Pico; public static double Sube;
  public static void Mide(string f) {       // mide el lado izquierdo y lo sube para poder oirlo
    byte[] b = File.ReadAllBytes(f); double s = 0; int n = 0; Pico = 0;
    for (int i = 44 + 4 * 24000; i + 3 < b.Length; i += 4) { int v = Math.Abs((int)BitConverter.ToInt16(b, i)); if (v > Pico) Pico = v; s += (double)v * v; n++; }
    Nivel = n > 0 ? (int)Math.Sqrt(s / n) : 0; Sube = Nivel > 0 ? Math.Min(30.0, Math.Max(1.0, 2500.0 / Nivel)) : 1;
    for (int i = 44; i + 1 < b.Length; i += 2) { double v = BitConverter.ToInt16(b, i) * Sube; short q = (short)Math.Max(-32768, Math.Min(32767, v)); b[i] = (byte)q; b[i + 1] = (byte)(q >> 8); }
    File.WriteAllBytes(f, b);
  }
}
'@
if (-not [Mic]::waveInGetNumDevs()) { Write-Host 'Windows no ve el microfono: instala antes micro-4.zip o posterior.' -ForegroundColor Red; return }
$antes = Get-ItemProperty $par; $f = "$env:TEMP\probar-micros.wav"
while ($true) {
  Write-Host ''; Write-Host '  1 = solo el de ARRIBA      2 = solo el OTRO (junto al USB-C)      Intro = salir' -ForegroundColor Yellow
  $q = Read-Host 'Cual pruebo'
  if (-not $q) { break }; if ($q -notin '1', '2') { continue }
  Set-ItemProperty $par MicUsa $(if ($q -eq '1') { 1 } else { 3 }) -Type DWord
  Write-Host 'Preparando...'; Start-Sleep 3
  [void][Mic]::M('open new type waveaudio alias m'); [void][Mic]::M('set m time format ms bitspersample 16 channels 2 samplespersec 48000 bytespersec 192000 alignment 4')
  $e = [Mic]::M('record m'); Start-Sleep -Milliseconds 500; Write-Host 'HABLA (4 segundos)' -ForegroundColor Green; Start-Sleep 4
  [void][Mic]::M('stop m'); [void][Mic]::M("save m `"$f`""); [void][Mic]::M('close m')
  if ($e -or -not (Test-Path $f)) { Write-Host "No se ha podido grabar (error $e)." -ForegroundColor Red; continue }
  [Mic]::Mide($f); Write-Host "Nivel $([Mic]::Nivel), pico $([Mic]::Pico).  Ahora te oyes (subido $([Math]::Round([Mic]::Sube, 1)) veces):"
  (New-Object Media.SoundPlayer $f).PlaySync(); Remove-Item $f
}
if ($null -ne $antes.MicUsa) { Set-ItemProperty $par MicUsa $antes.MicUsa -Type DWord } else { Remove-ItemProperty $par MicUsa }
