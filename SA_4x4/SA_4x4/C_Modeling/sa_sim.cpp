// ====================================================================
// Mo phong tung chu ky systolic array 4x4 tinh
//     e_in[j] = tich theo q cua T_q[x_j[q], z_j[q]]
//
//   g++ -O2 -std=c++11 -o sa_sim sa_sim.cpp
//   ./sa_sim demo_4q.txt     in loop, du lieu trong tung PE, ket qua
//   ./sa_sim demo_4q.txt --step   bam Enter de di tung chu ky
//   ./sa_sim --dla 10            sinh (2n-1)*n chuoi Ising -> demo_dla_10q.txt
//   ./sa_sim --gen           tao input_vectors.txt + golden_output.txt cho TB
//
// Moi thanh ghi trong struct Array ung voi mot thanh ghi trong RTL.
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

#ifndef SA_ROWS
#define SA_ROWS 4               // doi bang -DSA_ROWS=10 de thu mang 10x4 (chi demo)
#endif
static const int ROWS  = SA_ROWS; // hang = qubit
static const int COLS  = 4;     // cot  = chuoi Pauli chay song song
static const int K_MAX = 256;
static const int64_t ONE = int64_t(1) << FRAC_W;

// ---------------------------- so fixed-point ------------------------
static int64_t to_fix(double v) { return llround(v * double(ONE)); }
static double  to_dbl(int64_t v) { return double(v) / double(ONE); }

// Giong het SA_PE.v: nhan, cong 0.5 LSB, dich phai so hoc
static int64_t fix_mul(int64_t a, int64_t b) {
    return (a * b + (int64_t(1) << (FRAC_W - 1))) >> FRAC_W;
}

// ---------------------------- chay tung buoc ------------------------
static bool g_step = false;

static void wait_step() {
    if (!g_step) return;
    printf("\n[Enter] chu ky ke   [a] chay het   [q] thoat : ");
    fflush(stdout);
    std::string s;
    if (!std::getline(std::cin, s) || s == "a") { g_step = false; printf("\n"); }
    else if (s == "q") exit(0);
}

// ---------------------------- kieu du lieu --------------------------
struct Bloch { int64_t z, x, y; };          // bang T_q, <I> = 1 la hang so
struct Word  { unsigned x, z; };            // bit q thuoc qubit q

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
// Mo hinh 1: vong lap phan mem. Day la golden.
// ====================================================================
static void golden_pass(const Bloch t[ROWS], const std::vector<Word> &w,
                        bool accum, std::vector<int64_t> &e) {
    for (size_t j = 0; j < w.size(); j++) {          // tung chuoi Pauli
        int64_t p = accum ? e[j] : ONE;
        for (int q = 0; q < ROWS; q++)               // tung qubit
            p = fix_mul(p, lookup(t[q], (w[j].x >> q) & 1, (w[j].z >> q) & 1));
        e[j] = p;
    }
}

// ====================================================================
// Mo hinh 2: phan cung, cap nhat thanh ghi theo tung canh clock
// ====================================================================
struct Down {                               // du lieu di Bac -> Nam
    bool valid; unsigned x, z; int64_t p;
    int j;                                  // nhan de in, RTL khong co
};
struct PE {
    bool t_valid; Bloch t;                  // di Tay -> Dong roi nam lai
    Down d;
};
struct Array {
    bool run, first;                        // bo phat beat cua cot 0
    int  beat;
    bool t_skew[ROWS];                      // tre T theo hang   (chi so >= 1)
    bool col_run[COLS]; int col_addr[COLS]; // tre dia chi theo cot (>= 1)
    Down feed[COLS];                        // ngo ra bank, vao hang 0
    int  wr_addr[COLS];
    bool done_sr[ROWS + COLS];
    PE   pe[ROWS][COLS];
};

static void print_cycle(int t, const Array &s, const bool *run, const int *addr,
                        const bool *tv0, int K, int q0) {
    printf("\n---------------- Chu ky t = %d ----------------\n", t);

    printf("  Doc bank :");
    bool any = false;
    for (int c = 0; c < COLS; c++) {
        int j = addr[c] * COLS + c;
        if (run[c] && j < K) { printf("  cot %d <- P%d", c, j); any = true; }
    }
    printf(any ? "\n" : "  (khong)\n");

    printf("  Nap T    :");
    any = false;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            if (c == 0 ? tv0[r] : s.pe[r][c - 1].t_valid) {
                printf("  T_q%d -> PE(%d,%d)", q0 + r, r, c); any = true;
            }
    printf(any ? "\n" : "  (khong)\n");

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
            printf("  Ghi ra   :  e[%d] = %+.4f  (bank %d, dia chi %d)\n",
                   s.wr_addr[c] * COLS + c, to_dbl(o.p), c, s.wr_addr[c]);
    }
}

// Tra ve so chu ky tu luc START duoc nhan den khi vao trang thai READ
static int hardware_pass(const Bloch t[ROWS], const std::vector<Word> &w,
                         bool accum, std::vector<int64_t> &e, bool trace, int q0) {
    const int K = int(w.size());
    Array s = Array();
    s.run = s.first = true;                  // t = 0: chu ky ngay sau START

    for (int t_cyc = 0;; t_cyc++) {
        // ---- mach to hop ----
        bool run[COLS]; int addr[COLS]; bool tv0[ROWS];
        for (int c = 0; c < COLS; c++) {
            run[c]  = c ? s.col_run[c]  : s.run;
            addr[c] = c ? s.col_addr[c] : s.beat;
        }
        for (int r = 0; r < ROWS; r++) tv0[r] = r ? s.t_skew[r] : s.first;
        const bool last = s.run && s.beat == (K - 1) / COLS;

        if (trace) { print_cycle(t_cyc, s, run, addr, tv0, K, q0); wait_step(); }

        // ---- gia tri moi cua thanh ghi, tinh tu gia tri cu ----
        Array n = s;
        n.first = false;
        if (last)       n.run = false;
        else if (s.run) n.beat = s.beat + 1;
        for (int r = 1; r < ROWS; r++) n.t_skew[r] = tv0[r - 1];
        for (int c = 1; c < COLS; c++) { n.col_run[c] = run[c-1]; n.col_addr[c] = addr[c-1]; }

        for (int c = 0; c < COLS; c++) {     // doc bank, tre 1 chu ky
            const int j = addr[c] * COLS + c;
            n.feed[c] = Down();
            if (run[c] && j < K) {
                n.feed[c].valid = true;
                n.feed[c].x = w[j].x; n.feed[c].z = w[j].z;
                n.feed[c].p = accum ? e[j] : ONE;
                n.feed[c].j = j;
            }
        }

        for (int r = 0; r < ROWS; r++)       // 16 PE chay dong thoi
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

        for (int c = 0; c < COLS; c++) {     // hang cuoi ghi ra bo nho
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
// Che do demo
// ====================================================================
static int run_demo(const char *path) {
    std::ifstream f(path);
    if (!f) { fprintf(stderr, "Khong mo duoc file %s\n", path); return 1; }

    int N = 0;
    if (!(f >> N) || N < 1 || N > 32) { fprintf(stderr, "N phai tu 1 den 32\n"); return 1; }

    std::vector<double> th(N), ph(N);
    for (int q = 0; q < N; q++)
        if (!(f >> th[q] >> ph[q])) { fprintf(stderr, "Thieu theta phi cua qubit %d\n", q); return 1; }

    std::vector<std::string> str;
    std::string token;
    while (f >> token) {
        if (int(token.size()) != N || token.find_first_not_of("IXYZ") != std::string::npos) {
            fprintf(stderr, "Chuoi Pauli sai: %s (can %d ky tu I X Y Z)\n", token.c_str(), N);
            return 1;
        }
        str.push_back(token);
    }
    const int K = int(str.size());
    if (K < 1 || K > K_MAX) { fprintf(stderr, "Can 1 den %d chuoi Pauli\n", K_MAX); return 1; }

    const int passes = (N + ROWS - 1) / ROWS;
    const double PI = acos(-1.0);

    // Qubit thieu o luot cuoi duoc don I (nhan voi 1)
    std::vector<Bloch>  T(passes * ROWS, Bloch());
    std::vector<double> dz(N), dx(N), dy(N);

    printf("==================== 1. INPUT ====================\n");
    printf("N = %d qubit, K = %d chuoi Pauli, so Q%d.%d\n\n", N, K, DATA_W - FRAC_W, FRAC_W);
    printf("  q   theta     phi      <I>      <Z>      <X>      <Y>\n");
    for (int q = 0; q < N; q++) {
        double a = th[q] * PI / 180, b = ph[q] * PI / 180;
        dz[q] = cos(a); dx[q] = sin(a) * cos(b); dy[q] = sin(a) * sin(b);
        T[q].z = to_fix(dz[q]); T[q].x = to_fix(dx[q]); T[q].y = to_fix(dy[q]);
        printf("  %-2d %6.1f  %6.1f  %+.4f  %+.4f  %+.4f  %+.4f\n", q, th[q], ph[q],
               1.0, to_dbl(T[q].z), to_dbl(T[q].x), to_dbl(T[q].y));
    }
    printf("\n  Ky tu trai nhat cua chuoi la qubit %d, phai nhat la qubit 0.\n", N - 1);

    printf("\n==================== 2. LOOP =====================\n");
    printf("Phan mem (tuan tu, K*N = %d buoc):\n", K * N);
    printf("  for j = 0..%d            // chuoi Pauli\n", K - 1);
    printf("    p = 1.0\n");
    printf("    for q = 0..%d          // qubit\n", N - 1);
    printf("      p = p * T_q[x_j[q], z_j[q]]\n");
    printf("    e_in[j] = p\n\n");
    printf("Phan cung (tach loop):\n");
    printf("  for pass = 0..%d         // THOI GIAN: moi luot %d qubit\n", passes - 1, ROWS);
    printf("    for b = 0..%d          // THOI GIAN: moi beat %d chuoi\n", (K - 1) / COLS, COLS);
    printf("      parallel for c = 0..%d   // KHONG GIAN: cot, j = b*%d + c\n", COLS - 1, COLS);
    printf("        parallel for r = 0..%d // KHONG GIAN: hang, q = pass*%d + r\n", ROWS - 1, ROWS);
    printf("          PE(r,c) xu ly chuoi j o chu ky t = b + c + r + 1\n");

    printf("\nDu lieu ben trong loop:\n");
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

    printf("\n============ 3. DU LIEU TRONG MANG %dx%d ============\n", ROWS, COLS);
    printf("Moi o: chuoi dang xu ly, gia tri T tra duoc, tich vao -> tich ra.\n");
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
            printf("\n######## Luot %d: qubit %d..%d, tich dau vao = %s ########\n", ps,
                   ps * ROWS, ps * ROWS + ROWS - 1, ps ? "e cua luot truoc (ACCUM = 1)" : "1.0");
        golden_pass(&T[ps * ROWS], w, ps > 0, golden);
        total += hardware_pass(&T[ps * ROWS], w, ps > 0, hw, true, ps * ROWS);
    }

    printf("\n==================== 4. KET QUA ===================\n");
    printf("  j    chuoi%*s  mang       loop       so thuc     sai so\n", N > 5 ? N - 5 : 0, "");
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
               hw[j] == golden[j] ? "" : "   <-- KHAC LOOP");
    }
    printf("\nMang %dx%d %s vong lap phan mem. Tu START den READ: %d chu ky.\n", ROWS, COLS,
           ok ? "khop tung bit voi" : "KHONG khop", total);
    return ok ? 0 : 1;
}

// ====================================================================
// Sinh co so dai so Lie cua Ising truong ngang (chuoi ho)
//   toan tu sinh : X_i X_{i+1} (n-1 chuoi) va Z_i (n chuoi)
//   giao hoan tu : hai chuoi khong giao hoan thi [A,B] ~ A*B, tuc XOR bit x, z
//   lap den khi khong con chuoi moi -> (2n-1)*n chuoi
// ====================================================================
static int run_dla(int n) {
    if (n < 2 || n > 11) {
        fprintf(stderr, "n phai tu 2 den 11 (n = 12 can 276 chuoi, qua %d)\n", K_MAX);
        return 1;
    }
    std::vector<Word> g;
    for (int i = 0; i + 1 < n; i++) { Word a = { 3u << i, 0 }; g.push_back(a); }
    for (int i = 0; i < n; i++)     { Word a = { 0, 1u << i }; g.push_back(a); }
    const size_t n_gen = g.size();

    for (size_t a = 0; a < g.size(); a++)
        for (size_t b = 0; b < n_gen; b++) {
            unsigned v = (g[a].x & g[b].z) ^ (g[a].z & g[b].x);
            bool anti = false;
            for (; v; v &= v - 1) anti = !anti;
            if (!anti) continue;
            Word c = { g[a].x ^ g[b].x, g[a].z ^ g[b].z };
            bool seen = false;
            for (const Word &w : g) seen = seen || (w.x == c.x && w.z == c.z);
            if (!seen) g.push_back(c);
        }

    const std::string path = "demo_dla_" + std::to_string(n) + "q.txt";
    FILE *f = fopen(path.c_str(), "w");
    if (!f) { fprintf(stderr, "Khong tao duoc %s\n", path.c_str()); return 1; }
    fprintf(f, "%d\n", n);
    for (int q = 0; q < n; q++) fprintf(f, "%d %d\n", 10 + 5 * q, 30 * q);
    for (const Word &w : g) {
        for (int q = n - 1; q >= 0; q--) fputc(pauli_name((w.x >> q) & 1, (w.z >> q) & 1), f);
        fputc('\n', f);
    }
    fclose(f);
    printf("%d toan tu sinh -> %d chuoi, (2n-1)*n = %d. Da ghi %s\n",
           int(n_gen), int(g.size()), (2 * n - 1) * n, path.c_str());
    return 0;
}

// ====================================================================
// Che do tao vector cho testbench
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
    if (ROWS != 4) { fprintf(stderr, "--gen chi dung cho mang 4x4\n"); return 1; }
    fin  = fopen("input_vectors.txt", "w");
    fout = fopen("golden_output.txt", "w");
    if (!fin || !fout) { fprintf(stderr, "Khong tao duoc file vector\n"); return 1; }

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

    std::vector<Word> all;                       // du 4^4 = 256 chuoi
    for (unsigned i = 0; i < 256; i++) { Word k = { i & 15, i >> 4 }; all.push_back(k); }

    Bloch t[ROWS];
    std::vector<int64_t> e;
    int count = 0;

    // Trang thai ngau nhien, du 256 chuoi
    random_state(t); e.assign(256, 0); emit(t, all, false, e); count++;

    // Cac trang thai o cuc: <Z>, <X>, <Y> = +1 roi -1
    for (int axis = 0; axis < 3; axis++)
        for (int sign = 1; sign >= -1; sign -= 2) {
            for (int q = 0; q < ROWS; q++) {
                t[q] = Bloch();
                (axis == 0 ? t[q].z : axis == 1 ? t[q].x : t[q].y) = sign * ONE;
            }
            e.assign(256, 0); emit(t, all, false, e); count++;
        }

    // K le, khong chia het cho 4, va hai bien cua mot bank
    const int ks[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 63, 64, 65, 253, 254, 255 };
    for (int K : ks) {
        random_state(t); e.assign(K, 0); emit(t, random_words(K), false, e); count++;
    }

    // N = 8 va N = 12: nhieu luot, luot sau dung ACCUM = 1
    for (int passes = 2; passes <= 3; passes++) {
        const int K = passes == 2 ? 256 : 37;
        e.assign(K, 0);
        for (int ps = 0; ps < passes; ps++) {
            random_state(t); emit(t, random_words(K), ps > 0, e); count++;
        }
    }

    fclose(fin); fclose(fout);
    printf("Da tao %d testcase: input_vectors.txt, golden_output.txt\n", count);
    printf("Mo hinh tung chu ky %s golden.\n", gen_ok ? "khop tung bit voi" : "KHONG khop");
    return gen_ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--gen")) return run_gen();
    if (argc == 3 && !strcmp(argv[1], "--dla")) return run_dla(atoi(argv[2]));
    if (argc == 3 && !strcmp(argv[2], "--step")) { g_step = true; return run_demo(argv[1]); }
    if (argc == 2) return run_demo(argv[1]);
    printf("Cach dung:\n"
           "  %s demo_4q.txt          in tat ca chu ky\n"
           "  %s demo_4q.txt --step   bam Enter de di tung chu ky\n"
           "  %s --dla 10             sinh (2n-1)*n chuoi Ising cho n qubit\n"
           "  %s --gen                tao vector cho testbench\n",
           argv[0], argv[0], argv[0], argv[0]);
    return 1;
}
