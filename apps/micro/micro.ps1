# micro.ps1 - prueba de los microfonos (T500Dsp, fase 1).  Lo abre PROBAR.cmd
$ErrorActionPreference = 'SilentlyContinue'; $aqui = $PSScriptRoot; $d = 'C:\T500\drivers'; $par = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp\Parameters'
$bueno = (Get-FileHash "$aqui\drivers\T500Dsp\T500Dsp.sys").Hash
function Puesto { $i = (Get-ItemProperty HKLM:\SYSTEM\CurrentControlSet\Services\T500Dsp).ImagePath -replace '^\\SystemRoot', $env:windir -replace '^\\\?\?\\', '' -replace '^system32', "$env:windir\system32"; return (Get-FileHash $i).Hash -eq $bueno }
if (-not (Puesto)) {
  Write-Host 'PRIMERA PARTE: instalar los drivers' -ForegroundColor Yellow
  New-Item -ItemType Directory $d -Force | Out-Null; Copy-Item "$aqui\drivers\*" $d -Recurse -Force
  Set-ItemProperty $par Pruebas 1 -Type DWord
  $env:T500_SIN_PAUSA = '1'
  & cmd.exe /c "`"$d\instalar.cmd`" T500Rpm T500Dsp" | Out-Host
  Write-Host ''; Write-Host 'REINICIA la tablet.  Al entrar, deja que termine la ventana que sale sola, y abre otra vez PROBAR.cmd.' -ForegroundColor Green
  return
}
if ((Get-ItemProperty $par).Hecho -ne 1) { Write-Host 'El sonido todavia no esta en marcha.  Espera un minuto y vuelve a abrir PROBAR.cmd (si acabas de instalar, reinicia antes).' -ForegroundColor Yellow; return }
if ((Get-ItemProperty $par).Pruebas -ne 1) { Set-ItemProperty $par Pruebas 1 -Type DWord; Write-Host 'Preparado.  REINICIA la tablet y abre otra vez PROBAR.cmd.' -ForegroundColor Green; return }
$enc = ((Get-Date) - (Get-CimInstance Win32_OperatingSystem).LastBootUpTime).TotalSeconds; if ($enc -lt 60) { Write-Host 'Esperando a que acabe de arrancar...'; Start-Sleep ([int](60 - $enc)) }
Write-Host 'SEGUNDA PARTE: grabar' -ForegroundColor Yellow
Write-Host 'Si suena algo, se callara un momento.  Al pulsar Intro, HABLA SIN PARAR (cuenta en voz alta) hasta que diga BASTA.  La tablet se quedara parada un momento.'
[void](Read-Host 'Pulsa Intro')
$wav = "$env:windir\T500Dsp-micro.wav"; Remove-Item $wav -Force
Set-ItemProperty $par MicroHecho 0 -Type DWord; Set-ItemProperty $par Micro 1 -Type DWord
for ($i = 0; $i -lt 15 -and -not ($h = (Get-ItemProperty $par).MicroHecho); $i++) { Write-Host -NoNewline '.'; Start-Sleep 1 }
Write-Host ''; Write-Host 'BASTA.' -ForegroundColor Green
$z = Join-Path ([Environment]::GetFolderPath('Desktop')) 'micro.zip'; $t = "$env:TEMP\micro-t500"; Remove-Item $z, $t -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
"Resultado $h, $(Get-Date)", (Get-ItemProperty $par | Select-Object * -Exclude PS* | Format-List | Out-String), (Get-PnpDevice -PresentOnly | Where-Object Service -eq 'SensorsHIDClassDriver' | Format-Table Status, Problem, InstanceId -AutoSize | Out-String -Width 200) | Set-Content "$t\resultado.txt" -Encoding UTF8
foreach ($f in "$env:windir\T500Dsp.log", "$env:windir\T500Rpm.log", "$env:windir\T500Audio.log", "$d\instalar-sonido.txt", $wav) { if (Test-Path $f) { if ($f -like '*.log') { Get-Content $f -Tail 3000 | Set-Content "$t\$(Split-Path $f -Leaf)" -Encoding UTF8 } else { Copy-Item $f $t } } }
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
if ($h -eq 1) {
  Write-Host 'HA GRABADO.  Vas a oirlo (izquierda, el microfono principal; derecha, el segundo):' -ForegroundColor Green
  Start-Sleep 1; (New-Object Media.SoundPlayer $wav).PlaySync()
} else { Write-Host "No ha grabado (se ha quedado en el paso $h)." -ForegroundColor Red }
Write-Host 'Manda micro.zip, que esta en el Escritorio.  Lleva tu voz grabada: no lo publiques.'
