#!/usr/bin/env python3
"""Xuất DLA của g-sim.py (sinh từ X_i X_{i+1} và Z_i) thành mặt nạ (x, z) cho CGLA.

  python3 export_dla.py 5 > dla/TFIM_N5.txt

Thứ tự phần tử đúng bằng thứ tự qp.lie_closure trong g-sim.py. Mỗi dòng: "x z s e0"
  bit n của x = 1 nếu qubit n có X hoặc Y; bit n của z = 1 nếu qubit n có Z hoặc Y
  s = 1 nếu phần tử mang hệ số -1 (vd. -Y0X1), 0 nếu hệ số +1
  e0 = <0|h_j|0> tính bằng đúng công thức trace của g-sim.py, để đối chiếu độc lập
"""
import sys
import pennylane as qp
from pennylane import X, Z, I

n = int(sys.argv[1])
gens = [X(i) @ X(i + 1) for i in range(n - 1)] + [Z(i) for i in range(n)]
dla = qp.lie_closure([g.pauli_rep for g in gens], pauli=True)

print(f"# N {n}")
print(f"# D {len(dla)}")
for h in dla:
    terms = [(w, c) for w, c in h.items() if abs(c) > 1e-12]
    if len(terms) != 1 or abs(abs(terms[0][1]) - 1) > 1e-12 or abs(complex(terms[0][1]).imag) > 1e-12:
        sys.exit(f"phần tử DLA không phải một Pauli word hệ số +-1: {h}")
    x = z = 0
    for q, p in terms[0][0].items():
        x |= (p in "XY") << q
        z |= (p in "ZY") << q
    rho = qp.prod(*(I(i) + Z(i) for i in h.wires)).pauli_rep
    e = (h @ rho).trace()
    print(f"{x:08X} {z:08X} {int(complex(terms[0][1]).real < 0)} {int(round(complex(e).real))}")
