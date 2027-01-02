#!/bin/sh
# sh corre.sh carpeta   (carpeta: con persist/ -el registro de sensores de la tablet- y vendor/)
cd "$(dirname "$0")" && T=$(mktemp -d) && O="-g -fsanitize=address,undefined -fno-sanitize=alignment -w" && export ASAN_OPTIONS=detect_leaks=0
gcc $O glink.c -o $T/glink && $T/glink | tail -3 || exit 1
for f in rpc sens; do sed 's/L"\([A-Za-z0-9]*\)"/u"\1"/g' ../src/$f.h > $T/$f.h; done
cp simulador.c $T/ && gcc $O $T/simulador.c -o $T/sim -I$T && $T/sim "$1"
