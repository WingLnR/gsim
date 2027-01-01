/* Dia chi tu cua DLA_Core (byte = nhan 4). Bien dich voi cung DLA_NQ, DLA_DB, DLA_GB da dat trong IP. */
#ifndef DLA_IP_H
#define DLA_IP_H
#include "dla_model.h"
#define DLA_IP_BASE_ADDR 0xA0000000UL
#define DLA_RW (DLA_GB + DLA_DB - 1)
#define DLA_REGION(r) ((uint32_t)(r) << DLA_RW)
#define DLA_IP_MAP_SIZE (4UL << (DLA_RW + 3))
enum { DLA_G, DLA_START, DLA_STATUS, DLA_D, DLA_NPAIR, DLA_CYCLES, DLA_VERSION };
/* START: 1 = DLA + structure constant + e_in, 2 = chi e_in (doi trang thai dau, giu DLA)
 * STATUS: bit 0 xong, 1 dang chay, 2 DLA > 2^DB, 3 so cong sai */
#define DLA_A_GATE(g, z) (DLA_REGION(1) + 2 * (uint32_t)(g) + (z))        /* ghi x truoc, z sau */
#define DLA_A_T(q, s)    (DLA_REGION(2) + 4 * (uint32_t)(q) + (s))        /* s: 1 = <Z>, 2 = <X>, 3 = <Y> */
#define DLA_A_STR(c, z)  (DLA_REGION(3) + 2 * (uint32_t)(c) + (z))
#define DLA_A_PAIR(g, k) (DLA_REGION(4) + ((uint32_t)(g) << (DLA_DB - 1)) + (k))
#define DLA_A_GINFO(g)   (DLA_REGION(5) + (g))                            /* {so cap, chi so trong DLA} */
#define DLA_A_EIN(c)     (DLA_REGION(6) + (c))
#define DLA_VER(ver) (((ver) & ~0xFU) == (0xD1000000U | DLA_NQ << 16 | DLA_DB << 8 | DLA_GB << 4))

typedef void (*dla_wr_t)(uint32_t addr, uint32_t data);
static inline void dla_load_state(dla_wr_t wr, const DlaProblem *p) {
    for (int q = 0; q < p->n; q++) {
        const double a = p->ang[q][0], b = p->ang[q][1];
        wr(DLA_A_T(q, 1), (uint32_t)dla_fix(cos(a)));
        wr(DLA_A_T(q, 2), (uint32_t)dla_fix(sin(a) * cos(b)));
        wr(DLA_A_T(q, 3), (uint32_t)dla_fix(sin(a) * sin(b)));
    }
}
static inline void dla_load(dla_wr_t wr, const DlaProblem *p) {
    wr(DLA_G, (uint32_t)p->G);
    for (int g = 0; g < p->G; g++) { wr(DLA_A_GATE(g, 0), p->gate[g].x); wr(DLA_A_GATE(g, 1), p->gate[g].z); }
    dla_load_state(wr, p);
}
#endif
