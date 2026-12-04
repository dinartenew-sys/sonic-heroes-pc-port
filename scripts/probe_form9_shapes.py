#!/usr/bin/env python3
"""Measure the form-9 pair handlers 9/13 (fn_80032510), 9/5 (fn_800342CC) and
9/12 (fn_800351F0) in the Gekko interpreter on synthetic owners and records.

Usage: python -I scripts/probe_form9_shapes.py DOL [13|5|12 ...]
One interpreter instance is reused (handlers only write owner/record memory
that setup() rewrites). Source observations on synthetic inputs only; not
retail runtime evidence. Hooks: libm ceil/tan and sqrt replaced by exact math
(see probe_form9_pairs.install_hooks).
"""
import hashlib, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_form9_pairs as P

D9, DP = (0.8, 1.0, 0.5), (2.0, 1.0, 3.0)
CPU = None


def call(form, pos, prev=None, d9=D9, dp=DP, angp=(0, 0, 0), flagsp=0, posp=(0, 0, 0), swapped=False,
         push9=0, pushp=1, words=None, ang9=(0, 0, 0)):
    global CPU
    if CPU is None:
        CPU = v.Cpu(DOL)
        v.gen_sin_table(CPU)
    c = CPU
    P.setup(c, form, pos, posp, d9, dp, angp=angp, flagsp=flagsp, prev9=prev or pos, push9=push9, pushp=pushp)
    for j in range(3):
        c.w32(P.A9 + 0x24 + 4 * j, ang9[j] & 0xFFFF)
    args = [0, P.O9, P.A9, P.OP, P.AP] if not swapped else [0, P.OP, P.AP, P.O9, P.A9]
    c.call(P.HANDLERS[form], args, limit=600000)
    g = lambda o: tuple(round(c.rf(o + 0x60 + 4 * j), 3) for j in range(3))
    fl = lambda o: c.r32(o + 8) >> 16
    return g(P.O9), g(P.OP), fl(P.O9), fl(P.OP)


def changed(res, pos, posp=(0, 0, 0)):
    return any(abs(a - b) > 0.0005 for a, b in zip(res[0], pos)) or any(abs(a - b) > 0.0005 for a, b in zip(res[1], posp)) or res[2] or res[3]


def extent(form, axis, lo, hi, step, base, **kw):
    hits = []
    x = lo
    while x <= hi + 1e-9:
        p = list(base); p[axis] = x
        if changed(call(form, tuple(p), **kw), tuple(p)):
            hits.append(round(x, 3))
        x += step
    return (hits[0], hits[-1], len(hits)) if hits else None


def sec13():
    print("== 9/13 fn_80032510 (stationary: previous position = current)")
    print("dims form9 %s partner %s, base position (0,0,0.5)" % (D9, DP))
    b = (0.0, 0.0, 0.5)
    for ax, n in enumerate("XYZ"):
        print(" hit range %s: %s" % (n, extent(13, ax, -6, 6, 0.1, b)))
    print(" hit range Z, deep (x0,y0): %s" % (extent(13, 2, -40, 3, 0.5, (0, 0, 0)),))
    for pos in ((0.5, 0.3, 0.2), (0.5, 0.0, 1.5), (0.5, 0.0, -2.0)):
        print(" pos", pos, "->", call(13, pos))
    for tag, d9, dp in (("a9 1.2", (1.2, 1.0, 0.5), DP), ("b9 1.5", (0.8, 1.5, 0.5), DP), ("c9 0.9", (0.8, 1.0, 0.9), DP),
                        ("a 3", D9, (3.0, 1.0, 3.0)), ("b 2", D9, (2.0, 2.0, 3.0)), ("c 6", D9, (2.0, 1.0, 6.0))):
        print(" %-7s X %s Y %s Z(deep) %s result(0,0,0.5): %s" % (
            tag, extent(13, 0, -6, 6, 0.1, b, d9=d9, dp=dp), extent(13, 1, -6, 6, 0.1, b, d9=d9, dp=dp),
            extent(13, 2, -40, 3, 0.5, (0, 0, 0), d9=d9, dp=dp), call(13, b, d9=d9, dp=dp)[0]))
    print(" swept from +z (prev z=5 -> z=0.3, x=0.5):", call(13, (0.5, 0, 0.3), prev=(0.5, 0, 5.0)))
    print(" swept from -z (prev z=-5 -> z=-0.3, x=0.5):", call(13, (0.5, 0, -0.3), prev=(0.5, 0, -5.0)))
    print(" swept across x (prev x=-8 -> x=0.3, z=0.2):", call(13, (0.3, 0, 0.2), prev=(-8, 0, 0.2)))
    print(" partner moved to (3,0,0), form9 at (3.5,0,0.2):", call(13, (3.5, 0, 0.2), posp=(3, 0, 0)))
    for name, ang in (("Y 0x4000", (0, 0x4000, 0)), ("Y 0x8000", (0, 0x8000, 0)), ("X 0x4000", (0x4000, 0, 0)), ("Z 0x4000", (0, 0, 0x4000))):
        print(" angle words %s: (0.2,0.2,0.2)->%s (0.2,0.2,2)->%s (2,0.2,0.2)->%s" % (
            name, call(13, (0.2, 0.2, 0.2), angp=ang)[0], call(13, (0.2, 0.2, 2.0), angp=ang)[0], call(13, (2.0, 0.2, 0.2), angp=ang)[0]))
    for fl in (0x20, 0x8000, 0x200, 0x8220):
        print(" partner flags %#x: (0.5,0,0.2)->%s" % (fl, call(13, (0.5, 0, 0.2), flagsp=fl)[0]))
    print(" no push gating effect? push9=0xFF pushp=0:", call(13, (0.5, 0, 0.2), push9=0xFF, pushp=0)[0])


def sec5():
    print("== 9/5 fn_800342CC (stationary)")
    b = (0.0, 0.0, 0.0)
    for ax, n in enumerate("XYZ"):
        print(" hit range %s (others 0): %s" % (n, extent(5, ax, -6, 6, 0.1, b)))
    for pos in ((0, 0.5, 0), (0, 1.5, 0), (0, 1.9, 0), (0, 2.1, 0), (0, -0.5, 0), (0, -1.9, 0), (0.5, 0.5, 0.5), (0.5, -0.5, 0.5)):
        print(" pos", pos, "->", call(5, pos))
    for tag, d9, dp in (("a9 1.2", (1.2, 1.0, 0.5), DP), ("b9 1.5", (0.8, 1.5, 0.5), DP), ("c9 0.9", (0.8, 1.0, 0.9), DP),
                        ("a 3", D9, (3.0, 1.0, 3.0)), ("b 2", D9, (2.0, 2.0, 3.0)), ("c 6", D9, (2.0, 1.0, 6.0))):
        print(" %-7s X %s Y %s Z %s" % (tag, extent(5, 0, -8, 8, 0.1, b, d9=d9, dp=dp), extent(5, 1, -6, 6, 0.1, b, d9=d9, dp=dp),
                                        extent(5, 2, -8, 8, 0.1, b, d9=d9, dp=dp)))
    print(" landing at x=-1..1 (y start 0.3):", [(x, call(5, (x, 0.3, 0))[0][1]) for x in (-1.0, 0.0, 1.0)])
    for name, ang in (("+0x24 0x1000", (0x1000, 0, 0)), ("+0x28 0x1000", (0, 0x1000, 0)), ("+0x2C 0x1000", (0, 0, 0x1000)),
                      ("+0x2C 0x2000", (0, 0, 0x2000)), ("+0x2C 0x4000", (0, 0, 0x4000)), ("+0x2C 0xF000", (0, 0, 0xF000)),
                      ("+0x28 0x4000", (0, 0x4000, 0))):
        rows = []
        for x in (-1.0, 0.0, 1.0):
            r = call(5, (x, 0.3, 0.0), angp=ang)
            rows.append("x=%g -> %s fl=%x/%x" % (x, r[0], r[2], r[3]))
        print(" angle words %-14s %s" % (name, " | ".join(rows)))
    for fl in (0x20, 0x8000, 0x200, 0x8220, 0x02, 0x08):
        print(" partner flags %#x: (0.3,0.3,0)->%s" % (fl, call(5, (0.3, 0.3, 0), flagsp=fl)))
    print(" swept from above (prev y=8 -> 0.3):", call(5, (0, 0.3, 0), prev=(0, 8, 0)))
    print(" swept from below (prev y=-8 -> -0.3):", call(5, (0, -0.3, 0), prev=(0, -8, 0)))
    print(" swept from side (prev x=8 -> x=0.3 y=0.3):", call(5, (0.3, 0.3, 0), prev=(8, 0.3, 0)))


def sec12():
    print("== 9/12 fn_800351F0")
    for sw in (False, True):
        print(" swapped=%s" % sw)
        for pos in ((0, 0, 0), (0.5, 0.0, 0.0), (0, 0.5, 0), (0, 1.0, 0), (0, 2.0, 0), (0, -1.0, 0), (0, -2.0, 0), (1.0, 0, 0), (2.0, 0, 0), (3.0, 0, 0)):
            print("  pos", pos, "->", call(12, pos, swapped=sw))


DOL = None


def main():
    global DOL
    DOL = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(DOL).hexdigest() == v.DOL_SHA1
    sel = [int(x) for x in sys.argv[2:]] or [13, 5, 12]
    for f in sel:
        {13: sec13, 5: sec5, 12: sec12}[f]()
        sys.stdout.flush()


if __name__ == "__main__":
    main()
