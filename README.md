# Windows 11 ARM64 en el Galaxy Tab A7 Wi-Fi (SM-T500)

Port de Windows 11 ARM64 (22631.7714) a la Samsung Galaxy Tab A7 Wi-Fi **SM-T500** (Snapdragon 662, SM6115 "bengal", gta4lwifi), con una UEFI basada en Mu-Silicium y drivers propios.

**Guía de instalación desde cero: [docs/TUTORIAL.md](docs/TUTORIAL.md)** (English quick start at the end).

## Estado

| Funciona | No funciona (todavía) |
|---|---|
| Arranque, escritorio, menú Inicio y Configuración | Wi-Fi, Bluetooth |
| Pantalla táctil (Himax HX83102E por SPI) | Sonido, cámaras |
| USB host: teclado, ratón, hub, detección en caliente | GPU (sin aceleración) |
| Batería con % real, carga, carga con la tablet apagada | Giro automático (acelerómetro en desarrollo) |
| Botones, hora real, temperatura, brillo | Apagado de núcleos en reposo |
| 8 núcleos con gobernador de frecuencia propio, suspensión, apagado | |

Detalle completo: [estado-sm-t500.txt](estado-sm-t500.txt).

## Contenido

```
docs/TUTORIAL.md        Guía de instalación paso a paso
binarios/               UEFI lista para flashear y paquete de drivers (ver binarios/LEEME.md)
1-info.cmd ... 3-massstorage.cmd   Scripts del PC: información, copia de seguridad, modo disco con letras/formato
windows/                preparar-imagen (crea la imagen a partir de tu ISO), apply-windows, parchear-sistema,
                        arreglar-setup, primer-inicio, unattend.xml
drivers/                Código de los drivers (HimaxSpiTouch, T500Pmic, T500Plataforma, T500UsbC, T500Pep)
overlay/, tools/        Port gta4lwifi para Mu-Silicium y herramientas de la UEFI (ACPI, mapa de memoria)
.github/workflows/      Compilación de la UEFI y de los drivers en GitHub Actions
```

Este repositorio **no distribuye Windows ni ficheros de Microsoft**: `windows\preparar-imagen.cmd` parchea la imagen que descarga cada uno.
El firmware del táctil tampoco se incluye: se copia de la propia tablet.

## Compilar

- **UEFI:** *Actions → Compilar UEFI gta4lwifi (SM-T500) → Run workflow* (`lpi = none`). El artefacto es la imagen para la partición `boot`.
- **Drivers:** *Actions → Build HimaxSpiTouch (ARM64)* (compila todos los drivers). Salen firmados con un certificado de prueba (hace falta `testsigning on`).

## Créditos

Basado en [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) (port gta4l) y en las guías de Project Silicium.
El protocolo del táctil y del PMIC se tomó del kernel de Android de la tablet (LineageOS `android_kernel_samsung_sm6115`).
