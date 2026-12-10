# usb-rescan.ps1 — espera el aviso del driver HimaxSpiTouch (evento Global\HimaxUsbRescan)
# y lanza "pnputil /scan-devices" para que Windows vea lo que se conecta por USB.
# Se instala como tarea programada que se ejecuta como SYSTEM al arrancar:
#   schtasks /create /tn UsbRescan /sc onstart /ru SYSTEM /rl highest /f /tr "powershell -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File C:\usb-rescan.ps1"
$log = "$env:SystemRoot\usb-rescan.log"
while ($true) {
    try { $e = [System.Threading.EventWaitHandle]::OpenExisting('Global\HimaxUsbRescan') }
    catch { Start-Sleep -Seconds 5; continue }
    Add-Content $log "$(Get-Date -Format s) esperando avisos"
    while ($true) {
        [void]$e.WaitOne()
        pnputil.exe /scan-devices | Out-Null
        Add-Content $log "$(Get-Date -Format s) reescaneo"
    }
}
