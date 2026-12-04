#!/usr/bin/env python3
"""Emit interpreter observations of form-9 pair handlers 9/2, 9/3, 9/8, 9/11 against
yawed partners (owner angle +0x70 plus record angle +0x28, flags word 0x200).
Runs the reference DOL's own handlers in the Gekko interpreter on synthetic
owners; the output holds only numbers (positions, flags), not game data.
Not retail parity. Usage: python -I scripts/emit_form9_rotated_expectations.py DOL OUT.txt"""
import hashlib, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import fit_form9_pairs as F
import fit_form9_rotated as R

PARTNER = (3.0, -2.0, 5.0)
YAWS = [(0, 0), (0, 5461), (0, 16384), (2000, 0), (10922, 10922), (0, 50000), (30000, 20000), (65000, 1000)]
LOCALS = [(2.5, 0.2, 0.3), (1.0, 0.9, 0.2), (0.3, -0.8, 0.4), (0.3, 0.2, 3.4), (0.5, 0.5, 2.0)]
D9 = (0.8, 0.0, 0.0)   # the host World models the form-9 body as a sphere: dims (radius, 0, 0)

def world(local, units):
    t = units * 2 * math.pi / 65536.0
    c, s = math.cos(t), math.sin(t)
    x, y, z = local
    return (c * x + s * z + PARTNER[0], y + PARTNER[1], -s * x + c * z + PARTNER[2])

def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    lines = ["# form owner_yaw rec_yaw  world_pos(3) world_prev(3) partner_pos(3) -> result_pos(3) form9_flags",
             "# interpreter observations on synthetic owners, partner dims (2,1,3), form-9 dims (0.8,0,0); not retail parity"]
    for form in (2, 3, 8, 11):
        for local in LOCALS:
            pv = R.far(local)
            for own, rec in YAWS:
                u = (own + rec) & 0xFFFF
                w, wp = world(local, u), world(pv, u)
                r = F.call(dol, form, D9, R.DP, w, wp, posp=PARTNER, angp=(0, rec, 0), flagsp=0x200,
                           ownangp=(0, own, 0))
                lines.append("%d %d %d  %s  %s  %s -> %s %d" % (
                    form, own, rec, " ".join("%.6f" % t for t in w), " ".join("%.6f" % t for t in wp),
                    " ".join("%.6f" % t for t in PARTNER), " ".join("%.6f" % t for t in r["p9"]), r["f9"]))
    Path(sys.argv[2]).write_text("\n".join(lines) + "\n")
    print(len(lines) - 2, "cases")

if __name__ == "__main__":
    main()
