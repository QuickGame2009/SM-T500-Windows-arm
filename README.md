# Windows 11 ARM64 en la Galaxy Tab A7 Wi-Fi (SM-T500)

Windows 11 Pro ARM64 (22631.7714) instalado directamente en una Samsung Galaxy Tab A7 Wi-Fi **SM-T500**: no es un emulador ni un escritorio remoto. Usa una UEFI basada en Mu-Silicium y drivers escritos para esta tablet, porque no hay drivers de Windows para su procesador.

**👉 Guía de instalación desde cero: [docs/TUTORIAL.md](docs/TUTORIAL.md)** · *English quick start at the end of the guide.*
**Descargas:** UEFI y drivers en [Releases](../../releases) o en [binarios/](binarios/).

**Si instalas o ya tienes la v2026.12.31, pasa después este parche.** Sin él, los juegos y programas de 32 bits van muy lentos porque no usan la GPU. [Descárgalo](binarios/SM-T500-parche-32bits-2027-01-01.zip) y abre `PARCHE-32BITS.cmd` en la tablet.
*If you install or already have v2026.12.31, run this patch afterwards. Without it, 32-bit games and programs run very slowly because they are not using the GPU. [Download it](binarios/SM-T500-parche-32bits-2027-01-01.zip) and open `PARCHE-32BITS.cmd` on the tablet.*

> ⚠️ Se borra Android y todos los datos de la tablet. Desbloquear el bootloader activa Knox para siempre. Proyecto experimental: lo haces bajo tu responsabilidad.

**Índice:** [La tablet](#la-tablet) · [Qué funciona](#qué-funciona) · [Gráfica y vídeo](#gráfica-y-vídeo) · [Qué necesitas](#qué-necesitas) · [Instalación](#instalación-en-resumen) · [Uso diario](#uso-diario) · [Cómo funciona](#cómo-funciona) · [Contenido](#contenido) · [Compilar](#compilar) · [Preguntas frecuentes](#preguntas-frecuentes) · [Ayudar](#ayudar) · [Créditos y fuentes](#créditos-y-fuentes)

## La tablet

| | |
|---|---|
| Modelo | Samsung Galaxy Tab A7 Wi-Fi, SM-T500 (nombre en clave `gta4lwifi`) |
| Procesador | Snapdragon 662 (SM6115, "bengal"), 8 núcleos |
| Pantalla | 1200×2000, panel con táctil Himax HX83102E |
| Gráfica | Adreno 610 (con [aceleración en Windows](#gráfica-y-vídeo)) |
| Disco | eMMC; Windows ocupa la partición de datos de Android, unos 52 GB |

Los detalles de cada chip están en el [mapa del hardware](docs/mapa-hardware-sm-t500.md).

## Qué funciona

✅ funciona en una instalación limpia hecha con la guía (29-12-2026, en una sola tablet) · ❌ no funciona

| | Estado | Notas |
|---|:---:|---|
| Pantalla táctil | ✅ | Paneles Himax HX83102E, 10 dedos |
| USB | ✅ | Teclado, ratón, hub y red USB, también en caliente |
| Batería y carga | ✅ | Porcentaje real. Los límites de Android: 1,55 A a 5 V y 1,65 A a 9 V (Quick Charge). El tope de tensión baja con los ciclos de la batería. También carga con la tablet apagada, a 5 V |
| Botones, hora y temperatura | ✅ | |
| Brillo | ✅ | Con un icono propio junto al reloj |
| CPU | ✅ | 8 núcleos, con modos de ahorro a máximo |
| Suspensión y apagado | ✅ | La hibernación está desactivada |
| Recuperación de Windows (WinRE) | ✅ | Con táctil y USB |
| Bluetooth | ✅ | Teclado, ratón, altavoces e Internet desde el móvil |
| Ranura microSD | ✅ | Unos 22 MB/s de lectura y 9 de escritura, con cambio de tarjeta en marcha |
| Wi-Fi | ✅ | 2,4 y 5 GHz hasta 433 Mbit/s de enlace, WPA2, WPA3 y botón WPS. Funciona desde el asistente de Windows |
| Sonido de la tablet | ✅ | Los cuatro altavoces, en estéreo. Faltan el micrófono y los auriculares con cable. |
| Giro automático | ✅ | Con el acelerómetro. Los altavoces izquierdo y derecho también giran |
| Brillo automático | ✅ | Con el sensor de luz |
| Aceleración gráfica (GPU) | ✅ | Escritorio, Edge, Steam y juegos de OpenGL y DirectX 9, ya desde el asistente de Windows. Ver [abajo](#gráfica-y-vídeo) |
| Vídeo por hardware (Venus) | ✅ | H.264, HEVC y VP9 hasta 1080p, también en Edge y YouTube |
| Pantalla a 60 Hz sin cortes | ✅ | Driver de pantalla propio, con giro, cambio de resolución y barra de brillo desde Windows |
| Micrófono y auriculares con cable | ❌ | |
| Cámaras | ❌ | |
| Juegos con antitrampas | ❌ | Roblox no abre («Critical system files are missing or damaged»): lo más probable es que rechace el modo de prueba de Windows, que nuestros drivers necesitan. **No lo desactives:** la tablet podría no arrancar |

## Gráfica y vídeo

La GPU y el descodificador de vídeo funcionan con drivers propios y [Mesa](https://mesa3d.org/) adaptado a Windows ARM64. Se instalan solos con Windows. Si la gráfica falla al encender, Windows vuelve a su pantalla básica.

| | Estado | Resultado en la SM-T500 |
|---|:---:|---|
| Escritorio de Windows dibujado por la GPU | Funciona | 60 imágenes por segundo al mover ventanas |
| Direct3D 10 y 10.1 | Funciona | En programas ARM64, x64 y x86 |
| Direct3D 11 | A medias | Lo que usan Edge y los programas de vídeo. Faltan, entre otras cosas, los sombreadores de cálculo y el teselado |
| DirectX 9 | Funciona | Probado con dos juegos de 32 bits. Portal a 1280×768: de 40 a 50 imágenes por segundo. LIMBO a 480 líneas: unas 35 |
| OpenGL | Funciona | Half-Life a 1280×768: de 40 a 60 imágenes por segundo, sin suavizado de bordes |
| Vídeo H.264, HEVC y VP9 | Funciona | Hasta 1080p y 8 bits. En Edge, H.264 a 1080p gasta un 17 % de un núcleo; sin Venus, unos dos tercios |
| DirectX 12 y Vulkan | No | DirectX 12 no está previsto |
| Vídeo AV1 y de 10 bits | No | El chip no descodifica AV1 |

Los juegos y programas de PC (x86 y x64) los traduce Windows a ARM mientras se usan, así que en los juegos antiguos el límite suele ser el procesador, no la gráfica.

Las piezas son `T500Gpu` (enciende la Adreno y le manda el trabajo), `T500Display` (la pantalla y la tarjeta gráfica que ve Windows), `T500Venus` (vídeo), `T500Rpm` (alimentación) y `drivers/mesa-t500` (Direct3D y OpenGL).

## Actualizaciones de Windows

La versión 23H2 ya solo recibe las de Microsoft Defender, que se instalan con normalidad. Las versiones 24H2 y posteriores no funcionan en este procesador.

## Qué necesitas

- Una SM-T500 de **64 GB** (la de 32 GB no vale: no queda sitio para Windows; tiene que ser la Wi-Fi: la SM-T505 LTE no está probada) con un panel táctil Himax (`hx83102e`; la guía explica cómo mirarlo).
- Un PC con Windows 10 u 11 y un cable USB-C de datos.
- La ISO de Windows 11 **22631.7714 ARM64** de [uupdump.net](https://uupdump.net/) (este repositorio no distribuye Windows).

## Instalación en resumen

Esto es solo una vista general. Sigue la [guía completa](docs/TUTORIAL.md), que explica cada paso y qué hacer si algo falla.

1. Desbloquear el bootloader e instalar TWRP.
2. `1-info.cmd` y `2-backup.cmd`: comprobar la tablet y hacer la **copia de seguridad**. Las particiones `efs` y `persist` son únicas de cada tablet: guárdalas bien y no las compartas.
3. Crear la ISO de Windows con uupdump.net y dejar `platform-tools` en la carpeta del kit.
4. Con la tablet en TWRP y conectada, abrir **`INSTALADOR.cmd`**: elegir la ISO, **Preparar** (no borra nada) y **Instalar Windows** (pide escribir `BORRAR`).
5. Reiniciar la tablet. En unos 20-30 minutos se instala todo, se reinicia sola una vez más y sale el asistente de Windows, ya con gráfica, Wi-Fi y sonido.

La guía explica también cómo hacerlo sin el instalador, con los scripts de uno en uno.

**Sin probar todavía:** partir de una tablet que nunca ha tenido Windows, otros PC, la vuelta a Android y paneles distintos de `lide_hsd` con el instalador nuevo.

## Uso diario

- **Brillo:** icono del sol junto al reloj, o Ctrl+Alt+Flecha arriba/abajo.
- **Velocidad de la CPU:** automática; máxima con el cargador y normal con batería. Para cambiarla, `C:\T500\cpu-modo` como administrador.
- **microSD:** aparece sola al meter la bandeja. Expúlsala antes de sacarla, como un pendrive.
- **Registros:** con `Log` = 1 en `HKLM\SYSTEM\CurrentControlSet\Services\<driver>\Parameters`, cada driver escribe `C:\Windows\<driver>.log`.

## Cómo funciona

1. **La UEFI** ocupa el sitio del arranque de Android (`boot`). Prepara la memoria y la pantalla, y describe el hardware a Windows con tablas ACPI.
2. **El arranque de Windows** está en la partición `cache` y Windows en `userdata`. No se mueve ni se cambia de tamaño ninguna partición: en la tabla solo se corrigen los identificadores repetidos y el tipo de esas dos.
3. **Dos parches** en `partmgr.sys` y `volmgr.sys` hacen que Windows acepte esa tabla de particiones. Se aplican en tu PC, sobre tu propia imagen.
4. **Los drivers** manejan directamente los chips de la tablet: táctil, batería, CPU, USB-C, alimentación, Bluetooth, microSD, Wi-Fi y sonido. Cada uno está explicado en [drivers/README.md](drivers/README.md).

## Contenido

```
INSTALADOR.cmd                   La ventana que prepara la imagen e instala Windows
CORREGIR-IMAGEN.cmd              Pone los scripts del kit en una imagen ya preparada
LEER-REGISTROS.cmd               Copia al PC los registros de una instalación, con la tablet en TWRP
1-info.cmd ... 6-bluetooth.cmd   Los mismos pasos de uno en uno (su código está en scripts/)
docs/                            Guía de instalación, mapa del hardware, lo que falta y diario del proyecto
binarios/                        UEFI lista para flashear y paquetes de drivers
windows/                         preparar-imagen (crea la imagen a partir de tu ISO), instalación y WinRE
drivers/                         Código de los drivers, uno por carpeta (ver drivers/README.md)
uefi/                            Lo propio del SM-T500 para Mu-Silicium: port, tablas ACPI y herramientas
apps/                            Programas de prueba y de medida usados al desarrollar
tools/                           Utilidades: brillo, prueba de la microSD, actualizar un driver
experimental/                    Pruebas aparcadas; nada de aquí se instala
.github/workflows/               Compilación de los drivers y de la UEFI en GitHub Actions
```

Este repositorio **no distribuye Windows ni ficheros de Microsoft**: `windows\preparar-imagen.cmd` parchea la imagen que descarga cada uno, en su PC. El firmware del táctil, del Bluetooth, del Wi-Fi y del sonido tampoco se incluye: se copia de la propia tablet.

## Compilar

- **UEFI:** *Actions → Compilar UEFI gta4lwifi (SM-T500) → Run workflow* (`lpi = none`).
- **Drivers:** *Actions → Compilar drivers (ARM64)* (también solo, con cada cambio en `drivers/`). Salen con firma de prueba (por eso la instalación activa `testsigning`).

Los paquetes compilados quedan como artefactos de cada ejecución. Lo que se añade a Mu-Silicium está explicado en [uefi/README.md](uefi/README.md).

## Preguntas frecuentes

**¿Puedo volver a Android?** Sí, instalando con Odin el firmware oficial del SM-T500. Los datos anteriores no se recuperan y Knox queda activado.

**¿Puedo tener Android y Windows a la vez?** No con este método: Windows ocupa la partición de datos de Android y la UEFI, su arranque.

**¿Vale para la SM-T505 (LTE)?** No está probada. No uses esta UEFI en ella sin adaptarla.

**¿Vale cualquier versión de Windows 11?** No. El parche solo reconoce la 22631.7714 y la 22621.1.

**¿Por qué hace falta el firmware de mi tablet?** El del táctil, el Bluetooth, el Wi-Fi y el sonido son de sus fabricantes y no se pueden publicar. Los scripts los copian de tu tablet, donde ya están.

**El táctil no responde.** Mira qué panel tienes (paso 4 de la guía). Los Novatek (`nt36523`) y FocalTech (`ft8201ab`) no son compatibles.

## Ayudar

Si lo pruebas, cuéntalo en [Issues](../../issues), aunque funcione todo. Es útil incluir el panel de tu tablet, la versión de la UEFI y los drivers, qué falla y los registros de los drivers.

**No subas** la carpeta `backup\`, `efs`, `persist` ni los ficheros de firmware: contienen datos únicos de tu tablet o material de los fabricantes.

Lo que más falta hace es probar la instalación completa en otras tablets, sobre todo en una que venga de Android. Qué hace falta para cada cosa, con datos y orden recomendado: [docs/lo-que-falta.md](docs/lo-que-falta.md).

## Créditos y fuentes

Este proyecto se apoya en el trabajo de mucha gente. Lo más importante:

**Base del proyecto**

- [Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium): la UEFI. Partimos de su port `gta4l` (Galaxy Tab A7 LTE).
- [Silicium-ACPI](https://github.com/Project-Silicium/Silicium-ACPI) y [Device-Binaries](https://github.com/Project-Silicium/Device-Binaries): tablas ACPI del SM6115 y binarios de la plataforma.
- [Guías de Project Silicium](https://github.com/Project-Silicium/Guides): instalación de Windows en dispositivos con Snapdragon.

**Cómo funciona el hardware**

- [Kernel de Android de la tablet](https://github.com/LineageOS/android_kernel_samsung_sm6115) (Samsung y Qualcomm, publicado por LineageOS): protocolo del táctil Himax, cargador, batería, USB-C, panel y formatos de vídeo.
- [Linux](https://github.com/torvalds/linux): la referencia principal del chip SM6115. De ahí salen los relojes, los pines, el SPI y la UART (GENI), el RPM y GLINK, la microSD, el Bluetooth (`btqca`, `hci_qca`), las llamadas a TrustZone y Venus.
- [Soporte de la Lenovo Tab P11 en Linux](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/qcom/sm6115p-lenovo-j606f.dts): la tablet más parecida a esta.
- [postmarketOS: Snapdragon 460/662](https://wiki.postmarketos.org/wiki/Qualcomm_Snapdragon_460/662_(SM4250/SM6115)): qué funciona en Linux con este chip.

**Gráfica y vídeo**

- [Mesa](https://mesa3d.org/) y su driver [freedreno](https://docs.mesa3d.org/drivers/freedreno.html): Direct3D 10 y OpenGL para la Adreno.
- [FFmpeg](https://ffmpeg.org/): para comprobar, imagen a imagen, que el vídeo de Venus sale igual.

**Windows**

- [Documentación de drivers de Microsoft](https://learn.microsoft.com/windows-hardware/drivers/) y sus [ejemplos](https://github.com/microsoft/Windows-driver-samples) (`drivers/T500Display` parte de uno).
- [UUP dump](https://uupdump.net/): para obtener la ISO de Windows ARM64.

**Personas y ayuda**

- [Claude](https://claude.ai) (Anthropic): ha escrito casi todo el código propio de los drivers y los cambios de la UEFI, con las ideas, las decisiones y las pruebas en la tablet de QuickGame2009.
- abujcec y quienes lo han probado en sus tablets ([issue #1](../../issues/1)).

> *"Built by developers, pushed to the limits by people who refuse to say impossible."* — abujcec

Cada proyecto conserva su propia licencia. El firmware de Qualcomm, Samsung y Himax es de sus dueños y no se incluye aquí.
