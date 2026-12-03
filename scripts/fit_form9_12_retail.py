#!/usr/bin/env python3
"""9/12 (fn_800351F0) in the retail dispatcher argument order: fn_80026490
passes (r3, r4, r5 = form-9 record, r6, r7 = form-12 record); the handler
saves r30=r4/r28=r5 (reference: form 9) and r31=r6/r29=r7 (shape and pushed
owner: form 12). Compare a closed form with the Gekko interpreter on random
synthetic cases; optional reference-frame yaw (record +0x28 word of the
form-9 record). Synthetic observations, not retail evidence.
Usage: python -I scripts/fit_form9_12_retail.py DOL"""
import sys, math, random
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import probe_form9_shapes as S
S.DOL = Path(sys.argv[1]).read_bytes()


def foot(a, b, rho, y):
    f6 = y + b
    if a == 2 * b:
        return 0.5 * (f6 - rho - a)
    return (4 * a * b * b + 2 * a * b * f6 - rho * a * a) / (a * a - 4 * b * b)


def model(ref, pushed, A, a, b, yaw=0.0):
    s = [ref[i] - pushed[i] for i in range(3)]
    c, sn = math.cos(yaw), math.sin(yaw)
    sx, sz = c * s[0] + sn * s[2], -sn * s[0] + c * s[2]   # world -> frame (yaw about Y)
    rho = math.hypot(sx, sz)
    ux, uz = (sx / rho, sz / rho) if rho * rho > 0.01 else (1.0, 0.0)
    f30 = foot(a, b, rho, s[1])
    vx, vz = ux * (2 * f30 - rho), uz * (2 * f30 - rho)
    wx, wz = c * vx - sn * vz, sn * vx + c * vz            # frame -> world
    gate = rho <= A + a and -(A + b) <= s[1] <= A - b
    return (pushed[0] - wx, pushed[1], pushed[2] - wz), gate


random.seed(7)
for yaw_word in (0, 0x4000, 0x2000):
    yaw = yaw_word * 2 * math.pi / 65536
    n = bad = 0; worst = 0.0; gates = {}
    for _ in range(250):
        A = random.choice([0.8, 1.0, 2.0]); a = random.choice([0.5, 0.8, 1.0, 1.5, 2.0]); b = random.choice([0.5, 1.0, 1.5])
        ref = (round(random.uniform(-3, 3), 2), round(random.uniform(-1.5, 2.5), 2), round(random.uniform(-3, 3), 2))
        r = S.call(12, ref, d9=(A, 1.0, 0.5), dp=(a, b, 3.0), swapped=False, push9=1, pushp=0, ang9=(0, yaw_word, 0))
        hit = bool(r[2] or r[3])
        m, gate = model(ref, (0, 0, 0), A, a, b, yaw)
        gates[hit, gate] = gates.get((hit, gate), 0) + 1
        if not hit:
            continue
        err = sum(abs(r[1][i] - m[i]) for i in range(3))
        n += 1; worst = max(worst, err)
        if err > 0.01:
            bad += 1
            if bad <= 4:
                print("  MISS yaw=%#x A=%.1f a=%.1f b=%.1f ref=%s got=%s model=%s" % (yaw_word, A, a, b, ref, r[1], tuple(round(q, 3) for q in m)))
    print("yaw word %#06x: reacting %d, mismatches %d, worst %.4f, (hit,gate) %s" % (yaw_word, n, bad, worst, gates))
