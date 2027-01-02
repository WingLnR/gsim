"""
Tính e_in bằng Python cho cùng 1000 trạng thái đầu vào với SW/test_1000.c
và đo thời gian trung bình.

    pip install pennylane
    python test_1000.py                 1000 test, n = 10
    python test_1000.py 1000 8          1000 test, n = 8
    python test_1000.py 1000 10 golden_1000.txt    so thêm với golden của phần cứng

DLA và cách 1 lấy từ file gốc (lie_closure, rho_in, trace). File gốc chỉ có
|0...0>, tức test 0 ở đây; các trạng thái khác thay (I + Z) của mỗi qubit bằng
(I + x X + y Y + z Z).
"""
import math
import sys
import time

import numpy as np
import pennylane as qp
from pennylane import I, X, Y, Z

TOTAL = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
n = int(sys.argv[2]) if len(sys.argv) > 2 else 10
GOLDEN = sys.argv[3] if len(sys.argv) > 3 else None
SLOW_PER_GROUP = 10          # cách 1 rất chậm nên chỉ đo vài test mỗi nhóm
EIN_NQ = 64                  # như -DEIN_NQ khi biên dịch test_1000.c
Q_BITS = max(4, (EIN_NQ - 1).bit_length())
GROUPS = ["BASIS", "AXIS", "SPECIAL", "RANDOM"]

# ---------------------------------------------------------------- đầu vào
# Bộ sinh số giống hệt test_1000.c (xorshift32, hạt giống 2026)
_state = 2026


def rng():
    global _state
    _state ^= (_state << 13) & 0xFFFFFFFF
    _state ^= _state >> 17
    _state ^= (_state << 5) & 0xFFFFFFFF
    return _state


AXIS = [(0, 0), (180, 0), (90, 0), (90, 180), (90, 90), (90, 270)]


def make_test(index):
    part = index / TOTAL
    group = 0 if part < 0.2 else 1 if part < 0.4 else 2 if part < 0.6 else 3
    T = np.ones((n, 4))                       # cột: I, X, Y, Z
    for q in range(n):
        if group == 0:
            th, ph = (180.0 if (index >> q) & 1 else 0.0), 0.0
        elif group == 1:
            th, ph = AXIS[rng() % 6]
        elif group == 2:
            th = 15.0 * (rng() % 13)
            ph = 15.0 * (rng() % 24)
        else:
            th = 180.0 * (rng() / 4294967296.0)
            ph = 360.0 * (rng() / 4294967296.0)
        th, ph = math.radians(th), math.radians(ph)
        T[q, 1:] = math.sin(th) * math.cos(ph), math.sin(th) * math.sin(ph), math.cos(th)
    T[np.abs(T) < 1e-15] = 0.0                # sin(pi) = 1.2e-16 -> 0
    return group, T


# ---------------------------------------------------------------- DLA, như file gốc
generators = [X(i) @ X(i + 1) for i in range(n - 1)]
generators += [Z(i) for i in range(n)]
generators = [op.pauli_rep for op in generators]
dla = qp.lie_closure(generators, pauli=True)
dim_g = len(dla)

# Mỗi phần tử DLA là một chuỗi Pauli: đổi sang mã 0..3 cho từng qubit
coef = np.empty(dim_g)
codes = np.zeros((dim_g, n), dtype=np.intp)
for j, h in enumerate(dla):
    (word, c), = h.items()
    coef[j] = np.real(c)
    for wire, p in word.items():
        codes[j, wire] = "IXYZ".index(p)
rows = np.arange(n)
strings = [[(q, codes[j, q]) for q in range(n) if codes[j, q]] for j in range(dim_g)]


# ---------------------------------------------------------------- 3 cách tính e_in
def ein_pennylane(T):
    """Cách 1: đúng như file gốc, (h_i @ rho_in).trace()"""
    e_in = np.zeros(dim_g, dtype=float)
    for i, h_i in enumerate(dla):
        factors = []
        for q in h_i.wires:
            f = I(q)
            for value, P in zip(T[q, 1:], (X, Y, Z)):
                if value != 0.0:
                    f = f + float(value) * P(q)
            factors.append(f)
        rho_in = qp.prod(*factors)
        rho_in = rho_in.pauli_rep
        e_in[i] = np.real((h_i @ rho_in).trace())
    return e_in


def ein_loop(T):
    """Cách 2: vòng lặp Python, nhân các số của từng chuỗi"""
    t = T.tolist()
    out = [0.0] * dim_g
    for j, s in enumerate(strings):
        v = coef[j]
        for q, p in s:
            v *= t[q][p]
        out[j] = v
    return np.array(out)


def ein_numpy(T):
    """Cách 3: NumPy, tính 190 chuỗi cùng lúc"""
    return coef * T[rows, codes].prod(axis=1)


def timed(f, T):
    t0 = time.perf_counter_ns()
    e = f(T)
    return e, time.perf_counter_ns() - t0


# ---------------------------------------------------------------- golden phần cứng
def read_golden(path):
    """Đổi golden_1000.txt về thứ tự của dla; Z đơn không nằm trong file"""
    tok = open(path).read().split()
    pos, out = 0, []
    while pos < len(tok):
        m = int(tok[pos], 16)
        out.append({int(tok[pos + 2 + 2 * k], 16): int(tok[pos + 3 + 2 * k], 16) for k in range(m)})
        pos += 2 + 2 * m
    return out


def hw_address(j):
    s = strings[j]
    if len(s) == 1:
        return None
    (p, a), (q, b) = s[0], s[-1]
    return q << (Q_BITS + 2) | (2 * p + (a == 2)) << 1 | int(b == 2)


# ---------------------------------------------------------------- chạy
tests = [make_test(k) for k in range(TOTAL)]
golden = read_golden(GOLDEN) if GOLDEN else None
address = [hw_address(j) for j in range(dim_g)]

ein_numpy(tests[0][1]); ein_loop(tests[0][1])            # chạy nóng, không tính giờ
total = [0] * 4
passed = [0] * 4
t_loop = [0] * 4
t_np = [0] * 4
slow = {g: [] for g in range(4)}
max_err = 0.0

for k, (g, T) in enumerate(tests):
    e_np, dt_np = timed(ein_numpy, T)
    e_lp, dt_lp = timed(ein_loop, T)
    t_np[g] += dt_np
    t_loop[g] += dt_lp
    total[g] += 1
    ok = np.max(np.abs(e_np - e_lp)) < 1e-12

    # Cách 1: với góc bất kỳ, rho_in có tới 4^10 số hạng nên chỉ đo BASIS và AXIS
    if g < 2 and len(slow[g]) < SLOW_PER_GROUP:
        e_pl, dt = timed(ein_pennylane, T)
        slow[g].append(dt)
        ok = ok and np.max(np.abs(e_pl - e_np)) < 1e-12

    if golden:
        for j, a in enumerate(address):
            if a is not None:
                v = golden[k][a]
                v = (v - (1 << 32) if v >> 31 else v) / 2.0**30
                max_err = max(max_err, abs(v * coef[j] - e_np[j]))
        ok = ok and max_err < 1e-7
    passed[g] += ok

batch = np.stack([T for _, T in tests])
t0 = time.perf_counter_ns()
e_all = coef * batch[:, rows, codes].prod(axis=2)
t_batch = time.perf_counter_ns() - t0

print("======================================")
print(f"N = {n} qubit, {dim_g} chuoi DLA")
for g, name in enumerate(GROUPS):
    print(f"{name:<8} PASS          = {passed[g]} / {total[g]}")
print("======================================")
print(f"TOTAL TESTS            = {sum(total)}")
print(f"TOTAL PASS             = {sum(passed)}")
print(f"TOTAL FAIL             = {sum(total) - sum(passed)}")
if golden:
    print(f"SAI LECH VOI GOLDEN HW = {max_err:.1e}")
print("======================================")
print("AVG E_IN TIME / TEST")
many = [x for g in slow for x in slow[g]]
if many:
    print(f"1. PennyLane (file goc) = {sum(many) / len(many):.2f} ns/test   (do {len(many)} test)")
print(f"2. Vong lap Python     = {sum(t_loop) / TOTAL:.2f} ns/test")
print(f"3. NumPy, tung test    = {sum(t_np) / TOTAL:.2f} ns/test")
print(f"4. NumPy, ca {TOTAL} test = {t_batch / TOTAL:.2f} ns/test")
print("======================================")
