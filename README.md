# Windows 11 ARM64 en la Galaxy Tab A7 Wi-Fi (SM-T500)

Windows 11 Pro ARM64 (22631.7714) en la Samsung Galaxy Tab A7 Wi-Fi **SM-T500** (Snapdragon 662, SM6115 "bengal", gta4lwifi), con una UEFI basada en Mu-Silicium y drivers propios.

**👉 Guía de instalación desde cero: [docs/TUTORIAL.md](docs/TUTORIAL.md)** · *English quick start at the end of the guide.*
**Descargas:** UEFI y drivers en [Releases](../../releases) (o en [binarios/](binarios/)).

> ⚠️ Se borra Android y todos los datos de la tablet. Desbloquear el bootloader activa Knox para siempre. Proyecto experimental: lo haces bajo tu responsabilidad.

## Qué funciona

| Funciona | No funciona (todavía) |
|---|---|
| Instalación normal con el asistente de Windows (o automática), en horizontal | Wi-Fi |
| Pantalla táctil (Himax HX83102E por SPI) | Sonido, cámaras |
| USB host: teclado, ratón, hub, red USB, detección en caliente | GPU (sin aceleración) |
| Batería con % real, carga rápida (USB-C 3 A y QC 9 V), carga con la tablet apagada | Giro automático |
| Botones, hora, temperatura, brillo | |
| 8 núcleos con gobernador propio y modos (ahorro … máximo), suspensión, apagado | |
| Entorno de recuperación (WinRE) con táctil y USB | |
| Bluetooth: teclado, ratón, altavoces, Internet desde el móvil (se instala aparte, ver la guía) | |
| Ranura microSD (hasta ~22 MB/s, cambio de tarjeta en marcha; se instala con el Bluetooth) | |

Sin Wi-Fi, para tener Internet vale un adaptador de red USB o compartir Internet desde el móvil por USB (ver la guía).
Windows Update: la 23H2 ya no recibe actualizaciones acumulativas (solo las de Defender, que se pueden instalar); las versiones 24H2 y posteriores no funcionan en este procesador.

## Qué necesitas

- Una SM-T500 (la Wi-Fi; la SM-T505 LTE no está probada) con un panel táctil Himax (`hx83102e`; la guía explica cómo mirarlo).
- Un PC con Windows 10 u 11 y un cable USB-C de datos.
- La ISO de Windows 11 **22631.7714 ARM64** de [uupdump.net](https://uupdump.net/) (este repositorio no distribuye Windows).

## Contenido

```
1-info.cmd ... 6-bluetooth.cmd   Los pasos que se ejecutan en el PC (su código está en scripts/)
docs/                            Guía de instalación (TUTORIAL.md), mapa del hardware y diario del proyecto
binarios/                        UEFI lista para flashear y paquetes de drivers
windows/                         preparar-imagen (crea la imagen a partir de tu ISO), instalación y WinRE
drivers/                         Código de los drivers, uno por carpeta (ver drivers/README.md)
uefi/                            Lo propio del SM-T500 para Mu-Silicium: port, tablas ACPI y herramientas
tools/                           Utilidades: brillo, prueba de la microSD, actualizar un driver
experimental/                    Pruebas aparcadas; nada de aquí se instala
.github/workflows/               Compilación de los drivers y de la UEFI en GitHub Actions
```

Este repositorio **no distribuye Windows ni ficheros de Microsoft**: `windows\preparar-imagen.cmd` parchea la imagen que descarga cada uno, en su PC. El firmware del táctil y del Bluetooth tampoco se incluye: se copia de la propia tablet.

## Compilar

- **UEFI:** *Actions → Compilar UEFI gta4lwifi (SM-T500) → Run workflow* (`lpi = none`).
- **Drivers:** *Actions → Compilar drivers (ARM64)* (también solo, con cada cambio en `drivers/`). Salen con firma de prueba (por eso la instalación activa `testsigning`).

## Créditos

Basado en [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium) (port gta4l) y en las guías de Project Silicium.
El protocolo del táctil y del PMIC se tomó del kernel de Android de la tablet (LineageOS `android_kernel_samsung_sm6115`).
Gracias a quienes lo han probado en sus tablets (issue #1).
