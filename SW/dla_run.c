/* ====================================================================
 * Chay DLA_Core tren KR260 va so tung bit voi mo hinh C
 *
 *   gcc -O2 -o dla_run dla_run.c -lm       (them -DDLA_NQ= -DDLA_DB= -DDLA_GB= neu khac mac dinh)
 *   sudo ./load_bitstream.sh
 *   sudo ./dla_run ising10.dla [MHz]       MHz: xung nhip PL, chi de doi chu ky ra micro giay
 * ==================================================================== */
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "dla_ip.h"

#ifndef DLA_EXTERN_BUS
static volatile uint32_t *ip;
static void bus_wr(uint32_t a, uint32_t d) { ip[a] = d; __sync_synchronize(); }
static uint32_t bus_rd(uint32_t a) { const uint32_t v = ip[a]; __sync_synchronize(); return v; }
static int bus_open(void) {
    const int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("/dev/mem"); return 0; }
    void *m = mmap(NULL, DLA_IP_MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, DLA_IP_BASE_ADDR);
    close(fd);
    if (m == MAP_FAILED) { perror("mmap"); return 0; }
    ip = m; return 1;
}
#else
void bus_wr(uint32_t a, uint32_t d); uint32_t bus_rd(uint32_t a); int bus_open(void);
#endif
static double us(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec * 1e-3; }
static int go(uint32_t mode) {
    bus_wr(DLA_START, mode);
    for (long i = 0; i < 100000000L; i++) if (bus_rd(DLA_STATUS) & 1) return 1;
    fprintf(stderr, "LOI: het thoi gian cho\n"); return 0;
}
static int bad;
static void cmp(const char *what, int i, uint32_t hw, uint32_t sw) {
    if (hw != sw && bad++ < 8) printf("  SAI %s %d: mach %08x, mo hinh %08x\n", what, i, hw, sw);
}

int main(int argc, char **v) {
    static DlaProblem P; static DlaResult R;
    if (argc < 2) { fprintf(stderr, "dung: dla_run bai_toan.dla [MHz]\n"); return 2; }
    const double mhz = argc > 2 ? atof(v[2]) : 100;
    if (!dla_read(v[1], &P) || !bus_open()) return 1;
    const uint32_t ver = bus_rd(DLA_VERSION);
    if (!DLA_VER(ver)) { fprintf(stderr, "LOI: VERSION = %08x (sai bitstream, dia chi goc, DLA_NQ, DLA_DB hoac DLA_GB)\n", ver); return 1; }

    double t0 = us(); dla_solve(&P, &R); const double t_sw = us() - t0;
    t0 = us(); dla_load(bus_wr, &P); const double t_ld = us() - t0;
    t0 = us(); if (!go(1)) return 1; const double t_hw = us() - t0;
    const uint32_t st = bus_rd(DLA_STATUS), cyc = bus_rd(DLA_CYCLES);
    if (st & 4) { printf("DLA lon hon %d phan tu, mach dung. Mo hinh C: %s\n", DLA_DMAX, R.ovf ? "cung vay" : "KHONG, sai"); return !R.ovf; }
    if (st & 8) { printf("LOI: so cong khong hop le\n"); return 1; }

    cmp("D", 0, bus_rd(DLA_D), R.D); cmp("so cap", 0, bus_rd(DLA_NPAIR), R.npair);
    for (int i = 0; i < R.D; i++) { cmp("chuoi x", i, bus_rd(DLA_A_STR(i, 0)), R.s[i].x); cmp("chuoi z", i, bus_rd(DLA_A_STR(i, 1)), R.s[i].z); cmp("e_in", i, bus_rd(DLA_A_EIN(i)), (uint32_t)R.ein[i]); }
    for (int g = 0; g < P.G; g++) { cmp("cong", g, bus_rd(DLA_A_GINFO(g)), (uint32_t)R.cnt[g] << 16 | R.gidx[g]); for (int k = 0; k < R.cnt[g]; k++) cmp("cap", g, bus_rd(DLA_A_PAIR(g, k)), R.pair[g][k]); }

    printf("n = %d, %d cong, DLA = %d, %d cap khac 0\n", P.n, P.G, R.D, R.npair);
    for (int i = 0; i < R.D && i < 6; i++) printf("  e_in[%d] %s = %+.9f\n", i, dla_str(R.s[i], P.n), ldexp((int32_t)bus_rd(DLA_A_EIN(i)), -DLA_FRAC));
    printf("mach: %u chu ky = %.2f us o %.0f MHz\n", cyc, cyc / mhz, mhz);
    printf("do tu CPU: nap %.1f us, chay %.1f us ; mo hinh C tren CPU nay: %.1f us (mot lan)\n", t_ld, t_hw, t_sw);
    printf(bad ? "SAI %d gia tri\n" : "DAT, khop tung bit\n", bad);
    return bad != 0;
}
