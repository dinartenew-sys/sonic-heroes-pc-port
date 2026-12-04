#!/usr/bin/env python3
"""Pair handler 9/10 (fn_800282DC) run directly in the Gekko interpreter on synthetic
two-owner scenes and compared with a float32 model of the decoded formula (synthetic
interpreter numbers, not retail parity).

Decoded (read from the DOL listing, all arithmetic float32):
  r28/r29 = owner/record that sweeps (the form-10 side; the dispatcher calls 9/10 with form 10 first),
  r30/r31 = owner/record whose sphere is tested.
  R = rec29.a + rec31.a                     (the 0x14 dimension of each record, no -0.1)
  cur   = owner28 position (+0x60)
  start = rec29 word4 & 0x40000000 ? rec29 centre (+8..+0x10, raw, no owner offset)
                                   : (owner28.x + 0.001, owner28.y, owner28.z), and rec29 word4 |= 0x40000000
  C     = rec31 centre placed like every other handler (word4 0x20: raw; 0x8000: + owner30 position;
          else rotated by the owner angles + owner30 position; upright only here)
  line  = origin cur, direction d = cur - start;  out = cur + d * (dot(C-cur,d) / dot(d,d))
  hit   = dist(C,out) < R and (dot(cur-out, start-out) < 0 or dist(cur,C) < R or dist(start,C) < R)
  a hit calls fn_8003B7C8 (record contacts) and fn_8003B97C (damage); nothing is moved.
Zero-length d gives NaN and no hit.

Usage: python -I scripts/probe_pair_910.py DOL [N] [SEED]
"""
import hashlib, math, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_pair_engine as E

H = 0x800282DC


def f(x): return v.f32(x)


def dist(a, b):
    d = [f(a[i] - b[i]) for i in range(3)]
    # fn_800D7218: x*x + y*y first, then z*z added (float32 each)
    s = f(f(f(d[0] * d[0]) + f(d[1] * d[1])) + f(d[2] * d[2]))
    return f(math.sqrt(s)) if s > 0 else 0.0


def model(cur, rec29_w4, rec29_c, a29, C, a31):
    """returns (hit, new rec29 word4)"""
    if rec29_w4 & 0x40000000:
        start = tuple(rec29_c)
        w4 = rec29_w4
    else:
        start = (f(0.001 + cur[0]), cur[1], cur[2])
        w4 = rec29_w4 | 0x40000000
    R = f(a29 + a31)
    d = tuple(f(cur[i] - start[i]) for i in range(3))
    dd = f(f(f(d[0] * d[0]) + f(d[1] * d[1])) + f(d[2] * d[2]))
    if dd == 0: return False, w4
    num = f(f(f(f(C[2] - cur[2]) * d[2]) + f(f(f(C[0] - cur[0]) * d[0]) + f(f(C[1] - cur[1]) * d[1]))))
    t = f(num / dd)
    out = tuple(f(cur[i] + f(d[i] * t)) for i in range(3))
    if not dist(C, out) < R: return False, w4
    dot = f(f(f(cur[2] - out[2]) * f(start[2] - out[2])) +
            f(f(f(cur[0] - out[0]) * f(start[0] - out[0])) + f(f(cur[1] - out[1]) * f(start[1] - out[1]))))
    if dot < 0: return True, w4
    if dist(cur, C) < R: return True, w4
    return dist(start, C) < R, w4


def case(rng, mode):
    g = lambda lo, hi: f(rng.uniform(lo, hi))
    pos = tuple(g(-3, 3) for _ in range(3))
    q = tuple(g(-3, 3) for _ in range(3))
    c29 = tuple(g(-3, 3) for _ in range(3)) if mode == 1 else (0.0, 0.0, 0.0)
    w4_29 = 0x40000000 if mode == 1 else rng.choice([0, 0, 0x400])
    pl = rng.choice([0, 0x20, 0x8000, 0])
    c31 = tuple(g(-1.5, 1.5) for _ in range(3))
    if pl == 0x20: c31 = tuple(g(-3, 3) for _ in range(3))
    return dict(pos=pos, q=q, c29=c29, w29=w4_29, c31=c31, w31=pl, a29=f(rng.choice([0.3, 0.5, 1.0, 1.5])),
                a31=f(rng.choice([0.5, 1.0, 2.0])))


def scene_of(cs):
    rec = lambda form, dims, w4, c: dict(form=form, push=1, dmg=1, w4=w4, center=c, dims=dims, yaw=0)
    o = lambda kind, pos, r: dict(kind=kind, flags=0, range=100.0, id=1, atk=1, hp=10, pos=pos, prev=pos, yaw=0, recs=[r])
    return dict(owners=[o(9, cs["pos"], rec(10, (cs["a29"], 1.0, 1.0), cs["w29"], cs["c29"])),
                        o(9, cs["q"], rec(9, (cs["a31"], 1.0, 1.0), cs["w31"], cs["c31"]))])


def run(dol, cs):
    c = E.make_cpu(dol)
    addrs = E.put(c, scene_of(cs))
    ra = [a + E.REC_OFF for a in addrs]
    c.call(H, [0, addrs[0], ra[0], addrs[1], ra[1]], limit=400000)
    return (c.rb(addrs[0] + 8) << 8 | c.rb(addrs[0] + 9), c.rb(addrs[0] + 2) << 8 | c.rb(addrs[0] + 3),
            c.r32(ra[0] + 4), c.rb(addrs[1] + 8) << 8 | c.rb(addrs[1] + 9), c.rb(addrs[1] + 2) << 8 | c.rb(addrs[1] + 3))


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 400
    rng = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 910)
    bad = hits = 0
    for i in range(n):
        cs = case(rng, i % 2)
        f0, h0, w, f1, h1 = run(dol, cs)
        # world placement of the sphere centre (upright, owner angles zero)
        C = cs["c31"] if cs["w31"] == 0x20 else tuple(f(cs["q"][j] + cs["c31"][j]) for j in range(3))
        hit, w4 = model(cs["pos"], cs["w29"], cs["c29"], cs["a29"], C, cs["a31"])
        got = (h0 > 0, w)
        hits += hit
        if got != (hit, w4) or (f0 & 1) != int(hit) or (f1 & 1) != int(hit):
            bad += 1
            if bad <= 8: print("MISMATCH", i, cs, "interp", f0, h0, hex(w), f1, h1, "model", hit, hex(w4))
    print("cases %d hits %d mismatches %d" % (n, hits, bad))


if __name__ == "__main__":
    main()
