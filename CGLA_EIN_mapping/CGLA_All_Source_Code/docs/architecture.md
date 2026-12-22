# CGLA 4x4 Architecture

The design contains sixteen 32-bit PEs arranged in four rows of four, plus four registered Row Connection (RC) blocks. Vertical routing is circular: PE row3 -> RC0 -> PE row0 -> RC1 -> PE row1 -> RC2 -> PE row2 -> RC3 -> PE row3.

Each PE owns an independent 1024 x 32-bit local data BRAM. Port A is dedicated to the PE/LSU. Port B is dedicated to external Arbiter access. The Arbiter is never in the PE execution-side load/store path.

The external decoded bus uses a 32-bit byte address. Control/status reside at 0x0..0xC, instruction memory begins at 0x1000, and PE local-memory windows occupy 0x10000..0x1FFFF with 4 KiB per PE.
