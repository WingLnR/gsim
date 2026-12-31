/* ====================================================================
 * Chay mot bai toan g-sim tren KR260
 *
 *   gcc -O2 -DGS_NQ=16 -o gsim_run gsim_run.c -lm      GS_NQ = NQ cua IP
 *   sudo ./load_bitstream.sh
 *   sudo ./gsim_run ising10.gsim [refresh] [MHz]
 *
 * refresh: nap lai e_in sau moi bao nhieu vong, 0 = mot lan (mac dinh 100)
 * MHz    : xung nhip PL, chi de doi so chu ky ra micro giay
 * ==================================================================== */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "gsim_ip.h"

#ifndef GS_EXTERN_BUS
static volatile uint32_t *ip;
static void bus_wr(void *c, uint32_t a, uint32_t d) { (void)c; ip[a] = d; __sync_synchronize(); }
static uint32_t bus_rd(void *c, uint32_t a) { (void)c; const uint32_t v = ip[a]; __sync_synchronize(); return v; }
static int bus_open(void) {
    const int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("/dev/mem"); return 0; }
    void *m = mmap(NULL, GSIM_IP_MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, GSIM_IP_BASE_ADDR);
    close(fd);
    if (m == MAP_FAILED) { perror("mmap"); return 0; }
    ip = m; return 1;
}
#else
void bus_wr(void *c, uint32_t a, uint32_t d); uint32_t bus_rd(void *c, uint32_t a); int bus_open(void);
#endif

static int wait_bit0(const GsBus *b, uint32_t a) {
    for (long i = 0; i < 200000000L; i++) if (b->rd(b->ctx, a) & 1) return 1;
    return 0;
}

int main(int argc, char **argv) {
    static GsProblem P; static GsProgram C;
    const GsBus b = { bus_wr, bus_rd, NULL };
    if (argc < 2) { fprintf(stderr, "dung: gsim_run bai_toan.gsim [refresh] [MHz]\n"); return 2; }
    const int refresh = argc > 2 ? atoi(argv[2]) : 100;
    const double mhz = argc > 3 ? atof(argv[3]) : 100;
    gs_read(argv[1], &P); gs_compile(&P, &C);
    if (gs_fits(&P, &C)) { fprintf(stderr, "LOI: %s\n", gs_fits(&P, &C)); return 1; }
    if (P.iters < 1) { fprintf(stderr, "LOI: iters phai >= 1\n"); return 1; }
    if (!bus_open()) return 1;

    const uint32_t ver = bus_rd(NULL, GS_REG(R_VERSION)), want = 0x47530000U | GS_QB << 12 | (GS_FRAC + 2);
    if ((ver & ~0xF00U) != want) { fprintf(stderr, "LOI: VERSION = %08x, can %08x (sai bitstream, dia chi goc, GS_NQ hoac GS_FRAC)\n", ver, want); return 1; }
    printf("IP: P = %d, %d bit\nn = %d, %d cong, %d tham so, %d nua lop, %d so hang trong H\n",
           1 << (ver >> 8 & 15), GS_FRAC + 2, P.n, P.ngate, P.npar, C.nhalf, C.nobs);

    gs_load(&b, &P, &C);
    if (!wait_bit0(&b, GS_EIN_READY)) { fprintf(stderr, "LOI: khoi e_in khong xong\n"); return 1; }
    gs_start(&b, P.iters, P.npar > 0, refresh);
    if (!wait_bit0(&b, GS_REG(R_STATUS))) { fprintf(stderr, "LOI: het thoi gian cho\n"); return 1; }

    const uint32_t cyc = bus_rd(NULL, GS_REG(R_CYCLES));
    const int first = P.iters > 1024 ? P.iters - 1024 : 0, step = (P.iters - first) / 10 + 1;      /* IP giu 1024 vong cuoi */
    for (int i = first; i < P.iters; i++) if ((i - first) % step == 0 || i == P.iters - 1) printf("vong %5d   E = %+.8f\n", i, gs_get_energy(&b, &C, i));
    for (int i = 0; i < P.npar; i++) printf("theta %d %+.8f\n", i, gs_get_theta(&b, i));
    printf("%u chu ky, %.1f chu ky moi vong, %.3f us moi vong o %.0f MHz\n", cyc, (double)cyc / P.iters, cyc / mhz / P.iters, mhz);
    return 0;
}
