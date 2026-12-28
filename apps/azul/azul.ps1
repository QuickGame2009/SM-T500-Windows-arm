# El pantallazo azul se queda en la pantalla hasta apagar, con todos sus datos.  Quita tambien la caja negra, que no sirve: la RAM se borra al reiniciar.
$k = 'HKLM:\SYSTEM\CurrentControlSet\Control\CrashControl'
Set-ItemProperty $k AutoReboot 0 -Type DWord
Set-ItemProperty $k DisplayParameters 1 -Type DWord
sc.exe delete T500Caja | Out-Null
Unregister-ScheduledTask 'T500 caja negra' -Confirm:$false -ErrorAction SilentlyContinue
Remove-ItemProperty 'HKLM:\SOFTWARE\T500' Caja -ErrorAction SilentlyContinue
$v = Get-ItemProperty $k
if ($v.AutoReboot -eq 0 -and $v.DisplayParameters -eq 1) { Write-Host 'LISTO.  Vale del todo desde el proximo reinicio.' -ForegroundColor Green } else { Write-Host "No se ha podido cambiar: $($v.AutoReboot), $($v.DisplayParameters)" -ForegroundColor Red }
Write-Host 'Si sale el pantallazo azul: hazle una foto y luego apaga con el boton.'
