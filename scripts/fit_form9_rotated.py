#!/usr/bin/env python3
"""Rotated-partner experiments for form-9 pair handlers 9/7 and 9/11 in the Gekko
interpreter. Tests whether a partner rotated by owner angles (+0x6C/70/74) or
record angles (+0x24/28/2C) behaves as the upright handler seen in its own frame.
Usage: python -I scripts/fit_form9_rotated.py DOL [FORM]
Synthetic inputs only; not retail parity."""
import hashlib, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import fit_form9_pairs as F

D9, DP = (0.8, 1.0, 0.5), (2.0, 1.0, 3.0)

def roty(p, deg):
    t = math.radians(deg); c, s = math.cos(t), math.sin(t)
    x, y, z = p
    return (c * x + s * z, y, -s * x + c * z)

def units(deg):
    return int(round(deg / 360.0 * 65536)) & 0xFFFF

def run(dol, form, pos, deg_owner=0, deg_rec=0, flags=0, partner=(0, 0, 0), prev=None):
    r = F.call(dol, form, D9, DP, pos, prev or pos, posp=partner,
               angp=(0, units(deg_rec), 0), flagsp=flags, ownangp=(0, units(deg_owner), 0))
    return r

def far(local):
    """Previous position well outside the box along the axis of the largest offset,
    so side/top classification is a real sweep and not a floating-point tie."""
    i = max(range(3), key=lambda k: abs(local[k]) / (DP[k]))
    p = list(local)
    p[i] = math.copysign(9.0, local[i])
    return tuple(p)

def summary(dol, form, local):
    """Per flag word and angle source: does yaw equivariance (world = local rotated
    by +deg about Y, row-vector convention) hold at every tested angle?"""
    pv = far(local)
    base = run(dol, form, local, prev=pv)
    out = {}
    for flags in (0, 0x200, 0x8000, 0x20):
        for which in ("owner", "rec", "both"):
            ok = True
            for deg in (30, 90, -45, 170):
                w, wp = roty(local, deg), roty(pv, deg)
                if which == "both":
                    r = run(dol, form, w, flags=flags, deg_owner=deg // 3, deg_rec=deg - deg // 3, prev=wp)
                else:
                    kw = {"deg_owner": deg} if which == "owner" else {"deg_rec": deg}
                    r = run(dol, form, w, flags=flags, prev=wp, **kw)
                back = roty(r["p9"], -deg)
                ok &= max(abs(a - b) for a, b in zip(back, base["p9"])) < 0.01 and r["f9"] == base["f9"]
            out[(flags, which)] = ok
    return base, out

def carry_check(dol, forms=(2, 3, 4, 6, 7, 8, 11)):
    """No-carry observation: changing the partner owner's stored previous position
    (+0x7C/80/84), i.e. a platform that moved or rotated since the last frame,
    must not change what the handler does to the form-9 body or the partner."""
    res = {}
    for form in forms:
        for local in ((2.5, 0.2, 0.3), (0.3, 1.7, 0.2), (0.3, 0.2, 3.4)):
            pv = far(local)
            a = F.call(dol, form, D9, DP, local, pv, posp=(0, 0, 0), flagsp=0x200)
            b = F.call(dol, form, D9, DP, local, pv, posp=(0, 0, 0), flagsp=0x200, prevp=(40.0, -7.0, 13.0))
            res[(form, local)] = a == b
    return res

def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    if len(sys.argv) > 2 and sys.argv[2] == "carry":
        for k, same in carry_check(dol).items():
            print("9/%d local=%s partner prev changes result: %s" % (k[0], k[1], "NO" if same else "YES"))
        return
    forms = [int(x) for x in sys.argv[2:]] or [2, 3, 4, 6, 7, 8, 11]
    for form in forms:
        for local in ((2.5, 0.2, 0.3), (0.3, 1.7, 0.2), (0.3, 0.2, 3.4)):
            base, out = summary(dol, form, local)
            print("9/%d local=%s upright=%s f=%x  %s" % (form, local, [round(t, 3) for t in base["p9"]], base["f9"],
                  " ".join("%#x/%s=%s" % (k[0], k[1], "Y" if ok else "n") for k, ok in out.items())))

if __name__ == "__main__":
    main()
