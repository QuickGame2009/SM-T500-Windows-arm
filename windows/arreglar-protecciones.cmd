@echo off
rem arreglar-protecciones.cmd - en la TABLET: si un encendido se corta a medias, algunos drivers se quedan apagados por seguridad.  Dice cuales, los vuelve a
rem activar, guarda los registros en protecciones.zip (Escritorio) y ofrece reiniciar.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText('%~f0'); & ([ScriptBlock]::Create($t.Substring($t.LastIndexOf('#PS#')+4)))"
pause
exit /b
#PS#
$ErrorActionPreference='SilentlyContinue'; $t="$env:TEMP\protecciones"; $z=Join-Path ([Environment]::GetFolderPath('Desktop')) 'protecciones.zip'
Remove-Item $t,$z -Recurse -Force; New-Item -ItemType Directory $t | Out-Null
function Clave($d){"HKLM:\SYSTEM\CurrentControlSet\Services\$d\Parameters"}
function Lee($d,$n,$serie=0){$v=(Get-ItemProperty (Clave $d)).$n; if($null -eq $v){$serie}else{[int]$v}}
# la ultima linea del registro que diga una cosa o la contraria
function Ultima($d,$a,$b){$l=Get-Content "C:\Windows\$d.log" -Tail 4000|Where-Object{$_ -match "$a|$b"}|Select-Object -Last 1; [bool]($l -match $a)}
$script:mal=0; $script:cambios=@(); $lineas=New-Object Collections.ArrayList
function Di($que,$salta,$texto,$poner){
  if(-not (Test-Path (Clave $que[1]))){$l="{0,-26} no esta instalado" -f $que[0]; $c='DarkGray'}
  elseif($salta){$l="{0,-26} HA SALTADO: $texto" -f $que[0]; $c='Yellow'; $script:mal++; foreach($p in $poner){$script:cambios+=,@($que[1],$p[0],$p[1])}}
  else{$l="{0,-26} bien" -f $que[0]; $c='Green'}
  Write-Host $l -ForegroundColor $c; [void]$lineas.Add($l)}
$enc=(Get-CimInstance Win32_OperatingSystem).LastBootUpTime
Write-Host "`nProtecciones de los drivers`n" -ForegroundColor Cyan
$n=Lee T500Dsp Paso
Di @('Sonido','T500Dsp') ($n -ne 0 -or (Lee T500Dsp Cortes) -ge 2) "se corto en el paso $n.  Sin sonido, giro ni brillo automatico" @(@('Paso',0),@('Cortes',0))
Di @('Giro y brillo automatico','T500Dsp') ((Lee T500Dsp FallosSens) -ge 2 -or (Lee T500Dsp CaidasSens) -ge 3) 'apagados' @(@('FallosSens',0),@('CaidasSens',0))
$n=Lee T500Display CompletaCortes; $f=Lee T500Display Fallos
$p=@(@('CompletaCortes',0),@('Fallos',0)); if($n -ge 3){$p+=,@('Completa',2)}
Di @('Grafica (3D)','T500Display') ($n -ge 1 -or $f -ge 3) "este encendido puede ir sin la GPU, y los juegos, lentos ($n)" $p
Di @('Velocidad del procesador','T500Plataforma') ((Lee T500Plataforma CpuReport 1) -eq 0 -or (Ultima T500Plataforma 'GOV:.*este arranque va sin' 'GOV: 30 s sin|GOV: el arranque anterior')) 'no sube sola: todo va lento' @(@('CpuReport',1),@('CpuGovGuard',0),@('CpuGuard',0))
Di @('Brillo','T500Plataforma') ((Lee T500Plataforma BrilloStage 2) -eq 1) 'la barra de brillo no hace nada' @(@('BrilloStage',2),@('BrilloGuard',0))
Di @('Wi-Fi','T500Wifi') ((Lee T500Wifi Fallos) -ge 2) 'apagado' @(@('Fallos',0),@('Paso',0))
Di @('Bateria y carga','T500Pmic') ((Lee T500Pmic PmicDiag 1) -eq 0) 'sin porcentaje ni carga rapida' @(@('PmicDiag',1),@('PmicGuard',0))
Di @('Video por hardware','T500Venus') ((Lee T500Venus Paso) -ne 0 -and (Select-String 'C:\Windows\T500Venus.log' -Pattern 'la vez anterior Windows se corto' -Quiet)) 'los videos van por el procesador' @(,@('Paso',0))
$r=@("$(Get-Date)   encendida $enc")+$lineas+@('')
foreach($d in 'T500Dsp','T500Display','T500Plataforma','T500Wifi','T500Pmic','T500Venus','T500Gpu'){$k=Get-Item (Clave $d); foreach($v in $k.GetValueNames()){if($v -match 'Paso|Fallos|Caidas|Cortes|Guard|Hecho|Completa|Arranque|Diag|Stage|CwBus|Xhci|CpuGov|CpuReport'){$r+="$d  $v = $($k.GetValue($v))"}}}
$r+=Get-PnpDevice|Where-Object Service -like 'T500*'|ForEach-Object{"$($_.Status)  $($_.Problem)  $($_.Service)"}
$r+=Get-WinEvent -FilterHashtable @{LogName='System';Id=41,1001,6005,6006,6008,1074;StartTime=(Get-Date).AddHours(-24)}|Sort-Object RecordId|ForEach-Object{"$($_.TimeCreated.ToString('dd HH:mm:ss'))  $($_.Id)  $(($_.Message -replace '\s+',' '))"}
foreach($n in 'T500Dsp','T500Audio','T500Rpm','T500Display','T500Gpu','T500Plataforma','T500Venus'){Get-Content "C:\Windows\$n.log" -Tail 4000|Set-Content "$t\$n.log"}
Write-Host ''
if($mal){
  foreach($c in $cambios){Set-ItemProperty (Clave $c[0]) $c[1] $c[2] -Type DWord}
  $no=@($cambios|Where-Object{(Lee $_[0] $_[1] -1) -ne $_[2]})
  $r+=$(if($no){"NO se ha podido cambiar: $(($no|ForEach-Object{$_[0]+' '+$_[1]}) -join ', ')"}else{'quitadas'})}
$r|Out-File "$t\resumen.txt" -Encoding UTF8 -Width 300
Compress-Archive "$t\*" $z -Force; Remove-Item $t -Recurse -Force
if(-not $mal){Write-Host 'No ha saltado ninguna.  Mandame protecciones.zip, del Escritorio, y miro que le pasa.' -ForegroundColor Yellow; return}
if($no){Write-Host 'Alguna no se ha podido quitar.  Mandame protecciones.zip, del Escritorio.' -ForegroundColor Red; return}
Write-Host 'QUITADAS.  Falta reiniciar.  Los registros quedan en protecciones.zip, en el Escritorio.' -ForegroundColor Green
if((Read-Host 'Cierra lo que tengas abierto.  Reinicio ahora? (S/N)') -match '^\s*s'){shutdown /r /t 3}
