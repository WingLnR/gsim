/*
 * CGLA library - single-source ARMSIL / VIVADOSIL / ARMZYNQ flow
 *
 * Design goal:
 *   One abstraction-level C mapping source describes the CGLA application.
 *   The compile-time mode decides what the same mapping means:
 *
 *     ARMSIL    : execute the mapping in a C architecture simulator.
 *     VIVADOSIL : emit address-tagged hex images for the RTL testbench.
 *     ARMZYNQ   : compile the same mapping and download it to the FPGA CGLA IP.
 *     CHECKRULE : validate mapping/routing rules without execution.
 *
 * The architecture implemented here matches the RTL in this project:
 *   - 4x4 PEs
 *   - 4 registered Row Connections
 *   - 1024x32 local memory in every PE
 *   - PE local memory access is direct; Arbiter is NOT in the PE execution path
 *   - 8 logical instruction phases per frame:
 *       RC0, PE_ROW0, RC1, PE_ROW1, RC2, PE_ROW2, RC3, PE_ROW3
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <inttypes.h>
#include "CGLA.h"

#if defined(ARMZYNQ)
#include "FPGA_Driver.c"
#endif

// ================================================================
// Internal compiler/simulator data structures
// ================================================================
typedef struct {
    U16 pe_inst[CGLA_ROWS][CGLA_COLS];
    U8  rc_sel[CGLA_ROWS][8];
    U8  pe_used[CGLA_ROWS][CGLA_COLS];
} CGLA_FRAME;

typedef struct {
    U8  pe_id;
    U16 word_addr;
    U32 data;
} CGLA_DATA_RECORD;

static CGLA_FRAME g_frames[CGLA_MAX_FRAMES];
static CGLA_FRAME g_current_frame;
static unsigned g_frame_count;
static int g_frame_open;

static CGLA_DATA_RECORD g_data_records[CGLA_MAX_DATA_RECORDS];
static unsigned g_data_record_count;

static U64 g_program[CGLA_MAX_PROGRAM_WORDS];
static unsigned g_program_word_count;

// ARMSIL architectural state.
static U32 LMM[CGLA_NUM_PE][CGLA_LOCAL_MEM_WORDS];
static U32 PE_D1[CGLA_ROWS][CGLA_COLS];
static U32 PE_D2[CGLA_ROWS][CGLA_COLS];
static U32 RC_OUT[CGLA_ROWS][8];

static int g_error;
static char g_error_msg[512];
static char g_mapping[262144];
static size_t g_mapping_len;
static int g_hw_ready;
static int g_hw_executed;

#define INSTRUCTION_FILE_NAME "Instruction_File.hex"
#define DATA_FILE_NAME        "Data_File.hex"
#define COMMON_FILE_NAME      "common2.vh"
#define MAPPING_FILE_NAME     "Mapping_File.txt"
#define RAW_PROGRAM_FILE_NAME "Instruction_Raw.hex"
#define ARMSIL_TRACE_NAME     "ARMSIL_Trace.txt"

// ================================================================
// Utility helpers
// ================================================================
static void set_error(const char *fmt, ...)
{
    va_list ap;
    if (g_error)
        return;
    g_error = 1;
    va_start(ap, fmt);
    vsnprintf(g_error_msg, sizeof(g_error_msg), fmt, ap);
    va_end(ap);
}

static void append_mapping(const char *fmt, ...)
{
    va_list ap;
    size_t left;
    int written;

    if (g_mapping_len >= sizeof(g_mapping) - 1)
        return;

    left = sizeof(g_mapping) - g_mapping_len;
    va_start(ap, fmt);
    written = vsnprintf(g_mapping + g_mapping_len, left, fmt, ap);
    va_end(ap);

    if (written < 0)
        return;
    if ((size_t)written >= left)
        g_mapping_len = sizeof(g_mapping) - 1;
    else
        g_mapping_len += (size_t)written;
}

static const char *opcode_name(U8 op)
{
    static const char *names[12] = {
        "NOP", "ADD", "SUB", "INC", "DEC", "AND",
        "OR", "NOT", "XOR", "NAND", "NOR", "XNOR"
    };
    return (op <= OP_XNOR) ? names[op] : "ILLEGAL";
}

static int valid_pe(CGLA_PE p)
{
    return p.row < CGLA_ROWS && p.col < CGLA_COLS;
}

static int valid_source(CGLA_SOURCE s)
{
    return s.row < CGLA_ROWS && s.col < CGLA_COLS && s.port <= D2;
}

static U16 encode_pe_instruction(U8 opcode, U8 mux_select, U8 lsu_op, U16 addr)
{
    return (U16)((((U16)opcode & 0xFu) << 12) |
                 (((U16)mux_select & 0x1u) << 11) |
                 (((U16)lsu_op & 0x1u) << 10) |
                 ((U16)addr & 0x03FFu));
}

static U8 encode_rc_source(CGLA_SOURCE src)
{
    return (U8)(src.col * 2u + (src.port == D2 ? 1u : 0u));
}

#if defined(VIVADOSIL) || defined(ARMZYNQ)
static U32 local_mem_bus_addr(U8 pe_id, U16 word_addr)
{
    return CGLA_PE_MEM_BASE + (U32)pe_id * CGLA_PE_MEM_STRIDE + (U32)word_addr * 4u;
}
#endif

static void initialize_frame(CGLA_FRAME *f)
{
    unsigned r, c, k;
    memset(f, 0, sizeof(*f));

    for (r = 0; r < CGLA_ROWS; ++r) {
        for (c = 0; c < CGLA_COLS; ++c)
            f->pe_inst[r][c] = encode_pe_instruction(OP_NOP, 0, 0, 0);
        for (k = 0; k < 8; ++k)
            f->rc_sel[r][k] = 0;
    }
}

static int validate_operation(CGLA_PE dst, CGLA_SOURCE src)
{
    U8 required_row;

    if (!g_frame_open) {
        set_error("operation issued without BeginFrame()");
        return 0;
    }
    if (!valid_pe(dst) || !valid_source(src)) {
        set_error("invalid PE/source coordinate");
        return 0;
    }

    required_row = (U8)((dst.row + 3u) & 3u);
    if (src.row != required_row) {
        set_error("illegal route to PE%u%u: source must be in row %u, got PE%u%u.%s",
                  dst.row, dst.col, required_row,
                  src.row, src.col, src.port == D2 ? "D2" : "D1");
        return 0;
    }

    if (g_current_frame.pe_used[dst.row][dst.col]) {
        set_error("PE%u%u receives more than one operation in the same frame",
                  dst.row, dst.col);
        return 0;
    }
    return 1;
}

static int validate_second_source(CGLA_PE dst, CGLA_SOURCE src)
{
    U8 required_row;
    if (!valid_source(src)) {
        set_error("invalid Source2 coordinate");
        return 0;
    }
    required_row = (U8)((dst.row + 3u) & 3u);
    if (src.row != required_row) {
        set_error("illegal Source2 route to PE%u%u: required row %u, got row %u",
                  dst.row, dst.col, required_row, src.row);
        return 0;
    }
    return 1;
}

static void map_input(CGLA_PE dst, unsigned input_index, CGLA_SOURCE src)
{
    unsigned rc_output = (unsigned)dst.col * 2u + input_index;
    g_current_frame.rc_sel[dst.row][rc_output] = encode_rc_source(src);
}

static void add_or_update_data_record(U8 pe_id, U16 word_addr, U32 data)
{
    unsigned i;
    for (i = 0; i < g_data_record_count; ++i) {
        if (g_data_records[i].pe_id == pe_id &&
            g_data_records[i].word_addr == word_addr) {
            g_data_records[i].data = data;
            return;
        }
    }

    if (g_data_record_count >= CGLA_MAX_DATA_RECORDS) {
        set_error("too many local-memory initialization records");
        return;
    }

    g_data_records[g_data_record_count].pe_id = pe_id;
    g_data_records[g_data_record_count].word_addr = word_addr;
    g_data_records[g_data_record_count].data = data;
    ++g_data_record_count;
}

// ================================================================
// Public abstraction-level API
// ================================================================
void Init(void)
{
    memset(g_frames, 0, sizeof(g_frames));
    memset(&g_current_frame, 0, sizeof(g_current_frame));
    memset(g_data_records, 0, sizeof(g_data_records));
    memset(g_program, 0, sizeof(g_program));
    memset(LMM, 0, sizeof(LMM));
    memset(PE_D1, 0, sizeof(PE_D1));
    memset(PE_D2, 0, sizeof(PE_D2));
    memset(RC_OUT, 0, sizeof(RC_OUT));
    memset(g_error_msg, 0, sizeof(g_error_msg));
    memset(g_mapping, 0, sizeof(g_mapping));

    g_frame_count = 0;
    g_frame_open = 0;
    g_data_record_count = 0;
    g_program_word_count = 0;
    g_error = 0;
    g_mapping_len = 0;
    g_hw_ready = 0;
    g_hw_executed = 0;

#if defined(ARMZYNQ)
    if (!cgra_open())
        set_error("cannot open/map the CGLA UIO device");
    else
        g_hw_ready = 1;
#endif

#if defined(ARMSIL)
    printf("============================================================\n");
    printf(" CGLA ARMSIL - C architecture simulator\n");
    printf("============================================================\n");
#elif defined(VIVADOSIL)
    printf("============================================================\n");
    printf(" CGLA VIVADOSIL - RTL hex-image generator\n");
    printf("============================================================\n");
#elif defined(ARMZYNQ)
    printf("============================================================\n");
    printf(" CGLA ARMZYNQ - FPGA download/execute mode\n");
    printf("============================================================\n");
#elif defined(CHECKRULE)
    printf("============================================================\n");
    printf(" CGLA CHECKRULE - mapping legality check\n");
    printf("============================================================\n");
#else
    set_error("select one platform mode: ARMSIL, VIVADOSIL, ARMZYNQ or CHECKRULE");
#endif
}

void BeginFrame(void)
{
    if (g_error)
        return;
    if (g_frame_open) {
        set_error("BeginFrame() called while a frame is already open");
        return;
    }
    if (g_frame_count >= CGLA_MAX_FRAMES) {
        set_error("frame limit exceeded");
        return;
    }
    initialize_frame(&g_current_frame);
    g_frame_open = 1;
    append_mapping("FRAME %u\n", g_frame_count);
}

void EndFrame(void)
{
    if (g_error)
        return;
    if (!g_frame_open) {
        set_error("EndFrame() called without BeginFrame()");
        return;
    }
    g_frames[g_frame_count] = g_current_frame;
    ++g_frame_count;
    g_frame_open = 0;
    append_mapping("\n");
}

void EX(CGLA_PE dst, CGLA_SOURCE src1, CGLA_SOURCE src2, U8 opcode)
{
    U16 inst;
    if (g_error)
        return;
    if (opcode > OP_XNOR) {
        set_error("unsupported ALU opcode 0x%X", opcode);
        return;
    }
    if (!validate_operation(dst, src1) || !validate_second_source(dst, src2))
        return;

    map_input(dst, 0, src1);
    map_input(dst, 1, src2);
    inst = encode_pe_instruction(opcode, 0, 0, 0);
    g_current_frame.pe_inst[dst.row][dst.col] = inst;
    g_current_frame.pe_used[dst.row][dst.col] = 1;

    append_mapping("  EX PE%u%u <- PE%u%u.%s, PE%u%u.%s  OP=%s  PE_INST=%04X\n",
                   dst.row, dst.col,
                   src1.row, src1.col, src1.port == D2 ? "D2" : "D1",
                   src2.row, src2.col, src2.port == D2 ? "D2" : "D1",
                   opcode_name(opcode), inst);
}

void LW(CGLA_PE dst, CGLA_SOURCE src1, U16 addr)
{
    U16 inst;
    if (g_error)
        return;
    if (addr >= CGLA_LOCAL_MEM_WORDS) {
        set_error("LW address 0x%X is outside local memory", addr);
        return;
    }
    if (!validate_operation(dst, src1))
        return;

    // Source1 goes to S1. D2 is produced by the PE-local BRAM read.
    // Route the same source into S2 only to keep the RC configuration deterministic.
    map_input(dst, 0, src1);
    map_input(dst, 1, src1);
    inst = encode_pe_instruction(OP_NOP, 1, 0, addr);
    g_current_frame.pe_inst[dst.row][dst.col] = inst;
    g_current_frame.pe_used[dst.row][dst.col] = 1;

    append_mapping("  LW PE%u%u <- local_mem[%03X], pass PE%u%u.%s  PE_INST=%04X\n",
                   dst.row, dst.col, addr,
                   src1.row, src1.col, src1.port == D2 ? "D2" : "D1", inst);
}

void SW(CGLA_PE dst, CGLA_SOURCE src1, CGLA_SOURCE src2, U16 addr)
{
    U16 inst;
    if (g_error)
        return;
    if (addr >= CGLA_LOCAL_MEM_WORDS) {
        set_error("SW address 0x%X is outside local memory", addr);
        return;
    }
    if (!validate_operation(dst, src1) || !validate_second_source(dst, src2))
        return;

    map_input(dst, 0, src1);
    map_input(dst, 1, src2);
    inst = encode_pe_instruction(OP_NOP, 0, 1, addr);
    g_current_frame.pe_inst[dst.row][dst.col] = inst;
    g_current_frame.pe_used[dst.row][dst.col] = 1;

    append_mapping("  SW PE%u%u.local_mem[%03X] <- PE%u%u.%s, D2 pass PE%u%u.%s  PE_INST=%04X\n",
                   dst.row, dst.col, addr,
                   src1.row, src1.col, src1.port == D2 ? "D2" : "D1",
                   src2.row, src2.col, src2.port == D2 ? "D2" : "D1", inst);
}

void LDM_Write(U8 pe_id, U16 word_addr, U32 data)
{
    if (g_error)
        return;
    if (pe_id >= CGLA_NUM_PE || word_addr >= CGLA_LOCAL_MEM_WORDS) {
        set_error("LDM_Write out of range: PE=%u address=0x%X", pe_id, word_addr);
        return;
    }

    // ARMSIL uses this directly as the initial local-memory image.
    LMM[pe_id][word_addr] = data;

    // VIVADOSIL and ARMZYNQ consume the same staged record list.
    add_or_update_data_record(pe_id, word_addr, data);
}

U32 LDM_Read(U8 pe_id, U16 word_addr)
{
    if (pe_id >= CGLA_NUM_PE || word_addr >= CGLA_LOCAL_MEM_WORDS) {
        set_error("LDM_Read out of range: PE=%u address=0x%X", pe_id, word_addr);
        return 0;
    }

#if defined(ARMZYNQ)
    if (!g_hw_ready || !g_hw_executed) {
        set_error("LDM_Read in ARMZYNQ mode requires successful Final() execution first");
        return 0;
    }
    return cgra_read32(local_mem_bus_addr(pe_id, word_addr));
#else
    return LMM[pe_id][word_addr];
#endif
}

unsigned CGLA_Program_Word_Count(void)
{
    return g_frame_count * CGLA_FRAME_WORDS;
}

unsigned CGLA_Frame_Count(void)
{
    return g_frame_count;
}

int CGLA_Has_Error(void)
{
    return g_error;
}

const char *CGLA_Last_Error(void)
{
    return g_error ? g_error_msg : "no error";
}

// ================================================================
// Instruction packing - shared by every mode
// ================================================================
static U64 pack_pe_row(const CGLA_FRAME *f, unsigned row)
{
    return ((U64)f->pe_inst[row][0] << 48) |
           ((U64)f->pe_inst[row][1] << 32) |
           ((U64)f->pe_inst[row][2] << 16) |
           ((U64)f->pe_inst[row][3]);
}

static U64 pack_rc(const CGLA_FRAME *f, unsigned row)
{
    U64 word = 0;
    unsigned k;
    for (k = 0; k < 8; ++k)
        word |= ((U64)(f->rc_sel[row][k] & 0x7u)) << (21u - 3u * k);
    return word;
}

static void build_program(void)
{
    unsigned f, phase;
    g_program_word_count = 0;

    if (g_frame_open) {
        set_error("Final() reached while a frame is still open");
        return;
    }

    for (f = 0; f < g_frame_count; ++f) {
        for (phase = 0; phase < CGLA_FRAME_WORDS; ++phase) {
            unsigned row = phase >> 1;
            U64 word = (phase & 1u) ? pack_pe_row(&g_frames[f], row)
                                     : pack_rc(&g_frames[f], row);
            if (g_program_word_count >= CGLA_MAX_PROGRAM_WORDS) {
                set_error("instruction memory overflow");
                return;
            }
            g_program[g_program_word_count++] = word;
        }
    }
}

// ================================================================
// ARMSIL architecture simulator
// ================================================================
#if defined(ARMSIL)
static U32 alu_eval(U8 opcode, U32 s1, U32 s2)
{
    switch (opcode & 0xFu) {
    case OP_NOP:  return s1;
    case OP_ADD:  return s1 + s2;
    case OP_SUB:  return s1 - s2;
    case OP_INC:  return s1 + 1u;
    case OP_DEC:  return s1 - 1u;
    case OP_AND:  return s1 & s2;
    case OP_OR:   return s1 | s2;
    case OP_NOT:  return ~s1;
    case OP_XOR:  return s1 ^ s2;
    case OP_NAND: return ~(s1 & s2);
    case OP_NOR:  return ~(s1 | s2);
    case OP_XNOR: return ~(s1 ^ s2);
    default:
        set_error("ARMSIL encountered illegal opcode 0x%X", opcode);
        return 0;
    }
}

#endif /* ARMSIL alu_eval */

#if defined(ARMSIL) || defined(VIVADOSIL)
static const char *phase_name(unsigned phase)
{
    static const char *names[8] = {
        "RC0", "PE_ROW0", "RC1", "PE_ROW1",
        "RC2", "PE_ROW2", "RC3", "PE_ROW3"
    };
    return names[phase & 7u];
}
#endif

#if defined(ARMSIL)
static void armsil_execute_rc(unsigned row, U64 instruction, FILE *trace)
{
    U32 next_out[8];
    unsigned src_row = (row + 3u) & 3u;
    unsigned k;

    for (k = 0; k < 8; ++k) {
        unsigned shift = 21u - 3u * k;
        U8 select = (U8)((instruction >> shift) & 0x7u);
        unsigned src_col = select >> 1;
        unsigned src_port = select & 1u;
        next_out[k] = src_port ? PE_D2[src_row][src_col]
                               : PE_D1[src_row][src_col];

        if (trace != NULL) {
            fprintf(trace,
                    "  RC%u.D%u%u <- PE%u%u.%s  sel=%u  value=%08" PRIX32 "\n",
                    row, k / 2u + 1u, k % 2u + 1u,
                    src_row, src_col, src_port ? "D2" : "D1",
                    select, next_out[k]);
        }
    }

    // Registered RC: all outputs update together at the simulated clock edge.
    for (k = 0; k < 8; ++k)
        RC_OUT[row][k] = next_out[k];
}

static void armsil_execute_pe_row(unsigned row, U64 instruction, FILE *trace)
{
    U32 next_d1[4];
    U32 next_d2[4];
    U8 do_store[4] = {0, 0, 0, 0};
    U16 store_addr[4] = {0, 0, 0, 0};
    U32 store_data[4] = {0, 0, 0, 0};
    unsigned col;

    for (col = 0; col < 4; ++col) {
        U16 pe_inst = (U16)((instruction >> (48u - 16u * col)) & 0xFFFFu);
        U8 opcode = (U8)((pe_inst >> 12) & 0xFu);
        U8 mux_select = (U8)((pe_inst >> 11) & 0x1u);
        U8 lsu_op = (U8)((pe_inst >> 10) & 0x1u);
        U16 addr = (U16)(pe_inst & 0x03FFu);
        U32 s1 = RC_OUT[row][col * 2u];
        U32 s2 = RC_OUT[row][col * 2u + 1u];
        U8 pe_id = (U8)(row * 4u + col);

        next_d1[col] = alu_eval(opcode, s1, s2);

        if (lsu_op) {
            // SW: local Port-A write. Arbiter is not involved.
            do_store[col] = 1;
            store_addr[col] = addr;
            store_data[col] = s1;
            next_d2[col] = s2;
        } else if (mux_select) {
            // LW: synchronous local BRAM read. At the end of this PE phase,
            // the BRAM read register and D2 expose this value to later phases.
            next_d2[col] = LMM[pe_id][addr];
        } else {
            next_d2[col] = s2;
        }

        if (trace != NULL) {
            fprintf(trace,
                    "  PE%u%u INST=%04X S1=%08" PRIX32 " S2=%08" PRIX32
                    " OP=%s MUX=%u LSU=%u ADDR=%03X -> D1=%08" PRIX32
                    " D2=%08" PRIX32,
                    row, col, pe_inst, s1, s2,
                    opcode_name(opcode), mux_select, lsu_op, addr,
                    next_d1[col], next_d2[col]);
            if (!lsu_op && mux_select)
                fprintf(trace, "  LW[%03X]=%08" PRIX32, addr, next_d2[col]);
            if (lsu_op)
                fprintf(trace, "  SW[%03X]=%08" PRIX32, addr, s1);
            fputc('\n', trace);
        }
    }

    // Nonblocking-assignment semantics: update all PEs in the row together.
    for (col = 0; col < 4; ++col) {
        U8 pe_id = (U8)(row * 4u + col);
        PE_D1[row][col] = next_d1[col];
        PE_D2[row][col] = next_d2[col];
        if (do_store[col])
            LMM[pe_id][store_addr[col]] = store_data[col];
    }
}

static void armsil_print_pe_row(unsigned row)
{
    unsigned col;
    for (col = 0; col < 4; ++col) {
        printf("  PE%u%u : D1=%08" PRIX32 " D2=%08" PRIX32 "\n",
               row, col, PE_D1[row][col], PE_D2[row][col]);
    }
}

static int run_armsil(void)
{
    FILE *trace = fopen(ARMSIL_TRACE_NAME, "w");
    unsigned pc;

    if (trace == NULL) {
        set_error("cannot create %s", ARMSIL_TRACE_NAME);
        return 0;
    }

    fprintf(trace, "CGLA ARMSIL TRACE\n");
    fprintf(trace, "PROGRAM_WORDS=%u FRAMES=%u\n\n",
            g_program_word_count, g_frame_count);

    for (pc = 0; pc < g_program_word_count; ++pc) {
        unsigned phase = pc & 7u;
        unsigned row = phase >> 1;
        U64 instruction = g_program[pc];

        fprintf(trace,
                "CYCLE=%u PC=%u PHASE=%u %s RAW=%016" PRIX64 "\n",
                pc + 1u, pc, phase, phase_name(phase), instruction);

        printf("[ARMSIL] Cycle %2u  PC=%02u  %-7s  %016" PRIX64 "\n",
               pc + 1u, pc, phase_name(phase), instruction);

        if ((phase & 1u) == 0u)
            armsil_execute_rc(row, instruction, trace);
        else {
            armsil_execute_pe_row(row, instruction, trace);
            armsil_print_pe_row(row);
        }

        if (g_error)
            break;
    }

    fclose(trace);
    return !g_error;
}

// ================================================================
// VIVADOSIL output writer
// ================================================================
#endif /* ARMSIL */

#if defined(VIVADOSIL)
static int write_vivadosil_files(void)
{
    FILE *fi = NULL;
    FILE *fd = NULL;
    FILE *fc = NULL;
    FILE *fm = NULL;
    FILE *fr = NULL;
    unsigned i;

    fi = fopen(INSTRUCTION_FILE_NAME, "w");
    fd = fopen(DATA_FILE_NAME, "w");
    fc = fopen(COMMON_FILE_NAME, "w");
    fm = fopen(MAPPING_FILE_NAME, "w");
    fr = fopen(RAW_PROGRAM_FILE_NAME, "w");

    if (fi == NULL || fd == NULL || fc == NULL || fm == NULL || fr == NULL) {
        if (fi) fclose(fi);
        if (fd) fclose(fd);
        if (fc) fclose(fc);
        if (fm) fclose(fm);
        if (fr) fclose(fr);
        set_error("cannot create one or more VIVADOSIL output files");
        return 0;
    }

    // Address-tagged instruction image.
    // 96 bits/line = 32-bit byte address + 64-bit instruction word.
    for (i = 0; i < g_program_word_count; ++i) {
        U32 addr = CGLA_IMEM_BASE + i * 8u;
        fprintf(fi, "%08" PRIX32 "_%016" PRIX64 "\n", addr, g_program[i]);
        fprintf(fr, "%016" PRIX64 "\n", g_program[i]);
    }

    // Address-tagged data image.
    // 64 bits/line = 32-bit byte address + 32-bit data word.
    for (i = 0; i < g_data_record_count; ++i) {
        U32 addr = local_mem_bus_addr(g_data_records[i].pe_id,
                                      g_data_records[i].word_addr);
        fprintf(fd, "%08" PRIX32 "_%08" PRIX32 "\n",
                addr, g_data_records[i].data);
    }

    fprintf(fc, "`define CGLA_INSTRUCTION_DEPTH %u\n", g_program_word_count);
    fprintf(fc, "`define CGLA_DATA_DEPTH %u\n", g_data_record_count);
    fprintf(fc, "`define CGLA_PROGRAM_WORD_COUNT %u\n", g_program_word_count);

    fprintf(fm, "CGLA MAPPING\n");
    fprintf(fm, "============\n");
    fprintf(fm, "Frames       : %u\n", g_frame_count);
    fprintf(fm, "Program words: %u\n", g_program_word_count);
    fprintf(fm, "Data records : %u\n\n", g_data_record_count);
    fprintf(fm, "%s", g_mapping);
    fprintf(fm, "\nINSTRUCTION STREAM\n");
    for (i = 0; i < g_program_word_count; ++i)
        fprintf(fm, "PC=%03u PHASE=%u %-7s RAW=%016" PRIX64 "\n",
                i, i & 7u, phase_name(i & 7u), g_program[i]);

    fclose(fi);
    fclose(fd);
    fclose(fc);
    fclose(fm);
    fclose(fr);
    return 1;
}
#endif /* VIVADOSIL */

// ================================================================
// ARMZYNQ image download and execution
// ================================================================
#if defined(ARMZYNQ)
static unsigned hardware_timeout_limit(void)
{
    const char *s = getenv("CGLA_HW_TIMEOUT");
    unsigned long value;
    char *endp;

    if (s == NULL || *s == '\0')
        return 10000000u;

    value = strtoul(s, &endp, 0);
    if (endp == s || *endp != '\0' || value == 0 || value > 0xFFFFFFFFul)
        return 10000000u;
    return (unsigned)value;
}

static int run_armzynq(void)
{
    unsigned i;
    unsigned timeout;
    unsigned timeout_limit;
    U32 status = 0;

    if (!g_hw_ready) {
        set_error("ARMZYNQ hardware mapping is not ready");
        return 0;
    }

    // IDLE -> LOAD.
    cgra_write32(CGLA_CONTROL_ADDR, CGLA_CMD_LOAD);

    // Initialize all PE local memories via the external/Arbiter path.
    for (i = 0; i < g_data_record_count; ++i) {
        U32 addr = local_mem_bus_addr(g_data_records[i].pe_id,
                                      g_data_records[i].word_addr);
        cgra_write32(addr, g_data_records[i].data);
    }

    // Instruction memory is externally 32-bit, internally 64-bit.
    // The RTL commits the instruction when the high word is written.
    for (i = 0; i < g_program_word_count; ++i) {
        U32 addr = CGLA_IMEM_BASE + i * 8u;
        U32 low = (U32)(g_program[i] & 0xFFFFFFFFu);
        U32 high = (U32)(g_program[i] >> 32);
        cgra_write32(addr + 0u, low);
        cgra_write32(addr + 4u, high);
    }

    cgra_write32(CGLA_COUNT_ADDR, g_program_word_count);

    // LOAD -> EXEC.
    cgra_write32(CGLA_CONTROL_ADDR, CGLA_CMD_START);

    timeout_limit = hardware_timeout_limit();
    for (timeout = 0; timeout < timeout_limit; ++timeout) {
        status = cgra_read32(CGLA_STATUS_ADDR);
        if (status & CGLA_STATUS_READ)
            break;
    }

    if (!(status & CGLA_STATUS_READ)) {
        set_error("ARMZYNQ timeout waiting for READ state; STATUS=0x%08X", status);
        return 0;
    }

    g_hw_executed = 1;
    printf("[ARMZYNQ] execution complete after %u poll(s), STATUS=0x%08X\n",
           timeout + 1u, status);
    return 1;
}
#endif

// ================================================================
// Final / Close
// ================================================================
void Final(void)
{
    if (g_error)
        goto final_report;

    build_program();
    if (g_error)
        goto final_report;

#if defined(ARMSIL)
    if (run_armsil()) {
        printf("[ARMSIL] PASS: %u frame(s), %u instruction word(s)\n",
               g_frame_count, g_program_word_count);
        printf("[ARMSIL] Trace: %s\n", ARMSIL_TRACE_NAME);
    }
#elif defined(VIVADOSIL)
    if (write_vivadosil_files()) {
        printf("[VIVADOSIL] Generated %s (%u instructions)\n",
               INSTRUCTION_FILE_NAME, g_program_word_count);
        printf("[VIVADOSIL] Generated %s (%u data writes)\n",
               DATA_FILE_NAME, g_data_record_count);
        printf("[VIVADOSIL] Generated %s, %s and %s\n",
               COMMON_FILE_NAME, MAPPING_FILE_NAME, RAW_PROGRAM_FILE_NAME);
    }
#elif defined(ARMZYNQ)
    run_armzynq();
#elif defined(CHECKRULE)
    printf("[CHECKRULE] SUCCESS: mapping contains no routing/collision error.\n");
#else
    set_error("no execution mode selected");
#endif

final_report:
    if (g_error)
        fprintf(stderr, "[CGLA ERROR] %s\n", g_error_msg);
}

void Close(void)
{
#if defined(ARMZYNQ)
    if (g_hw_ready) {
        if (g_hw_executed)
            cgra_write32(CGLA_CONTROL_ADDR, CGLA_CMD_STOP);
        cgra_close();
        g_hw_ready = 0;
        g_hw_executed = 0;
    }
#endif
}
