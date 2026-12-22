#!/usr/bin/env python3
"""Kiểm mask ngẫu nhiên (không phải DLA thật) cho N = 1..16, có cả hệ số -1 trên đường chéo.
Golden trong file tính bằng Python, độc lập với EIN.c. Chạy ARMSIL rồi RTL."""
import random, subprocess, sys
rng = random.Random(1)
bad = 0
for n in range(1, 17):
    for neg in ([0, 1] if n < 16 else [0]):
        b, full = rng.randrange(1 << n), (1 << n) - 1
        with open("dla/_rand.txt", "w") as f:
            f.write(f"# N {n}\n")
            for j in range(120):
                x = 0 if j % 2 else rng.choice([1, 1 << (n - 1), full, rng.randint(1, full)])
                z = rng.randrange(1 << n)
                s = rng.randrange(2) if (x or neg) else 0
                e = 0 if x else (-1) ** s
                f.write(f"{x:08X} {z:08X} {s} {e}\n")
        for bb in (b, 0):
            for cmd in ("./ARMSIL.sh", "./RTL_SIM.sh"):
                r = subprocess.run([cmd, "dla/_rand.txt", f"{bb:X}", "basis"], capture_output=True, text=True)
                ok = r.returncode == 0 and "PASS" in (r.stdout if "RTL" in cmd else r.stderr) and "FAIL" not in r.stdout + r.stderr
                if not ok:
                    bad += 1
                    print("FAIL", n, neg, bb, cmd, r.stdout[-300:], r.stderr[-300:])
print("random_test:", "FAIL" if bad else "ALL PASS")
sys.exit(bool(bad))
