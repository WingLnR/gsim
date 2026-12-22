#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../CGLA.h"
#include "../CGLAlib.c"

/*
 * EIN: e_in[j] = <b| s_j P(x_j, z_j) |b>  (float32) của g-sim, map lên CGLA 4x4.
 *
 *   e_in[j] = 0                               nếu x_j != 0
 *           = (-1)^(s_j ^ parity(z_j & b))    nếu x_j == 0
 *
 * RTL và ISA của template giữ nguyên: chỉ dùng LW / SW / EX với ADD, DEC, AND, XOR.
 * ISA không có dịch bit, nhân, hay so sánh. Hai đẳng thức thay thế:
 *
 *   (1) x -> 0 / giữ nguyên:  V & (x - 1),  V = +-1.0f
 *       x = 0       : x - 1 = FFFFFFFF            -> V
 *       1<=x<=2^23  : bit 31..23 của x-1 bằng 0   -> 0  (V chỉ có bit ở 31..23)
 *
 *   (2) XOR hai bit p < q bằng MỘT phép ADD (nhớ chạy từ p tới q):
 *       các bit giữa p và q bằng 0  =>  bit q của (w + 2^q - 2^p) = w[q] ^ w[p]
 *       Host đặt các bit của z cách nhau 1 bit trống (qubit cuối ở bit 31), nên một
 *       lệnh ADD gộp được mọi cặp cùng lúc; AND sau đó xoá bit rác.
 *       n bit -> ceil(log2 n) tầng ADD+AND, parity nằm sẵn ở bit dấu 31.
 *
 * MAP_ZERO (b = 0, đúng trạng thái |0..0> trong g-sim.py): 4 làn, 1 frame = 4 phần tử
 *   ROW0  LW  x_j      D1 = 1.0 (đi vòng ring)   D2 = x
 *   ROW1  DEC x        D1 = x-1                  D2 = 1.0
 *   ROW2  AND          D1 = e_in[j]              D2 = 1.0
 *   ROW3  SW  e_in[j]                            D2 = 1.0  -> RC0 -> ROW0
 *
 * MAP_BASIS (|b> bất kỳ): cột 0..2 là 3 làn dữ liệu, cột 3 LW hằng số cho hàng kế tiếp
 *   (RC phát 1 hằng số cho cả 3 làn). 1 nhóm = 3 phần tử = 7 + 2*S hàng, S = ceil(log2 nb).
 *
 * Dùng: ./main <dla.txt> [b_hex] [zero|basis]
 */

#define MAX_D      4096
#define F_ONE      0x3F800000u
#define SIGN_BIT   0x80000000u
#define MAX_ROWS   (CGLA_MAX_FRAMES * CGLA_ROWS)
#define MAX_STAGE  4

enum { MAP_ZERO, MAP_BASIS };

static U32 g_x[MAX_D], g_z[MAX_D], g_s[MAX_D];
static int g_e0[MAX_D];
static unsigned g_n, g_d;

/* ---------------- cấp phát bộ nhớ cục bộ cho từng PE ---------------- */
static unsigned g_top[CGLA_NUM_PE];
static struct { U32 value; U16 addr; } g_const[CGLA_NUM_PE][16];
static unsigned g_const_count[CGLA_NUM_PE];

static U16 alloc_word(unsigned pe)
{
    return (U16)g_top[pe]++;            /* LW/SW của thư viện tự kiểm tra < 1024 */
}

static U16 const_addr(unsigned pe, U32 value)
{
    unsigned i;
    for (i = 0; i < g_const_count[pe]; ++i)
        if (g_const[pe][i].value == value)
            return g_const[pe][i].addr;
    g_const[pe][i].value = value;
    g_const[pe][i].addr = alloc_word(pe);
    ++g_const_count[pe];
    LDM_Write((U8)pe, g_const[pe][i].addr, value);
    return g_const[pe][i].addr;
}

/* ---------------- con trỏ hàng: tự mở/đóng frame ---------------- */
static unsigned g_row;
static unsigned cur(void)  { return g_row & 3u; }
static unsigned prv(void)  { return (g_row + 3u) & 3u; }
static void next_row(void)
{
    if (cur() == 3u) EndFrame();
    ++g_row;
    if (cur() == 0u) BeginFrame();
}

/* ---------------- vị trí kết quả ---------------- */
static U8  g_out_pe[MAX_D];
static U16 g_out_addr[MAX_D];

static void load_word(unsigned col, U32 value, CGLA_SOURCE pass)
{
    unsigned pe = cur() * 4u + col;
    U16 a = alloc_word(pe);
    LDM_Write((U8)pe, a, value);
    LW(PE(cur(), col), pass, a);
}

static void store_result(unsigned col, unsigned j, CGLA_SOURCE data, CGLA_SOURCE pass)
{
    unsigned pe = cur() * 4u + col;
    g_out_pe[j] = (U8)pe;
    g_out_addr[j] = alloc_word(pe);
    SW(PE(cur(), col), data, pass, g_out_addr[j]);
}

/* ---------------- MAP_ZERO ---------------- */
static void map_zero(unsigned first, unsigned count)
{
    unsigned g, k;

    /* Frame mở đầu: nạp 1.0 vào D2 của hàng 3, sau đó hằng số tự đi vòng ring. */
    BeginFrame();
    for (k = 0; k < 4; ++k)
        LW(PE(3, k), SRC(2, k, D1), const_addr(12u + k, F_ONE));
    EndFrame();

    for (g = 0; g < count; g += 4) {
        g_row = 0;
        BeginFrame();
        for (k = 0; k < 4 && g + k < count; ++k)
            load_word(k, g_x[first + g + k], SRC(3, k, D2));
        g_row = 1;
        for (k = 0; k < 4 && g + k < count; ++k)
            EX(PE(1, k), SRC(0, k, D2), SRC(0, k, D1), OP_DEC);
        g_row = 2;
        for (k = 0; k < 4 && g + k < count; ++k)
            EX(PE(2, k), SRC(1, k, D1), SRC(1, k, D2), OP_AND);
        g_row = 3;
        for (k = 0; k < 4 && g + k < count; ++k)
            store_result(k, first + g + k, SRC(2, k, D1), SRC(2, k, D2));
        EndFrame();
    }
}

/* ---------------- MAP_BASIS ---------------- */
static U32 g_mc[MAX_STAGE], g_kc[MAX_STAGE];
static unsigned g_nb, g_stage;      /* nb = N, cộng 1 nếu cần bit hệ số */

/* bit thứ n của nb bit -> vị trí 31 - 2*(nb-1-n) */
static U32 spread(U32 v)
{
    U32 r = 0;
    unsigned n;
    for (n = 0; n < g_nb; ++n)
        r |= ((v >> n) & 1u) << (31u - 2u * (g_nb - 1u - n));
    return r;
}

static void make_stage_constants(void)
{
    unsigned pos[16], m = g_nb, i;

    for (i = 0; i < m; ++i)
        pos[i] = 31u - 2u * (m - 1u - i);
    g_stage = 0;
    while (m > 1) {
        U32 add = 0, keep = 0;
        unsigned lone = m & 1u, w = 0, np[16];
        if (lone) { np[w++] = pos[0]; keep |= 1u << pos[0]; }
        for (i = lone; i < m; i += 2) {
            add += (1u << pos[i + 1]) - (1u << pos[i]);
            keep |= 1u << pos[i + 1];
            np[w++] = pos[i + 1];
        }
        g_mc[g_stage] = add;
        g_kc[g_stage] = keep;
        ++g_stage;
        memcpy(pos, np, w * sizeof(pos[0]));
        m = w;
    }
}

/* cột 3: nạp hằng số cho hàng kế tiếp */
static void feed(U32 value)
{
    LW(PE(cur(), 3), SRC(prv(), 3, D1), const_addr(cur() * 4u + 3u, value));
}

/* một hàng: mọi làn tính D1 op hằng số; cột 3 nạp hằng số kế tiếp nếu có */
static void lane_const(unsigned lanes, U8 port, U8 op, const U32 *next)
{
    unsigned k;
    for (k = 0; k < lanes; ++k)
        EX(PE(cur(), k), SRC(prv(), k, port), SRC(prv(), 3, D2), op);
    if (next) feed(*next);
    next_row();
}

static unsigned rows_per_group(void) { return 7u + 2u * g_stage; }

static void map_basis(unsigned first, unsigned count, U32 bmask)
{
    const U32 one = F_ONE;
    unsigned g, k, i, lanes, pad;

    g_row = 0;
    BeginFrame();
    for (g = 0; g < count; g += 3) {
        lanes = count - g < 3 ? count - g : 3;

        for (k = 0; k < lanes; ++k) {                           /* LW z */
            unsigned j = first + g + k;
            U32 bits = g_z[j] | (g_nb > g_n ? g_s[j] << g_n : 0u);
            load_word(k, spread(bits), SRC(prv(), k, D1));
        }
        feed(bmask);
        next_row();

        lane_const(lanes, D2, OP_AND, g_stage ? &g_mc[0] : &one);       /* z & b */
        for (i = 0; i < g_stage; ++i) {
            lane_const(lanes, D1, OP_ADD, &g_kc[i]);                    /* gộp cặp */
            lane_const(lanes, D1, OP_AND, i + 1 < g_stage ? &g_mc[i + 1] : &one);
        }
        lane_const(lanes, D1, OP_XOR, NULL);                    /* V = +-1.0f */

        for (k = 0; k < lanes; ++k)                             /* LW x, D1 = V */
            load_word(k, g_x[first + g + k], SRC(prv(), k, D1));
        next_row();
        for (k = 0; k < lanes; ++k)                             /* x-1, D2 = V */
            EX(PE(cur(), k), SRC(prv(), k, D2), SRC(prv(), k, D1), OP_DEC);
        next_row();
        for (k = 0; k < lanes; ++k)                             /* V & (x-1) */
            EX(PE(cur(), k), SRC(prv(), k, D1), SRC(prv(), k, D2), OP_AND);
        next_row();
        for (k = 0; k < lanes; ++k)
            store_result(k, first + g + k, SRC(prv(), k, D1), SRC(prv(), k, D1));
        if (g + 3 < count) next_row();
    }
    pad = 3u - cur();                                           /* đệm NOP hết frame */
    g_row += pad;
    EndFrame();
}

/* ---------------- golden: tính trực tiếp theo định nghĩa ---------------- */
#if !defined(CHECKRULE)
static U32 golden(unsigned j, U32 b)
{
    U32 v = g_z[j] & b, p = g_s[j];
    if (g_x[j]) return 0;
    for (; v; v &= v - 1) p ^= 1u;
    return p ? (F_ONE | SIGN_BIT) : F_ONE;
}
#endif

static int read_dla(const char *path)
{
    char line[256];
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 0; }
    while (fgets(line, sizeof(line), f)) {
        unsigned x, z, s; int e;
        if (line[0] == '#') { (void)sscanf(line, "# N %u", &g_n); continue; }
        if (sscanf(line, "%x %x %u %d", &x, &z, &s, &e) != 4) continue;
        if (g_d >= MAX_D) { fprintf(stderr, "D > %d\n", MAX_D); fclose(f); return 0; }
        g_x[g_d] = x; g_z[g_d] = z; g_s[g_d] = s; g_e0[g_d] = e;
        ++g_d;
    }
    fclose(f);
    return g_n > 0 && g_d > 0;
}

int main(int argc, char **argv)
{
    U32 b = 0;
    unsigned mode, cap, tile = 0, first, j, neg_diag = 0, errors = 0, words = 0;

    if (argc < 2) {
        fprintf(stderr, "usage: %s dla.txt [b_hex] [zero|basis]\n", argv[0]);
        return 1;
    }
    if (!read_dla(argv[1])) return 1;
    if (argc > 2) b = (U32)strtoul(argv[2], NULL, 16);
    for (j = 0; j < g_d; ++j)
        if (g_x[j] == 0 && g_s[j]) neg_diag = 1;

    mode = (b == 0 && !neg_diag) ? MAP_ZERO : MAP_BASIS;
    if (argc > 3) mode = strcmp(argv[3], "zero") == 0 ? MAP_ZERO : MAP_BASIS;
    if (mode == MAP_ZERO && (b || neg_diag)) {
        fprintf(stderr, "MAP_ZERO chỉ đúng khi b = 0 và không có hệ số -1 trên đường chéo\n");
        return 1;
    }
    g_nb = g_n + neg_diag;
    if (g_n > 23 || (mode == MAP_BASIS && g_nb > 16) || (b >> g_n)) {
        fprintf(stderr, "N=%u hoặc b=%X vượt giới hạn mapping\n", g_n, b);
        return 1;
    }

    if (mode == MAP_ZERO) {
        cap = (CGLA_MAX_FRAMES - 1) * 4;
    } else {
        make_stage_constants();
        cap = MAX_ROWS / rows_per_group() * 3;
    }

    /* D lớn hơn sức chứa Instruction Memory -> chia nhiều lượt nạp/chạy (tile). */
    for (first = 0; first < g_d; first += cap, ++tile) {
        unsigned count = g_d - first < cap ? g_d - first : cap;
        char dir[32];

        snprintf(dir, sizeof(dir), "tile%u", tile);
        (void)mkdir(dir, 0777);
        if (chdir(dir)) { perror(dir); return 1; }

        memset(g_top, 0, sizeof(g_top));
        memset(g_const_count, 0, sizeof(g_const_count));
        Init();
        if (mode == MAP_ZERO)
            map_zero(first, count);
        else
            map_basis(first, count, spread(b | (neg_diag << g_n)));
        Final();
        if (CGLA_Has_Error()) { Close(); return 1; }
        words += CGLA_Program_Word_Count();

#if defined(VIVADOSIL)
        {
            FILE *f = fopen("Golden_File.hex", "w");
            if (!f) { perror("Golden_File.hex"); return 1; }
            for (j = first; j < first + count; ++j)
                fprintf(f, "%08X_%08X\n",
                        local_mem_bus_addr(g_out_pe[j], g_out_addr[j]), golden(j, b));
            fclose(f);
        }
#elif defined(ARMSIL) || defined(ARMZYNQ)
        for (j = first; j < first + count; ++j) {
            U32 got = LDM_Read(g_out_pe[j], g_out_addr[j]);
            U32 exp = golden(j, b);
            /* b = 0: đối chiếu thêm với e_in của chính g-sim.py (PennyLane) */
            int bad = got != exp ||
                      (b == 0 && got != (g_e0[j] == 0 ? 0u : g_e0[j] > 0 ? F_ONE : F_ONE | SIGN_BIT));
            printf("e_in[%u] = %08X  golden %08X%s\n", j, got, exp, bad ? "  <-- SAI" : "");
            errors += (unsigned)bad;
        }
#endif
        Close();
        if (chdir("..")) return 1;
    }

    fprintf(stderr, "[EIN] N=%u D=%u b=%X %s: %u tile, %u lệnh, %s\n",
            g_n, g_d, b, mode == MAP_ZERO ? "MAP_ZERO" : "MAP_BASIS",
            tile, words,
#if defined(ARMSIL) || defined(ARMZYNQ)
            errors ? "FAIL" : "PASS");
#else
            "xong (mode này không tính kết quả)");
#endif
    return errors ? 2 : 0;
}
