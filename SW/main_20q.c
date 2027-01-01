/* ================================================================
 * Test và benchmark IP DLA_EIN (DLA + structure constant + e_in)
 * Ising trường ngang, 20 qubit: 39 cổng, DLA 780 phần tử, 1482 cặp
 *
 *   gcc -O3 -Wall -o main_20q main_20q.c -lm
 *   sudo ./load_bitstream.sh
 *   sudo ./main_20q                1000 testcase
 *   sudo ./main_20q 5000 100       5000 testcase, xung nhịp PL 100 MHz
 *
 * Phần 1: START = 1, mạch dựng DLA, structure constant và e_in.
 *         So từng bit mọi chuỗi, mọi cặp (b, c, dấu) và e_in.
 * Phần 2: START = 2, mỗi testcase một trạng thái đầu khác, giữ DLA,
 *         mạch chỉ tính lại e_in. So từng bit cả 780 giá trị.
 *
 * Golden Q2.30 tự tính trên CPU (dla_model.h), không cần file nào khác
 * ngoài dla_ip.h và dla_model.h cùng thư mục.
 *
 * DLA_NQ, DLA_DB, DLA_GB phải bằng NQ, DB, GB của IP trong Vivado,
 * mặc định 20, 10, 6. IP khác thì thêm vào lệnh gcc, ví dụ
 * -DDLA_NQ=16 -DDLA_DB=9 -DDLA_GB=5.
 * ================================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <math.h>
#include <time.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include "dla_ip.h"

#define N_QUBITS             20
#define NUM_GATES            (2 * N_QUBITS - 1)
#define DLA_SIZE             (N_QUBITS * (2 * N_QUBITS - 1))
#define NUM_PAIRS            (NUM_GATES * (2 * N_QUBITS - 2))

#if DLA_NQ < N_QUBITS
#error "DLA_NQ nho hon so qubit cua file nay"
#endif
#if (1 << DLA_DB) < DLA_SIZE
#error "DLA khong vua, can tang DLA_DB"
#endif
#if (1 << DLA_GB) < NUM_GATES
#error "So cong khong vua, can tang DLA_GB"
#endif

/* ================================================================
 * Test configuration
 * ================================================================ */
#define DEFAULT_TESTS        1000
#define MAX_TESTS            100000
#define FULL_RUNS            20                /* số lần đo phần 1 */
#define SW_ROUNDS            20
#define STATUS_DONE          1U
#define STATUS_ERROR         0xCU              /* DLA quá lớn, số cổng sai */
#define READY_TIMEOUT        1000000U

/* ================================================================
 * Thanh ghi (index = địa chỉ byte / 4)
 * ================================================================ */
#ifndef DLA_EXTERN_BUS
static volatile uint32_t *ip;

static void write_reg(uint32_t offset, uint32_t value)
{
    ip[offset] = value;
    __sync_synchronize();
}

static uint32_t read_reg(uint32_t offset)
{
    uint32_t value = ip[offset];
    __sync_synchronize();
    return value;
}

static int open_ip(void)
{
    void *map;
    int mem_fd = open("/dev/mem", O_RDWR | O_SYNC);

    if (mem_fd < 0) {
        perror("ERROR: Cannot open /dev/mem");
        return -1;
    }
    map = mmap(NULL, DLA_IP_MAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED,
               mem_fd, DLA_IP_BASE_ADDR);
    close(mem_fd);
    if (map == MAP_FAILED) {
        perror("ERROR: mmap DLA_Acceleration_IP failed");
        return -1;
    }
    ip = (volatile uint32_t *)map;
    return 0;
}
#else                                          /* chạy với mạch mô phỏng */
void     write_reg(uint32_t offset, uint32_t value);
uint32_t read_reg(uint32_t offset);
int      open_ip(void);
#endif

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}

/* Đọc địa chỉ mà IP trên board không có thì CPU báo bus error */
static void on_bus_error(int sig)
{
    static const char msg[] =
        "\nERROR: BUS ERROR, dia chi vua doc khong co trong IP tren board.\n"
        "  - Bitstream phai la DLA_EIN, dia chi goc 0xA0000000.\n"
        "  - Range trong Address Editor: 1M voi NQ=20, DB=10, GB=6.\n";
    ssize_t r = write(STDERR_FILENO, msg, sizeof msg - 1);

    (void)r;
    (void)sig;
    _exit(EXIT_FAILURE);
}

/* ================================================================
 * Sinh đầu vào. Bộ số cố định nên lần nào cũng như nhau.
 *   test 0       : |0...0>
 *   test 1       : |+...+>
 *   test 2       : |+i...+i>
 *   test lẻ khác : theta, phi là bội của 15 độ
 *   còn lại      : theta, phi bất kỳ
 * ================================================================ */
static uint32_t rng_state = 2026;

static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void make_state(DlaProblem *p, int index)
{
    int q;

    for (q = 0; q < N_QUBITS; q++) {
        double th, ph;                         /* độ */

        if (index < 3) {
            th = index == 0 ? 0.0 : 90.0;
            ph = index == 2 ? 90.0 : 0.0;
        }
        else if (index & 1) {
            th = 15.0 * (rng() % 13U);
            ph = 15.0 * (rng() % 24U);
        }
        else {
            th = 180.0 * (rng() / 4294967296.0);
            ph = 360.0 * (rng() / 4294967296.0);
        }
        p->ang[q][0] = th * M_PI / 180.0;
        p->ang[q][1] = ph * M_PI / 180.0;
    }
}

/* Cổng Z từng qubit, rồi XX từng cặp kề nhau */
static void make_gates(DlaProblem *p)
{
    int q;

    memset(p, 0, sizeof *p);
    p->n = N_QUBITS;
    p->G = NUM_GATES;
    for (q = 0; q < N_QUBITS; q++)
        p->gate[q].z = 1U << q;
    for (q = 0; q < N_QUBITS - 1; q++)
        p->gate[N_QUBITS + q].x = 3U << q;
}

/* ================================================================
 * START rồi chờ. Return: 0 = xong, -1 = quá thời gian hoặc mạch báo lỗi
 * ================================================================ */
static int run_ip(uint32_t mode)
{
    uint32_t status, wait = 0;

    write_reg(DLA_START, mode);
    while (((status = read_reg(DLA_STATUS)) & STATUS_DONE) == 0U)
        if (++wait >= READY_TIMEOUT) {
            printf("ERROR: TIMEOUT, STATUS = %08" PRIX32 "\n", status);
            return -1;
        }
    if (status & STATUS_ERROR) {
        printf("ERROR: STATUS = %08" PRIX32 " (bit 2: DLA qua lon, bit 3: so cong sai)\n", status);
        return -1;
    }
    return 0;
}

static int shown;

static int check(const char *what, int i, uint32_t actual, uint32_t expected)
{
    if (actual == expected)
        return 0;
    if (shown++ < 10)
        printf("       %s %d : HW=%08" PRIX32 " GOLDEN=%08" PRIX32 "\n", what, i, actual, expected);
    return 1;
}

/* So toàn bộ kết quả phần 1. Return: số giá trị sai, *count = số đã so */
static int check_full(const DlaProblem *p, const DlaResult *r, int *count)
{
    int bad = 0, i, g, k;

    bad += check("so phan tu DLA", 0, read_reg(DLA_D), (uint32_t)r->D);
    bad += check("so cap", 0, read_reg(DLA_NPAIR), (uint32_t)r->npair);
    for (i = 0; i < r->D; i++) {
        bad += check("chuoi x", i, read_reg(DLA_A_STR(i, 0)), r->s[i].x);
        bad += check("chuoi z", i, read_reg(DLA_A_STR(i, 1)), r->s[i].z);
        bad += check("e_in", i, read_reg(DLA_A_EIN(i)), (uint32_t)r->ein[i]);
    }
    for (g = 0; g < p->G; g++) {
        bad += check("cong", g, read_reg(DLA_A_GINFO(g)), (uint32_t)r->cnt[g] << 16 | (uint32_t)r->gidx[g]);
        for (k = 0; k < r->cnt[g]; k++)
            bad += check("cap cua cong", g, read_reg(DLA_A_PAIR(g, k)), r->pair[g][k]);
    }
    *count = 2 + 3 * r->D + p->G + r->npair;
    return bad;
}

static void print_speed(double hw, double sw)
{
    if (hw < sw)
        printf("HARDWARE        : nhanh hon %.2f lan\n", sw / hw);
    else
        printf("HARDWARE        : CHAM hon %.2f lan\n", hw / sw);
}

/* ================================================================
 * MAIN
 * ================================================================ */
int main(int argc, char *argv[])
{
    static DlaProblem prob;
    static DlaResult  gold;
    static uint32_t   raw[DLA_SIZE];

    const int    total = argc > 1 ? atoi(argv[1]) : DEFAULT_TESTS;
    const double mhz   = argc > 2 ? atof(argv[2]) : 100.0;
    const struct timespec pause = { 0, 200000 };
    volatile int32_t sink = 0;
    uint32_t version, cyc_full, cyc_ein = 0;
    uint64_t t0, t1, t2, t3;
    uint64_t t_load = 0, t_full = 0, t_sw_full, t_sw = 0;
    uint64_t t_write = 0, t_exec = 0, t_read = 0;
    int k, i, r, count, bad_full, pass_count = 0, fail_count = 0;

    if (total < 1 || total > MAX_TESTS || !(mhz > 0.0)) {
        fprintf(stderr, "Cach dung: %s [so testcase 1..%d] [MHz]\n", argv[0], MAX_TESTS);
        return EXIT_FAILURE;
    }
    if (open_ip() != 0)
        return EXIT_FAILURE;
    signal(SIGBUS, on_bus_error);

    printf("\n============================================================\n");
    printf("        DLA_EIN IP : ISING %d QUBIT, %d TESTCASE\n", N_QUBITS, total);
    printf("============================================================\n");
    version = read_reg(DLA_VERSION);
    if (!DLA_VER(version)) {
        fprintf(stderr,
                "ERROR: VERSION = %08" PRIX32 ", IP khong phai DLA_EIN voi NQ=%d, DB=%d, GB=%d\n",
                version, DLA_NQ, DLA_DB, DLA_GB);
        return EXIT_FAILURE;
    }

    /* ================= Phần 1: DLA, structure constant, e_in ================= */
    make_gates(&prob);
    make_state(&prob, 4);                      /* góc bất kỳ */
    dla_solve(&prob, &gold);
    if (gold.ovf || gold.D != DLA_SIZE || gold.npair != NUM_PAIRS) {
        fprintf(stderr, "ERROR: golden sai, D = %d, so cap = %d\n", gold.D, gold.npair);
        return EXIT_FAILURE;
    }

    for (r = 0; r < FULL_RUNS; r++) {
        nanosleep(&pause, NULL);               /* để mạch xóa xong bảng băm */
        t0 = now_ns();
        dla_load(write_reg, &prob);
        t1 = now_ns();
        if (run_ip(1) != 0)
            return EXIT_FAILURE;
        t2 = now_ns();
        t_load += t1 - t0;
        t_full += t2 - t1;
    }
    cyc_full = read_reg(DLA_CYCLES);
    bad_full = check_full(&prob, &gold, &count);

    t0 = now_ns();
    for (r = 0; r < SW_ROUNDS; r++) {
        dla_solve(&prob, &gold);
        sink = sink + gold.ein[r];
    }
    t_sw_full = now_ns() - t0;

    printf("PHAN 1: DLA + STRUCTURE CONSTANT + e_in\n");
    printf("DLA             : %d phan tu\n", gold.D);
    printf("CAP KHAC 0      : %d\n", gold.npair);
    printf("SO VOI GOLDEN   : %d gia tri, sai %d\n", count, bad_full);
    printf("CYCLES          : %" PRIu32 " chu ky = %.2f us o %.0f MHz\n", cyc_full, cyc_full / mhz, mhz);
    printf("WRITE cong, goc : %10.1f ns\n", (double)t_load / FULL_RUNS);
    printf("START -> DONE   : %10.1f ns\n", (double)t_full / FULL_RUNS);
    printf("SOFTWARE        : %10.1f ns (1 nhan CPU, cung thuat toan)\n", (double)t_sw_full / SW_ROUNDS);
    print_speed((double)(t_load + t_full) / FULL_RUNS, (double)t_sw_full / SW_ROUNDS);
    printf("                  (chua tinh doc ket qua ve CPU)\n");
    printf("------------------------------------------------------------\n");

    /* ================= Phần 2: chỉ e_in, mỗi test một trạng thái ================= */
    for (k = 0; k < total; k++) {
        int mismatch = 0;

        make_state(&prob, k);

        t0 = now_ns();
        for (r = 0; r < SW_ROUNDS; r++) {
            dla_ein(&prob, &gold);
            sink = sink + gold.ein[r];
        }
        t_sw += now_ns() - t0;

        t0 = now_ns();
        dla_load_state(write_reg, &prob);
        t1 = now_ns();
        if (run_ip(2) != 0) {
            fail_count++;
            printf("[FAIL] TC=%04d\n", k + 1);
            break;
        }
        t2 = now_ns();
        for (i = 0; i < DLA_SIZE; i++)
            raw[i] = read_reg(DLA_A_EIN(i));
        t3 = now_ns();

        t_write += t1 - t0;
        t_exec  += t2 - t1;
        t_read  += t3 - t2;
        if (k == 0)
            cyc_ein = read_reg(DLA_CYCLES);

        for (i = 0; i < DLA_SIZE; i++)
            mismatch += check("e_in", i, raw[i], (uint32_t)gold.ein[i]);
        if (mismatch == 0)
            pass_count++;
        else if (++fail_count <= 5)
            printf("[FAIL] TC=%04d MISMATCH=%d/%d\n", k + 1, mismatch, DLA_SIZE);
    }

    {
        const double done = pass_count + fail_count;
        const double hw   = (double)(t_write + t_exec + t_read) / done;
        const double sw   = (double)t_sw / SW_ROUNDS / done;

        printf("PHAN 2: CHI e_in, DOI TRANG THAI DAU\n");
        printf("TOTAL TESTCASES : %.0f\n", done);
        printf("PASSED          : %d\n", pass_count);
        printf("FAILED          : %d\n", fail_count);
        printf("CYCLES          : %" PRIu32 " chu ky = %.2f us o %.0f MHz\n", cyc_ein, cyc_ein / mhz, mhz);
        printf("WRITE X Y Z     : %10.1f ns/test\n", (double)t_write / done);
        printf("START -> DONE   : %10.1f ns/test\n", (double)t_exec / done);
        printf("READ  e_in      : %10.1f ns/test\n", (double)t_read / done);
        printf("HARDWARE TOTAL  : %10.1f ns/test\n", hw);
        printf("SOFTWARE        : %10.1f ns/test (1 nhan CPU, cung thuat toan)\n", sw);
        print_speed(hw, sw);
    }
    printf("============================================================\n");
    printf("RESULT          : %s\n", bad_full + fail_count == 0 ? "ALL TESTS PASSED" : "TEST FAILED");
    printf("============================================================\n\n");

    return bad_full + fail_count == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
