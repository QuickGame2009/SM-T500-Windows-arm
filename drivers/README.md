# Drivers del SM-T500 (Windows 11 ARM64)

Cada carpeta es un driver completo: su `.sln`, su `.inf` y su código en `src/`. Lo único compartido está en `common/`.

| Driver | Qué hace | Dispositivo de la UEFI |
|---|---|---|
| [HimaxSpiTouch](HimaxSpiTouch) | Pantalla táctil (Himax HX83102E por SPI) | `ACPI\HMXT8310` |
| [T500Pmic](T500Pmic) | Batería, carga, detección USB-C, botones y hora | `ACPI\SMTA0001` |
| [T500Plataforma](T500Plataforma) | Velocidad de la CPU (modos) y brillo | `ACPI\SMTA0002` |
| [T500UsbC](T500UsbC) | Conector USB-C para Windows | `ACPI\SMTA0003` |
| [T500Rpm](T500Rpm) | Alimentación: el único que habla con el RPM | `ACPI\SMTA0004` |
| [T500Bt](T500Bt) | Bluetooth (WCN3988) | `ACPI\SMTA0005` |
| [T500Sd](T500Sd) | Ranura microSD | `ACPI\SMTA0006` |
| [T500Dsp](T500Dsp) | ADSP: altavoces, acelerómetro (giro automático) y sensor de luz (brillo automático) | — |
| [T500Audio](T500Audio) | Tarjeta de sonido de Windows; el sonido lo lleva T500Dsp | — |
| [T500Wifi](T500Wifi) | Wi-Fi (WCN3950): arranca el módem, donde vive la radio, y se presenta a Windows como tarjeta WiFiCx | — |
| [T500Pep](T500Pep) | PEP: energía y reposo de la CPU (servicio de arranque) | — |

## Quién depende de quién

- **T500Bt**, **T500Sd**, **T500Dsp** y **T500Wifi** piden la corriente a **T500Rpm** (`common/t500rpm.h`). Sin él no funcionan.
- **T500Wifi** comparte con **T500Dsp** el código para arrancar un procesador (`T500Dsp/src/fw.h`, `smem.h`), pero no lo necesita instalado.
- **T500Audio** le da el sonido a **T500Dsp** (`common/t500dsp.h`): van siempre juntos.
- **T500UsbC** recibe el estado del conector de **T500Pmic** (`common/t500typec.h`).
- Los demás son independientes.

## Instalar o actualizar

*Actions → Compilar drivers (ARM64)* genera el paquete `SM-T500-drivers` con todos y `instalar.cmd`. En la tablet, como administrador:

```
instalar.cmd                 todos
instalar.cmd T500Bt T500Sd   solo esos
```

**Wi-Fi:** `instalar.cmd T500Wifi` saca el firmware de las particiones de Android de la propia tablet (solo lee). El módem solo puede arrancar una vez por encendido: para actualizar pide reiniciar y termina solo al entrar en Windows, sin perder las contraseñas. Con `Ahorro` = 0 en `Parameters` la radio no duerme nunca. `T500Wifi/prueba` tiene un simulador para probarlo en Linux.

**Sonido, giro y brillo automáticos:** `instalar.cmd T500Dsp` saca de la propia tablet el firmware del ADSP (`apnhlos`), los ajustes de los altavoces (`vendor`) y los de los sensores (`persist` y `vendor`); solo lee. El ADSP también arranca una sola vez por encendido: para actualizar deja los drivers apagados, pide reiniciar y termina solo. En `Parameters`: `Sensores`, `Luz` y `GiroFijo`. El resultado queda en `instalar-sonido.txt`. `T500Dsp/prueba` tiene un simulador.

Los dos instaladores comparten `android.ps1` (leer las particiones de Android).

En una instalación nueva, `windows\preparar-imagen` ya mete los básicos.

## Registros

Con `Log` = 1 en `HKLM\SYSTEM\CurrentControlSet\Services\<driver>\Parameters`, cada uno escribe `C:\Windows\<driver>.log`.
