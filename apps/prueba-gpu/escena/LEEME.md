# Escenas 3D para T500Gpu

`escena.c` dibuja con OpenGL ES en un PC. Mesa (freedreno, licencia MIT) cree que hay una Adreno 610 y prepara las órdenes y los programas; el parche las guarda y `a_t5g.py` las pasa a `.t5g`. La etapa 9 de T500Gpu las ejecuta en la GPU de la tablet.

```
patch -p1 < mesa-26.2.8.patch          # en Mesa 26.2.8
meson setup b -Dgallium-drivers=freedreno -Dvulkan-drivers= -Dplatforms= -Dglx=disabled -Dgbm=disabled -Dllvm=disabled -Dtools=drm-shim,freedreno -Dbuildtype=release && ninja -C b
gcc -O2 -o escena escena.c -lEGL -lGLESv2 -lm
MESA=/ruta/mesa/b ./correr.sh cubo cub && ./a_t5g.py cub/envio000 cubo.t5g 512 512
```
