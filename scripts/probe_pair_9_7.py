#!/usr/bin/env python3
"""Drive the reference form-9 versus form-7 pair handler (fn_80032ADC) in the
Gekko interpreter with synthetic owners and records and print what it does.

Usage: python -I scripts/probe_pair_9_7.py DOL [REPORT.json]
Synthetic inputs only; no retail runtime claim. Output stays under build/.
"""
import hashlib, json, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

FN = 0x80032ADC
COMBOS = [(0, 0, 0x00, 0x01)]
O9, O7 = 0x82100000, 0x82110000
A9, A7 = 0x82101000, 0x82111000      # record arrays (one record each)
HL9, HL7 = 0x82102000, 0x82112000


def setup(cpu, pos9, pos7, d9, d7, ang7=(0, 0, 0), flags7=0, kind9=0, kind7=5, push9=0xFF, push7=0xFF, prev9=None):
    for o, arr, hl, pos, kind in ((O9, A9, HL9, pos9, kind9), (O7, A7, HL7, pos7, kind7)):
        for k in range(0x90):
            cpu.mem[o + k] = 0
        cpu.mem[o] = 0; cpu.mem[o + 1] = kind & 0xFF
        cpu.w32(o + 0x10, arr)
        cpu.w32(o + 0x14, hl)
        for j in range(3):
            cpu.wf(o + 0x60 + 4 * j, pos[j])
        cpu.w32(o + 0x78, 0)
    pv = prev9 if prev9 is not None else pos9
    for j in range(3):
        cpu.wf(O9 + 0x7C + 4 * j, pv[j])
    for rec, d, ang, fl, push, form in ((A9, d9, (0, 0, 0), 0, push9, 9), (A7, d7, ang7, flags7, push7, 7)):
        for k in range(0x30):
            cpu.mem[rec + k] = 0
        cpu.mem[rec + 1] = form
        cpu.mem[rec + 2] = push
        cpu.w32(rec + 4, fl)
        for j in range(3):
            cpu.wf(rec + 0x14 + 4 * j, d[j])
        for j in range(3):
            cpu.w32(rec + 0x24 + 4 * j, ang[j] & 0xFFFF)
    cpu.hooks[0x8003e2e4] = lambda c: None
    # Table-driven approximations (tables built at run time, absent from the
    # static image) replaced by exact math: sqrt and reciprocal square root in f1.
    cpu.hooks[0x801991F4] = lambda c: c.f.__setitem__(1, v.f32(math.sqrt(c.f[1])) if c.f[1] > 0 else 0.0)
    cpu.hooks[0x80199248] = lambda c: c.f.__setitem__(1, v.f32(1.0 / math.sqrt(c.f[1])) if c.f[1] > 0 else 0.0)


def run(cpu):
    cpu.call(FN, [0, O9, A9, O7, A7], limit=200000)
    p9 = [round(cpu.rf(O9 + 0x60 + 4 * j), 4) for j in range(3)]
    p7 = [round(cpu.rf(O7 + 0x60 + 4 * j), 4) for j in range(3)]
    return {"p9": p9, "p7": p7, "flags9": hex(cpu.r32(O9 + 8) >> 16), "flags7": hex(cpu.r32(O7 + 8) >> 16),
            "hits9": s16(cpu.mem.get(O9 + 2, 0) << 8 | cpu.mem.get(O9 + 3, 0)),
            "hits7": s16(cpu.mem.get(O7 + 2, 0) << 8 | cpu.mem.get(O7 + 3, 0))}


def s16(x):
    return x - 65536 if x & 0x8000 else x


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    out = []
    box = (2.0, 1.0, 3.0)       # half extents a, b, c
    ch = (0.8, 1.0, 0.5)        # form-9 dims a, b, c
    cases = {
        "apart": (5, 0, 0),
        "on_top": (0.5, 1.7, 0.2),
        "under": (0.5, -1.7, 0.2),
        "side_x": (2.5, 0.0, 0.2),
        "side_z": (0.2, 0.0, 3.5),
        "inside": (0.1, 0.1, 0.1),
    }
    for K9, K7, P9, P7 in COMBOS:
      for variant, fl in (("box", 0), ("edge", 0x04000000)):
        for name, p in cases.items():
            cpu = v.Cpu(dol)
            v.gen_sin_table(cpu)
            setup(cpu, p, (0, 0, 0), ch, box, flags7=fl, kind9=K9, kind7=K7, push9=P9, push7=P7)
            try:
                r = run(cpu)
            except Exception as e:
                r = {"error": repr(e)}
            r.update(variant=variant, case=name, start=p)
            out.append(r)
            print(variant, name, r)
    if len(sys.argv) > 2:
        Path(sys.argv[2]).parent.mkdir(parents=True, exist_ok=True)
        Path(sys.argv[2]).write_text(json.dumps(out, indent=2))


main()
