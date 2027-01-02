/* ================================================================
 * Đo thời gian tính e_in: software (CPU) so với IP trên PL
 *
 *   gcc -O3 -Wall -o ein_bench bench.c -lm
 *   sudo ./ein_bench              n = 10
 *   sudo ./ein_bench 8            n = 8
 *   ./ein_bench 10 sw             chỉ đo software, không đụng tới IP
 *
 * Mô hình XX và Z. Phải nạp bitstream trước khi đo phần cứng.
 * ================================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

#include "ein_ip.h"

#define MAX_QUBITS           EIN_NQ
#define MAX_RESULTS          (2 * EIN_NQ * (EIN_NQ - 1))               /* 2*n*(n-1), chưa kể Z đơn */
#define READY_TIMEOUT        1000000U
#define SW_RUNS              200000
#define HW_RUNS              2000
#define NUM_STATES           16                /* đổi trạng thái liên tục */

typedef struct { double x[MAX_QUBITS], y[MAX_QUBITS], z[MAX_QUBITS]; } state_t;

static double now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec * 1e-3;
}

static uint32_t to_q30(double v) { return (uint32_t)(int32_t)lround(v * 1073741824.0); }

/* Thứ tự kết quả: q = 1..n-1, i = 0..2q-1, đóng X rồi đóng Y */
static int slot(int q, int i, int b) { return 2 * q * (q - 1) + 2 * i + b; }

/* Cách 1: tính riêng từng chuỗi, nhân đủ n số */
__attribute__((noinline))
static void sw_naive(int n, const state_t *s, double *e)
{
    for (int q = 1; q < n; q++)
        for (int i = 0; i < 2 * q; i++)
            for (int b = 0; b < 2; b++) {
                const int p = i / 2;
                double v = 1.0;
                for (int k = 0; k < n; k++) {
                    double t = 1.0;
                    if (k == p)               t = (i & 1) ? s->y[k] : s->x[k];
                    else if (k == q)          t = b ? s->y[k] : s->x[k];
                    else if (k > p && k < q)  t = s->z[k];
                    v *= t;
                }
                e[slot(q, i, b)] = v;
            }
}

/* Cách 2: dùng chung phần đầu, cùng thuật toán với phần cứng */
__attribute__((noinline))
static void sw_shared(int n, const state_t *s, double *e)
{
    double S[2 * MAX_QUBITS];
    S[0] = s->x[0];
    S[1] = s->y[0];
    for (int q = 1; q < n; q++) {
        double *out = e + slot(q, 0, 0);
        for (int i = 0; i < 2 * q; i++) {
            out[2 * i]     = S[i] * s->x[q];
            out[2 * i + 1] = S[i] * s->y[q];
            S[i] *= s->z[q];
        }
        S[2 * q]     = s->x[q];
        S[2 * q + 1] = s->y[q];
    }
}

static double bench_sw(void (*f)(int, const state_t *, double *), int n, const state_t *st)
{
    double e[MAX_RESULTS];
    volatile double sink = 0.0;
    double best = 1e30;

    for (int rep = 0; rep < 5; rep++) {
        const double t0 = now_us();
        for (int r = 0; r < SW_RUNS / 5; r++) {
            f(n, &st[r % NUM_STATES], e);
            sink = sink + e[r % slot(n, 0, 0)];
        }
        const double t = (now_us() - t0) / (SW_RUNS / 5);
        if (t < best) best = t;
    }
    return best;
}

int main(int argc, char *argv[])
{
    const int n = argc > 1 ? atoi(argv[1]) : 10;
    const int sw_only = argc > 2 && strcmp(argv[2], "sw") == 0;
    state_t st[NUM_STATES];
    uint32_t fx[NUM_STATES][MAX_QUBITS], fy[NUM_STATES][MAX_QUBITS], fz[NUM_STATES][MAX_QUBITS];

    if (n < 2 || n > MAX_QUBITS) {
        fprintf(stderr, "ERROR: n phai tu 2 den %d\n", MAX_QUBITS);
        return EXIT_FAILURE;
    }

    srand(1);
    for (int r = 0; r < NUM_STATES; r++)
        for (int q = 0; q < MAX_QUBITS; q++) {
            const double th = M_PI * rand() / RAND_MAX, ph = 2 * M_PI * rand() / RAND_MAX;
            st[r].x[q] = sin(th) * cos(ph);
            st[r].y[q] = sin(th) * sin(ph);
            st[r].z[q] = cos(th);
            fx[r][q] = to_q30(st[r].x[q]);
            fy[r][q] = to_q30(st[r].y[q]);
            fz[r][q] = to_q30(st[r].z[q]);
        }

    const int results = slot(n, 0, 0);
    printf("\nn = %d qubit, %d chuoi (%d qua PE + %d Z don)\n\n", n, results + n, results, n);

    const double t_naive  = bench_sw(sw_naive, n, st);
    const double t_shared = bench_sw(sw_shared, n, st);
    printf("SOFTWARE (1 nhan CPU, double)\n");
    printf("  tinh rieng tung chuoi      : %9.3f us\n", t_naive);
    printf("  dung chung phan dau        : %9.3f us\n", t_shared);
    if (sw_only)
        return EXIT_SUCCESS;

    const int fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) { perror("ERROR: Cannot open /dev/mem"); return EXIT_FAILURE; }
    volatile uint32_t *ip = (volatile uint32_t *)mmap(NULL, EIN_IP_MAP_SIZE,
            PROT_READ | PROT_WRITE, MAP_SHARED, fd, EIN_IP_BASE_ADDR);
    if (ip == MAP_FAILED) { perror("ERROR: mmap failed"); close(fd); return EXIT_FAILURE; }

    double t_load = 0, t_exec = 0, t_read = 0, max_err = 0;
    uint32_t raw[MAX_RESULTS];
    double ref[MAX_RESULTS];
    int timeout = 0;

    write_reg(ip, REG_STOP_OFFSET, 1);
    for (int r = 0; r < HW_RUNS && !timeout; r++) {
        const int k = r % NUM_STATES;
        uint32_t wait = 0;

        const double t0 = now_us();
        write_reg(ip, REG_LOAD_OFFSET, 1);
        write_reg(ip, REG_N_OFFSET, (uint32_t)n);
        for (int q = 0; q < n; q++) {
            write_reg(ip, (uint32_t)(8 * q + SEL_X), fx[k][q]);
            write_reg(ip, (uint32_t)(8 * q + SEL_Y), fy[k][q]);
            write_reg(ip, (uint32_t)(8 * q + SEL_PASS), fz[k][q]);
        }
        const double t1 = now_us();
        write_reg(ip, REG_START_OFFSET, 1);
        while ((read_reg(ip, REG_READY_OFFSET) & 1U) == 0U)
            if (++wait >= READY_TIMEOUT) { timeout = 1; break; }
        const double t2 = now_us();
        for (int q = 1; q < n; q++)
            for (int i = 0; i < 2 * q; i++)
                for (int b = 0; b < 2; b++)
                    raw[slot(q, i, b)] = read_reg(ip, REG_E(0, q, i, b));
        const double t3 = now_us();
        write_reg(ip, REG_STOP_OFFSET, 1);

        t_load += t1 - t0; t_exec += t2 - t1; t_read += t3 - t2;

        sw_shared(n, &st[k], ref);
        for (int j = 0; j < results; j++) {
            const double d = fabs((double)(int32_t)raw[j] / 1073741824.0 - ref[j]);
            if (d > max_err) max_err = d;
        }
    }
    munmap((void *)ip, EIN_IP_MAP_SIZE);
    close(fd);

    if (timeout) { printf("\nERROR: TIMEOUT waiting READ_READY\n"); return EXIT_FAILURE; }

    t_load /= HW_RUNS; t_exec /= HW_RUNS; t_read /= HW_RUNS;
    const double t_hw = t_load + t_exec + t_read;
    printf("\nPHAN CUNG (qua AXI-Lite)\n");
    printf("  1. ghi bang T (%3d lan ghi) : %9.3f us\n", 2 + 3 * n, t_load);
    printf("  2. START den READ_READY     : %9.3f us\n", t_exec);
    printf("  3. doc e_in   (%3d lan doc) : %9.3f us\n", results, t_read);
    printf("  Tong                        : %9.3f us\n", t_hw);
    printf("  Sai lech lon nhat so voi CPU: %9.1e%s\n", max_err, max_err < 1e-7 ? "" : "   <-- SAI");
    printf("\nPhan cung / software (dung chung phan dau): ");
    if (t_hw < t_shared) printf("nhanh hon %.1f lan\n\n", t_shared / t_hw);
    else                 printf("CHAM hon %.1f lan\n\n", t_hw / t_shared);
    return max_err < 1e-7 ? EXIT_SUCCESS : EXIT_FAILURE;
}
