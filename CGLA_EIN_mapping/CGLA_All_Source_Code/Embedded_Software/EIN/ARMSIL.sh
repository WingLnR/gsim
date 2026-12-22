#!/bin/sh
# ./ARMSIL.sh dla/TFIM_N10.txt [b_hex] [zero|basis]
set -eu
CC=${CC:-gcc}
rm -rf tile[0-9]*
$CC -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic -O2 EIN.c -o main -I.. -DARMSIL -DMODE32
./main "$@" > ARMSIL_Log.txt
rm -f main
