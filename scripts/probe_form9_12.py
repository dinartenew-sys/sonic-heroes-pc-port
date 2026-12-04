#!/usr/bin/env python3
"""Probe pair handler 9/12 (fn_800351F0) with the owners passed swapped, varying
dimensions. Synthetic input in the Gekko interpreter; not retail evidence.
Usage: python -I scripts/probe_form9_12.py DOL"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import probe_form9_shapes as S
S.DOL = Path(sys.argv[1]).read_bytes()
D9, DP = (0.8, 1.0, 0.5), (2.0, 1.0, 3.0)
def r(pos, d9=D9, dp=DP, **kw):
    res = S.call(12, pos, d9=d9, dp=dp, swapped=True, **kw)
    return res
base = r((0, 0, 0))
print("base", base)
for i, n in enumerate("abc"):
    row = []
    for val in (0.5, 1.0, 1.5, 2.0, 3.0, 4.0):
        d = list(DP); d[i] = val
        row.append((val, r((0, 0, 0), dp=tuple(d))[0][0]))
    print("partner", n, row)
for i, n in enumerate("abc"):
    row = []
    for val in (0.3, 0.5, 0.8, 1.0, 1.5, 2.0):
        d = list(D9); d[i] = val
        row.append((val, r((0, 0, 0), d9=tuple(d))[0][0]))
    print("form9", n, row)
for ax, n in enumerate("XYZ"):
    row = []
    for t in [x * 0.25 for x in range(-16, 17)]:
        p = [0, 0, 0]; p[ax] = t
        o = r(tuple(p))
        if o[2] or o[3] or abs(o[0][0] - p[0]) > 1e-3: row.append((t, o[0][0], o[2], o[3]))
    print("sweep", n, row)
