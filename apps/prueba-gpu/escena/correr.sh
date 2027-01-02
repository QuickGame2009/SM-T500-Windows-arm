#!/bin/bash
# correr.sh escena carpeta : con el Mesa propio y la GPU fingida (A610)
B=${MESA:?carpeta de compilacion de Mesa}; L=$(find $B/src -name "*.so*" ! -path "*.p/*" -printf '%h\n' | sort -u | tr '\n' ':')
mkdir -p $2; rm -f $2/envio*
P=$B/egl; mkdir -p $P; EG=$(find $B/src/egl -name "libEGL*.so*" ! -name "*.p" -type f | head -1)
printf '{"file_format_version":"1.0.0","ICD":{"library_path":"%s"}}' $EG > $P/v.json
T5G_DIR=$2 FD_GPU_ID=610 FD_MESA_DEBUG=${D:-sysmem,nobin,notile,noubwc} MESA_SHADER_CACHE_DISABLE=1 __EGL_VENDOR_LIBRARY_FILENAMES=$P/v.json LIBGL_DRIVERS_PATH=$(dirname $(find $B/src -name "libgallium*.so" -o -name "libdril*.so" | head -1)) LD_LIBRARY_PATH=$L LD_PRELOAD=$B/src/freedreno/drm-shim/libfreedreno_noop_drm_shim.so ./escena $1 2>&1 | tail -8
ls -la $2
