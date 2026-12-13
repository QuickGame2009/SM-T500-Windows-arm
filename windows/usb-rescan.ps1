# usb-rescan.ps1 — espera el aviso del driver HimaxSpiTouch (evento Global\HimaxUsbRescan)
# y lanza "pnputil /scan-devices" para que Windows vea lo que se conecta por USB.
# Se instala como tarea programada que se ejecuta como SYSTEM al arrancar (instalar-rescan.cmd).
$log = "$env:SystemRoot\usb-rescan.log"
Add-Content $log "$(Get-Date -Format s) inicio (usuario: $([Security.Principal.WindowsIdentity]::GetCurrent().Name))"
$fallos = 0
while ($true) {
    try { $e = [System.Threading.EventWaitHandle]::OpenExisting('Global\HimaxUsbRescan') }
    catch {
        if ($fallos -lt 3) { Add-Content $log "$(Get-Date -Format s) no se puede abrir el evento: $($_.Exception.Message)" }
        $fallos++; Start-Sleep -Seconds 5; continue
    }
    Add-Content $log "$(Get-Date -Format s) esperando avisos"
    while ($true) {
        [void]$e.WaitOne()
        pnputil.exe /scan-devices | Out-Null
        Add-Content $log "$(Get-Date -Format s) reescaneo"
    }
}
