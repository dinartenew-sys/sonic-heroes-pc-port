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
         push9=0, pushp=1, ownangp=(0, 0, 0), prevp=None):
    """Partner at posp, form-9 at pos9 (world). Returns dict of new positions and flags."""
    c = cpu_for(dol)
    P.setup(c, form, tuple(pos9), tuple(posp), d9, dp, angp=angp, flagsp=flagsp,
            push9=push9, pushp=pushp, prev9=tuple(prev9), ownangp=ownangp, prevp=prevp)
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


def fit4_side(dol, seeds=(1, 2, 3), n=100):
    """9/4 fn_800383A4, side-entry sub-model only (mid-height point, previous position far
    outside on the entry side, upright partner, harness mode word 0): the current x is
    shifted by -b9 before testing; reaction when |x-b9| < a+a9 (x) or |z| < c+a9 (z); the
    point is put on the face at +-(half-extent - 0.001) in that axis, the other horizontal
    axis keeps its shifted value (x-b9 for a z push) and y becomes y-b9."""
    bad = tot = 0
    for seed in seeds:
        random.seed(seed)
        for _ in range(n):
            a9, b9, c9 = (round(random.uniform(.3, 1.2), 2) for _ in range(3))
            ap, bp, cp = round(random.uniform(1.2, 3), 2), round(random.uniform(1.3, 3), 2), round(random.uniform(1.2, 3), 2)
            Hx, Hz = ap + a9, cp + a9
            if Hx <= b9: continue
            for ax, sg in ((0, 1), (0, -1), (2, 1), (2, -1)):
                edge = (Hx + sg * b9) if ax == 0 else Hz        # |coord| limit on this side
                lim = (Hx + b9) if (ax == 0 and sg > 0) else ((Hx - b9) if ax == 0 else Hz)
                for frac, expect in ((0.97, True), (1.03, False)):
                    pos = [0.0, 0.0, 0.0]; prev = [0.0, 0.0, 0.0]
                    pos[ax] = sg * lim * frac; prev[ax] = sg * 12.0
                    r = call(dol, 4, (a9, b9, c9), (ap, bp, cp), tuple(pos), tuple(prev))
                    tot += 1
                    got = r["f9"] != 0
                    if ax == 0: want = (sg * (Hx - 0.001), -b9, 0.0)
                    else: want = (-b9, -b9, sg * (Hz - 0.001))
                    ok = got == expect and (not expect or all(abs(a - b) < 2e-3 for a, b in zip(r["p9"], want)))
                    if not ok:
                        bad += 1
                        if bad < 5: print("  mismatch", (a9, b9, c9), (ap, bp, cp), ax, sg, frac, r["p9"], want, hex(r["f9"]))
    print("form 9/4 side-entry sub-model: %d mismatches of %d probes" % (bad, tot))


def model6(d9,dp,p,pv):
    """returns (new_pos, flags) or None. mode 0, upright, partner flag bit clear."""
    a9,b9,c9=d9;ap,bp,cp=dp
    x,y,z=p; px,py,pz=pv
    h=a9
    Xc=b9-x; Xp=b9-px
    f5=Xc-b9
    if not (f5>ap):
        f2=0.6*f5+0.4*(Xc+b9)
        if ap<f2 or ((Xp-b9)>ap-0.1 and Xc<Xp):
            if abs(z)<c9+cp and abs(y)<c9+bp: return ((-ap+0.001,y,z),0x19)
            return None
    f2=Xc+b9
    if -ap<f2<2-ap:
        if abs(z)<h+cp and abs(y)<h+bp: return ((ap+2*b9,y,z),0x13)
        return None
    if not (f2>-ap and ap>f5): return None
    E1=h+cp;E2=h+bp
    cur_in=abs(z)<E1 and abs(y)<E2
    prev_in=abs(pz)<E1 and abs(py)<E2
    if prev_in:
        if not cur_in: return None
        u,v=pz,py
        if E1>E2:
            g=u+E1-E2
            if -g>v and v>g: r=0
            else:
                hh=u-E1+E2
                if -hh<v and v<hh: r=1
                else: r=2 if v<0 else 3
        else:
            g=v+E2-E1
            if -g>u and u>g: r=2
            else:
                hh=v-E2+E1
                if -hh<u and u<hh: r=3
                else: r=0 if u<0 else 1
        if r==0: return ((x,y,-E1+0.001),0x15)
        if r==1: return ((x,y,E1-0.001),0x15)
        if r==2: return ((x,-E2+0.001,z),0x15)
        return ((x,E2-0.001,z),0x15)
    # swept entry: prev outside the yz box
    dz=z-pz; dy=y-py
    out=[x,y,z]; hit=False
    if dz>0:
        Fz=-E1
        if pz<=Fz<=z:
            yi=py+(dy/dz)*(Fz-pz)
            if -E2<=yi<=E2: out[2]=Fz+0.001;hit=True
    else:
        Fz=E1
        if z<=Fz<=pz:
            if dz!=0:
                yi=py+(dy/dz)*(Fz-pz)
                if -E2<=yi<=E2: out[2]=Fz-0.001;hit=True
    if dy>0:
        Fy=-E2
        if py<=Fy<=y and dy!=0:
            zi=pz+(dz/dy)*(Fy-py)
            if -E1<=zi<=E1: out[1]=Fy+0.001;hit=True
    else:
        Fy=E2
        if y<=Fy<=py and dy!=0:
            zi=pz+(dz/dy)*(Fy-py)
            if -E1<=zi<=E1: out[1]=Fy-0.001;hit=True
    return (tuple(out),0x15) if hit else None

def fit6(dol, seeds=(1, 2, 3), n=400):
    """9/6 fn_800311CC exact model (mode word 0, upright partner, partner record flag bit
    that enables the x/y intersection writes clear). Previous position is free."""
    bad = tot = 0
    for seed in seeds:
        random.seed(seed)
        for _ in range(n):
            d9 = tuple(round(random.uniform(.3, 1.2), 2) for _ in range(3))
            dp = tuple(round(random.uniform(1.2, 3), 2) for _ in range(3))
            ap, bp, cp = dp; a9, b9, c9 = d9
            rnd = lambda: (random.uniform(-ap - 2, ap + 2 * b9 + 2), random.uniform(-bp - a9 - 2, bp + a9 + 2),
                           random.uniform(-cp - a9 - 2, cp + a9 + 2))
            p = tuple(round(c, 2) for c in rnd()); pv = tuple(round(c, 2) for c in rnd())
            r = call(dol, 6, d9, dp, p, pv)
            m = model6(d9, dp, p, pv)
            tot += 1
            ok = (r["f9"] == 0) if m is None else (r["f9"] == m[1] and all(abs(a - b) < 2e-3 for a, b in zip(r["p9"], m[0])))
            if not ok:
                bad += 1
                if bad < 5: print("  mismatch", d9, dp, p, pv, hex(r["f9"]), r["p9"], m)
    print("form 9/6: %d mismatches of %d random cases" % (bad, tot))

def model4_land(d9,dp,p,pv,rec4=0,pflag=0):
    """9/4 fn_800383A4 landing blocks only (top then bottom). Returns ('top'|'bot'|None, y_new). yaw 0, mode 0, cy=0."""
    a9,b9,c9=d9;ap,bp,cp=dp
    x,y,z=p;px,py,pz=pv
    X=x-b9; Z=z; PX=px; PZ=pz
    f7=(X*X+Z*Z)-(PX*PX+PZ*PZ)
    f19=y-b9; f20=y+b9
    f4=bp+b9-1.0
    PY=py+b9
    # A
    def A():
        if f19<=bp+0.01:
            ok = (PY>=b9) if pflag else (PY>=f4)
            if ok and abs(X)<c9+ap and abs(Z)<c9+cp: return True
        if (rec4&1)==0 and f7<0 and f19<=bp+1.0 and y>=f4 and PY>=f4:
            if abs(X)<a9+ap and abs(Z)<a9+cp: return True
        return False
    if A(): return ('top',y+bp-0.01-f19)
    # B
    if f20>-bp-0.01:
        if PY<=-f4 or (PY<=-bp and y<=-bp):
            if abs(X)<0.99*(a9+ap) and abs(Z)<0.99*(a9+cp):
                if abs(PX)<0.99*(a9+ap) and abs(PZ)<0.99*(a9+cp):
                    return ('bot',y-bp-0.01-f20)
    return (None,None)

def fit4_land(dol, seeds=(1, 2, 3), n=500):
    """9/4 landing rule (mode word 0, partner yaw 0, flags clear). Side pushes are not
    modelled here; a case counts as a landing only when just y changed with flags 0x19/0x13."""
    bad = tot = 0
    for seed in seeds:
        rnd = random.Random(seed)
        u = lambda a, b: round(rnd.uniform(a, b), 2)
        for i in range(n):
            d9 = (u(.3, 1), u(.3, 1), u(.3, 1)); dp = (u(1, 3), u(.5, 3), u(1, 3))
            p = (u(-4, 4), u(-4, 4), u(-4, 4)); pv = (u(-4, 4), u(-4, 4), u(-4, 4))
            if i % 2: pv = tuple(round(a + rnd.uniform(-.3, .3), 2) for a in p)
            r = call(dol, 4, d9, dp, p, pv)
            k, yn = model4_land(d9, dp, p, pv)
            ychg = abs(r["p9"][1] - p[1]) > 1e-4 and abs(r["p9"][0] - p[0]) < 1e-4 and abs(r["p9"][2] - p[2]) < 1e-4
            act = {0x19: "top", 0x13: "bot"}.get(r["f9"]) if ychg else None
            tot += 1
            if act != k or (k and abs(r["p9"][1] - yn) > 2e-3):
                bad += 1
                print("  mismatch", act, k, d9, dp, p, pv, r["p9"], yn)
    print("form 9/4 landing: %d mismatches of %d random cases" % (bad, tot))


def model4_swept(d9, dp, p, pv):
    """9/4 swept side-push classification (mode word 0, partner yaw 0, flags clear, no landing).
    Returns 'x+','x-','z+','z-' (push to that face, written at the face minus 0.001) or None.
    Horizontal half extents Hx = a_p + a9, Hz = c_p + a9; current point shifted X = x - b9.
    y gate: -b_p - b9 + 0.3 < y < b_p + b9 - 0.01 (previous y does not matter).
    Previous point (unshifted) inside the box: current must also be inside; the push goes to the
    face nearest the previous point (smaller H - |s|; sign of the previous coordinate).
    Previous outside: segment prev->(X, Z) must cross the box (slab entry t in [0,1]); the face
    is the entry face of the later slab."""
    a9, b9, c9 = d9; ap, bp, cp = dp
    if not (-bp - b9 + 0.3 < p[1] < bp + b9 - 0.01): return None
    Hx, Hz = ap + a9, cp + a9
    X, Z = p[0] - b9, p[2]; px, pz = pv[0], pv[2]
    if abs(px) < Hx and abs(pz) < Hz:
        if not (abs(X) < Hx and abs(Z) < Hz): return None
        return ("x" + ("+" if px > 0 else "-")) if Hx - abs(px) < Hz - abs(pz) else ("z" + ("+" if pz > 0 else "-"))
    ent, ex, face = -1e9, 1e9, None
    for ax, s0, d, H in (("x", px, X - px, Hx), ("z", pz, Z - pz, Hz)):
        if d == 0:
            if abs(s0) >= H: return None
            continue
        t1, t2 = (-H - s0) / d, (H - s0) / d
        if t1 > t2: t1, t2 = t2, t1
        if t1 > ent: ent, face = t1, ax + ("-" if d > 0 else "+")
        ex = min(ex, t2)
    if ent >= ex or ent < 0 or ent > 1: return None
    return face

def fit4_swept(dol, seeds=(1, 2, 3, 4, 5), n=800):
    """Randomized check of model4_swept against the interpreter. Cases where the landing model
    fires are skipped (landing is fitted separately); cases within 2e-3 of a decision boundary
    (face tie, box edge, slab corner) are skipped because float rounding can flip them."""
    bad = tot = skipped = 0
    for seed in seeds:
        rnd = random.Random(seed)
        u = lambda a, b: round(rnd.uniform(a, b), 2)
        for i in range(n):
            a9, b9, c9 = u(.3, 1), u(.3, 1), u(.3, 1); dp = (u(1.2, 3), u(1.3, 3), u(1.2, 3)); d9 = (a9, b9, c9)
            ap, bp, cp = dp; Hx, Hz = ap + a9, cp + a9
            p = (u(-4, 4), u(-bp - 1.5, bp + 1.5), u(-4, 4))
            pv = (u(-6, 6), u(-bp - 1.5, bp + 1.5), u(-6, 6)) if i % 2 else (u(-Hx, Hx), u(-bp - 1.5, bp + 1.5), u(-Hz, Hz))
            if model4_land(d9, dp, p, pv)[0]: skipped += 1; continue
            X, Z = p[0] - b9, p[2]
            near = (abs(abs(X) - Hx) < 2e-3 or abs(abs(Z) - Hz) < 2e-3 or abs(abs(pv[0]) - Hx) < 2e-3
                    or abs(abs(pv[2]) - Hz) < 2e-3 or abs((Hx - abs(pv[0])) - (Hz - abs(pv[2]))) < 2e-3
                    or abs(p[1] - (-bp - b9 + 0.3)) < 2e-3 or abs(p[1] - (bp + b9 - 0.01)) < 2e-3)
            near = near or abs(pv[1] - (bp - 1.0)) < 2e-3 or abs(pv[1] + bp - 1.0) < 2e-3 or abs(abs(X) - (c9 + ap)) < 2e-3 or abs(abs(Z) - (c9 + cp)) < 2e-3
            if near: skipped += 1; continue
            r = call(dol, 4, d9, dp, p, pv)
            m = model4_swept(d9, dp, p, pv)
            if r["f9"] == 0 and all(abs(a - b) < 1e-4 for a, b in zip(r["p9"], p)): act = None
            elif r["f9"] == 0x15:
                x2, z2 = r["p9"][0], r["p9"][2]
                act = ("z" if abs(z2 - p[2]) > 1e-3 else "x") + ("+" if (z2 if abs(z2 - p[2]) > 1e-3 else x2) > 0 else "-")
            else: act = "other%x" % r["f9"]
            tot += 1
            if act == m and m:
                want = 1 if m[1] == "+" else -1
                want = ((want * (Hx - 0.001), p[1] - b9, p[2]) if m[0] == "x" else (p[0] - b9, p[1] - b9, want * (Hz - 0.001)))
                if any(abs(a - b) > 2e-3 for a, b in zip(r["p9"], want)): act = "pos" + act
            if act != m:
                bad += 1
                if bad < 6: print("  mismatch", act, m, d9, dp, p, pv, r["p9"], hex(r["f9"]))
    print("form 9/4 swept side-push classification: %d mismatches of %d random cases (%d skipped: landing or float ties)" % (bad, tot, skipped))

FITS = {6: fit6, 4: lambda d: (fit4_side(d), fit4_land(d), fit4_swept(d)),
        2: lambda d: _fit(d, 2, model2),
        3: lambda d: _fit(d, 3, model3, uses_prev=True),
        8: lambda d: _fit(d, 8, model8)}
if __name__ == "__main__":
    main()
