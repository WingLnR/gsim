/* ================================================================
 * Chạy nhiều trạng thái đầu vào qua IP e_in và đo thời gian
 *
 *   gcc -O3 -Wall -o ein_1000 test_1000.c -lm
 *   sudo ./ein_1000               1000 test, n = 10
 *   sudo ./ein_1000 5000 8        5000 test, n = 8
 *   ./ein_1000 1000 10 dump       ghi input_1000.txt, golden_1000.txt cho
 *                                 testbench, không đụng tới IP
 *
 * Bốn nhóm đầu vào, theo thứ tự:
 *   BASIS   20%  mỗi qubit |0> hoặc |1>        (test 0 là |0...0>)
 *   AXIS    20%  mỗi qubit |0> |1> |+> |-> |+i> |-i>
 *   SPECIAL 20%  theta, phi là bội của 15 độ
 *   RANDOM  40%  theta, phi bất kỳ
 *
 * Golden tính trên CPU bằng số Q2.30, phải khớp từng bit với IP.
 * Mô hình XX và Z. Phải nạp bitstream trước khi chạy.
 * ================================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

/* ================================================================
 * EIN Acceleration IP
 * ================================================================ */
#define EIN_IP_BASE_ADDR     0xA0000000UL
#define EIN_IP_MAP_SIZE      0x00004000UL

#define REG_N_OFFSET         0x100
#define REG_LOAD_OFFSET      0x101
#define REG_START_OFFSET     0x102
#define REG_STOP_OFFSET      0x103
#define REG_READY_OFFSET     0xC00
#define SEL_PASS             4                 /* Z              */
#define SEL_X                5                 /* mở X và đóng X */
#define SEL_Y                6                 /* mở Y và đóng Y */
#define READY_TIMEOUT        1000000U

#define MAX_QUBITS           10
#define MAX_RESULTS          180               /* 2*n*(n-1) */
#define MAX_TESTS            100000
#define NUM_GROUPS           4
#define SW_ROUNDS            50
#define PI                   3.14159265358979323846

typedef struct {
    int     group;
    double  dx[MAX_QUBITS], dy[MAX_QUBITS], dz[MAX_QUBITS];
    int32_t x[MAX_QUBITS],  y[MAX_QUBITS],  z[MAX_QUBITS];
} test_t;

static const char *GROUP_NAME[NUM_GROUPS] = { "BASIS", "AXIS", "SPECIAL", "RANDOM" };

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

static inline void write_reg(volatile uint32_t *base, uint32_t offset, uint32_t value)
{
    base[offset] = value;
    __sync_synchronize();
}

static inline uint32_t read_reg(volatile uint32_t *base, uint32_t offset)
{
    uint32_t value = base[offset];
    __sync_synchronize();
    return value;
}

/* ================================================================
 * Sinh đầu vào. Bộ số ngẫu nhiên cố định nên lần nào cũng như nhau.
 * ================================================================ */
static uint32_t rng_state = 2026;

static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static double rng_unit(void) { return rng() / 4294967296.0; }

static void make_test(test_t *t, int index, int total, int n)
{
    /*                            |0> |1> |+> |-> |+i> |-i> */
    static const double AXIS_TH[6] = { 0, 180, 90,  90, 90,  90 };
    static const double AXIS_PH[6] = { 0,   0,  0, 180, 90, 270 };
    const double part = (double)index / total;

    t->group = part < 0.2 ? 0 : part < 0.4 ? 1 : part < 0.6 ? 2 : 3;

    for (int q = 0; q < n; q++) {
        double th, ph;                         /* độ */
        uint32_t k;

        switch (t->group) {
        case 0:                                /* đi lần lượt 000, 001, 010, ... */
            th = ((index >> q) & 1) ? 180.0 : 0.0;
            ph = 0.0;
            break;
        case 1:
            k  = rng() % 6U;
            th = AXIS_TH[k];
            ph = AXIS_PH[k];
            break;
        case 2:
            th = 15.0 * (rng() % 13U);         /* 0 .. 180 */
            ph = 15.0 * (rng() % 24U);         /* 0 .. 345 */
            break;
        default:
            th = 180.0 * rng_unit();
            ph = 360.0 * rng_unit();
            break;
        }

        t->dx[q] = sin(th * PI / 180.0) * cos(ph * PI / 180.0);
        t->dy[q] = sin(th * PI / 180.0) * sin(ph * PI / 180.0);
        t->dz[q] = cos(th * PI / 180.0);
        t->x[q]  = (int32_t)lround(t->dx[q] * 1073741824.0);
        t->y[q]  = (int32_t)lround(t->dy[q] * 1073741824.0);
        t->z[q]  = (int32_t)lround(t->dz[q] * 1073741824.0);
    }
}

/* ================================================================
 * Golden Q2.30: cùng phép nhân và làm tròn với EIN_PE.v
 * Thứ tự kết quả: q = 1..n-1, i = 0..2q-1, đóng X rồi đóng Y
 * ================================================================ */
static int slot(int q, int i, int b) { return 2 * q * (q - 1) + 2 * i + b; }

static inline int32_t mul_q30(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * b + (1LL << 29)) >> 30);
}

static void golden_q30(int n, const test_t *t, int32_t *e)
{
    int32_t S[2 * MAX_QUBITS];

    S[0] = t->x[0];
    S[1] = t->y[0];
    for (int q = 1; q < n; q++) {
        for (int i = 0; i < 2 * q; i++) {
            e[slot(q, i, 0)] = mul_q30(S[i], t->x[q]);
            e[slot(q, i, 1)] = mul_q30(S[i], t->y[q]);
            S[i] = mul_q30(S[i], t->z[q]);
        }
        S[2 * q]     = t->x[q];
        S[2 * q + 1] = t->y[q];
    }
}

/* Software để so thời gian: số double, cùng thuật toán */
__attribute__((noinline))
static void software(int n, const test_t *t, double *e)
{
    double S[2 * MAX_QUBITS];

    S[0] = t->dx[0];
    S[1] = t->dy[0];
    for (int q = 1; q < n; q++) {
        double *out = e + slot(q, 0, 0);
        for (int i = 0; i < 2 * q; i++) {
            out[2 * i]     = S[i] * t->dx[q];
            out[2 * i + 1] = S[i] * t->dy[q];
            S[i] *= t->dz[q];
        }
        S[2 * q]     = t->dx[q];
        S[2 * q + 1] = t->dy[q];
    }
}

/* Ghi bộ test theo định dạng của TB_EIN_Core.v / TB_EIN_AXI.v */
static int dump_vectors(int total, int n, const test_t *tests)
{
    FILE *fi = fopen("input_1000.txt", "w");
    FILE *fo = fopen("golden_1000.txt", "w");
    int32_t e[MAX_RESULTS];

    if (fi == NULL || fo == NULL) {
        fprintf(stderr, "ERROR: Cannot create vector files\n");
        return EXIT_FAILURE;
    }
    for (int k = 0; k < total; k++) {
        const test_t *t = &tests[k];
        fprintf(fi, "%X 0 0\n", (unsigned)n);
        for (int q = 0; q < n; q++)
            fprintf(fi, "%08" PRIX32 " %08" PRIX32 " %08" PRIX32 " %08" PRIX32 " %08" PRIX32 "\n",
                    (uint32_t)t->x[q], (uint32_t)t->y[q],
                    (uint32_t)t->x[q], (uint32_t)t->y[q], (uint32_t)t->z[q]);

        /* Số chu kỳ START -> READ, xem mục 2 của README */
        const int t2 = 2 * n - 9 > 7 ? 2 * n - 9 : 7;
        const int cycles = n <= 6 ? 3 * n - 1 : t2 + 3 * n - 7;
        golden_q30(n, t, e);
        fprintf(fo, "%X %X\n", (unsigned)slot(n, 0, 0), (unsigned)cycles);
        for (int q = 1; q < n; q++)
            for (int i = 0; i < 2 * q; i++)
                for (int b = 0; b < 2; b++)
                    fprintf(fo, "%03X %08" PRIX32 "\n", (unsigned)(q << 6 | i << 1 | b),
                            (uint32_t)e[slot(q, i, b)]);
    }
    fclose(fi);
    fclose(fo);
    printf("Da ghi %d test: input_1000.txt, golden_1000.txt\n", total);
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[])
{
    const int total = argc > 1 ? atoi(argv[1]) : 1000;
    const int n     = argc > 2 ? atoi(argv[2]) : 10;
    const int dump  = argc > 3 && strcmp(argv[3], "dump") == 0;

    if (total < 1 || total > MAX_TESTS || n < 2 || n > MAX_QUBITS) {
        fprintf(stderr, "Cach dung: %s [so test 1..%d] [n 2..%d] [dump]\n",
                argv[0], MAX_TESTS, MAX_QUBITS);
        return EXIT_FAILURE;
    }

    test_t *tests = malloc((size_t)total * sizeof *tests);
    if (tests == NULL) {
        fprintf(stderr, "ERROR: Out of memory\n");
        return EXIT_FAILURE;
    }
    for (int k = 0; k < total; k++)
        make_test(&tests[k], k, total, n);

    if (dump) {
        const int rc = dump_vectors(total, n, tests);
        free(tests);
        return rc;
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

    const int results = slot(n, 0, 0);
    int32_t  golden[MAX_RESULTS];
    uint32_t raw[MAX_RESULTS];
    int group_total[NUM_GROUPS] = { 0 };
    int group_pass[NUM_GROUPS]  = { 0 };
    int pass = 0, fail = 0;
    uint64_t t_write = 0, t_exec = 0, t_read = 0;

    write_reg(ip, REG_STOP_OFFSET, 1);         /* đưa IP về IDLE */

    for (int k = 0; k < total; k++) {
        const test_t *t = &tests[k];
        uint32_t wait = 0;
        int ready = 1, bad = 0;

        /* Truyền vào: LOAD, N, bảng X Y Z */
        const uint64_t t0 = now_ns();
        write_reg(ip, REG_LOAD_OFFSET, 1);
        write_reg(ip, REG_N_OFFSET, (uint32_t)n);
        for (int q = 0; q < n; q++) {
            write_reg(ip, (uint32_t)(8 * q + SEL_X),    (uint32_t)t->x[q]);
            write_reg(ip, (uint32_t)(8 * q + SEL_Y),    (uint32_t)t->y[q]);
            write_reg(ip, (uint32_t)(8 * q + SEL_PASS), (uint32_t)t->z[q]);
        }

        /* Tính: START tới khi CPU thấy READ_READY */
        const uint64_t t1 = now_ns();
        write_reg(ip, REG_START_OFFSET, 1);
        while ((read_reg(ip, REG_READY_OFFSET) & 1U) == 0U)
            if (++wait >= READY_TIMEOUT) { ready = 0; break; }

        /* Truyền ra: đọc e_in */
        const uint64_t t2 = now_ns();
        if (ready)
            for (int q = 1; q < n; q++)
                for (int i = 0; i < 2 * q; i++) {
                    raw[slot(q, i, 0)] = read_reg(ip, (uint32_t)(q << 6 | i << 1));
                    raw[slot(q, i, 1)] = read_reg(ip, (uint32_t)(q << 6 | i << 1 | 1));
                }
        const uint64_t t3 = now_ns();
        write_reg(ip, REG_STOP_OFFSET, 1);

        t_write += t1 - t0;
        t_exec  += t2 - t1;
        t_read  += t3 - t2;

        group_total[t->group]++;
        if (!ready) {
            fail++;
            printf("[FAIL] TEST=%d %s : TIMEOUT waiting READ_READY\n", k, GROUP_NAME[t->group]);
            break;
        }

        golden_q30(n, t, golden);
        for (int j = 0; j < results; j++)
            if ((int32_t)raw[j] != golden[j]) bad++;
        if (bad == 0) {
            pass++;
            group_pass[t->group]++;
        }
        else {
            fail++;
            if (fail <= 5)
                printf("[FAIL] TEST=%d %s : %d/%d gia tri sai\n", k, GROUP_NAME[t->group], bad, results);
        }
    }
    munmap((void *)ip, EIN_IP_MAP_SIZE);
    close(fd);

    /* Software trên cùng bộ đầu vào */
    double e[MAX_RESULTS];
    volatile double sink = 0.0;
    const uint64_t s0 = now_ns();
    for (int r = 0; r < SW_ROUNDS; r++)
        for (int k = 0; k < total; k++) {
            software(n, &tests[k], e);
            sink = sink + e[k % results];
        }
    const double sw = (double)(now_ns() - s0) / SW_ROUNDS / total;

    const int      done       = pass + fail;
    const uint64_t t_transfer = t_write + t_read;
    const uint64_t t_total    = t_transfer + t_exec;
    const double   hw         = (double)t_total / done;

    printf("\n======================================\n");
    printf("N = %d qubit, %d chuoi DLA\n", n, n * (2 * n - 1));
    for (int g = 0; g < NUM_GROUPS; g++)
        printf("%-8s PASS          = %d / %d\n", GROUP_NAME[g], group_pass[g], group_total[g]);
    printf("======================================\n");
    printf("TOTAL TESTS            = %d\n", done);
    printf("TOTAL PASS             = %d\n", pass);
    printf("TOTAL FAIL             = %d\n", fail);
    printf("======================================\n");
    printf("TOTAL TRANSFER TIME    = %" PRIu64 " ns\n", t_transfer);
    printf("TOTAL COMPUTE TIME     = %" PRIu64 " ns\n", t_exec);
    printf("TOTAL TIME             = %" PRIu64 " ns\n", t_total);
    printf("AVG WRITE/TEST         = %.2f ns/test\n", (double)t_write / done);
    printf("AVG READ/TEST          = %.2f ns/test\n", (double)t_read / done);
    printf("AVG TRANSFER/TEST      = %.2f ns/test\n", (double)t_transfer / done);
    printf("AVG COMPUTE/TEST       = %.2f ns/test\n", (double)t_exec / done);
    printf("AVG TOTAL/TEST         = %.2f ns/test\n", hw);
    printf("======================================\n");
    printf("AVG SOFTWARE/TEST      = %.2f ns/test\n", sw);
    if (hw < sw) printf("HARDWARE               = nhanh hon %.2f lan\n", sw / hw);
    else         printf("HARDWARE               = CHAM hon %.2f lan\n", hw / sw);
    printf("======================================\n\n");

    free(tests);
    return fail == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
