/* ================================================================
 * Ảnh hưởng của số PE: chạy IP e_in với 10, 12, 14, 16, 18, 20 qubit
 *
 *   gcc -O3 -Wall -o ein_scale ein_scale.c -lm
 *   sudo ./ein_scale              1000 test mỗi cỡ
 *   sudo ./ein_scale 200 100      200 test, clock PL 100 MHz (để đổi ra ns)
 *
 * Cùng một file cho mọi bitstream: nạp bản NPE = 5, chạy, nạp bản
 * NPE = 10, chạy lại, rồi so hai bảng. Chương trình tự đọc NPE từ IP.
 *
 *   tinh (ck)  chu kỳ từ START tới READ do MẠCH đếm, không lẫn AXI.
 *              Chỉ cột này thay đổi theo số PE.
 *   cho (ns)   CPU ghi START rồi hỏi READ_READY, gồm cả trễ AXI
 *   nap, doc   CPU ghi bảng, CPU đọc e_in: không phụ thuộc số PE
 *
 * Mỗi giá trị e_in được so từng bit với golden Q2.30 tính trên CPU.
 * ================================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

#include "ein_ip.h"

#define NMAX           20
#define RESULTS(n)     (2 * (n) * ((n) - 1))
#define READY_TIMEOUT  1000000U
#define PI             3.14159265358979323846

#if EIN_NQ < NMAX
#error "IP phai co NQ >= 20"
#endif

static const int SIZES[] = { 10, 12, 14, 16, 18, 20 };

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

static uint32_t rng_state = 2026;
static double rng_unit(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state / 4294967296.0;
}

static int32_t mul_q30(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b + (1LL << 29)) >> 30);
}

/* Cùng phép nhân và làm tròn với EIN_PE.v; thứ tự q, i, đóng X rồi Y */
static void golden(int n, const int32_t *x, const int32_t *y, const int32_t *z, int32_t *e)
{
    int32_t S[2 * NMAX];

    S[0] = x[0];
    S[1] = y[0];
    for (int q = 1; q < n; q++) {
        for (int i = 0; i < 2 * q; i++) {
            *e++ = mul_q30(S[i], x[q]);
            *e++ = mul_q30(S[i], y[q]);
            S[i] = mul_q30(S[i], z[q]);
        }
        S[2 * q]     = x[q];
        S[2 * q + 1] = y[q];
    }
}

/* Số chu kỳ theo lịch chạy, xem mục 2 của README */
static int model_cycles(int n, int npe)
{
    int t = 1, r;
    for (r = 1; npe * r < n - 1; r++) {
        const int busy = npe * r < n - 1 - npe ? npe * r : n - 1 - npe;
        t += 2 * busy + 2 > npe + 1 ? 2 * busy + 2 : npe + 1;
    }
    return t + (n - 2 - npe * (r - 1)) + 2 * (n - 1) + 2;
}

int main(int argc, char *argv[])
{
    const int    total = argc > 1 ? atoi(argv[1]) : 1000;
    const double mhz   = argc > 2 ? atof(argv[2]) : 0.0;
    int bad_all = 0;

    if (total < 1 || mhz < 0) {
        fprintf(stderr, "Cach dung: %s [so test moi co] [clock PL, MHz]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) {
        perror("ERROR: Cannot open /dev/mem");
        return EXIT_FAILURE;
    }
    volatile uint32_t *ip = (volatile uint32_t *)mmap(NULL, EIN_IP_MAP_SIZE,
            PROT_READ | PROT_WRITE, MAP_SHARED, fd, EIN_IP_BASE_ADDR);
    if (ip == MAP_FAILED) {
        perror("ERROR: mmap EIN_Acceleration_IP failed");
        close(fd);
        return EXIT_FAILURE;
    }

    write_reg(ip, REG_STOP_OFFSET, 1);                 /* đưa IP về IDLE */
    const int npe = (int)read_reg(ip, REG_NPE_OFFSET);
    if (npe < 2 || npe > 127) {
        fprintf(stderr, "ERROR: IP tra ve NPE = %d. Sai bitstream, hoac EIN_NQ khac NQ cua IP\n", npe);
        return EXIT_FAILURE;
    }

    printf("\nIP co %d PE, %d test moi co\n\n", npe, total);
    printf("  n | so e_in | tinh (ck) | ly thuyet |%s cho (ns) | nap (ns) | doc (ns) | dung\n",
           mhz > 0 ? " tinh (ns) |" : "");

    for (size_t s = 0; s < sizeof SIZES / sizeof SIZES[0]; s++) {
        const int n = SIZES[s], m = RESULTS(n);
        uint64_t t_load = 0, t_wait = 0, t_read = 0;
        uint32_t cyc_min = UINT32_MAX, cyc_max = 0;
        int pass = 0;

        for (int k = 0; k < total; k++) {
            int32_t x[NMAX], y[NMAX], z[NMAX], ref[RESULTS(NMAX)] = { 0 }, e[RESULTS(NMAX)];
            uint32_t polls = 0;

            for (int q = 0; q < n; q++) {
                const double th = PI * rng_unit(), ph = 2 * PI * rng_unit();
                x[q] = (int32_t)lround(sin(th) * cos(ph) * 1073741824.0);
                y[q] = (int32_t)lround(sin(th) * sin(ph) * 1073741824.0);
                z[q] = (int32_t)lround(cos(th) * 1073741824.0);
            }

            const uint64_t t0 = now_ns();
            write_reg(ip, REG_LOAD_OFFSET, 1);
            write_reg(ip, REG_N_OFFSET, (uint32_t)n);
            for (int q = 0; q < n; q++) {
                write_reg(ip, REG_TABLE(q, SEL_X),    (uint32_t)x[q]);
                write_reg(ip, REG_TABLE(q, SEL_Y),    (uint32_t)y[q]);
                write_reg(ip, REG_TABLE(q, SEL_PASS), (uint32_t)z[q]);
            }
            const uint64_t t1 = now_ns();
            write_reg(ip, REG_START_OFFSET, 1);
            while (!(read_reg(ip, REG_READY_OFFSET) & 1U))
                if (++polls >= READY_TIMEOUT) {
                    fprintf(stderr, "ERROR: TIMEOUT, n = %d, test %d\n", n, k);
                    return EXIT_FAILURE;
                }
            const uint64_t t2 = now_ns();
            int j = 0;
            for (int q = 1; q < n; q++)
                for (int i = 0; i < 2 * q; i++) {
                    e[j++] = (int32_t)read_reg(ip, REG_E(0, q, i, 0));
                    e[j++] = (int32_t)read_reg(ip, REG_E(0, q, i, 1));
                }
            const uint64_t t3 = now_ns();
            const uint32_t cyc = read_reg(ip, REG_CYCLES_OFFSET);
            write_reg(ip, REG_STOP_OFFSET, 1);

            t_load += t1 - t0;
            t_wait += t2 - t1;
            t_read += t3 - t2;
            if (cyc < cyc_min) cyc_min = cyc;
            if (cyc > cyc_max) cyc_max = cyc;

            golden(n, x, y, z, ref);
            int bad = 0;
            for (j = 0; j < m; j++) bad += e[j] != ref[j];
            if (!bad) pass++;
        }

        const int model = model_cycles(n, npe);
        const int ok = pass == total && cyc_min == cyc_max && (int)cyc_max == model;
        printf(" %2d | %7d | %9u | %9d |", n, m, cyc_max, model);
        if (mhz > 0) printf(" %9.0f |", cyc_max * 1000.0 / mhz);
        printf(" %8.0f | %8.0f | %8.0f | %d/%d%s\n", (double)t_wait / total,
               (double)t_load / total, (double)t_read / total, pass, total, ok ? "" : "  <-- SAI");
        if (!ok) bad_all++;
    }
    munmap((void *)ip, EIN_IP_MAP_SIZE);
    close(fd);
    printf("\n%s\n\n", bad_all ? "CO LOI" : "TAT CA DUNG");
    return bad_all ? EXIT_FAILURE : EXIT_SUCCESS;
}
