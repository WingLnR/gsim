/* ====================================================================
 * Mo hinh C cua DLA_Core: DLA, structure constant cua tung cong, e_in.
 * Thu tu phan tu, thu tu cap va cach lam tron giong het mach, nen dung
 * lam golden cho testbench va de so ket qua doc ve tu board.
 *
 * Mot qubit = 2 bit (x, z): I = 00, X = 10, Y = 11, Z = 01.
 * ==================================================================== */
#ifndef DLA_MODEL_H
#define DLA_MODEL_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DLA_NQ
#define DLA_NQ 20
#endif
#ifndef DLA_DB
#define DLA_DB 10
#endif
#ifndef DLA_GB
#define DLA_GB 6
#endif
#define DLA_DMAX (1 << DLA_DB)
#define DLA_GMAX (1 << DLA_GB)
#define DLA_HS   (2 * DLA_DMAX)
#define DLA_FRAC 30

typedef struct { uint32_t x, z; } Pauli;
typedef struct {
    int n, G;
    Pauli gate[DLA_GMAX];
    double ang[32][2];                       /* theta, phi cua trang thai dau tung qubit */
} DlaProblem;
typedef struct {
    int D, npair, ovf;
    long probes, lookups;
    Pauli s[DLA_DMAX];
    int32_t ein[DLA_DMAX];
    int gidx[DLA_GMAX], cnt[DLA_GMAX];       /* cong g la phan tu nao, bao nhieu cap */
    uint32_t pair[DLA_GMAX][DLA_DMAX / 2];   /* {s = -1, c[14:0], b[15:0]}, b < c */
    int32_t slot[DLA_HS];
} DlaResult;

static inline int32_t dla_fix(double v) { return (int32_t)llround(ldexp(v, DLA_FRAC)); }
static inline int32_t dla_mul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b + (1LL << (DLA_FRAC - 1))) >> DLA_FRAC); }

/* [Pa, Pb] = 2 i s Pc. Tra ve s, 0 neu giao hoan */
static inline int dla_comm(Pauli a, Pauli b, Pauli *c) {
    #define PC(v) __builtin_popcount(v)
    c->x = a.x ^ b.x; c->z = a.z ^ b.z;
    if (!((PC(a.x & b.z) + PC(a.z & b.x)) & 1)) return 0;
    const int phi = (PC(a.x & a.z) + PC(b.x & b.z) - PC(c->x & c->z) + 2 * PC(a.z & b.x)) & 3;
    return phi == 1 ? 1 : -1;
}
static inline uint32_t dla_hash(Pauli p) {
    const uint64_t k = (uint64_t)p.x << 32 | p.z; uint64_t m = 0x9E3779B97F4A7C15ULL; uint32_t h = 0;
    for (int i = 0; i <= DLA_DB; i++) { h |= (uint32_t)__builtin_parityll(k & m) << i; m = m << 11 | m >> 53; }
    return h;
}
/* chi so cua p, them moi neu chua co, -1 neu DLA qua lon */
static inline int dla_find(DlaResult *r, Pauli p) {
    uint32_t h = dla_hash(p); r->lookups++;
    for (;; h = (h + 1) & (DLA_HS - 1)) {
        const int i = r->slot[h]; r->probes++;
        if (i < 0) break;
        if (r->s[i].x == p.x && r->s[i].z == p.z) return i;
    }
    if (r->D == DLA_DMAX) return -1;
    r->s[r->D] = p; r->slot[h] = r->D;
    return r->D++;
}
static inline void dla_ein(const DlaProblem *p, DlaResult *r) {
    int32_t t[32][4];
    for (int q = 0; q < p->n; q++) {
        const double a = p->ang[q][0], b = p->ang[q][1];
        t[q][1] = dla_fix(cos(a)); t[q][2] = dla_fix(sin(a) * cos(b)); t[q][3] = dla_fix(sin(a) * sin(b));
    }
    for (int i = 0; i < r->D; i++) {
        int32_t v = 1 << DLA_FRAC;
        for (uint32_t s = r->s[i].x | r->s[i].z; s; s &= s - 1) {
            const int q = __builtin_ctz(s);
            v = dla_mul(v, t[q][(r->s[i].x >> q & 1) << 1 | (r->s[i].z >> q & 1)]);
        }
        r->ein[i] = v;
    }
}
static inline void dla_solve(const DlaProblem *p, DlaResult *r) {
    r->D = r->npair = r->ovf = 0; r->probes = r->lookups = 0;
    memset(r->slot, -1, sizeof r->slot);
    for (int g = 0; g < p->G; g++) { r->gidx[g] = dla_find(r, p->gate[g]); r->cnt[g] = 0; if (r->gidx[g] < 0) { r->ovf = 1; return; } }
    for (int b = 0; b < r->D; b++) for (int g = 0; g < p->G; g++) {
        Pauli c; const int s = dla_comm(p->gate[g], r->s[b], &c);
        if (!s) continue;
        const int i = dla_find(r, c);
        if (i < 0) { r->ovf = 1; return; }
        if (b < i) { r->pair[g][r->cnt[g]++] = (uint32_t)(s < 0) << 31 | (uint32_t)i << 16 | (uint32_t)b; r->npair++; }
    }
    dla_ein(p, r);
}

/* "XIZY": ky tu dau la qubit 0 */
static inline int dla_parse(const char *s, Pauli *p) {
    p->x = p->z = 0; int q = 0;
    for (; s[q]; q++) {
        if (q >= DLA_NQ || !strchr("IXYZ", s[q])) return -1;
        if (s[q] == 'X' || s[q] == 'Y') p->x |= 1u << q;
        if (s[q] == 'Z' || s[q] == 'Y') p->z |= 1u << q;
    }
    return q;
}
static inline const char *dla_str(Pauli p, int n) {
    static char b[33];
    for (int q = 0; q < n; q++) b[q] = "IZXY"[(p.x >> q & 1) << 1 | (p.z >> q & 1)];
    b[n] = 0; return b;
}
/* File bai toan: "n G", G chuoi Pauli, roi n dong "theta phi" (radian). # la chu thich */
static inline int dla_read(const char *name, DlaProblem *p) {
    FILE *f = fopen(name, "r"); char w[256]; double v[2 + 64]; int nv = 0, ng = 0;
    if (!f) { perror(name); return 0; }
    memset(p, 0, sizeof *p);
    while (fscanf(f, "%255s", w) == 1) {
        if (w[0] == '#') { int c; while ((c = fgetc(f)) != '\n' && c != EOF) ; continue; }
        if (nv >= 2 && ng < p->G) {
            if (dla_parse(w, &p->gate[ng]) != p->n) { fprintf(stderr, "LOI: cong %d sai: %s\n", ng, w); fclose(f); return 0; }
            ng++; continue;
        }
        if (nv >= 2 + 2 * (nv >= 2 ? p->n : 0) && nv >= 2) break;
        char *e; v[nv++] = strtod(w, &e);
        if (*e) { fprintf(stderr, "LOI: khong hieu %s\n", w); fclose(f); return 0; }
        if (nv == 2) {
            p->n = (int)v[0]; p->G = (int)v[1];
            if (p->n < 1 || p->n > DLA_NQ || p->G < 1 || p->G > DLA_GMAX) { fprintf(stderr, "LOI: can n <= %d, G <= %d\n", DLA_NQ, DLA_GMAX); fclose(f); return 0; }
        }
    }
    fclose(f);
    if (nv != 2 + 2 * p->n || ng != p->G) { fprintf(stderr, "LOI: file thieu du lieu\n"); return 0; }
    for (int q = 0; q < p->n; q++) { p->ang[q][0] = v[2 + 2 * q]; p->ang[q][1] = v[3 + 2 * q]; }
    return 1;
}
#endif
