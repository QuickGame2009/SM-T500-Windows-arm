#!/bin/sh
# Prueba del Wi-Fi en un PC con Linux, contra un modem y una radio fingidos:  sh corre.sh
cd "$(dirname "$0")" && T=$(mktemp -d) && for f in qrtr ficheros wlfw radio redes; do sed 's/L"\([a-z0-9]*\)"/u"\1"/g' ../../../T500Modem/src/$f.h > $T/$f.h; done
cp ../../src/interfaz.h ../../src/wdi.h simulador.c $T/ && cd $T && gcc -g -fsanitize=address -fshort-wchar -w simulador.c -o sim -I. && ./sim | tail -${1:-20}
