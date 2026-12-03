#!/usr/bin/env python3
"""Harness and randomized fits for form-9 pair handlers 9/2, 9/3, 9/4, 9/6, 9/8
against the DOL's own code in the Gekko interpreter.
Usage: python -I scripts/fit_form9_pairs.py DOL [explore|fit] [FORM]
Synthetic inputs only; not retail parity."""
import hashlib, math, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_form9_pairs as P

_cpu = None
def cpu_for(dol):
    global _cpu
    if _cpu is None:
        _cpu = v.Cpu(dol); v.gen_sin_table(_cpu)
    return _cpu

def call(dol, form, d9, dp, pos9, prev9, posp=(0, 0, 0), angp=(0, 0, 0), flagsp=0,
         push9=0, pushp=1):
    """Partner at posp, form-9 at pos9 (world). Returns dict of new positions and flags."""
    c = cpu_for(dol)
    P.setup(c, form, tuple(pos9), tuple(posp), d9, dp, angp=angp, flagsp=flagsp,
            push9=push9, pushp=pushp, prev9=tuple(prev9))
    for k in range(0x90, 0x100):
        pass
    c.call(P.HANDLERS[form], [0, P.O9, P.A9, P.OP, P.AP], limit=600000)
    g = lambda o: [c.rf(o + 0x60 + 4 * j) for j in range(3)]
    return {"p9": g(P.O9), "pp": g(P.OP), "f9": c.r32(P.O9 + 8) >> 16, "fp": c.r32(P.OP + 8) >> 16,
            "dir": [c.rf(P.O9 + 0x54 + 4 * j) for j in range(3)]}

def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "explore"
    form = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    if mode == "explore":
        explore(dol, form)
    else:
        import importlib
        FITS[form](dol)

def explore(dol, form):
    d9, dp = (0.8, 1.0, 0.5), (2.0, 1.0, 3.0)
    print("scan +X at y=0, prev far +X")
    for x in (0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 2.7, 2.79, 2.81, 3.0):
        r = call(dol, form, d9, dp, (x, 0, 0), (9, 0, 0))
        print(" x=%.2f ->" % x, [round(t, 4) for t in r["p9"]], hex(r["f9"]), hex(r["fp"]), [round(t,3) for t in r["dir"]], [round(t,3) for t in r["pp"]])
    print("scan +Y at x=0.3, prev above")
    for y in (0.0, 0.5, 1.0, 1.5, 1.9, 2.0, 2.1):
        r = call(dol, form, d9, dp, (0.3, y, 0), (0.3, 9, 0))
        print(" y=%.2f ->" % y, [round(t, 4) for t in r["p9"]], hex(r["f9"]), hex(r["fp"]))
    for y in (0.0, -0.5, -1.0, -1.5, -1.9, -2.0):
        r = call(dol, form, d9, dp, (0.3, y, 0), (0.3, -9, 0))
        print(" y=%.2f prev below ->" % y, [round(t, 4) for t in r["p9"]], hex(r["f9"]), hex(r["fp"]))

# ---- exact models (upright partner, zero yaw; synthetic interpreter observations) ----
import math, random

def model2(d9, dp, pos):
    """9/2 fn_80037490: cylinder, rho<a9+ap and |y|<b9+bp reacts."""
    a9, b9, c9 = d9; ap, bp, _ = dp
    x, y, z = pos; rho = math.hypot(x, z); f26 = b9 + bp; R = a9 + ap
    if not (rho < R and abs(y) < f26):
        return pos
    if y * y < (f26 - 3.0) ** 2:                       # side push, 0.1 inward bias
        s = R - rho - 0.1
        if rho * rho < 0.01:
            return (x, y, z + 0.1 * s)
        return (x + x / rho * s, y, z + z / rho * s)
    if rho < c9 + ap:                                  # land on top/bottom face
        return (x, math.copysign(f26, y), z)
    return pos                                         # flags only

def model3(d9, dp, pos, prev):
    """9/3 fn_800361FC: cylinder, landing direction from the previous local y."""
    a9, b9, c9 = d9; ap, bp, _ = dp
    x, y, z = pos; rho = math.hypot(x, z); T = b9 + bp; R = a9 + ap
    if not (rho < R and abs(y) < T):
        return pos
    if rho < c9 + ap:
        return (x, (T - 0.05) if prev[1] > 0 else -(T - 0.05), z)
    s = R - rho
    return (x + x / rho * s, y, z + z / rho * s)

def model8(d9, dp, pos):
    """9/8 fn_8002C4C4: capsule. Cap tests run top first, then bottom."""
    a9, b9, c9 = d9; ap, bp, _ = dp
    x, y, z = pos; R = a9 + ap; rho2 = x * x + z * z
    if not rho2 < R * R:
        return pos
    if abs(y) <= bp:
        rho = math.sqrt(rho2)
        if rho == 0:
            return (math.nan,) * 3                     # 0/0 on the exact axis
        return (x * R / rho, y, z * R / rho)
    if rho2 + (y - bp) ** 2 < R * R: cy = bp
    elif rho2 + (y + bp) ** 2 < R * R: cy = -bp
    else: return pos
    dx, dy, dz = x, y - cy, z
    s = R / math.sqrt(dx * dx + dy * dy + dz * dz)
    return (dx * s, cy + dy * s, dz * s)

def _fit(dol, form, fn, seeds=(1, 2, 3), n=300, uses_prev=False):
    bad = tot = 0
    for seed in seeds:
        random.seed(seed)
        for _ in range(n):
            d9 = tuple(round(random.uniform(.3, 2), 2) for _ in range(3))
            dp = tuple(round(random.uniform(.5, 3), 2) for _ in range(3))
            pos = tuple(round(random.uniform(-4, 4), 2) for _ in range(3))
            prev = tuple(round(random.uniform(-4, 4), 2) for _ in range(3))
            r = call(dol, form, d9, dp, pos, prev)
            m = fn(d9, dp, pos, prev) if uses_prev else fn(d9, dp, pos)
            tot += 1
            nan_ok = all(math.isnan(a) == math.isnan(b) for a, b in zip(r["p9"], m))
            err = max((abs(a - b) for a, b in zip(r["p9"], m) if not math.isnan(a + b)), default=0)
            if err > 2e-3 or not nan_ok:
                bad += 1
                if bad < 5: print("  mismatch", d9, dp, pos, prev, r["p9"], m)
    print("form 9/%d: %d mismatches of %d random cases" % (form, bad, tot))

FITS = {2: lambda d: _fit(d, 2, model2),
        3: lambda d: _fit(d, 3, model3, uses_prev=True),
        8: lambda d: _fit(d, 8, model8)}
if __name__ == "__main__":
    main()
