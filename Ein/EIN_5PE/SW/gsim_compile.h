/* ====================================================================
 * Dich mot mach fermion tu do bat ky thanh lich chay cua GSIM_Core
 *
 * Moi chuoi Pauli dang  Z_i  hoac  A_i Z..Z B_j  (A, B la X hoac Y) la mot cap
 * chi so Majorana (a, b), 0 <= a, b < 2n:
 *     g_{2i} = Z..Z X_i ,  g_{2i+1} = Z..Z Y_i ,  M[a][b] = < -i g_a g_b >
 * Cong exp(-i t/2 S) la phep xoay hai chi so (a, b) cua M.
 *
 * Phan cung chi xoay hai VI TRI lien nhau (k, k+1): nua lop h chan dung k chan,
 * h le dung k le. Cap o xa duoc dua lai gan bang phep doi cho, chinh la phep
 * xoay 1/4 vong tren cung mach. Vi vay mach chay duoc moi phep xoay trong SO(2n).
 *
 * Moi o lich (h, j), k = 2j + (h & 1):  goc = scale * theta[pid] + quad * 1/4 vong
 * Nhieu o co the dung chung mot tham so.
 * ==================================================================== */
#ifndef GSIM_COMPILE_H
#define GSIM_COMPILE_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef GS_NQ
#define GS_NQ 64
#endif
#define GS_HMAX 1024
#define GS_NP   4096
#define GS_NT   9000
#define GS_NG   40000

typedef struct { int a, b, sg; } GsPair;                 /* chuoi = sg * (-i g_a g_b) */
typedef struct { int a, b, pid; double scale; char s[GS_NQ + 1]; int q0; } GsGate;
typedef struct { int a, b; double w; char s[GS_NQ + 1]; int q0; } GsTerm;
typedef struct { int32_t scale; int16_t pid; int8_t quad; } GsSlot;

typedef struct {                                        /* bai toan */
    int n, ngate, nterm, npar, iters;
    double eta, ang[GS_NQ][2], theta[GS_NP];
    GsGate gate[GS_NG];
    GsTerm term[GS_NT];
} GsProblem;

typedef struct {                                        /* lich da dich */
    int nhalf;
    int pos[2 * GS_NQ], sg[2 * GS_NQ], at[2 * GS_NQ];   /* chi so -> vi tri, dau ; vi tri -> chi so */
    int next[2 * GS_NQ], last[2 * GS_NQ];
    int nobs, oa[GS_NT], ob[GS_NT];
    double ow[GS_NT], norm;                             /* H chia norm de khong tran so */
    GsSlot slot[GS_HMAX][GS_NQ];
} GsProgram;

/* "XZZY" bat dau o qubit q0 -> cap Majorana ; 0 neu chuoi khong thuoc so(2n) */
static int gs_pair(const char *s, int q0, int n, GsPair *r) {
    const int L = (int)strlen(s);
    if (L < 1 || q0 < 0 || q0 + L > n) return 0;
    if (L == 1) {
        if (s[0] != 'Z') return 0;
        r->a = 2 * q0; r->b = 2 * q0 + 1; r->sg = 1; return 1;
    }
    for (int i = 1; i + 1 < L; i++) if (s[i] != 'Z') return 0;
    if ((s[0] != 'X' && s[0] != 'Y') || (s[L - 1] != 'X' && s[L - 1] != 'Y')) return 0;
    r->a = 2 * q0 + (s[0] == 'X');                      /* -i X Z = -Y ,  -i Y Z = X */
    r->b = 2 * (q0 + L - 1) + (s[L - 1] == 'Y');
    r->sg = s[0] == 'X' ? 1 : -1;
    return 1;
}
static void gs_die(const char *m, const char *s) { fprintf(stderr, "%s: %s\n", m, s); exit(1); }

/* cong exp(-i scale*theta[pid]/2 S) */
static void gs_gate(GsProblem *p, int pid, double scale, const char *s, int q0) {
    GsPair r;
    if (!gs_pair(s, q0, p->n, &r)) gs_die("chuoi khong thuoc so(2n)", s);
    if (p->ngate == GS_NG || pid < 0 || pid >= GS_NP) gs_die("qua nhieu cong hoac tham so", s);
    GsGate *g = &p->gate[p->ngate++];
    g->a = r.a; g->b = r.b; g->scale = scale; g->pid = pid; g->q0 = q0; strcpy(g->s, s);
    if (r.sg < 0) { g->a = r.b; g->b = r.a; }
    if (pid >= p->npar) p->npar = pid + 1;
}
static void gs_term(GsProblem *p, double w, const char *s, int q0) {
    GsPair r;
    if (!gs_pair(s, q0, p->n, &r)) gs_die("so hang cua H khong thuoc so(2n)", s);
    if (p->nterm == GS_NT) gs_die("H qua nhieu so hang", s);
    GsTerm *t = &p->term[p->nterm++];
    t->a = r.a; t->b = r.b; t->w = w * r.sg; t->q0 = q0; strcpy(t->s, s);
}

/* dat phep xoay hai vi tri k, k+1 vao o som nhat ; gop voi o cu neu cung cap */
static void gs_place(GsProgram *c, int k, int32_t scale, int pid, int quad) {
    if (c->last[k] >= 0 && c->last[k] == c->last[k + 1]) {
        GsSlot *s = &c->slot[c->last[k] / GS_NQ][c->last[k] % GS_NQ];
        const int32_t sum = s->scale + scale;
        if (!scale || !s->scale || (s->pid == pid && sum > -131072 && sum < 131072)) {
            if (scale) { s->scale = sum; s->pid = (int16_t)pid; }
            s->quad = (int8_t)((s->quad + quad) & 3);
            return;
        }
    }
    int h = c->next[k] > c->next[k + 1] ? c->next[k] : c->next[k + 1];
    if ((h ^ k) & 1) h++;
    if (h >= GS_HMAX) gs_die("mach qua sau", "tang GS_HMAX");
    c->slot[h][k / 2] = (GsSlot){ scale, (int16_t)pid, (int8_t)(quad & 3) };
    c->last[k] = c->last[k + 1] = h * GS_NQ + k / 2;
    c->next[k] = c->next[k + 1] = h + 1;
    if (h + 1 > c->nhalf) c->nhalf = h + 1;
}
static void gs_swap(GsProgram *c, int k) {              /* v_k' = -v_{k+1} , v_{k+1}' = v_k */
    const int x = c->at[k], y = c->at[k + 1];
    gs_place(c, k, 0, 0, 1);
    c->at[k] = y; c->at[k + 1] = x; c->pos[x] = k + 1; c->pos[y] = k; c->sg[y] = -c->sg[y];
}
static void gs_route(GsProgram *c, int a, int b, int up) {     /* a di len up buoc, b di xuong phan con lai */
    int lo = c->pos[a], hi = c->pos[b];
    if (lo > hi) { const int t = lo; lo = hi; hi = t; }
    int down = hi - lo - 1 - up;
    while (up-- > 0) gs_swap(c, lo++);
    while (down-- > 0) gs_swap(c, --hi);
}
static void gs_compile(const GsProblem *p, GsProgram *c) {
    const int N = 2 * p->n;
    memset(c, 0, sizeof *c);
    for (int k = 0; k < N; k++) { c->pos[k] = c->at[k] = k; c->sg[k] = 1; c->last[k] = -1; }
    GsProgram *t = malloc(sizeof *t), *best = malloc(sizeof *best);
    for (int i = 0; i < p->ngate; i++) {
        const GsGate *g = &p->gate[i];
        const int D = abs(c->pos[g->a] - c->pos[g->b]);
        const int32_t sc = (int32_t)lround(g->scale * 65536);
        if (sc <= -131072 || sc >= 131072) gs_die("he so goc phai nam trong (-2, 2)", g->s);
        if (D > 1) {                                    /* thu moi cach chia duong di, lay cach som nhat */
            int bt = 1 << 30;
            for (int up = 0; up < D; up++) {
                if (D > 8 && up != 0 && up != D - 1 && abs(up - D / 2) > 1) continue;
                *t = *c; gs_route(t, g->a, g->b, up);
                const int x = t->pos[g->a], y = t->pos[g->b], k = x < y ? x : y;
                int e = t->next[k] > t->next[k + 1] ? t->next[k] : t->next[k + 1];
                e += (e ^ k) & 1;
                if (e < bt) { bt = e; *best = *t; }
            }
            *c = *best;
        }
        const int x = c->pos[g->a], y = c->pos[g->b], sg = c->sg[g->a] * c->sg[g->b];
        gs_place(c, x < y ? x : y, x < y ? sg * sc : -sg * sc, g->pid, 0);
    }
    free(t); free(best);
    if (!c->nhalf) c->nhalf = 1;
    /* H o vi tri cuoi mach, gop so hang trung */
    double *row = calloc(N, sizeof *row);
    for (int i = 0; i < p->nterm; i++) {
        int x = c->pos[p->term[i].a], y = c->pos[p->term[i].b], j;
        double w = p->term[i].w * c->sg[p->term[i].a] * c->sg[p->term[i].b];
        if (x > y) { const int z = x; x = y; y = z; w = -w; }
        for (j = 0; j < c->nobs && (c->oa[j] != x || c->ob[j] != y); j++) ;
        if (j == c->nobs) { c->oa[j] = x; c->ob[j] = y; c->ow[j] = 0; c->nobs++; }
        c->ow[j] += w;
    }
    for (int j = 0; j < c->nobs; j++) { row[c->oa[j]] += fabs(c->ow[j]); row[c->ob[j]] += fabs(c->ow[j]); }
    for (int k = 0; k < N; k++) if (row[k] > c->norm) c->norm = row[k];
    if (c->norm == 0) c->norm = 1;
    free(row);
}

/* ------------------------- file bai toan ----------------------------- *
 *   n 6                      so qubit (dong dau tien)
 *   qubit 0 1.57 0.3         goc Bloch cua qubit 0 (mac dinh |0>)
 *   theta 0 0.1              gia tri dau cua tham so
 *   gate 0 1.0 XX 2          exp(-i 1.0*theta0/2 X2 X3)
 *   ham -1.0 Z 4             them -1.0 * Z4 vao H
 *   eta 0.05                 buoc hoc
 *   iters 100                                                             */
static void gs_read(const char *path, GsProblem *p) {
    FILE *f = fopen(path, "r"); char line[512], s[128]; int i, q; double x, y;
    if (!f) gs_die("khong mo duoc file", path);
    memset(p, 0, sizeof *p); p->iters = 1;
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#'); if (h) *h = 0;
        if (sscanf(line, " n %d", &i) == 1) { if (i < 2 || i > GS_NQ) gs_die("n khong hop le", line); p->n = i; }
        else if (sscanf(line, " qubit %d %lf %lf", &i, &x, &y) == 3 && i >= 0 && i < p->n) { p->ang[i][0] = x; p->ang[i][1] = y; }
        else if (sscanf(line, " theta %d %lf", &i, &x) == 2 && i >= 0 && i < GS_NP) p->theta[i] = x;
        else if (sscanf(line, " gate %d %lf %64s %d", &i, &x, s, &q) == 4) gs_gate(p, i, x, s, q);
        else if (sscanf(line, " ham %lf %64s %d", &x, s, &q) == 3) gs_term(p, x, s, q);
        else if (sscanf(line, " eta %lf", &x) == 1) p->eta = x;
        else if (sscanf(line, " iters %d", &i) == 1) p->iters = i;
        else if (strspn(line, " \t\r\n") != strlen(line)) gs_die("dong khong hieu", line);
    }
    fclose(f);
    if (!p->n || !p->nterm) gs_die("thieu n hoac H", path);
}

/* ---------------------------- mo hinh mau ----------------------------- */
static double gs_rand(void) { return rand() / (RAND_MAX + 1.0); }
static const char *GS_MODELS[] = { "ising", "ising_tied", "xy", "xydm", "hopping", "ring", "longrange", NULL };
/* moi mo hinh: trang thai dau tich ngau nhien (ring: |0..0>), H ngau nhien tung vi tri */
static int gs_model(const char *m, int n, int L, GsProblem *p) {
    static const char *P2[] = { "XX", "YY", "XY", "YX" };
    int id = 0; char s[GS_NQ + 1];
    memset(p, 0, sizeof *p); p->n = n; p->iters = 1; p->eta = 0.05;
    while (GS_MODELS[id] && strcmp(GS_MODELS[id], m)) id++;
    if (!GS_MODELS[id]) return 0;
    if (id != 5) for (int q = 0; q < n; q++) { p->ang[q][0] = M_PI * gs_rand(); p->ang[q][1] = 2 * M_PI * gs_rand(); }
    #define R (2 * gs_rand() - 1)
    double J[4][GS_NQ], hz[GS_NQ];
    for (int q = 0; q < n; q++) { hz[q] = R; for (int k = 0; k < 4; k++) J[k][q] = R; }
    int pid = 0;
    for (int l = 0; l < L; l++) {
        if (id == 0 || id == 5) {                       /* Ising truong ngang, chuoi mo / vong kin */
            for (int q = 0; q < n; q++) gs_gate(p, pid++, 1, "Z", q);
            for (int q = 0; q + 1 < n; q++) gs_gate(p, pid++, 1, "XX", q);
            if (id == 5) {                              /* so chan le +1: X_0 X_{n-1} = -Y Z..Z Y */
                memset(s, 'Z', n); s[0] = s[n - 1] = 'Y'; s[n] = 0; gs_gate(p, pid++, -1, s, 0);
            }
        } else if (id == 1) {                           /* 2 tham so moi lop, dung chung, co he so tung vi tri */
            for (int q = 0; q < n; q++) gs_gate(p, pid, hz[q], "Z", q);
            for (int q = 0; q + 1 < n; q++) gs_gate(p, pid + 1, J[0][q], "XX", q);
            pid += 2;
        } else if (id == 2 || id == 3) {                /* XY trong truong z ; them XY, YX (Dzyaloshinskii-Moriya) */
            for (int q = 0; q < n; q++) gs_gate(p, pid++, 1, "Z", q);
            for (int k = 0; k < (id == 2 ? 2 : 4); k++) for (int o = 0; o < 2; o++) for (int q = o; q + 1 < n; q += 2) gs_gate(p, pid++, 1, P2[k], q);
        } else if (id == 4) {                           /* xoay orbital mot electron: mot goc cho hai chuoi */
            for (int o = 0; o < 2; o++) for (int q = o; q + 1 < n; q += 2) {
                gs_gate(p, pid, 1, "XY", q); gs_gate(p, pid, -1, "YX", q); pid++;
            }
            for (int q = 0; q < n; q++) gs_gate(p, pid++, 1, "Z", q);
        } else {                                        /* chuoi dai ngau nhien A Z..Z B */
            for (int g = 0; g < n; g++) {
                const int a = (int)(gs_rand() * n), b = (int)(gs_rand() * n), lo = a < b ? a : b, len = abs(a - b) + 1;
                memset(s, 'Z', len); s[len] = 0;
                if (len > 1) { s[0] = gs_rand() < .5 ? 'X' : 'Y'; s[len - 1] = gs_rand() < .5 ? 'X' : 'Y'; }
                gs_gate(p, pid++, R, s, lo);
            }
        }
    }
    for (int q = 0; q < n; q++) gs_term(p, hz[q], "Z", q);
    for (int k = 0; k < (id < 2 || id == 5 ? 1 : id == 3 || id == 6 ? 4 : 2); k++) for (int q = 0; q + 1 < n; q++) gs_term(p, J[k][q], P2[k], q);
    if (id == 5) { memset(s, 'Z', n); s[0] = s[n - 1] = 'Y'; s[n] = 0; gs_term(p, -J[0][n - 1], s, 0); }
    if (id == 6) for (int a = 0; a < n; a++) for (int b = a + 2; b < n; b++) {
        memset(s, 'Z', b - a + 1); s[0] = 'X'; s[b - a] = 'X'; s[b - a + 1] = 0; gs_term(p, R / n, s, a);
    }
    for (int i = 0; i < p->npar; i++) p->theta[i] = 2 * M_PI * (gs_rand() - 0.5);
    #undef R
    return 1;
}
#endif
