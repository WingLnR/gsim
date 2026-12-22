#!/bin/sh
# ./ARMZYNQ.sh dla/TFIM_N10.txt [b_hex] [zero|basis]
set -eu
CC=${CC:-gcc}
rm -rf tile[0-9]*
$CC -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Wpedantic -O2 EIN.c -o main -I.. -DARMZYNQ -DMODE32
if [ "${CGLA_RUN_HW:-0}" = "1" ]; then
    ./main "$@"
    rm -f main
else
    echo "Đã build ./main. Đặt CGLA_RUN_HW=1 để chạy trên FPGA (CGLA_UIO_DEV mặc định /dev/uio0)."
fi
