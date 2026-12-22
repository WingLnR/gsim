#ifndef CGLA_H
#define CGLA_H

#include <stdint.h>

typedef uint8_t  U8;
typedef uint16_t U16;
typedef uint32_t U32;
typedef uint64_t U64;

// ================================================================
// CGLA architectural constants
// ================================================================
#define CGLA_ROWS              4
#define CGLA_COLS              4
#define CGLA_NUM_PE            16
#define CGLA_NUM_RC            4
#define CGLA_LOCAL_MEM_WORDS   1024
#define CGLA_MAX_FRAMES        128
#define CGLA_FRAME_WORDS       8
#define CGLA_MAX_PROGRAM_WORDS 1024
#define CGLA_MAX_DATA_RECORDS  16384

// ================================================================
// External CGLA IP address map (byte offsets inside the IP window)
// ================================================================
#define CGLA_CONTROL_ADDR      0x00000000u
#define CGLA_STATUS_ADDR       0x00000004u
#define CGLA_COUNT_ADDR        0x00000008u
#define CGLA_PC_ADDR           0x0000000Cu
#define CGLA_IMEM_BASE         0x00001000u
#define CGLA_PE_MEM_BASE       0x00010000u
#define CGLA_PE_MEM_STRIDE     0x00001000u
#define CGLA_IP_MAP_SIZE       0x00020000u

#define CGLA_CMD_LOAD          0x00000001u
#define CGLA_CMD_START         0x00000002u
#define CGLA_CMD_STOP          0x00000004u

#define CGLA_STATUS_IDLE       (1u << 0)
#define CGLA_STATUS_LOAD       (1u << 1)
#define CGLA_STATUS_EXEC       (1u << 2)
#define CGLA_STATUS_READ       (1u << 3)

// ================================================================
// ALU opcode encoding - must match RTL
// ================================================================
#define OP_NOP   0x0u
#define OP_ADD   0x1u
#define OP_SUB   0x2u
#define OP_INC   0x3u
#define OP_DEC   0x4u
#define OP_AND   0x5u
#define OP_OR    0x6u
#define OP_NOT   0x7u
#define OP_XOR   0x8u
#define OP_NAND  0x9u
#define OP_NOR   0xAu
#define OP_XNOR  0xBu

#define D1 0u
#define D2 1u

typedef struct {
    U8 row;
    U8 col;
} CGLA_PE;

typedef struct {
    U8 row;
    U8 col;
    U8 port;
} CGLA_SOURCE;

#define PE(r,c)      ((CGLA_PE){(U8)(r),(U8)(c)})
#define SRC(r,c,p)   ((CGLA_SOURCE){(U8)(r),(U8)(c),(U8)(p)})

// ================================================================
// Public application-level interface
//
// The SAME application source is compiled in one of these modes:
//   -DARMSIL     : C-level CGLA architecture simulator
//   -DVIVADOSIL  : compiler/image generator for RTL testbench
//   -DARMZYNQ    : compiler + host driver that programs the FPGA CGLA IP
//   -DCHECKRULE  : mapping/routing legality check only
// ================================================================
void Init(void);
void Final(void);
void Close(void);

void BeginFrame(void);
void EndFrame(void);

void EX(CGLA_PE dst, CGLA_SOURCE src1, CGLA_SOURCE src2, U8 opcode);
void LW(CGLA_PE dst, CGLA_SOURCE src1, U16 addr);
void SW(CGLA_PE dst, CGLA_SOURCE src1, CGLA_SOURCE src2, U16 addr);

void LDM_Write(U8 pe_id, U16 word_addr, U32 data);
U32  LDM_Read(U8 pe_id, U16 word_addr);

unsigned CGLA_Program_Word_Count(void);
unsigned CGLA_Frame_Count(void);
int      CGLA_Has_Error(void);
const char *CGLA_Last_Error(void);

// ================================================================
// ARMZYNQ driver interface
// ================================================================
#if defined(ARMZYNQ)
int  cgra_open(void);
void cgra_close(void);
void cgra_write32(U32 byte_offset, U32 value);
U32  cgra_read32(U32 byte_offset);
#endif

#endif
