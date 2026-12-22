# CGLA Demo_CGRA-style Refactor - Implementation Report

## 1. Scope of this revision

The original standalone `compiler/` and `simulator/` software flow has been refactored to follow the software organization and compile-time mode pattern used by the supplied `Demo_CGRA-main` reference.

The central idea is now:

```text
one abstraction-level application source (H1.c)
                  |
        +---------+----------+-------------+
        |                    |             |
      ARMSIL              VIVADOSIL     ARMZYNQ
        |                    |             |
 C architecture       instruction/data   FPGA IP
 simulator             hex generation     download/run
```

`CHECKRULE` is also supplied as a mapping/routing legality mode.

## 2. New software organization

- `Compiler_Driver/CGLA.h`: architecture definitions and abstraction API.
- `Compiler_Driver/CGLAlib.c`: shared mapping/compiler/simulator backend selected by compile-time mode.
- `Compiler_Driver/FPGA_Driver.c`: Linux UIO MMIO driver for ARMZYNQ mode.
- `Embedded_Software/H1/H1.c`: one H1 mapping source used by ARMSIL, VIVADOSIL, ARMZYNQ and CHECKRULE.
- `Embedded_Software/H1/*.sh`: reference-style build/run scripts.

The RTL and TB remain Verilog-2001 and use the same ISA and memory contract as the C software.

## 3. Architecture invariants preserved

- 4x4 PEs = 16 PEs.
- Four registered Row Connection blocks.
- 1024 x 32-bit local BRAM in every PE.
- PE local `LW/SW` accesses use the PE/LSU local Port A directly.
- The Arbiter never participates in internal PE local-memory access.
- External AXI/TB/ARM access uses BRAM Port B through the Arbiter.
- 1024 x 64-bit instruction memory.
- Eight logical instruction phases per frame:
  `RC0, PE_ROW0, RC1, PE_ROW1, RC2, PE_ROW2, RC3, PE_ROW3`.

## 4. H1 mapping used for validation

The test application is:

```text
h1 = ((a + b) ^ (c - d)) & (e + f)
```

with:

```text
a=10, b=20, c=50, d=8, e=7, f=5
```

The mathematical reference result is:

```text
h1 = 0x00000004
```

Frame 0 maps the computation through all four PE rows. Frame 1 circulates the result once around the vertical ring and stores it at:

```text
PE30 local_mem[1]
PE ID = 12
external byte address = 0x0001C004
```

This deterministic result location can be read by the RTL testbench or ARMZYNQ software after execution.

## 5. Validation performed in this environment

The following commands were executed:

```text
make checkrule
make armsil
make vivadosil
make armzynq-build
```

All C sources were compiled using:

```text
gcc -std=c11 -Wall -Wextra -Wpedantic -O2
```

No C compiler warning/error remained.

### CHECKRULE

Result:

```text
[CHECKRULE] SUCCESS: mapping contains no routing/collision error.
[CHECKRULE] h1 mapping accepted: 2 frame(s), 16 word(s).
```

### ARMSIL

The cycle-level simulation executed 16 logical instruction words (two frames) and produced:

```text
Golden = 0x00000004
CGLA   = 0x00000004
[PASS] h1 mapping is correct.
```

A detailed trace is stored in `Embedded_Software/H1/ARMSIL_Trace.txt`.

### VIVADOSIL

Generated:

```text
Instruction_File.hex : 16 address-tagged 64-bit CGLA instructions
Data_File.hex        : 6 address-tagged 32-bit local-memory initialization writes
Instruction_Raw.hex  : raw 64-bit sequential instruction stream
Mapping_File.txt     : human-readable placement/routing/instruction map
common2.vh           : generated image depth constants for TB
```

`TB_CGLA_Core.v` uses `$readmemh` to consume `Instruction_File.hex` and `Data_File.hex`, then replays those records through the external CGLA bus. Data therefore reaches PE local memories through the Arbiter/Port-B path rather than through direct TB hierarchy writes.

### ARMZYNQ

ARMZYNQ mode compiled successfully. It implements the following sequence over a Linux UIO mapping:

1. `LOAD`
2. write local-memory initialization data through the external address map
3. write 64-bit instruction words as low/high 32-bit transactions
4. write `PROGRAM_WORD_COUNT`
5. `START`
6. poll `STATUS` for READ-ready
7. read `PE30.local_mem[1]`
8. `STOP`

Hardware execution was not performed in this environment because no CGLA FPGA/UIO device is available here.

## 6. RTL simulation status

`TB_CGLA_Core.v` was rewritten to consume the exact VIVADOSIL-generated files. The available environment does not contain Icarus Verilog/Verilator/XSim, so RTL execution could not be run here. `make rtl_sim` automatically runs the VIVADOSIL generator first and then executes the TB when `iverilog` is installed.

## 7. Compiler / simulator / RTL encoding cross-check

The following definitions are kept identical across the shared C library, generated images, RTL and TB:

- PE instruction `[15:12] ALU_OP, [11] MUX_SELECT, [10] LSU_OP, [9:0] ADDR`.
- PE row packing: PE0 `[63:48]`, PE1 `[47:32]`, PE2 `[31:16]`, PE3 `[15:0]`.
- RC instruction: reserved `[63:24]`, eight 3-bit route selectors in `[23:0]`.
- RC selector 0..7 maps to `PE0.D1, PE0.D2, PE1.D1, PE1.D2, PE2.D1, PE2.D2, PE3.D1, PE3.D2`.
- Frame order is the eight phases stated above.
- Local-memory instruction address is a 10-bit word address; external bus address is byte-addressed.
