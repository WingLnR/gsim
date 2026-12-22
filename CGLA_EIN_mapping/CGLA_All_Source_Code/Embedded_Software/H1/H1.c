#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "../CGLA.h"
#include "../CGLAlib.c"

/*
 * h1 = ((a + b) ^ (c - d)) & (e + f)
 *
 * This single source is used for all three main software flows:
 *
 *   ARMSIL:
 *       C-level architecture simulation of the mapped CGLA program.
 *
 *   VIVADOSIL:
 *       Generate Instruction_File.hex and Data_File.hex for TB_CGLA_Core.v.
 *
 *   ARMZYNQ:
 *       Download the exact same instruction/data image to the FPGA CGLA IP
 *       through the host driver and execute it.
 */

int main(void)
{
    const U32 a = 47u;
    const U32 b = 20u;
    const U32 c = 50u;
    const U32 d = 8u;
    const U32 e = 7u;
    const U32 f = 5u;
#if !defined(CHECKRULE)
    const U32 golden = ((a + b) ^ (c - d)) & (e + f);
#endif
#if defined(ARMSIL) || defined(ARMZYNQ)
    U32 result = 0u;
#endif

    Init();

    // ============================================================
    // Local data-memory initialization
    //
    // PE ID = row*4 + column.
    // PE00..PE03 load a,b,c,d.
    // PE12(id=6) and PE13(id=7) load e,f.
    // ============================================================
    LDM_Write(0, 0, a);
    LDM_Write(1, 0, b);
    LDM_Write(2, 0, c);
    LDM_Write(3, 0, d);
    LDM_Write(6, 0, e);
    LDM_Write(7, 0, f);

    // ============================================================
    // FRAME 0
    //
    // PE_ROW0: load a,b,c,d from the local memories.
    // PE_ROW1: (a+b), (c-d), and load e,f.
    // PE_ROW2: XOR and (e+f).
    // PE_ROW3: final AND.
    // ============================================================
    BeginFrame();

    LW(PE(0,0), SRC(3,0,D1), 0);
    LW(PE(0,1), SRC(3,0,D1), 0);
    LW(PE(0,2), SRC(3,0,D1), 0);
    LW(PE(0,3), SRC(3,0,D1), 0);

    EX(PE(1,0), SRC(0,0,D2), SRC(0,1,D2), OP_ADD);
    EX(PE(1,1), SRC(0,2,D2), SRC(0,3,D2), OP_SUB);
    LW(PE(1,2), SRC(0,0,D1), 0);
    LW(PE(1,3), SRC(0,0,D1), 0);

    EX(PE(2,0), SRC(1,0,D1), SRC(1,1,D1), OP_XOR);
    EX(PE(2,1), SRC(1,2,D2), SRC(1,3,D2), OP_ADD);

    EX(PE(3,0), SRC(2,0,D1), SRC(2,1,D1), OP_AND);

    EndFrame();

    // ============================================================
    // FRAME 1
    //
    // The result currently exists at PE30.D1.
    // Circulate it once around the vertical CGLA ring and write it
    // back to PE30.local_mem[1], allowing the external bus/TB/ARM
    // software to read the final result from a deterministic address.
    // ============================================================
    BeginFrame();

    EX(PE(0,0), SRC(3,0,D1), SRC(3,0,D1), OP_NOP);
    EX(PE(1,0), SRC(0,0,D1), SRC(0,0,D1), OP_NOP);
    EX(PE(2,0), SRC(1,0,D1), SRC(1,0,D1), OP_NOP);
    SW(PE(3,0), SRC(2,0,D1), SRC(2,0,D1), 1);

    EndFrame();

    Final();

    if (CGLA_Has_Error()) {
        fprintf(stderr, "H1 failed: %s\n", CGLA_Last_Error());
        Close();
        return 1;
    }

#if defined(ARMSIL) || defined(ARMZYNQ)
    result = LDM_Read(12, 1);   // PE30 = PE ID 12

    printf("------------------------------------------------------------\n");
    printf("h1 = ((%u + %u) ^ (%u - %u)) & (%u + %u)\n",
           a, b, c, d, e, f);
    printf("Golden = 0x%08X\n", golden);
    printf("CGLA   = 0x%08X\n", result);

    if (result == golden)
        printf("[PASS] h1 mapping is correct.\n");
    else {
        printf("[FAIL] h1 mismatch.\n");
        Close();
        return 2;
    }
#elif defined(VIVADOSIL)
    printf("[VIVADOSIL] h1 golden value = 0x%08X\n", golden);
    printf("[VIVADOSIL] TB result location: PE30/local_mem[1] (PE ID 12)\n");
#elif defined(CHECKRULE)
    printf("[CHECKRULE] h1 mapping accepted: %u frame(s), %u word(s).\n",
           CGLA_Frame_Count(), CGLA_Program_Word_Count());
#endif

    Close();
    return 0;
}
