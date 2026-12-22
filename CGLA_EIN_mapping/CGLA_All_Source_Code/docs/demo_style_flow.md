# Demo_CGRA-style CGLA flow

## Why the software was refactored

The reference Demo_CGRA project uses one application mapping source with compile-time
execution modes. The key idea is not to keep a standalone simulator disconnected from
the compiler. Instead, the same mapping calls are interpreted differently depending on
the selected mode.

This CGLA implementation adopts that pattern while keeping the CGLA-specific ISA and
4x4/4-RC topology.

## Mode equivalence

| CGLA mode | Purpose | Reference-style role |
| --- | --- | --- |
| `ARMSIL` | C-level architecture execution | software CGLA simulator |
| `VIVADOSIL` | emit instruction/data images | RTL/Vivado simulation compiler |
| `ARMZYNQ` | program and run the FPGA IP | Zynq runtime/offload path |
| `CHECKRULE` | mapping legality only | route/rule checker |

## One-source application model

`Embedded_Software/H1/H1.c` contains:

- local-memory initialization with `LDM_Write()`
- frame boundaries with `BeginFrame()/EndFrame()`
- abstraction operations `LW`, `EX`, `SW`

There is no separate H1 simulator program and H1 compiler program. The compile mode
selects the backend.

## VIVADOSIL image contract

### Instruction_File.hex

Each line is 96 bits:

```text
[95:64] 32-bit byte address
[63:0]  64-bit CGLA instruction
```

The address starts at `0x00001000` and increments by 8 bytes.

### Data_File.hex

Each line is 64 bits:

```text
[63:32] 32-bit CGLA byte address
[31:0]  32-bit data
```

A PE local-memory address is:

```text
0x00010000 + PE_ID*0x1000 + WORD_ADDR*4
```

The RTL TB does not directly poke BRAM arrays. It replays these writes through the
CGLA external bus and Arbiter, therefore it verifies the real external Port-B path.

## ARMZYNQ hardware assumptions

`FPGA_Driver.c` uses Linux UIO. The UIO mapping is expected to begin at the CGLA IP
AXI4-Lite address window. Therefore all constants in `CGLA.h` are byte offsets inside
the IP.

Default UIO device:

```text
/dev/uio0
```

Override with:

```text
CGLA_UIO_DEV=/dev/uio1
```

The default map size is 0x20000 bytes and can be overridden with `CGLA_MAP_SIZE`.
