# micro.ps1 - el microfono en Windows (T500Audio y T500Dsp).  Lo abre PROBAR.cmd
$ErrorActionPreference = 'SilentlyContinue'; $aqui = $PSScriptRoot; $d = 'C:\T500\drivers'; $srv = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $par = "$srv\T500Dsp\Parameters"
function Puesto($n) { $i = (Get-ItemProperty "$srv\$n").ImagePath -replace '^\\SystemRoot', $env:windir -replace '^\\\?\?\\', '' -replace '^system32', "$env:windir\system32"; return (Get-FileHash $i).Hash -eq (Get-FileHash "$aqui\drivers\$n\$n.sys").Hash }
if (-not ((Puesto T500Dsp) -and (Puesto T500Audio))) {
  Write-Host 'PRIMERA PARTE: instalar los drivers' -ForegroundColor Yellow
  New-Item -ItemType Directory $d -Force | Out-Null; Copy-Item "$aqui\drivers\*" $d -Recurse -Force
  Remove-ItemProperty $par MicUsa, MicDb; Set-ItemProperty $par Pruebas 0 -Type DWord; Set-ItemProperty $par Micro 0 -Type DWord
  $env:T500_SIN_PAUSA = '1'
  & cmd.exe /c "`"$d\instalar.cmd`" T500Rpm T500Dsp" | Out-Host
  Write-Host ''; Write-Host 'REINICIA la tablet.  Al entrar, deja que termine la ventana que sale sola, y abre otra vez PROBAR.cmd.' -ForegroundColor Green
  return
}
if ((Get-ItemProperty $par).Hecho -ne 1) { Write-Host 'El sonido todavia no esta en marcha.  Espera un minuto y vuelve a abrir PROBAR.cmd (si acabas de instalar, reinicia antes).' -ForegroundColor Yellow; return }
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
    $script:sale += "$(Split-Path $f -Leaf), $(('izquierda (AMIC1, arriba)', 'derecha (AMIC3)')[$c]): pico $p, medio $($r[$c]), $n muestras"
  }
  Write-Host "   nivel del de arriba: $($r[0]); del otro: $($r[1])"; return $max
}
$t = "$env:TEMP\micro-t500"; Remove-Item $t -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
$hay = [T500.Mci]::waveInGetNumDevs(); $script:sale += "Microfonos que ve Windows: $hay"; $p1 = $p2 = -1; $veces = @()
if ($hay) {
  Write-Host 'SEGUNDA PARTE: grabar con Windows' -ForegroundColor Yellow
  [void](Read-Host 'Pon la tablet delante, a medio metro, sin acercarte a ningun microfono.  Pulsa Intro y habla 3 segundos'); [void](Empieza); Start-Sleep 3; Acaba "$t\1.wav"; Write-Host 'BASTA.  Ahora te oyes; mientras tanto se graba otra vez, no hables.' -ForegroundColor Green
  $p1 = Nivel "$t\1.wav"
  [void](Empieza); (New-Object Media.SoundPlayer "$t\1.wav").PlaySync(); Acaba "$t\2.wav"
  $p2 = Nivel "$t\2.wav"
  Write-Host 'Ahora se enciende y se apaga 4 veces, para ver que siempre vuelve.  Sigue hablando hasta que acabe.' -ForegroundColor Yellow
  $veces = @(); foreach ($i in 3..6) { Start-Sleep 4; [void](Empieza); Start-Sleep -Milliseconds 1500; Acaba "$t\$i.wav"; $veces += Nivel "$t\$i.wav"; if ($i -gt 3) { Remove-Item "$t\$i.wav" } }
}
$z = Join-Path ([Environment]::GetFolderPath('Desktop')) 'micro.zip'; Remove-Item $z -Force
$per = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone', 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone', 'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone\NonPackaged' | ForEach-Object { "permiso: $((Get-ItemProperty $_).Value)" }
"$(Get-Date)", $script:sale, $per, (Get-ItemProperty $par | Select-Object * -Exclude PS* | Format-List | Out-String), (Get-PnpDevice -PresentOnly | Where-Object { $_.Class -in 'AudioEndpoint', 'MEDIA' -or $_.Service -eq 'SensorsHIDClassDriver' } | Format-Table Status, Problem, Class, FriendlyName, InstanceId -AutoSize | Out-String -Width 250) | Set-Content "$t\resultado.txt" -Encoding UTF8
foreach ($f in "$env:windir\T500Dsp.log", "$env:windir\T500Audio.log", "$env:windir\T500Rpm.log") { if (Test-Path $f) { Get-Content $f -Tail 3000 | Set-Content "$t\$(Split-Path $f -Leaf)" -Encoding UTF8 } }
if (Test-Path "$d\instalar-sonido.txt") { Copy-Item "$d\instalar-sonido.txt" $t }
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
if (@($veces | Where-Object { $_ -lt 100 }).Count) { Write-Host "Al volver a encenderlo no siempre graba (picos: $($veces -join ', '))." -ForegroundColor Red } elseif ($p1 -gt 300) { Write-Host "El microfono graba en Windows (nivel $p1; mientras suena, $p2; al repetir, $($veces -join ', '))." -ForegroundColor Green } elseif ($hay) { Write-Host "Windows ve el microfono, pero no graba bien (nivel $p1)." -ForegroundColor Red } else { Write-Host 'Windows no ve ningun microfono.' -ForegroundColor Red }
Write-Host 'Manda micro.zip, que esta en el Escritorio.  Lleva tu voz grabada: no lo publiques.'
