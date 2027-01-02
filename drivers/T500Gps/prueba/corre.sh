#!/bin/sh
# sh corre.sh <carpeta con gnssdriver.h del WDK>
cd "$(dirname "$0")" && T=$(mktemp -d) && touch $T/winapifamily.h && sed 's/\r//' "$1/gnssdriver.h" > $T/gnssdriver.h && gcc -g -fsanitize=address,undefined -w -I$T prueba.c -o $T/p -lm && $T/p
