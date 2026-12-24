#!/bin/bash
# Nap bitstream vao PL cua KR260 (chay tren Linux cua board)
#
#   sudo ./load_bitstream.sh              dung file .bit duy nhat trong thu muc nay
#   sudo ./load_bitstream.sh ten_file.bit
set -eu

FPGA=/sys/class/fpga_manager/fpga0

if [ "$(id -u)" -ne 0 ]; then
    echo "ERROR: can quyen root, chay lai voi sudo"
    exit 1
fi

if [ $# -ge 1 ]; then
    BIT=$1
else
    shopt -s nullglob
    FILES=(*.bit)
    if [ ${#FILES[@]} -ne 1 ]; then
        echo "ERROR: thu muc nay co ${#FILES[@]} file .bit, hay ghi ro ten file"
        exit 1
    fi
    BIT=${FILES[0]}
fi

if [ ! -f "$BIT" ]; then
    echo "ERROR: khong tim thay $BIT"
    exit 1
fi

echo 0 > $FPGA/flags
cp "$BIT" /lib/firmware/
basename "$BIT" > $FPGA/firmware

STATE=$(cat $FPGA/state)
echo "Bitstream : $BIT"
echo "Trang thai: $STATE"

if [ "$STATE" != "operating" ]; then
    echo "ERROR: nap khong thanh cong, KHONG chay ein_test"
    exit 1
fi
