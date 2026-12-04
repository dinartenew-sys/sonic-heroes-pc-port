#!/usr/bin/env python3
"""Compare a closed-form model of pair handler 9/12 (fn_800351F0) with the
Gekko interpreter on synthetic inputs (owners swapped, upright, previous
position = current). Model, in the frame of the reference record (partner):
  rho = hypot(x, z), y = local height of the pushed owner,
  segment from (rho=0, y=+b) to (rho=a, y=-b), (a,b) = pushed record dims 1/2,
  f6 = y + b; f30 = foot parameter = (4ab^2 + 2ab*f6 - rho*a^2)/(a^2 - 4b^2),
  or 0.5*(f6 - rho - a) when a == 2b; push distance = rho - 2*f30 along the
  unit horizontal vector (toward the axis; +X when rho <= 0.1, the previous-position
  fallback being zero here).
Usage: python -I scripts/fit_form9_12.py DOL"""
import sys, math, random
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import probe_form9_shapes as S
S.DOL = Path(sys.argv[1]).read_bytes()


def model(pos, a, b):
    x, y, z = pos[0], -pos[1], pos[2]  # local frame: y is negated, z unused here
    rho = math.hypot(x, z)
    f6 = y + b
    f30 = 0.5 * (f6 - rho - a) if a == 2 * b else (4 * a * b * b + 2 * a * b * f6 - rho * a * a) / (a * a - 4 * b * b)
    ux, uz = (-x / rho, -z / rho) if rho * rho > 0.01 else (1.0, 0.0)
    d = rho - 2 * f30
    return (pos[0] + ux * d, pos[1], pos[2] + uz * d), f30


random.seed(5)
worst, n, miss = 0.0, 0, 0
gate_n = {}
for _ in range(400):
    a, b = random.choice([0.3, 0.5, 0.8, 1.0, 1.5, 2.0, 2.6]), random.choice([0.5, 0.8, 1.0, 1.5, 2.0])
    pos = (round(random.uniform(-2.5, 2.5), 2), round(random.uniform(-1.5, 2.5), 2), 0.0)
    r = S.call(12, pos, d9=(a, b, 0.5), dp=(2.0, 1.0, 3.0), swapped=True)
    hit = bool(r[2] or r[3])
    ya, rho = -pos[1], abs(pos[0])
    gate = rho <= 2.0 + a and -(2.0 + b) <= ya <= 2.0 - b  # record 28 (partner) a = 2.0
    gate_n[hit, gate] = gate_n.get((hit, gate), 0) + 1
    if not hit:
        continue
    m, f30 = model(pos, a, b)
    err = abs(r[0][0] - m[0]) + abs(r[0][1] - m[1]) + abs(r[0][2] - m[2])
    n += 1
    if err > 0.01:
        miss += 1
        if miss <= 12:
            print("MISS a=%.1f b=%.1f pos=%s got=%s model=%s f30=%.3f" % (a, b, pos, r[0], tuple(round(q, 3) for q in m), f30))
    worst = max(worst, err)
print("reacting cases %d, model mismatches %d, worst abs error %.4f" % (n, miss, worst))
print("reaction vs gate (hit, gate): %s" % gate_n)
