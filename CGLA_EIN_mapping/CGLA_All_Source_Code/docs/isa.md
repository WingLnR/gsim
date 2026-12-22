# CGLA ISA

## PE instruction (16 bits)
- [15:12] ALU_OP
- [11] MUX_SELECT
- [10] LSU_OP
- [9:0] ADDR (word address)

Four PE instructions are packed as PE0 [63:48], PE1 [47:32], PE2 [31:16], PE3 [15:0].

## ALU opcodes
0 NOP, 1 ADD, 2 SUB, 3 INC, 4 DEC, 5 AND, 6 OR, 7 NOT, 8 XOR, 9 NAND, A NOR, B XNOR. C-F reserved.

## LSU/MUX
- MUX=0: D2=S2
- MUX=1: D2=local BRAM read data
- LSU=0 with MUX=1: local LW
- LSU=1: local SW, local_mem[ADDR] <- S1

## RC instruction (64 bits)
[63:24] reserved=0. Select fields: D11[23:21], D12[20:18], D21[17:15], D22[14:12], D31[11:9], D32[8:6], D41[5:3], D42[2:0].

Select encoding: 0 PE0.D1, 1 PE0.D2, 2 PE1.D1, 3 PE1.D2, 4 PE2.D1, 5 PE2.D2, 6 PE3.D1, 7 PE3.D2.

## Eight-phase schedule
0 RC0, 1 PE_ROW0, 2 RC1, 3 PE_ROW1, 4 RC2, 5 PE_ROW2, 6 RC3, 7 PE_ROW3.
