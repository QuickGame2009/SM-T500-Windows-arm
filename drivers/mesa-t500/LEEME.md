# OpenGL para la GPU del SM-T500

Mesa 26.2.8 (licencia MIT) con freedreno, compilado para Windows ARM64. El parche cambia la parte que habla con el núcleo de Linux por `T500Gpu` (`src/freedreno/drm/t500/t500_drm.c`) y arregla lo que Windows no tiene.

Se compila en Linux con Zig (`pip install ziglang meson`) como compilador cruzado:

1. Descomprimir Mesa 26.2.8 y aplicar `mesa-26.2.8-t500.patch` con `patch -p1`.
2. Preparar las cabeceras de libdrm (`drm.h`, `xf86drm.h`...), con `drm/ioctl.h` como `sys/ioctl.h` y `sys/ioccom.h`.
3. `configurar.sh` (cambiar las rutas) y `ninja -C w src/gallium/targets/libgl-gdi/opengl32.dll`. Para programas x64 y de 32 bits, `arqui.py` prepara las carpetas `b_r64` y `b_r32`.

Salen `opengl32.dll` y `libgallium_wgl.dll`. Un programa usa la GPU si están en su misma carpeta. Con `-DT500_FALSA` se puede probar en un PC sin la tablet: los trabajos se guardan en `T5G_DIR`.
