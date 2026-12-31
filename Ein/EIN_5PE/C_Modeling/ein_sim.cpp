// ====================================================================
// Mo phong tung chu ky mang 5 PE chay vong, toi da 10 qubit
//   mo q0 -> mux -> PE1 -> ... -> PE5 -> FIFO -> quay ve mux
//   vong 1: PE j lam qubit j ; vong 2: PE j lam qubit j+5
//
//   g++ -O2 -std=c++11 -o ein_sim ein_sim.cpp
//   ./ein_sim xxz 4 --step          bam Enter de di tung chu ky
//   ./ein_sim xxz 10                in het mot lan
//   ./ein_sim xxz 4 --state s.txt   s.txt: moi dong "theta phi" (do), qubit 0 truoc
//   ./ein_sim --gen                 tao vector cho testbench
//
// Mo hinh: xxz   XX va Z              xxyy  XX va YY
//          xxyyz XX, YY va Z          xxzx0 XX, Z va X o qubit 0
//          ring  XX vong kin va Z (2 luot)
//
// Moi thanh ghi trong struct PE ung voi mot thanh ghi trong EIN_PE.v
// ====================================================================
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#ifndef DATA_BITS
#define DATA_BITS 32            // bien dich voi -DDATA_BITS=16 de dung so 16 bit (Q2.14)
#endif
static const int NQ = 10, NPE = 5, DATA_W = DATA_BITS, FRAC_W = DATA_W - 2;
static const uint64_t MASK = (uint64_t(1) << DATA_W) - 1;
static const int64_t ONE = int64_t(1) << FRAC_W;

static int64_t to_fix(double v) { return llround(v * double(ONE)); }
static double  to_dbl(int64_t v) { return double(v) / double(ONE); }
static int64_t fix_mul(int64_t a, int64_t b) {
    return (a * b + (int64_t(1) << (FRAC_W - 1))) >> FRAC_W;
}

struct State { double z, x, y; };                    // <Z>, <X>, <Y> so thuc
struct Table { int64_t ox, oy, cx, cy, ps; };        // mo X,Y | dong X,Y | di qua
struct Result { int bank, q, i, y; int64_t v; };     // y = 0: dong bang X, 1: bang Y

static int read_addr(const Result &r) { return r.bank << 10 | r.q << 6 | r.i << 1 | r.y; }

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

// ====================================================================
// Bang nap vao PE
//   luot 0: mo = dong = X, Y ; di qua = Z            -> A Z..Z B
//   luot 1: (chi vong kin) nhan voi ZZ..Z toan chuoi -> Z..Z A I..I B Z..Z
// ====================================================================
static std::vector<Table> make_table(const std::vector<State> &s, int pass) {
    const int n = int(s.size());
    std::vector<double> pre(n + 1, 1.0), suf(n + 1, 1.0);
    if (pass) {
        for (int q = 0; q < n; q++)      pre[q + 1] = pre[q] * s[q].z;
        for (int q = n - 1; q >= 0; q--) suf[q] = suf[q + 1] * s[q].z;
    }
    std::vector<Table> t(n);
    for (int q = 0; q < n; q++) {
        t[q].ox = to_fix(s[q].x * pre[q]);     t[q].oy = to_fix(s[q].y * pre[q]);
        t[q].cx = to_fix(s[q].x * suf[q + 1]); t[q].cy = to_fix(s[q].y * suf[q + 1]);
        t[q].ps = pass ? ONE : to_fix(s[q].z);
    }
    return t;
}

// ---------------- ten chuoi Pauli, ky tu trai nhat la qubit n-1 -----
// Thu tu S vao PE: X0 Y0 (Z0 neu ext) X1 Y1 X2 Y2 ...
static void s_origin(int i, bool ext, int &p, char &a) {
    if (ext && i == 2) { p = 0; a = 'Z'; return; }
    if (ext && i > 2) i--;
    p = i / 2; a = i % 2 ? 'Y' : 'X';
}
static std::string s_name(int n, int q, int i, bool ext, int bank) {
    int p; char a; s_origin(i, ext, p, a);           // S da tinh toi truoc qubit q
    std::string s(n, '.');
    for (int k = 0; k < q; k++)
        s[n-1-k] = k < p ? (bank ? 'Z' : 'I') : k == p ? a : (bank ? 'I' : 'Z');
    return s;
}
static std::string e_name(int n, int q, int i, bool ext, int bank, int y) {
    std::string s = s_name(n, q, i, ext, bank);
    s[n-1-q] = y ? 'Y' : 'X';
    for (int k = q + 1; k < n; k++) s[n-1-k] = bank ? 'Z' : 'I';
    return s;
}

// ====================================================================
// Mo hinh 1: vong lap phan mem dung chung phan dau. Day la golden.
// ====================================================================
static std::vector<Result> golden_pass(const std::vector<Table> &t, bool ext, int bank) {
    const int n = int(t.size());
    std::vector<Result> out;
    std::vector<int> count(n, 0);
    for (int p = 0; p < n; p++)                      // qubit mo chuoi
        for (int a = 0; a < (ext && p == 0 ? 3 : 2); a++) {
            int64_t S = a == 0 ? t[p].ox : a == 1 ? t[p].oy : t[p].ps;
            for (int q = p + 1; q < n; q++) {        // qubit dong chuoi
                const int i = count[q]++;
                out.push_back(Result{ bank, q, i, 0, fix_mul(S, t[q].cx) });
                out.push_back(Result{ bank, q, i, 1, fix_mul(S, t[q].cy) });
                S = fix_mul(S, t[q].ps);             // di qua, dung lai cho q+1
            }
        }
    return out;
}

// ====================================================================
// Mo hinh 2: phan cung, cap nhat thanh ghi theo tung canh clock
// ====================================================================
struct Link { bool valid, last; int64_t s; int i; };   // i: nhan de in, RTL khong co
struct PE {
    int  role, open, cnt;                            // open: 0 khong, 1 X, 2 Y
    Link out;                                        // thanh ghi link sang phai
    bool r_valid, r_end; int r_q, r_addr; int64_t rx, ry;
};
struct Opener { int open; Link out; };               // open: 1 X, 2 Y, 3 Z
static int g_fifo_max = 0;

static std::string pad(std::string s, size_t w) {
    if (s.size() < w) s.append(w - s.size(), ' ');
    return s;
}
static std::string val(int64_t v) { char b[32]; snprintf(b, sizeof b, "%+.4f", to_dbl(v)); return b; }
static int own_index(int q, int k, bool ext) { return 2 * q + (ext && q ? 1 : 0) + k - 1; }

static void print_cycle(int t, const Opener &op, const std::vector<PE> &s, const std::vector<Link> &fifo,
                        const Link *in, bool from_fifo, const std::vector<Table> &tb, bool ext, int bank) {
    const int n = int(tb.size());
    const size_t w = size_t(n) + 10;
    const std::string bar = "  +-----+-----+" + std::string(w, '-') + "+" + std::string(w, '-') + "+"
                          + std::string(w, '-') + "+" + std::string(w + 4, '-') + "+\n";
    printf("\n---------------- Chu ky t = %d ----------------\n%s", t, bar.c_str());
    printf("  | PE  | vai |%s|%s|%s|%s|\n%s", pad(" S vao", w).c_str(), pad(" S x dong X", w).c_str(),
           pad(" S x dong Y", w).c_str(), pad(" gui sang phai", w + 4).c_str(), bar.c_str());
    std::string d;
    if (op.open)
        d = " " + s_name(n, 1, own_index(0, op.open, ext), ext, bank) + " "
          + val(op.open == 1 ? tb[0].ox : op.open == 2 ? tb[0].oy : tb[0].ps) + " mo";
    printf("  | mo  | q0  |%s|%s|%s|%s|\n", pad("", w).c_str(), pad("", w).c_str(),
           pad("", w).c_str(), pad(d, w + 4).c_str());
    for (int k = 0; k < NPE; k++) {
        const int q = k + 1 + NPE * s[k].role;
        std::string a, b, c, vai = q < n ? "q" + std::to_string(q) : "-";
        d.clear();
        if (in[k].valid) {
            a = " " + s_name(n, q, in[k].i, ext, bank) + val(in[k].s);
            b = " " + e_name(n, q, in[k].i, ext, bank, 0) + val(fix_mul(in[k].s, tb[q].cx));
            c = " " + e_name(n, q, in[k].i, ext, bank, 1) + val(fix_mul(in[k].s, tb[q].cy));
            if (q < n - 1) d = " " + s_name(n, q + 1, in[k].i, ext, bank) + " " + val(fix_mul(in[k].s, tb[q].ps));
        } else if (s[k].open) {
            d = " " + s_name(n, q + 1, own_index(q, s[k].open, ext), ext, bank) + " "
              + val(s[k].open == 1 ? tb[q].ox : tb[q].oy) + " mo";
        }
        // tach ten chuoi va gia tri bang mot dau cach
        for (std::string *p : { &a, &b, &c }) if (!p->empty()) p->insert(size_t(n) + 1, " ");
        printf("  | PE%d | %-3s |%s|%s|%s|%s|\n", k + 1, vai.c_str(), pad(a, w).c_str(), pad(b, w).c_str(),
               pad(c, w).c_str(), pad(d, w + 4).c_str());
    }
    printf("%s", bar.c_str());
    if (n > NPE + 1) {
        printf("  FIFO (%d) :", int(fifo.size()));
        for (const Link &l : fifo) printf(" %s", s_name(n, NPE + 1, l.i, ext, bank).c_str());
        printf(from_fifo ? "   -> PE1 lay o dau tien\n" : "\n");
    }
    for (int k = 0; k < NPE; k++)
        if (s[k].r_valid)
            printf("  Ghi bank %d, q%d[%d] : %s = %s , %s = %s\n", k + 1, s[k].r_q, s[k].r_addr,
                   e_name(n, s[k].r_q, s[k].r_addr, ext, bank, 0).c_str(), val(s[k].rx).c_str(),
                   e_name(n, s[k].r_q, s[k].r_addr, ext, bank, 1).c_str(), val(s[k].ry).c_str());
}

// Tra ve so chu ky tu START den READ
static int hardware_pass(const std::vector<Table> &tb, bool ext, int bank,
                         std::vector<Result> &out, bool trace) {
    const int n = int(tb.size());
    const int trip2 = std::max(7, 2 * n - 9 + (ext ? 1 : 0));   // chu ky vong 2 vao PE1
    Opener op = Opener(); op.open = 1;               // t = 0: chu ky ngay sau START
    std::vector<PE> s(NPE, PE());
    std::vector<Link> fifo;
    for (int t = 0;; t++) {
        // ---- mach to hop: ngo vao cua tung PE ----
        const bool rd = !fifo.empty() && t >= trip2;
        Link in[NPE];
        in[0] = rd ? fifo[0] : op.out;
        for (int k = 1; k < NPE; k++) in[k] = s[k-1].out;
        g_fifo_max = std::max(g_fifo_max, int(fifo.size()));
        if (trace) { print_cycle(t, op, s, fifo, in, rd, tb, ext, bank); wait_step(); }

        // ---- gia tri moi cua thanh ghi, tinh tu gia tri cu ----
        Opener op_n = op; op_n.out = Link();
        if (op.open) {
            const int k = op.open;
            op_n.out.valid = true;
            op_n.out.last = k == 3 || (k == 2 && !ext);
            op_n.out.s = k == 1 ? tb[0].ox : k == 2 ? tb[0].oy : tb[0].ps;
            op_n.out.i = own_index(0, k, ext);
            op_n.open = k == 1 ? 2 : (k == 2 && ext) ? 3 : 0;
        }
        std::vector<PE> x = s;
        for (int k = 0; k < NPE; k++) {
            const int q = k + 1 + NPE * s[k].role;
            const bool end = q == n - 1;
            const Link &l = in[k];
            x[k].out = Link();
            x[k].r_valid = l.valid; x[k].r_end = l.valid && l.last && end;
            if (l.valid) {
                if (q >= n || s[k].open || (k == 0 && rd && op.out.valid)) {
                    fprintf(stderr, "LOI LICH: PE%d, t = %d\n", k + 1, t); exit(2);
                }
                x[k].cnt = s[k].cnt + 1;
                if (!end) { x[k].out = l; x[k].out.last = false; x[k].out.s = fix_mul(l.s, tb[q].ps); }
                if (l.last && !end) x[k].open = 1;
                x[k].r_q = q; x[k].r_addr = s[k].cnt;
                x[k].rx = fix_mul(l.s, tb[q].cx); x[k].ry = fix_mul(l.s, tb[q].cy);
            } else if (s[k].open) {
                const bool y = s[k].open == 2;
                x[k].out.valid = true; x[k].out.last = y;
                x[k].out.s = y ? tb[q].oy : tb[q].ox; x[k].out.i = own_index(q, s[k].open, ext);
                x[k].open = y ? 0 : 2;
                if (y) { x[k].role = 1; x[k].cnt = 0; }      // doi vai: q -> q+5
            }
            if (s[k].r_valid) {
                out.push_back(Result{ bank, s[k].r_q, s[k].r_addr, 0, s[k].rx });
                out.push_back(Result{ bank, s[k].r_q, s[k].r_addr, 1, s[k].ry });
            }
        }
        if (rd) fifo.erase(fifo.begin());
        if (s[NPE-1].out.valid) fifo.push_back(s[NPE-1].out);
        for (int k = 0; k < NPE; k++) if (s[k].r_end) return t + 2;
        op = op_n; s = x;
    }
}

static bool same(const std::vector<Result> &a, const std::vector<Result> &b) {
    std::map<int, int64_t> m;
    for (const Result &r : a) m[read_addr(r)] = r.v;
    if (a.size() != b.size() || m.size() != a.size()) return false;
    for (const Result &r : b) {
        std::map<int, int64_t>::iterator it = m.find(read_addr(r));
        if (it == m.end() || it->second != r.v) return false;
    }
    return true;
}

// ====================================================================
// DLA: lap giao hoan tu tu bo toan tu sinh
// ====================================================================
static std::vector<std::string> dla(const std::string &model, int n) {
    std::vector<std::string> g;
    const std::string id(n, 'I');
    auto two = [&](int i, char c) { std::string s = id; s[n-1-i] = c; s[n-1-(i+1)%n] = c; return s; };
    auto one = [&](int i, char c) { std::string s = id; s[n-1-i] = c; return s; };
    for (int i = 0; i + (model == "ring" ? 0 : 1) < n; i++) g.push_back(two(i, 'X'));
    if (model == "xxyy" || model == "xxyyz") for (int i = 0; i + 1 < n; i++) g.push_back(two(i, 'Y'));
    if (model != "xxyy") for (int i = 0; i < n; i++) g.push_back(one(i, 'Z'));
    if (model == "xxzx0") g.push_back(one(0, 'X'));

    const std::string L = "IXZY";                    // ma bit: x = 1, z = 2, nhan = XOR
    std::set<std::string> seen;
    std::vector<std::string> all;
    for (const std::string &s : g) if (seen.insert(s).second) all.push_back(s);
    const size_t ng = all.size();
    for (size_t a = 0; a < all.size(); a++)
        for (size_t b = 0; b < ng; b++) {
            std::string c(n, 'I'); bool anti = false;
            for (int k = 0; k < n; k++) {
                size_t u = L.find(all[a][k]), v = L.find(all[b][k]);
                if (u && v && u != v) anti = !anti;
                c[k] = L[u ^ v];
            }
            if (anti && seen.insert(c).second) all.push_back(c);
        }
    return all;
}

// ====================================================================
// Che do demo
// ====================================================================
static int run_demo(const std::string &model, int n, const char *state_file) {
    std::vector<State> st(n);
    const double PI = acos(-1.0);
    std::ifstream f;
    if (state_file) {
        f.open(state_file);
        if (!f) { fprintf(stderr, "Khong mo duoc %s\n", state_file); return 1; }
    }
    printf("==================== 1. INPUT ====================\n");
    printf("Mo hinh %s, n = %d qubit, so Q%d.%d\n\n", model.c_str(), n, DATA_W - FRAC_W, FRAC_W);
    printf("  q   theta     phi      <Z>      <X>      <Y>\n");
    for (int q = 0; q < n; q++) {
        double th = 20 + 5 * q, ph = 30 + 15 * q;    // trang thai mau
        if (state_file && !(f >> th >> ph)) { fprintf(stderr, "Thieu theta phi cua qubit %d\n", q); return 1; }
        st[q].z = cos(th * PI / 180);
        st[q].x = sin(th * PI / 180) * cos(ph * PI / 180);
        st[q].y = sin(th * PI / 180) * sin(ph * PI / 180);
        printf("  %-2d %6.1f  %6.1f  %+.4f  %+.4f  %+.4f\n", q, th, ph, st[q].z, st[q].x, st[q].y);
    }

    const bool ext = model == "xxzx0";
    const int passes = model == "ring" ? 2 : 1;
    const std::vector<std::string> need = dla(model, n);

    printf("\n==================== 2. LOOP =====================\n");
    printf("Phan mem (dung chung phan dau cua chuoi):\n");
    printf("  for p = 0..%d                 // qubit mo chuoi\n", n - 1);
    printf("    for A in %s\n", ext ? "X, Y (va Z neu p = 0)" : "X, Y");
    printf("      S = mo[p][A]\n");
    printf("      for q = p+1..%d           // qubit dong chuoi\n", n - 1);
    printf("        e[A_p .. X_q] = S * dong_X[q]\n");
    printf("        e[A_p .. Y_q] = S * dong_Y[q]\n");
    printf("        S = S * di_qua[q]      // dung lai cho q+1\n\n");
    printf("Phan cung: 5 PE, moi PE ba phep nhan song song.\n");
    printf("  Vong 1: PE j lam qubit j   (S thu i vao PE j o chu ky t = j + i)\n");
    if (n > NPE + 1)
        printf("  Vong 2: PE j lam qubit j+5 (S thu i vao PE j o chu ky t = %d + j + i)\n",
               std::max(7, 2 * n - 9 + (model == "xxzx0" ? 1 : 0)) - 1);
    else
        printf("  n <= 6 nen chi can vong 1, khong dung FIFO.\n");
    printf("  S ghi la '..ZX': dau cham la qubit chua tinh, trai nhat la qubit %d.\n", n - 1);

    std::map<std::string, int64_t> e;
    bool ok = true; int cycles = 0;
    printf("\n============ 3. DU LIEU TRONG MANG 5 PE ============\n");
    for (int ps = 0; ps < passes; ps++) {
        std::vector<Table> tb = make_table(st, ps);
        if (passes > 1) printf("\n################ Luot %d ################\n", ps);
        printf("\n  Bang trong PE :   mo X     mo Y   dong X   dong Y  di qua\n");
        for (int q = 0; q < n; q++)
            printf("    q%-2d          %s  %s  %s  %s  %s\n", q, val(tb[q].ox).c_str(), val(tb[q].oy).c_str(),
                   val(tb[q].cx).c_str(), val(tb[q].cy).c_str(), val(tb[q].ps).c_str());
        std::vector<Result> hw;
        cycles += hardware_pass(tb, ext, ps, hw, true);
        ok = ok && same(golden_pass(tb, ext, ps), hw);
        for (const Result &r : hw) e[e_name(n, r.q, r.i, ext, ps, r.y)] = r.v;

        // Chuoi khong qua bo nhan: lay thang tu bang (luot 1: host tinh san)
        for (int q = 0; q < n; q++) {
            std::string s(n, ps ? 'Z' : 'I');
            s[n-1-q] = ps ? 'I' : 'Z';
            double v = st[q].z;
            if (ps) { v = 1; for (int k = 0; k < n; k++) if (k != q) v *= st[k].z; }
            e[s] = to_fix(v);
        }
        if (ext) {
            std::string s(n, 'I');
            s[n-1] = 'X'; e[s] = tb[0].ox;
            s[n-1] = 'Y'; e[s] = tb[0].oy;
        }
    }

    printf("\n==================== 4. KET QUA ===================\n");
    printf("  j    chuoi%*s  mang 5PE   so thuc     sai so\n", n > 5 ? n - 5 : 0, "");
    double worst = 0; int missing = 0;
    for (size_t j = 0; j < need.size(); j++) {
        double d = 1.0;
        for (int q = 0; q < n; q++) {
            const char c = need[j][n-1-q];
            d *= c == 'I' ? 1.0 : c == 'Z' ? st[q].z : c == 'X' ? st[q].x : st[q].y;
        }
        if (!e.count(need[j])) { missing++; printf("  %-4d %-5s  THIEU\n", int(j), need[j].c_str()); continue; }
        const double err = fabs(to_dbl(e[need[j]]) - d);
        if (err > worst) worst = err;
        printf("  %-4d %-5s  %+.5f   %+.6f   %.1e\n", int(j), need[j].c_str(), to_dbl(e[need[j]]), d, err);
    }
    printf("\nDLA co %d chuoi, mang 5 PE tinh duoc %d", int(need.size()), int(need.size()) - missing);
    if (e.size() > need.size()) printf(" (va %d chuoi thua, bo qua)", int(e.size() - need.size()));
    printf(".\nMang 5 PE %s vong lap phan mem, sai so lon nhat %.1e.\n", ok ? "khop tung bit voi" : "KHONG khop", worst);
    printf("Tu START den READ: %d chu ky. FIFO dung nhieu nhat %d o.\n", cycles, g_fifo_max);
    return ok && !missing ? 0 : 1;
}

// ====================================================================
// Che do tao vector cho testbench
// ====================================================================
static int run_gen() {
    FILE *fi = fopen("input_vectors.txt", "w"), *fo = fopen("golden_output.txt", "w");
    if (!fi || !fo) { fprintf(stderr, "Khong tao duoc file vector\n"); return 1; }
    std::mt19937 rng(2026);
    const double PI = acos(-1.0);
    auto rnd = [&](double hi) { return hi * (rng() / 4294967296.0); };
    auto random_state = [&](int n) {
        std::vector<State> s(n);
        for (State &q : s) {
            double a = rnd(PI), b = rnd(2 * PI);
            q.z = cos(a); q.x = sin(a) * cos(b); q.y = sin(a) * sin(b);
        }
        return s;
    };
    bool ok = true; int count = 0;
    std::vector<Result> bank0;                       // bank 0 phai con nguyen sau luot 1

    auto emit = [&](const std::vector<Table> &t, bool ext, int bank, bool keep) {
        std::vector<Result> g = golden_pass(t, ext, bank), h;
        const int cyc = hardware_pass(t, ext, bank, h, false);
        ok = ok && same(g, h);
        if (!bank) bank0 = g;
        const int n = int(t.size());
        fprintf(fi, "%X %X %X\n", unsigned(n), ext ? 1u : 0u, unsigned(bank));
        for (const Table &r : t)
            fprintf(fi, "%08X %08X %08X %08X %08X\n", unsigned(r.ox & MASK), unsigned(r.oy & MASK),
                    unsigned(r.cx & MASK), unsigned(r.cy & MASK), unsigned(r.ps & MASK));
        if (keep) g.insert(g.end(), bank0.begin(), bank0.end());
        fprintf(fo, "%X %X\n", unsigned(g.size() + 5 * n), unsigned(cyc));
        for (const Result &r : g) fprintf(fo, "%03X %08X\n", unsigned(read_addr(r)), unsigned(uint32_t(r.v)));
        for (int q = 0; q < n; q++) {                // doc lai bang T
            const int64_t v[5] = { t[q].ox, t[q].oy, t[q].cx, t[q].cy, t[q].ps };
            for (int k = 0; k < 5; k++)
                fprintf(fo, "%03X %08X\n", unsigned(0x800 + 8 * q + k), unsigned(uint32_t(v[k])));
        }
        count++;
    };

    for (int n = 2; n <= NQ; n++) emit(make_table(random_state(n), 0), false, 0, false);
    for (int n = NQ; n >= 2; n--) emit(make_table(random_state(n), 0), true, 0, false);
    for (int n = 2; n <= NQ; n++) {                  // vong kin: 2 luot
        std::vector<State> s = random_state(n);
        emit(make_table(s, 0), false, 0, false);
        emit(make_table(s, 1), false, 1, true);
    }
    for (int sign = 1; sign >= -1; sign -= 2) {      // cac gia tri bien +1, -1
        State a = { double(sign), 0, 0 }, b = { 0, double(sign), 0 }, c = { 0, 0, double(sign) };
        emit(make_table(std::vector<State>(NQ, a), 0), true, 0, false);
        emit(make_table(std::vector<State>(NQ, b), 0), true, 0, false);
        emit(make_table(std::vector<State>(NQ, c), 0), true, 0, false);
        Table all = { sign * ONE, sign * ONE, sign * ONE, sign * ONE, sign * ONE };
        emit(std::vector<Table>(NQ, all), true, 0, false);
    }
    fclose(fi); fclose(fo);
    printf("Da tao %d testcase: input_vectors.txt, golden_output.txt\n", count);
    printf("Mo hinh tung chu ky %s golden.\n", ok ? "khop tung bit voi" : "KHONG khop");
    return ok ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--gen")) return run_gen();
    const std::set<std::string> models = { "xxz", "xxyy", "xxyyz", "xxzx0", "ring" };
    if (argc >= 3 && models.count(argv[1])) {
        const int n = atoi(argv[2]);
        const char *state = nullptr; bool bad = false;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--step")) g_step = true;
            else if (!strcmp(argv[i], "--state") && i + 1 < argc) state = argv[++i];
            else bad = true;
        }
        const int lo = !strcmp(argv[1], "ring") ? 3 : 2;
        if (n < lo || n > NQ) { fprintf(stderr, "n phai tu %d den %d\n", lo, NQ); return 1; }
        if (!bad) return run_demo(argv[1], n, state);
    }
    printf("Cach dung:\n"
           "  %s MO_HINH N [--step] [--state file]\n"
           "      MO_HINH: xxz, xxyy, xxyyz, xxzx0, ring   N: 2..%d\n"
           "  %s --gen     tao vector cho testbench\n", argv[0], NQ, argv[0]);
    return 1;
}
