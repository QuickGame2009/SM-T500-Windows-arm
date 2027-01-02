#!/bin/sh
# Prueba del Wi-Fi en un PC con Linux, contra un modem y una radio fingidos:  sh corre.sh
cd "$(dirname "$0")" && T=$(mktemp -d) && for f in qrtr ficheros wlfw radio redes; do sed 's/L"\([a-z0-9]*\)"/u"\1"/g' ../../src/$f.h > $T/$f.h; done
cp ../../../common/t500gps.h ../../src/interfaz.h ../../src/wdi.h ../../src/directo.h ../../src/punto.h ../../src/ayuda.h ../../src/gps.h simulador.c $T/ && sed 's/L"\(.*\)" FW_SESION L/0; (void)L/;s/RTL_CONSTANT_STRING(L"\([A-Za-z]*\)")/0/;s/= RTL_CONSTANT_STRING(.*FW_SESION.*Sesion");/= 0;/' ../../src/relevo.h > $T/relevo.h && sed -i "s#../../common/##" $T/gps.h && cd $T && gcc -g -fsanitize=address -fshort-wchar -w -Werror=implicit-function-declaration simulador.c -o sim -I. && ./sim | tail -${1:-20}
