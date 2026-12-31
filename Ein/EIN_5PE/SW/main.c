#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>

/* ================================================================
 * EIN Acceleration IP configuration
 *
 * Base address phải giống Address Editor trong Vivado.
 * ================================================================ */
#define EIN_IP_BASE_ADDR     0xA0000000UL
#define EIN_IP_MAP_SIZE      0x00004000UL      /* 16 KB */

/* ================================================================
 * Register map
 *
 * Index giống EIN_Arbiter (index = địa chỉ byte / 4).
 *
 * WRITE:
 *   0x000 + 8*q + sel -> bảng của qubit q
 *                        sel 0: mở X    1: mở Y    2: đóng X   3: đóng Y
 *                            4: đi qua  5: mở X và đóng X  6: mở Y và đóng Y
 *   0x100 -> N (số qubit)
 *   0x101 -> LOAD
 *   0x102 -> START   bit 0 = 1, bit 1 = EXT, bit 2 = BANK
 *   0x103 -> STOP
 *
 * READ:
 *   0x000 + {bank, q[3:0], i[4:0], y} -> e_in
 *   0x800 + 8*q + sel                 -> đọc lại bảng, sel 0..4
 *   0xC00                             -> READ_READY
 * ================================================================ */

/* Write registers */
#define REG_TABLE_OFFSET     0x000
#define REG_N_OFFSET         0x100
#define REG_LOAD_OFFSET      0x101
#define REG_START_OFFSET     0x102
#define REG_STOP_OFFSET      0x103

#define SEL_OPEN_X           0
#define SEL_OPEN_Y           1
#define SEL_CLOSE_X          2
#define SEL_CLOSE_Y          3
#define SEL_PASS             4

/* Read registers */
#define REG_READY_OFFSET     0xC00
#define READ_INDEX_LIMIT     0x1000            /* 16 KB / 4 */

/* ================================================================
 * Command / status
 * ================================================================ */
#define CMD_ASSERT           0x00000001U
#define CMD_EXT              0x00000002U
#define CMD_BANK             0x00000004U
#define READ_READY_MASK      0x00000001U

/* Polling timeout */
#define READY_TIMEOUT        1000000U

#define MAX_QUBITS           10

/* ================================================================
 * C-model files
 * ================================================================ */
#define DEFAULT_INPUT_FILE   "D:/Ein/EIN_5PE/C_Modeling/input_vectors.txt"
#define DEFAULT_GOLDEN_FILE  "D:/Ein/EIN_5PE/C_Modeling/golden_output.txt"

/* Bảng của một qubit, số Q2.30 */
typedef struct {
    uint32_t open_x;
    uint32_t open_y;
    uint32_t close_x;
    uint32_t close_y;
    uint32_t pass;
} ein_table_t;

/* ================================================================
 * MMIO write
 *
 * offset là register index, không cần << 2 trong source code.
 * ================================================================ */
static inline void write_reg(
    volatile uint32_t *base,
    uint32_t offset,
    uint32_t value
)
{
    base[offset] = value;

    /* Memory barrier để tránh compiler/CPU reorder MMIO access. */
    __sync_synchronize();
}

/* ================================================================
 * MMIO read
 * ================================================================ */
static inline uint32_t read_reg(
    volatile uint32_t *base,
    uint32_t offset
)
{
    uint32_t value;

    __sync_synchronize();
    value = base[offset];
    __sync_synchronize();

    return value;
}

/* IDLE -> LOAD */
static void ein_load(volatile uint32_t *ip)
{
    write_reg(ip, REG_LOAD_OFFSET, CMD_ASSERT);
}

/* LOAD -> EXEC */
static void ein_start(volatile uint32_t *ip, int ext, int bank)
{
    write_reg(
        ip,
        REG_START_OFFSET,
        CMD_ASSERT | (ext ? CMD_EXT : 0U) | (bank ? CMD_BANK : 0U)
    );
}

/* READ -> IDLE */
static void ein_stop(volatile uint32_t *ip)
{
    write_reg(ip, REG_STOP_OFFSET, CMD_ASSERT);
}

/* ================================================================
 * Write N and the table of every qubit
 * ================================================================ */
static void ein_write_inputs(
    volatile uint32_t *ip,
    uint32_t n,
    const ein_table_t *table
)
{
    uint32_t q;
    uint32_t base;

    write_reg(ip, REG_N_OFFSET, n);

    for (q = 0; q < n; q++) {
        base = REG_TABLE_OFFSET + 8U * q;

        write_reg(ip, base + SEL_OPEN_X,  table[q].open_x);
        write_reg(ip, base + SEL_OPEN_Y,  table[q].open_y);
        write_reg(ip, base + SEL_CLOSE_X, table[q].close_x);
        write_reg(ip, base + SEL_CLOSE_Y, table[q].close_y);
        write_reg(ip, base + SEL_PASS,    table[q].pass);
    }
}

/* ================================================================
 * Wait READ_READY
 *
 * Return:
 *   0  : ready
 *  -1  : timeout
 * ================================================================ */
static int ein_wait_ready(volatile uint32_t *ip)
{
    uint32_t timeout_count;

    for (timeout_count = 0; timeout_count < READY_TIMEOUT; timeout_count++) {
        if ((read_reg(ip, REG_READY_OFFSET) & READ_READY_MASK) != 0U)
            return 0;
    }

    return -1;
}

/* ================================================================
 * LOAD -> write inputs -> START -> poll READ_READY
 *
 * Sau khi trả về 0, IP ở trạng thái READ: đọc e_in rồi gọi ein_stop().
 * ================================================================ */
static int ein_execute(
    volatile uint32_t *ip,
    uint32_t n,
    int ext,
    int bank,
    const ein_table_t *table
)
{
    ein_load(ip);
    ein_write_inputs(ip, n, table);
    ein_start(ip, ext, bank);

    return ein_wait_ready(ip);
}

/* ================================================================
 * Đọc một testcase
 *
 * input_vectors.txt:
 *   N EXT BANK
 *   N dòng: open_x open_y close_x close_y pass
 *
 * Return: 1 = có testcase, 0 = hết file, -1 = file sai
 * ================================================================ */
static int read_testcase(
    FILE *fp,
    uint32_t *n,
    uint32_t *ext,
    uint32_t *bank,
    ein_table_t *table
)
{
    uint32_t q;
    int count;

    count = fscanf(fp, "%" SCNx32 " %" SCNx32 " %" SCNx32, n, ext, bank);

    if (count == EOF)
        return 0;
    if ((count != 3) || (*n < 2U) || (*n > MAX_QUBITS))
        return -1;

    for (q = 0; q < *n; q++) {
        count = fscanf(
            fp,
            "%" SCNx32 " %" SCNx32 " %" SCNx32 " %" SCNx32 " %" SCNx32,
            &table[q].open_x,
            &table[q].open_y,
            &table[q].close_x,
            &table[q].close_y,
            &table[q].pass
        );
        if (count != 5)
            return -1;
    }

    return 1;
}

/* ================================================================
 * MAIN
 *
 *   sudo ./ein_test
 *   sudo ./ein_test input_vectors.txt golden_output.txt
 * ================================================================ */
int main(int argc, char *argv[])
{
    int mem_fd;
    volatile uint32_t *ip;

    FILE *input_fp;
    FILE *golden_fp;
    const char *input_file  = DEFAULT_INPUT_FILE;
    const char *golden_file = DEFAULT_GOLDEN_FILE;

    ein_table_t table[MAX_QUBITS];
    uint32_t n;
    uint32_t ext;
    uint32_t bank;

    uint32_t read_count;
    uint32_t cycles;
    uint32_t j;
    uint32_t addr;
    uint32_t expected;
    uint32_t actual;

    unsigned long testcase_count = 0;
    unsigned long pass_count     = 0;
    unsigned long fail_count     = 0;
    unsigned long mismatch_count;
    int status;
    int timeout;
    int file_error = 0;

    if (argc >= 3) {
        input_file  = argv[1];
        golden_file = argv[2];
    }

    /* Mở file trước, để đường dẫn sai thì dừng trước khi đụng tới IP */
    input_fp = fopen(input_file, "r");
    if (input_fp == NULL) {
        fprintf(stderr, "ERROR: Cannot open input file: %s\n", input_file);
        return EXIT_FAILURE;
    }

    golden_fp = fopen(golden_file, "r");
    if (golden_fp == NULL) {
        fprintf(stderr, "ERROR: Cannot open golden file: %s\n", golden_file);
        fclose(input_fp);
        return EXIT_FAILURE;
    }

    mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (mem_fd < 0) {
        perror("ERROR: Cannot open /dev/mem");
        fclose(input_fp);
        fclose(golden_fp);
        return EXIT_FAILURE;
    }

    ip = (volatile uint32_t *)mmap(
        NULL,
        EIN_IP_MAP_SIZE,
        PROT_READ | PROT_WRITE,
        MAP_SHARED,
        mem_fd,
        EIN_IP_BASE_ADDR
    );
    if (ip == MAP_FAILED) {
        perror("ERROR: mmap EIN_Acceleration_IP failed");
        close(mem_fd);
        fclose(input_fp);
        fclose(golden_fp);
        return EXIT_FAILURE;
    }

    printf("\n");
    printf("============================================================\n");
    printf("             EIN ACCELERATION IP SELF TEST\n");
    printf("============================================================\n");
    printf("IP base address : 0x%08lX\n", EIN_IP_BASE_ADDR);
    printf("IP map size     : 0x%08lX\n", EIN_IP_MAP_SIZE);
    printf("Input vectors   : %s\n", input_file);
    printf("Golden outputs  : %s\n", golden_file);
    printf("============================================================\n\n");

    /* Lần chạy trước có thể dừng giữa chừng ở READ: đưa IP về IDLE */
    ein_stop(ip);

    while (1) {
        status = read_testcase(input_fp, &n, &ext, &bank, table);
        if (status == 0)
            break;

        /* golden_output.txt: "M CYCLES", rồi M dòng "index value".
         * CYCLES chỉ dùng trong mô phỏng RTL. */
        if ((status < 0) ||
            (fscanf(golden_fp, "%" SCNx32 " %" SCNx32,
                    &read_count, &cycles) != 2)) {
            file_error = 1;
            break;
        }

        testcase_count++;
        mismatch_count = 0;

        timeout = ein_execute(ip, n, (int)ext, (int)bank, table);
        if (timeout != 0)
            printf("[FAIL] TC=%04lu : TIMEOUT waiting READ_READY\n",
                   testcase_count);

        for (j = 0; j < read_count; j++) {
            if ((fscanf(golden_fp, "%" SCNx32 " %" SCNx32,
                        &addr, &expected) != 2) ||
                (addr >= READ_INDEX_LIMIT)) {
                file_error = 1;
                break;
            }
            if (timeout != 0)
                continue;

            actual = read_reg(ip, addr);
            if (actual != expected) {
                mismatch_count++;
                if (mismatch_count <= 5)
                    printf("       INDEX=%03" PRIX32 " HW=%08" PRIX32
                           " GOLDEN=%08" PRIX32 "\n",
                           addr, actual, expected);
            }
        }

        ein_stop(ip);

        if (file_error != 0)
            break;

        if ((timeout == 0) && (mismatch_count == 0)) {
            pass_count++;
            printf("[PASS] TC=%04lu N=%" PRIu32 " EXT=%" PRIu32
                   " BANK=%" PRIu32 " READS=%" PRIu32 "\n",
                   testcase_count, n, ext, bank, read_count);
        }
        else {
            fail_count++;
            if (timeout == 0)
                printf("[FAIL] TC=%04lu N=%" PRIu32 " EXT=%" PRIu32
                       " BANK=%" PRIu32 " MISMATCH=%lu\n",
                       testcase_count, n, ext, bank, mismatch_count);
        }
    }

    printf("\n");
    printf("============================================================\n");
    printf("                     TEST SUMMARY\n");
    printf("============================================================\n");
    printf("TOTAL TESTCASES : %lu\n", testcase_count);
    printf("PASSED          : %lu\n", pass_count);
    printf("FAILED          : %lu\n", fail_count);
    printf("============================================================\n");

    if (file_error != 0)
        printf("[ERROR] Vector file is truncated or malformed\n");

    if ((testcase_count > 0) && (fail_count == 0) && (file_error == 0))
        printf("RESULT          : ALL TESTS PASSED\n");
    else
        printf("RESULT          : TEST FAILED\n");
    printf("============================================================\n\n");

    fclose(input_fp);
    fclose(golden_fp);
    munmap((void *)ip, EIN_IP_MAP_SIZE);
    close(mem_fd);

    return ((testcase_count > 0) && (fail_count == 0) && (file_error == 0))
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
