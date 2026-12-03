#!/usr/bin/env python3
"""Drive the form-9 pair handlers 9/N in the Gekko interpreter on synthetic
owners and records and print the geometry each one reacts to.

Usage: python -I scripts/probe_form9_pairs.py DOL [HANDLER_FORM ...]
Synthetic inputs only; not a retail runtime claim. Reuses the setup of
probe_pair_9_7.py (see there for the two push-gating tables).
"""
import hashlib, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

HANDLERS = {0: 0x800308F0, 2: 0x80037490, 3: 0x800361FC, 4: 0x800383A4, 5: 0x800342CC,
            6: 0x800311CC, 7: 0x80032ADC, 8: 0x8002C4C4, 11: 0x8002B11C, 10: 0x800282DC, 12: 0x800351F0, 13: 0x80032510}
O9, OP = 0x82100000, 0x82110000
A9, AP = 0x82101000, 0x82111000
HL9, HLP = 0x82102000, 0x82112000


def install_hooks(cpu):
    def lookup_prev(c):
        # fn_8003E2E4: copy a stored previous position into r5; stubbed with
        # the probe's chosen previous position of the form-9 owner.
        if c.r[5]:
            for j in range(3):
                c.wf(c.r[5] + 4 * j, c.prev9[j])
        c.r[3] = 1
    cpu.hooks[0x8003e2e4] = lookup_prev
    cpu.hooks[0x801991F4] = lambda c: c.f.__setitem__(1, v.f32(math.sqrt(c.f[1])) if c.f[1] > 0 else 0.0)
    cpu.hooks[0x80199248] = lambda c: c.f.__setitem__(1, v.f32(1.0 / math.sqrt(c.f[1])) if c.f[1] > 0 else 0.0)
    # 0x801C8948 is libm ceil(double) (read from the DOL), not a square root;
    # 9/5 and 9/13 use it to turn path length / 2.5 into a step count.
    # 0x801C9278 is libm tan(double) (fdlibm layout, read from the DOL); 9/5 uses it
    # for a slope. Replaced by exact math (its kernel needs run-time tables).
    cpu.hooks[0x801C9278] = lambda c: c.f.__setitem__(1, math.tan(c.f[1]))
    cpu.hooks[0x801C8948] = lambda c: c.f.__setitem__(1, float(math.ceil(c.f[1])))


def setup(cpu, form, pos9, posp, d9, dp, angp=(0, 0, 0), flagsp=0, k9=0, kp=0,
          push9=0, pushp=1, prev9=None, prevp=None, ownangp=(0, 0, 0)):
    for o, arr, hl, pos, kind, prev in ((O9, A9, HL9, pos9, k9, prev9),
                                        (OP, AP, HLP, posp, kp, prevp)):
        for k in range(0x90):
            cpu.mem[o + k] = 0
        cpu.mem[o + 1] = kind & 0xFF
        cpu.w32(o + 0x10, arr)
        cpu.w32(o + 0x14, hl)
        for j in range(3):
            cpu.wf(o + 0x60 + 4 * j, pos[j])
            cpu.wf(o + 0x7C + 4 * j, (prev or pos)[j])
    for rec, f, d, ang, fl, push in ((A9, 9, d9, (0, 0, 0), 0, push9),
                                     (AP, form, dp, angp, flagsp, pushp)):
        for k in range(0x30):
            cpu.mem[rec + k] = 0
        cpu.mem[rec + 1] = f
        cpu.mem[rec + 2] = push
        cpu.w32(rec + 4, fl)
        for j in range(3):
            cpu.wf(rec + 0x14 + 4 * j, d[j])
            cpu.w32(rec + 0x24 + 4 * j, ang[j] & 0xFFFF)
    for j in range(3):
        cpu.w32(OP + 0x6C + 4 * j, ownangp[j] & 0xFFFF)
    cpu.prev9 = prev9 or pos9
    install_hooks(cpu)


def run(cpu, form, swapped=False):
    args = [0, O9, A9, OP, AP] if not swapped else [0, OP, AP, O9, A9]
    cpu.call(HANDLERS[form], args, limit=400000)
    g = lambda o, j: round(cpu.rf(o + 0x60 + 4 * j), 3)
    h = lambda o: cpu.r32(o + 8) >> 16
    return {"d9": [g(O9, j) for j in range(3)], "dp": [g(OP, j) for j in range(3)],
            "f9": h(O9), "fp": h(OP)}


def rest(dol, form, d9, dp, axis, dist=0.3, far=8.0, swapped=False, angp=(0, 0, 0), flagsp=0):
    """Place form 9 at `dist` along +/-axis, previous position far out along the
    same direction, and return the final world position and flags."""
    sign = 1 if axis[0] == "+" else -1
    idx = "XYZ".index(axis[1])
    pos = [0.0, 0.0, 0.0]
    prev = [0.0, 0.0, 0.0]
    pos[idx], prev[idx] = sign * dist, sign * far
    cpu = v.Cpu(dol)
    v.gen_sin_table(cpu)
    setup(cpu, form, tuple(pos), (0, 0, 0), d9, dp, angp=angp, flagsp=flagsp, prev9=tuple(prev))
    r = run(cpu, form, swapped)
    return r


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    forms = [int(x) for x in sys.argv[2:]] or sorted(HANDLERS)
    ch, pd = (0.8, 1.0, 0.5), (2.0, 1.0, 3.0)
    variants = [("base", ch, pd), ("p.a x1.5", ch, (3.0, 1.0, 3.0)), ("p.b x1.5", ch, (2.0, 1.5, 3.0)),
                ("p.c x1.5", ch, (2.0, 1.0, 4.5)), ("9.a x1.5", (1.2, 1.0, 0.5), pd),
                ("9.b x1.5", (0.8, 1.5, 0.5), pd), ("9.c x1.5", (0.8, 1.0, 0.75), pd)]
    for form in forms:
        print("== 9/%d" % form)
        for swapped in (False, True):
            lines = []
            bad = False
            changed = False
            for tag, d9, dp in variants:
                row = []
                for axis in ("+X", "-X", "+Y", "-Y", "+Z", "-Z"):
                    try:
                        r = rest(dol, form, d9, dp, axis, swapped=swapped)
                    except Exception as e:
                        row.append("ERR %s" % repr(e)[:60])
                        bad = True
                        break
                    j = "XYZ".index(axis[1])
                    delta = [round(x, 2) for x in r["d9"]]
                    if abs(r["d9"][j] - (0.3 if True else 0)) > 0.005 or any(abs(r["d9"][k]) > 0.005 for k in range(3) if k != j):
                        changed = True
                    row.append("%s%s f=%x/%x" % (axis, delta, r["f9"], r["fp"]))
                lines.append("  %-9s " % tag + " | ".join(row))
            if any("f=0/0" not in l and "f=" in l for l in lines) or bad or changed:
                print("  swapped=%s" % swapped)
                print(chr(10).join(lines))
                break


if __name__ == "__main__":
    main()
