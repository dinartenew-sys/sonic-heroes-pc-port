#!/usr/bin/env python3
"""Trace a form-9 pair handler in the Gekko interpreter, printing selected
float stack slots and branch decisions at chosen addresses (synthetic input).
Usage: python -I scripts/trace_form9_pair.py DOL FORM axis dist far [pcs...]"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_form9_pairs as P


def trace(dol, form, pos9, prev9, d9, dp, pcs, slots, flagsp=0, angp=(0, 0, 0), posp=(0, 0, 0), swapped=False, push9=0, pushp=1):
    cpu = v.Cpu(dol)
    v.gen_sin_table(cpu)
    P.setup(cpu, form, pos9, posp, d9, dp, angp=angp, flagsp=flagsp, prev9=prev9, push9=push9, pushp=pushp)
    args = [0, P.O9, P.A9, P.OP, P.AP] if not swapped else [0, P.OP, P.AP, P.O9, P.A9]
    for i, a in enumerate(args[1:]):
        cpu.r[4 + i] = a
    # replicate Cpu.call with logging
    for i, a in enumerate(args):
        cpu.r[3 + i] = a
    cpu.r[1] = 0x81000000
    cpu.lr = v.STOP
    pc = P.HANDLERS[form]
    n = 0
    log = []
    while pc != v.STOP:
        n += 1
        if pc in cpu.hooks:
            cpu.hooks[pc](cpu); pc = cpu.lr; continue
        if n > 400000:
            raise RuntimeError("limit")
        if pc in pcs:
            sp = cpu.r[1]
            log.append((hex(pc), {k: round(cpu.rf(sp + k), 3) for k in slots}))
        pc = cpu.step(pc)
    return cpu, log


def trace_regs(dol, form, pcs, fregs, slots, **kw):
    """Like trace() but also records float registers at the given pcs."""
    cpu = v.Cpu(dol)
    v.gen_sin_table(cpu)
    pos9, prev9, d9, dp = kw.pop("pos9"), kw.pop("prev9"), kw.pop("d9"), kw.pop("dp")
    P.setup(cpu, form, pos9, kw.pop("posp", (0, 0, 0)), d9, dp, prev9=prev9, **kw)
    for i, a in enumerate([0, P.O9, P.A9, P.OP, P.AP]):
        cpu.r[3 + i] = a
    cpu.r[1] = 0x81000000
    cpu.lr = v.STOP
    pc = P.HANDLERS[form]
    n = 0
    log = []
    while pc != v.STOP:
        n += 1
        if pc in cpu.hooks:
            cpu.hooks[pc](cpu); pc = cpu.lr; continue
        if n > 400000:
            raise RuntimeError("limit")
        if pc in pcs:
            sp = cpu.r[1]
            d = {"f%d" % k: round(cpu.f[k], 3) for k in fregs}
            d.update({"s%d" % k: round(cpu.rf(sp + k), 3) for k in slots})
            log.append((hex(pc), d))
        pc = cpu.step(pc)
    return cpu, log
