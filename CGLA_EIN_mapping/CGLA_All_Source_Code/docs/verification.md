# Verification Plan

Unit tests cover the dual-port local BRAM, PE EX/LW/SW behavior, all eight RC select values and fanout. The end-to-end core test loads the compiler-generated h1 program and data through the external Arbiter interface, starts execution, polls READ_READY, and reads PE30 local memory word 1.

Golden example:

`h1 = ((a+b) ^ (c-d)) & (e+f)` with a=10, b=20, c=50, d=8, e=7, f=5 gives 0x00000004.

The C compiler encoder, C simulator decoder and RTL decoder all use the field definitions documented in `isa.md`.
