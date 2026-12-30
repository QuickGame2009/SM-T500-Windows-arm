@echo off
rem micro-usb.cmd - compara el microfono de arriba con el que hay junto al USB-C y deja puesto el de arriba.  No hay que reiniciar.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "iex (([IO.File]::ReadAllText('%~f0') -split ('#P'+'S#'))[1])"
pause
exit /b
#PS#
$ErrorActionPreference = 'SilentlyContinue'; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'; $sal = Join-Path ([Environment]::GetFolderPath('Desktop')) 'micro-usb.txt'
Add-Type -Namespace T500 -Name Mci -MemberDefinition '[DllImport("winmm.dll", CharSet = CharSet.Unicode)] public static extern int mciSendStringW(string c, System.Text.StringBuilder r, int n, IntPtr h); [DllImport("winmm.dll")] public static extern int waveInGetNumDevs();'
$script:sale = @()
function Mci($c) { $b = New-Object Text.StringBuilder 256; $e = [T500.Mci]::mciSendStringW($c, $b, 256, [IntPtr]::Zero); if ($e) { $script:sale += "MCI: $c -> error $e" }; return $e }
function Empieza { [void](Mci 'open new type waveaudio alias m'); [void](Mci 'set m time format ms bitspersample 16 channels 2 samplespersec 48000 bytespersec 192000 alignment 4'); return (Mci 'record m') }
function Acaba($f) { [void](Mci 'stop m'); [void](Mci "save m `"$f`""); [void](Mci 'close m') }
function Nivel($f) {
  if (-not (Test-Path $f)) { return -1 }
  $b = [IO.File]::ReadAllBytes($f); $max = 0; $r = @(0, 0)
  foreach ($c in 0, 1) {
    $p = 0; $s = 0.0; $n = 0; for ($i = 44 + 2 * $c; $i + 1 -lt $b.Length; $i += 16) { $v = [Math]::Abs([int][BitConverter]::ToInt16($b, $i)); if ($v -gt $p) { $p = $v }; $s += $v * $v; $n++ }
    if ($n) { $r[$c] = [int][Math]::Sqrt($s / $n) }; if ($p -gt $max) { $max = $p }
    $script:sale += "$(Split-Path $f -Leaf), $(('izquierda (AMIC3)', 'derecha (AMIC1, arriba)')[$c]): pico $p, medio $($r[$c]), $n muestras"
  }
  Write-Host "   nivel del de arriba: $($r[1]); del otro: $($r[0])"; return $max
}

if (-not [T500.Mci]::waveInGetNumDevs()) { Write-Host 'Windows no ve el microfono: instala antes micro-4.zip.' -ForegroundColor Red; return }
Set-ItemProperty $par MicUsa 0 -Type DWord; Set-ItemProperty $par MicDb 12 -Type DWord; Start-Sleep 3
function Prueba($que, $n) { [void](Read-Host "$que  Pulsa Intro y habla 3 segundos"); $f = "$env:TEMP\micro-usb-$n.wav"; [void](Empieza); Start-Sleep 3; Acaba $f; $script:r = $null; [void](Nivel $f); Remove-Item $f; Start-Sleep 1; Write-Host '   BASTA.' }
Write-Host 'Pon la misma voz las dos veces, con la boca a un palmo.' -ForegroundColor Yellow
Prueba '1. Habla hacia el borde de arriba.' 1
Prueba '2. Habla hacia el conector USB-C (sin cable puesto).' 2
# de momento, el de arriba por los dos lados y algo mas alto
Start-Sleep 3; Set-ItemProperty $par MicUsa 1 -Type DWord; Set-ItemProperty $par MicDb 20 -Type DWord
$script:sale | Set-Content $sal -Encoding UTF8; Get-Content $sal
Write-Host 'Hecho.  Windows usa ahora el microfono de arriba por los dos lados, mas alto.  Pruebalo con la Grabadora de sonidos.' -ForegroundColor Green
Write-Host 'Manda micro-usb.txt, que esta en el Escritorio (solo lleva numeros, sin voz).'
