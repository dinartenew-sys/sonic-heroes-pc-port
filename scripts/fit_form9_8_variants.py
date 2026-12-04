#!/usr/bin/env python3
"""Randomized fit of the partner-record word4 variants of pair handler 9/8 (fn_8002C4C4) against
the DOL's own code in the Gekko interpreter: word4 0x04000000 (push along Z) and 0x10000000
(push along Y). Upright, unyawed partner at the origin, as in fit_form9_pairs.py. Synthetic
interpreter observations, not retail parity.
Usage: python -I scripts/fit_form9_8_variants.py DOL"""
import hashlib, math, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import fit_form9_pairs as F

def model(flag, d9, dp, pos):
    """Returns (position, form9 flags, partner flags) or None when nothing reacts."""
    a9 = d9[0]; ap, bp = dp[0], dp[1]
    x, y, z = pos; R = a9 + ap; rho2 = x * x + z * z
    if not rho2 < R * R: return None
    if abs(y) <= bp: fp = 0x5; top = None
    elif rho2 + (y - bp) ** 2 < R * R: fp = 0x3; top = True
    elif rho2 + (y + bp) ** 2 < R * R: fp = 0x9; top = False
    else: return None
    if flag == 0x04000000:
        return ((x, y, math.copysign(math.sqrt(R * R - x * x), z) if z != 0 or True else 0.0), 0x11, fp)
    # 0x10000000: along Y; the offset is bp + sqrt(R^2 - rho) (rho, not rho^2)
    rho = math.sqrt(rho2)
    mag = bp + math.sqrt(R * R - rho)
    sgn = y if top is None else (1.0 if top else -1.0)
    return ((x, math.copysign(mag, sgn), z), 0x11, fp)

def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    for flag in (0x04000000, 0x10000000):
        bad = tot = 0
        for seed in (1, 2, 3):
            random.seed(seed)
            for _ in range(300):
                d9 = tuple(round(random.uniform(.3, 2), 2) for _ in range(3))
                dp = tuple(round(random.uniform(.5, 3), 2) for _ in range(3))
                pos = tuple(round(random.uniform(-4, 4), 2) for _ in range(3))
                prev = tuple(round(random.uniform(-4, 4), 2) for _ in range(3))
                r = F.call(dol, 8, d9, dp, pos, prev, flagsp=flag)
                m = model(flag, d9, dp, pos); tot += 1
                if m is None:
                    ok = all(abs(a - b) < 2e-3 for a, b in zip(r["p9"], pos)) and r["f9"] == 0 and r["fp"] == 0
                else:
                    ok = all(abs(a - b) < 2e-3 for a, b in zip(r["p9"], m[0])) and r["f9"] == m[1] and r["fp"] == m[2]
                if not ok:
                    bad += 1
                    if bad < 6: print("  mismatch", hex(flag), d9, dp, pos, [round(t, 3) for t in r["p9"]], hex(r["f9"]), hex(r["fp"]), m)
        print("9/8 word4 %#x: %d mismatches of %d random cases" % (flag, bad, tot))

if __name__ == "__main__": main()
