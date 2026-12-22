# Crea la tarea T500-microSD (la llama instalar-sd.cmd).
$ErrorActionPreference = 'Stop'
$arg = '-NoProfile -ExecutionPolicy Bypass -File C:\T500\t500-sd.ps1'
$q = '&lt;QueryList&gt;&lt;Query Id="0" Path="System"&gt;&lt;Select Path="System"&gt;*[System[Provider[@Name="T500Bt"] and (EventID=100 or EventID=101)]]&lt;/Select&gt;&lt;/Query&gt;&lt;/QueryList&gt;'.Replace('"', "'")
function Tarea($nombre, $disparador, $argumentos) {
  $xml = @"
<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo><Description>Ranura microSD del SM-T500 (proyecto SM-T500-Windows-arm)</Description></RegistrationInfo>
  <Triggers>$disparador</Triggers>
  <Principals><Principal id="Author"><UserId>S-1-5-18</UserId><RunLevel>HighestAvailable</RunLevel></Principal></Principals>
  <Settings>
    <MultipleInstancesPolicy>Queue</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <ExecutionTimeLimit>PT10M</ExecutionTimeLimit>
    <Priority>5</Priority>
    <Enabled>true</Enabled>
  </Settings>
  <Actions Context="Author"><Exec><Command>powershell.exe</Command><Arguments>$argumentos</Arguments></Exec></Actions>
</Task>
"@
  Register-ScheduledTask -TaskName $nombre -Xml $xml -Force | Out-Null
}
Tarea 'T500-microSD' '<BootTrigger><Enabled>true</Enabled></BootTrigger>' "$arg -Inicio"
Tarea 'T500-microSD-cambio' "<EventTrigger><Enabled>true</Enabled><Subscription>$q</Subscription></EventTrigger>" $arg
