# OpenGL y Direct3D 10 para la GPU del SM-T500

Mesa 26.2.8 (licencia MIT) con freedreno, compilado para Windows. El parche cambia la parte que habla con el núcleo de Linux por `T500Gpu` (`src/freedreno/drm/t500/t500_drm.c`) y arregla lo que Windows no tiene. Se compila con Zig desde Linux o Windows:

1. Descomprimir Mesa 26.2.8 y poner el parche: `patch -p1 < mesa-26.2.8-t500.patch`.
2. `python compilar.py mesa trabajo salida arm64` (o `x64`, o `x86`).

Salen `opengl32.dll` y `libgallium_wgl.dll`. Un programa de OpenGL usa la GPU si están en su misma carpeta.

El Direct3D 10 (`libgallium_d3d10.dll`) necesita cabeceras del WDK, que son de Microsoft y no están aquí: lo compila GitHub (`.github/workflows/build-d3d10.yml`).

Con `-DT500_FALSA` se puede probar en un PC sin la tablet: los trabajos se guardan en `T5G_DIR`. Las cabeceras de `drm/include` son de libdrm (licencia MIT).
