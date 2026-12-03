#!/usr/bin/env python3
"""Emit deterministic synthetic expectations for the form-9 pair responses.

Uses the pure Python models in scripts/fit_form9_pairs.py (fitted against the
reference DOL in a Gekko interpreter). No DOL is read here. The output is a
synthetic expectation file, not retail parity. Cases within 1.5e-3 of a decision
boundary are dropped because float32 and float64 can legitimately disagree there.
Usage: python -I scripts/emit_form9_expectations.py OUT.txt"""
import math, random, sys, types
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
try:
    import fit_form9_pairs as F
except Exception:  # the module needs the interpreter helpers only for DOL runs
    raise

def result4(d9, dp, p, pv):
    """Landing, then swept side push, as a (position, flags) pair."""
    k, yn = F.model4_land(d9, dp, p, pv)
    if k == 'top': return ((p[0], yn, p[2]), 0x19)
    if k == 'bot': return ((p[0], yn, p[2]), 0x13)
    m = F.model4_swept(d9, dp, p, pv)
    if m is None: return (p, 0)
    ap, cp = dp[0], dp[2]; a9, b9 = d9[0], d9[1]
    Hx, Hz = ap + a9, cp + a9
    s = 1 if m[1] == '+' else -1
    if m[0] == 'x': return ((s * (Hx - 0.001), p[1] - b9, p[2]), 0x15)
    return ((p[0] - b9, p[1] - b9, s * (Hz - 0.001)), 0x15)

def result6(d9, dp, p, pv):
    m = F.model6(d9, dp, p, pv)
    return (p, 0) if m is None else (m[0], m[1])

MODELS = {
    2: lambda d9, dp, p, pv: (F.model2(d9, dp, p), -1),
    3: lambda d9, dp, p, pv: (F.model3(d9, dp, p, pv), -1),
    8: lambda d9, dp, p, pv: (F.model8(d9, dp, p), -1),
    4: result4,
    6: result6,
}

def stable(form, d9, dp, p, pv, nominal):
    """True when +-1.5e-3 jitter of the position or previous position cannot change the result."""
    pos0, fl0 = nominal
    for which in (0, 1):
        for ax in range(3):
            for sg in (-1.5e-3, 1.5e-3):
                q, qv = list(p), list(pv)
                (q if which == 0 else qv)[ax] += sg
                try:
                    pos1, fl1 = MODELS[form](d9, dp, tuple(q), tuple(qv))
                except ZeroDivisionError:
                    return False
                if fl1 != fl0: return False
                for a, b in zip(pos0, pos1):
                    if math.isnan(a) != math.isnan(b): return False
                    if not math.isnan(a) and abs(a - b) > 0.05: return False
    return True

def main():
    out = []
    for form in (2, 3, 4, 6, 8):
        rnd = random.Random(1000 + form)
        u = lambda a, b: round(rnd.uniform(a, b), 2)
        kept = 0
        for i in range(4000):
            if form in (4, 6):
                d9 = (u(.3, 1.2), u(.3, 1.2), u(.3, 1.2)); dp = (u(1.2, 3), u(1.3, 3), u(1.2, 3))
            else:
                d9 = (u(.3, 2), u(.3, 2), u(.3, 2)); dp = (u(.5, 3), u(.5, 3), u(.5, 3))
            ap, bp, cp = dp; a9, b9, c9 = d9
            if form == 6:
                rr = lambda: (u(-ap - 2, ap + 2 * b9 + 2), u(-bp - a9 - 2, bp + a9 + 2), u(-cp - a9 - 2, cp + a9 + 2))
                p, pv = rr(), rr()
            else:
                p = (u(-4, 4), u(-4, 4), u(-4, 4)); pv = (u(-4, 4), u(-4, 4), u(-4, 4))
                if form == 4 and i % 2: pv = tuple(round(c + rnd.uniform(-.3, .3), 2) for c in p)
            if form == 8 and p[0] == 0 and p[2] == 0: continue
            try: nominal = MODELS[form](d9, dp, p, pv)
            except ZeroDivisionError: continue
            if not stable(form, d9, dp, p, pv, nominal): continue
            f = lambda t: " ".join("%.4f" % c for c in t)
            r = " ".join("nan" if math.isnan(c) else "%.6f" % c for c in nominal[0])
            out.append("%d %s %s %s %s -> %s %d" % (form, f(d9), f(dp), f(p), f(pv), r, nominal[1]))
            kept += 1
            if kept >= 250: break
    Path(sys.argv[1]).write_text("# synthetic expectations from scripts/fit_form9_pairs.py models; not retail parity\n"
                                 "# form d9(3) dp(3) pos(3) prev(3) -> x y z flags(-1 = not compared)\n" + "\n".join(out) + "\n", newline="\n")
    print(len(out), "cases")

main()
