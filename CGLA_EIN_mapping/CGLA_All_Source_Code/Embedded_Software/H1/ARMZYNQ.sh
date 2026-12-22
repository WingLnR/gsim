#!/bin/sh
set -eu
CC=${CC:-gcc}
CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -O2"

$CC $CFLAGS H1.c -o main -I.. -DARMZYNQ -DMODE32

echo "ARMZYNQ executable built: ./main"
echo "UIO device defaults to /dev/uio0. Override with, for example:"
echo "  CGLA_UIO_DEV=/dev/uio1 ./main"
echo "The UIO mapping must expose at least 0x20000 bytes of the CGLA IP window."

if [ "${CGLA_RUN_HW:-0}" = "1" ]; then
    ./main
    rm -f main
else
    echo "Hardware execution skipped. Set CGLA_RUN_HW=1 to run on the FPGA."
fi
