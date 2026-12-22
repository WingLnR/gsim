// ====================================================================
// Mô phỏng từng chu kỳ systolic array 4x4 tính
//     e_in[j] = tích theo q của T_q[x_j[q], z_j[q]]
//
//   g++ -O2 -std=c++11 -o sa_sim sa_sim.cpp
//   ./sa_sim demo_4q.txt     in loop, dữ liệu trong từng PE, kết quả
//   ./sa_sim --gen           tạo input_vectors.txt + golden_output.txt cho TB
//
// Mỗi thanh ghi trong struct Array ứng với một thanh ghi trong RTL.
// ====================================================================
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#ifndef DATA_W
#define DATA_W 16
#endif
#ifndef FRAC_W
#define FRAC_W 14
#endif

static const int ROWS  = 4;     // hàng = qubit
static const int COLS  = 4;     // cột  = chuỗi Pauli chạy song song
static const int K_MAX = 256;
static const int64_t ONE = int64_t(1) << FRAC_W;

// ---------------------------- số fixed-point ------------------------
static int64_t to_fix(double v) { return llround(v * double(ONE)); }
static double  to_dbl(int64_t v) { return double(v) / double(ONE); }

// Giống hệt SA_PE.v: nhân, cộng 0.5 LSB, dịch phải số học
static int64_t fix_mul(int64_t a, int64_t b) {
    return (a * b + (int64_t(1) << (FRAC_W - 1))) >> FRAC_W;
}

// ---------------------------- kiểu dữ liệu --------------------------
struct Bloch { int64_t z, x, y; };          // bảng T_q, <I> = 1 là hằng số
struct Word  { unsigned x, z; };            // bit q thuộc qubit q

static int64_t lookup(const Bloch &t, unsigned x, unsigned z) {
    if (!x && !z) return ONE;               // 00: I
    if (!x)       return t.z;               // 01: Z
    if (!z)       return t.x;               // 10: X
    return t.y;                             // 11: Y
}
static char pauli_name(unsigned x, unsigned z) {
    return x ? (z ? 'Y' : 'X') : (z ? 'Z' : 'I');
}

// ====================================================================
// Mô hình 1: vòng lặp phần mềm. Đây là golden.
// ====================================================================
static void golden_pass(const Bloch t[ROWS], const std::vector<Word> &w,
                        bool accum, std::vector<int64_t> &e) {
    for (size_t j = 0; j < w.size(); j++) {          // từng chuỗi Pauli
        int64_t p = accum ? e[j] : ONE;
        for (int q = 0; q < ROWS; q++)               // từng qubit
            p = fix_mul(p, lookup(t[q], (w[j].x >> q) & 1, (w[j].z >> q) & 1));
        e[j] = p;
    }
}

// ====================================================================
// Mô hình 2: phần cứng, cập nhật thanh ghi theo từng cạnh clock
// ====================================================================
struct Down {                               // dữ liệu đi Bắc -> Nam
    bool valid; unsigned x, z; int64_t p;
    int j;                                  // nhãn để in, RTL không có
};
struct PE {
    bool t_valid; Bloch t;                  // đi Tây -> Đông rồi nằm lại
    Down d;
};
struct Array {
    bool run, first;                        // bộ phát beat của cột 0
    int  beat;
    bool t_skew[ROWS];                      // trễ T theo hàng   (chỉ số >= 1)
    bool col_run[COLS]; int col_addr[COLS]; // trễ địa chỉ theo cột (>= 1)
    Down feed[COLS];                        // ngõ ra bank, vào hàng 0
    int  wr_addr[COLS];
    bool done_sr[ROWS + COLS];
    PE   pe[ROWS][COLS];
};

static void print_cycle(int t, const Array &s, const bool *run, const int *addr,
                        const bool *tv0, int K, int q0) {
    printf("\n---------------- Chu kỳ t = %d ----------------\n", t);

    printf("  Đọc bank :");
    bool any = false;
    for (int c = 0; c < COLS; c++) {
        int j = addr[c] * COLS + c;
        if (run[c] && j < K) { printf("  cột %d <- P%d", c, j); any = true; }
    }
    printf(any ? "\n" : "  (không)\n");

    printf("  Nạp T    :");
    any = false;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (c == 0 ? tv0[r] : s.pe[r][c - 1].t_valid) {
                printf("  T_q%d -> PE(%d,%d)", q0 + r, r, c); any = true;
            }
    printf(any ? "\n" : "  (không)\n");

    const char *bar = "         +----------------------+----------------------"
                      "+----------------------+----------------------+\n";
    printf("%s", bar);
    for (int r = 0; r < ROWS; r++) {
        std::string a, b;
        for (int c = 0; c < COLS; c++) {
            const Down &in = r ? s.pe[r - 1][c].d : s.feed[c];
            char l1[64], l2[64];
            if (in.valid) {
                int64_t T = lookup(s.pe[r][c].t, in.x & 1, in.z & 1);
                snprintf(l1, sizeof l1, "P%d  <%c>=%+.4f", in.j,
                         pauli_name(in.x & 1, in.z & 1), to_dbl(T));
                snprintf(l2, sizeof l2, "%+.4f -> %+.4f", to_dbl(in.p),
                         to_dbl(fix_mul(in.p, T)));
            } else {
                snprintf(l1, sizeof l1, "."); l2[0] = 0;
            }
            char p1[80], p2[80];
            snprintf(p1, sizeof p1, " %-20s |", l1);
            snprintf(p2, sizeof p2, " %-20s |", l2);
            a += p1; b += p2;
        }
        printf("  R%d q%-3d|%s\n         |%s\n%s", r, q0 + r, a.c_str(), b.c_str(), bar);
    }

    for (int c = 0; c < COLS; c++) {
        const Down &o = s.pe[ROWS - 1][c].d;
        if (o.valid)
            printf("  Ghi ra   :  e[%d] = %+.4f  (bank %d, địa chỉ %d)\n",
                   s.wr_addr[c] * COLS + c, to_dbl(o.p), c, s.wr_addr[c]);
    }
}

// Trả về số chu kỳ từ lúc START được nhận đến khi vào trạng thái READ
static int hardware_pass(const Bloch t[ROWS], const std::vector<Word> &w,
                         bool accum, std::vector<int64_t> &e, bool trace, int q0) {
    const int K = int(w.size());
    Array s = Array();
    s.run = s.first = true;                  // t = 0: chu kỳ ngay sau START

    for (int t_cyc = 0;; t_cyc++) {
        // ---- mạch tổ hợp ----
        bool run[COLS]; int addr[COLS]; bool tv0[ROWS];
        for (int c = 0; c < COLS; c++) {
            run[c]  = c ? s.col_run[c]  : s.run;
            addr[c] = c ? s.col_addr[c] : s.beat;
        }
        for (int r = 0; r < ROWS; r++) tv0[r] = r ? s.t_skew[r] : s.first;
        const bool last = s.run && s.beat == (K - 1) / COLS;

        if (trace) print_cycle(t_cyc, s, run, addr, tv0, K, q0);

        // ---- giá trị mới của thanh ghi, tính từ giá trị cũ ----
        Array n = s;
        n.first = false;
        if (last)       n.run = false;
        else if (s.run) n.beat = s.beat + 1;
        for (int r = 1; r < ROWS; r++) n.t_skew[r] = tv0[r - 1];
        for (int c = 1; c < COLS; c++) { n.col_run[c] = run[c-1]; n.col_addr[c] = addr[c-1]; }

        for (int c = 0; c < COLS; c++) {     // đọc bank, trễ 1 chu kỳ
            const int j = addr[c] * COLS + c;
            n.feed[c] = Down();
            if (run[c] && j < K) {
                n.feed[c].valid = true;
                n.feed[c].x = w[j].x; n.feed[c].z = w[j].z;
                n.feed[c].p = accum ? e[j] : ONE;
                n.feed[c].j = j;
            }
        }

        for (int r = 0; r < ROWS; r++)       // 16 PE chạy đồng thời
            for (int c = 0; c < COLS; c++) {
                PE &o = n.pe[r][c];
                o.t_valid = c ? s.pe[r][c-1].t_valid : tv0[r];
                if (o.t_valid) o.t = c ? s.pe[r][c-1].t : t[r];

                const Down &in = r ? s.pe[r-1][c].d : s.feed[c];
                o.d.valid = in.valid;
                if (in.valid) {
                    o.d.p = fix_mul(in.p, lookup(s.pe[r][c].t, in.x & 1, in.z & 1));
                    o.d.x = in.x >> 1;
                    o.d.z = in.z >> 1;
                    o.d.j = in.j;
                }
            }

        for (int c = 0; c < COLS; c++) {     // hàng cuối ghi ra bộ nhớ
            const Down &o = s.pe[ROWS-1][c].d;
            if (o.valid) { e[s.wr_addr[c] * COLS + c] = o.p; n.wr_addr[c]++; }
        }

        n.done_sr[0] = last;
        for (int i = 1; i < ROWS + COLS; i++) n.done_sr[i] = s.done_sr[i-1];

        if (s.done_sr[ROWS + COLS - 1]) return t_cyc + 2;
        s = n;
    }
}

// ====================================================================
// Chế độ demo
// ====================================================================
static int run_demo(const char *path) {
    std::ifstream f(path);
    if (!f) { fprintf(stderr, "Không mở được file %s\n", path); return 1; }

    int N = 0;
    if (!(f >> N) || N < 1 || N > 32) { fprintf(stderr, "N phải từ 1 đến 32\n"); return 1; }

    std::vector<double> th(N), ph(N);
    for (int q = 0; q < N; q++)
        if (!(f >> th[q] >> ph[q])) { fprintf(stderr, "Thiếu theta phi của qubit %d\n", q); return 1; }

    std::vector<std::string> str;
    std::string token;
    while (f >> token) {
        if (int(token.size()) != N || token.find_first_not_of("IXYZ") != std::string::npos) {
            fprintf(stderr, "Chuỗi Pauli sai: %s (cần %d ký tự I X Y Z)\n", token.c_str(), N);
            return 1;
        }
        str.push_back(token);
    }
    const int K = int(str.size());
    if (K < 1 || K > K_MAX) { fprintf(stderr, "Cần 1 đến %d chuỗi Pauli\n", K_MAX); return 1; }

    const int passes = (N + ROWS - 1) / ROWS;
    const double PI = acos(-1.0);

    // Qubit thiếu ở lượt cuối được độn I (nhân với 1)
    std::vector<Bloch>  T(passes * ROWS, Bloch());
    std::vector<double> dz(N), dx(N), dy(N);

    printf("==================== 1. INPUT ====================\n");
    printf("N = %d qubit, K = %d chuỗi Pauli, số Q%d.%d\n\n", N, K, DATA_W - FRAC_W, FRAC_W);
    printf("  q   theta     phi      <I>      <Z>      <X>      <Y>\n");
    for (int q = 0; q < N; q++) {
        double a = th[q] * PI / 180, b = ph[q] * PI / 180;
        dz[q] = cos(a); dx[q] = sin(a) * cos(b); dy[q] = sin(a) * sin(b);
        T[q].z = to_fix(dz[q]); T[q].x = to_fix(dx[q]); T[q].y = to_fix(dy[q]);
        printf("  %-2d %6.1f  %6.1f  %+.4f  %+.4f  %+.4f  %+.4f\n", q, th[q], ph[q],
               1.0, to_dbl(T[q].z), to_dbl(T[q].x), to_dbl(T[q].y));
    }
    printf("\n  Ký tự trái nhất của chuỗi là qubit %d, phải nhất là qubit 0.\n", N - 1);

    printf("\n==================== 2. LOOP =====================\n");
    printf("Phần mềm (tuần tự, K*N = %d bước):\n", K * N);
    printf("  for j = 0..%d            // chuỗi Pauli\n", K - 1);
    printf("    p = 1.0\n");
    printf("    for q = 0..%d          // qubit\n", N - 1);
    printf("      p = p * T_q[x_j[q], z_j[q]]\n");
    printf("    e_in[j] = p\n\n");
    printf("Phần cứng (tách loop):\n");
    printf("  for pass = 0..%d         // THỜI GIAN: mỗi lượt %d qubit\n", passes - 1, ROWS);
    printf("    for b = 0..%d          // THỜI GIAN: mỗi beat %d chuỗi\n", (K - 1) / COLS, COLS);
    printf("      parallel for c = 0..%d   // KHÔNG GIAN: cột, j = b*%d + c\n", COLS - 1, COLS);
    printf("        parallel for r = 0..%d // KHÔNG GIAN: hàng, q = pass*%d + r\n", ROWS - 1, ROWS);
    printf("          PE(r,c) xử lý chuỗi j ở chu kỳ t = b + c + r + 1\n");

    printf("\nDữ liệu bên trong loop:\n");
    std::vector<int64_t> golden(K, ONE), hw(K, 0);
    for (int j = 0; j < K; j++) {
        int64_t p = ONE;
        printf("  P%-3d %s : 1", j, str[j].c_str());
        for (int q = 0; q < N; q++) {
            char ch = str[j][N - 1 - q];
            unsigned x = ch == 'X' || ch == 'Y', z = ch == 'Z' || ch == 'Y';
            p = fix_mul(p, lookup(T[q], x, z));
            printf(" -%c%d-> %+.4f", ch, q, to_dbl(p));
        }
        printf("\n");
    }

    printf("\n============ 3. DỮ LIỆU TRONG MẢNG 4x4 ============\n");
    printf("Mỗi ô: chuỗi đang xử lý, giá trị T tra được, tích vào -> tích ra.\n");
    int total = 0;
    for (int ps = 0; ps < passes; ps++) {
        std::vector<Word> w(K, Word());
        for (int j = 0; j < K; j++)
            for (int r = 0; r < ROWS && ps * ROWS + r < N; r++) {
                char ch = str[j][N - 1 - (ps * ROWS + r)];
                if (ch == 'X' || ch == 'Y') w[j].x |= 1u << r;
                if (ch == 'Z' || ch == 'Y') w[j].z |= 1u << r;
            }
        if (passes > 1)
            printf("\n######## Lượt %d: qubit %d..%d, tích đầu vào = %s ########\n", ps,
                   ps * ROWS, ps * ROWS + ROWS - 1, ps ? "e của lượt trước (ACCUM = 1)" : "1.0");
        golden_pass(&T[ps * ROWS], w, ps > 0, golden);
        total += hardware_pass(&T[ps * ROWS], w, ps > 0, hw, true, ps * ROWS);
    }

    printf("\n==================== 4. KẾT QUẢ ===================\n");
    printf("  j    chuỗi%*s  mảng 4x4   loop       số thực     sai số\n", N > 5 ? N - 5 : 0, "");
    bool ok = true;
    for (int j = 0; j < K; j++) {
        double d = 1.0;
        for (int q = 0; q < N; q++) {
            char ch = str[j][N - 1 - q];
            d *= ch == 'I' ? 1.0 : ch == 'Z' ? dz[q] : ch == 'X' ? dx[q] : dy[q];
        }
        ok = ok && hw[j] == golden[j];
        printf("  %-4d %-5s  %+.5f   %+.5f   %+.6f   %.1e%s\n", j, str[j].c_str(),
               to_dbl(hw[j]), to_dbl(golden[j]), d, fabs(to_dbl(hw[j]) - d),
               hw[j] == golden[j] ? "" : "   <-- KHÁC LOOP");
    }
    printf("\nMảng 4x4 %s vòng lặp phần mềm. Từ START đến READ: %d chu kỳ.\n",
           ok ? "khớp từng bit với" : "KHÔNG khớp", total);
    return ok ? 0 : 1;
}

// ====================================================================
// Chế độ tạo vector cho testbench
// ====================================================================
static FILE *fin, *fout;
static bool  gen_ok = true;

static void emit(const Bloch t[ROWS], const std::vector<Word> &w, bool accum,
                 std::vector<int64_t> &e) {
    const uint64_t mask = (uint64_t(1) << DATA_W) - 1;
    std::vector<int64_t> hw = e;
    golden_pass(t, w, accum, e);
    hardware_pass(t, w, accum, hw, false, 0);
    gen_ok = gen_ok && hw == e;

    fprintf(fin, "%X %X\n", accum ? 1 : 0, unsigned(w.size()));
    for (int q = 0; q < ROWS; q++)
        fprintf(fin, "%08llX %08llX %08llX\n", (unsigned long long)(uint64_t(t[q].z) & mask),
                (unsigned long long)(uint64_t(t[q].x) & mask),
                (unsigned long long)(uint64_t(t[q].y) & mask));
    for (size_t j = 0; j < w.size(); j++) fprintf(fin, "%X %X\n", w[j].x, w[j].z);
    for (size_t j = 0; j < e.size(); j++) fprintf(fout, "%08X\n", unsigned(uint32_t(e[j])));
}

static int run_gen() {
    fin  = fopen("input_vectors.txt", "w");
    fout = fopen("golden_output.txt", "w");
    if (!fin || !fout) { fprintf(stderr, "Không tạo được file vector\n"); return 1; }

    std::mt19937 rng(2026);
    const double PI = acos(-1.0);
    auto rnd = [&](double hi) { return hi * (rng() / 4294967296.0); };
    auto random_state = [&](Bloch t[ROWS]) {
        for (int q = 0; q < ROWS; q++) {
            double a = rnd(PI), b = rnd(2 * PI);
            t[q].z = to_fix(cos(a));
            t[q].x = to_fix(sin(a) * cos(b));
            t[q].y = to_fix(sin(a) * sin(b));
        }
    };
    auto random_words = [&](int K) {
        std::vector<Word> w(K);
        for (auto &i : w) { i.x = rng() & 15; i.z = rng() & 15; }
        return w;
    };

    std::vector<Word> all;                       // đủ 4^4 = 256 chuỗi
    for (unsigned i = 0; i < 256; i++) { Word k = { i & 15, i >> 4 }; all.push_back(k); }

    Bloch t[ROWS];
    std::vector<int64_t> e;
    int count = 0;

    // Trạng thái ngẫu nhiên, đủ 256 chuỗi
    random_state(t); e.assign(256, 0); emit(t, all, false, e); count++;

    // Các trạng thái ở cực: <Z>, <X>, <Y> = +1 rồi -1
    for (int axis = 0; axis < 3; axis++)
        for (int sign = 1; sign >= -1; sign -= 2) {
            for (int q = 0; q < ROWS; q++) {
                t[q] = Bloch();
                (axis == 0 ? t[q].z : axis == 1 ? t[q].x : t[q].y) = sign * ONE;
            }
            e.assign(256, 0); emit(t, all, false, e); count++;
        }

    // K lẻ, không chia hết cho 4, và hai biên của một bank
    const int ks[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 63, 64, 65, 253, 254, 255 };
    for (int K : ks) {
        random_state(t); e.assign(K, 0); emit(t, random_words(K), false, e); count++;
    }

    // N = 8 và N = 12: nhiều lượt, lượt sau dùng ACCUM = 1
    for (int passes = 2; passes <= 3; passes++) {
        const int K = passes == 2 ? 256 : 37;
        e.assign(K, 0);
        for (int ps = 0; ps < passes; ps++) {
            random_state(t); emit(t, random_words(K), ps > 0, e); count++;
        }
    }

    fclose(fin); fclose(fout);
    printf("Đã tạo %d testcase: input_vectors.txt, golden_output.txt\n", count);
    printf("Mô hình từng chu kỳ %s golden.\n", gen_ok ? "khớp từng bit với" : "KHÔNG khớp");
    return gen_ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--gen")) return run_gen();
    if (argc == 2) return run_demo(argv[1]);
    printf("Cách dùng:\n  %s demo_4q.txt   in dữ liệu từng chu kỳ\n"
           "  %s --gen         tạo vector cho testbench\n", argv[0], argv[0]);
    return 1;
}
