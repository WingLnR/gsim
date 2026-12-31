/* ====================================================================
 * Dia chi va trinh dieu khien cua GSIM_Core (dia chi tu, byte = nhan 4)
 *
 * Bien dich voi cung NQ da dat trong IP:  gcc -DGS_NQ=16 ...
 * Dung cho ca board (gsim_run.c) va sinh file lenh cho testbench.
 * ==================================================================== */
#ifndef GSIM_IP_H
#define GSIM_IP_H
#include "gsim_compile.h"

#define GSIM_IP_BASE_ADDR 0xA0000000UL
#ifndef GS_FRAC
#define GS_FRAC 30                                        /* 32 bit: 30 ; 18 bit: 16 */
#endif
#define GS_QB (GS_NQ <= 16 ? 4 : GS_NQ <= 32 ? 5 : GS_NQ <= 64 ? 6 : 7)     /* EIN_Core */
#define GS_RW (2 * GS_QB + 4)                             /* bit dia chi moi vung */
#define GS_REGION(r) ((uint32_t)(r) << GS_RW)
#define GSIM_IP_MAP_SIZE (4UL << (GS_RW + 3))

/* vung 0: EIN_Core, giong ein_ip.h */
#define GS_EIN_TABLE(q, sel) ((uint32_t)(8 * (q) + (sel)))
#define GS_EIN_CMD   (1U << (GS_QB + 4))                  /* +0 N, +1 LOAD, +2 START, +3 STOP, +4 DIRECT */
#define GS_EIN_READY (3U << (2 * GS_QB + 2))
/* vung 1: thanh ghi */
#define GS_REG(i)    (GS_REGION(1) + (i))
enum { R_N, R_NHALF, R_NPAR, R_NTRAIN, R_NOBS, R_ITERS, R_LR, R_REFRESH, R_START, R_STATUS, R_CYCLES, R_VERSION };
/* START: bit 0 = 1 ; bit 1 = tinh gradient. STATUS: bit 0 = xong, bit 1 = dang chay */
#define GS_SLOT(h, j)   (GS_REGION(2) + (uint32_t)(h) * GS_NQ + (j))
#define GS_THETA(p, hi) (GS_REGION(3) + 2 * (p) + (hi))    /* vong, Q8.32 ; ghi hi = 0 thi tu mo rong dau */
#define GS_OBS(k, w)    (GS_REGION(4) + 2 * (k) + (w))     /* w = 0: {a, b} ; 1: he so */
#define GS_GRAD(p, hi)  (GS_REGION(5) + 2 * (p) + (hi))    /* 40 bit, FRAC bit le */
#define GS_ENERGY(i, hi) (GS_REGION(6) + 2 * (i) + (hi))   /* 48 bit, FRAC bit le, vong i mod 1024 */
#define GS_ELEM(l, a, b) (GS_REGION(7) + ((((uint32_t)(l) * 2 * GS_NQ) + (a)) * 2 * GS_NQ) + (b))  /* M hoac L, a < b */

typedef struct {
    void (*wr)(void *ctx, uint32_t addr, uint32_t data);
    uint32_t (*rd)(void *ctx, uint32_t addr);
    void *ctx;
} GsBus;

static int32_t gs_fix(double v) { return (int32_t)llround(ldexp(v, GS_FRAC)); }
static int64_t gs_turn(double rad) { return llround(ldexp(rad / (2 * M_PI), 32)); }
static uint32_t gs_slot_word(const GsSlot *s) {
    return ((uint32_t)s->quad & 3) << 30 | ((uint32_t)s->pid & 0xFFF) << 18 | ((uint32_t)s->scale & 0x3FFFF);
}
static int32_t gs_lr(const GsProblem *p, const GsProgram *c) { return (int32_t)llround(ldexp(p->eta * c->norm / (2 * M_PI), 32)); }

/* gioi han cua IP, dung voi tham so mac dinh HW = 7, PW = 11, KW = 10 cua GSIM_Core */
#define GS_IP_HALF 128
#define GS_IP_PAR  2048
#define GS_IP_OBS  1024
static const char *gs_fits(const GsProblem *p, const GsProgram *c) {
    if (p->n < 2 || p->n > GS_NQ) return "so qubit vuot NQ";
    if (c->nhalf > GS_IP_HALF) return "qua nhieu nua lop (HW)";
    if (p->npar > GS_IP_PAR) return "qua nhieu tham so (PW)";
    if (c->nobs > GS_IP_OBS) return "qua nhieu so hang trong H (KW)";
    return NULL;
}

/* nap bai toan. trang thai tich do EIN_Core tinh */
static void gs_load(const GsBus *b, const GsProblem *p, const GsProgram *c) {
    #define W(a, d) b->wr(b->ctx, (a), (uint32_t)(d))
    W(GS_EIN_CMD + 3, 1); W(GS_EIN_CMD + 1, 1); W(GS_EIN_CMD, p->n);
    for (int q = 0; q < p->n; q++) {
        W(GS_EIN_TABLE(q, 5), gs_fix(sin(p->ang[q][0]) * cos(p->ang[q][1])));
        W(GS_EIN_TABLE(q, 6), gs_fix(sin(p->ang[q][0]) * sin(p->ang[q][1])));
        W(GS_EIN_TABLE(q, 4), gs_fix(cos(p->ang[q][0])));
    }
    W(GS_EIN_CMD + 2, 1);
    W(GS_REG(R_N), p->n); W(GS_REG(R_NHALF), c->nhalf); W(GS_REG(R_NPAR), p->npar ? p->npar : 1);
    W(GS_REG(R_NTRAIN), p->npar); W(GS_REG(R_NOBS), c->nobs); W(GS_REG(R_LR), gs_lr(p, c));
    for (int h = 0; h < c->nhalf; h++) for (int j = 0; j < p->n; j++) W(GS_SLOT(h, j), gs_slot_word(&c->slot[h][j]));
    for (int k = 0; k < c->nobs; k++) { W(GS_OBS(k, 0), c->oa[k] << 16 | c->ob[k]); W(GS_OBS(k, 1), gs_fix(c->ow[k] / c->norm)); }
    for (int i = 0; i < (p->npar ? p->npar : 1); i++) { const int64_t t = gs_turn(p->theta[i]); W(GS_THETA(i, 0), t); W(GS_THETA(i, 1), t >> 32); }
}
/* chay: grad = 0 chi xuoi va nang luong ; refresh = nap lai e_in sau moi bao nhieu vong, 0 = mot lan */
static void gs_start(const GsBus *b, int iters, int grad, int refresh) {
    W(GS_REG(R_ITERS), iters); W(GS_REG(R_REFRESH), refresh); W(GS_REG(R_START), 1 | (grad ? 2 : 0));
    #undef W
}
static int64_t gs_rd64(const GsBus *b, uint32_t lo, int bits) {
    const uint64_t v = (uint64_t)b->rd(b->ctx, lo + 1) << 32 | b->rd(b->ctx, lo);
    return (int64_t)(v << (64 - bits)) >> (64 - bits);
}
static double gs_get_energy(const GsBus *b, const GsProgram *c, int it) { return ldexp((double)gs_rd64(b, GS_ENERGY(it & 1023, 0), 48), -GS_FRAC) * c->norm; }
static double gs_get_grad(const GsBus *b, const GsProgram *c, int i) { return ldexp((double)gs_rd64(b, GS_GRAD(i, 0), 40), -GS_FRAC) * c->norm; }
static double gs_get_theta(const GsBus *b, int i) { return ldexp((double)gs_rd64(b, GS_THETA(i, 0), 40), -32) * 2 * M_PI; }
#endif
