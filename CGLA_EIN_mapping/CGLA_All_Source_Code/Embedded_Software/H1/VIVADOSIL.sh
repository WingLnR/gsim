#!/bin/sh
set -eu
CC=${CC:-gcc}
CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O2"
$CC $CFLAGS H1.c -o main -I.. -DVIVADOSIL -DMODE32
./main
rm -f main
