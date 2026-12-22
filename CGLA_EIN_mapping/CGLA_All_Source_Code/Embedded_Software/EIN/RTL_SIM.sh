#!/bin/sh
# ./RTL_SIM.sh dla/TFIM_N10.txt [b_hex] [zero|basis]   (cần iverilog)
set -eu
sh ./VIVADOSIL.sh "$@"
iverilog -g2001 -o tb_ein ../../rtl/*.v ../../tb/TB_CGLA_EIN_Core.v
vvp -n tb_ein +DIR=. +TILES="$(ls -d tile[0-9]* | wc -l)" | grep -v finish | tee RTL_Log.txt
! grep -q FAIL RTL_Log.txt
rm -f tb_ein
