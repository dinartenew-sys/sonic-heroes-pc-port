#!/usr/bin/env python3
"""Whole collision frames of the reference DOL run in the Gekko interpreter on synthetic
multi-owner scenes: the real fn_800215A8 (loops L1..L6, real pair dispatcher fn_80026490,
real pair handlers, real hit recording fn_8003B7C8 and damage fn_8003B97C). The result per
scene (final owner positions, flags, hit counts, hit points, record damage bytes and the
8-entry hit lists) is written to tests/data/pair_engine_expectations.txt and compared by
tests/ccl_engine_tests.cpp with port::ccl_engine, which wires the decoded loops to the
decoded handlers.

Scene construction (stated, synthetic): each scene is a description of 2..5 owners that this
script writes into interpreter memory with the layout the reference code reads: owner kind
u16 +0, hit count +2, attack +4, hp +6, flags +8, record count +0xA, range f32 +0xC, record
pointer +0x10, 8 hit-list entries +0x14 (free: byte +1 = 0xFF), position +0x60, owner angles
+0x6C/+0x70/+0x74 (words), object id +0x78, previous position +0x7C; 0x30-byte records with
form +1, push byte +2, damage byte +3, word4 +4, centre +8, dimensions +0x14, angle words
+0x24/+0x28/+0x2C. The owners are put into the per-kind lists directly (Entry's effect, as
in probe_pair_loops.py) and the frame is run once from a fresh state. Positions are on a
0.25 grid, ranges are large so that the owner-level range test always passes and the record
handlers decide. Flavours by seed % 4: 0 zero record centres and angles, 1 record centres,
2 partner yaw, 3 centres + yaw + word4 0x20/0x8000 placement. Fixed seeds; kinds 0, 1, 9
carry form 9 (kind 1: form 1), kinds 2..7 carry forms 2, 3, 4, 6, 7, 8, 11 or 0/9/10.
Interpreter stand-ins: sqrt/rsqrt/tan/ceil are replaced by exact math (their tables or
kernels need run-time data), the position-history lookup fn_8003E2E4 returns the scene's
previous position of the kind-0 owner with that object id, and ChangeWorld/PushMatrixEx/
PopMatrixEx of the frame function are no-ops. Synthetic interpreter numbers, not retail parity.

Usage: python -I scripts/probe_pair_engine.py DOL [check|emit OUT.txt [CCL_ENGINE_TESTS.exe]]
"""
import hashlib, math, os, random, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_set_ownership as S
import probe_pair_loops as L
import probe_hit_damage as H

FRAME = 0x800215A8
OWNER_BASE, REC_OFF = 0x82200000, 0x200
NOOP = (0x80052DD4, 0x8001F2EC, 0x8001F2D4)
SKIP = [0x40000, 0, 0x80000, 0x80000, 0x100000, 0x100000, 0x200000, 0x200000, 0, 0x400000, 0, 0]
PARTNER_FORMS = [2, 3, 4, 6, 7, 8, 11]


def f32(x):
    return struct.unpack(">f", struct.pack(">f", x))[0]


def grid(rng, lo, hi, step=0.25):
    return f32(rng.randrange(int(lo / step), int(hi / step) + 1) * step)


def make_rec(rng, kind, flavour):
    centres = flavour in (1, 3)
    yaws = flavour in (2, 3)
    w4 = rng.choice([0, 0, 0x400, 0x400, 0x800, 0xC00, 0x4, 0x8, 0x20400, 0x4000, 0x4400])
    if flavour == 3 and rng.random() < .3: w4 |= rng.choice([0x20, 0x8000])
    r = dict(push=rng.choice([0, 1, 1, 2, 3, 0xFF]), dmg=rng.choice([0, 1, 2, 3, 0x12, 0x13, 0x42, 0x0C, 0x07, 0x0B]),
             w4=w4, center=(0.0, 0.0, 0.0), yaw=0)
    if centres:
        r["center"] = (grid(rng, -.5, .5), grid(rng, -.5, .5), grid(rng, -.5, .5))
    if kind in (0, 9):
        r["form"] = 9
        r["dims"] = (rng.choice([0.5, 0.75, 1.0]), rng.choice([0.5, 1.0, 1.5]), rng.choice([0.5, 1.0]))
    elif kind == 1:
        r["form"] = 1
        r["dims"] = (rng.choice([0.5, 1.0, 1.5]), rng.choice([1.0, 2.0, 3.0]), rng.choice([0.5, 1.0]))
    else:
        r["form"] = rng.choice(PARTNER_FORMS if rng.random() < .85 else [0, 9, 10, 1])
        r["dims"] = (rng.choice([1.0, 1.5, 2.0, 3.0]), rng.choice([1.0, 2.0, 3.0]), rng.choice([1.0, 2.0, 3.0]))
        if yaws and r["form"] in (2, 3, 8, 11) and rng.random() < .7:
            r["yaw"] = rng.choice([0x2000, 0x4000, 0x8000, 0x1000, 0xC000])
    return r


def random_scene(seed):
    rng = random.Random(1000 + seed)
    flavour = seed % 4
    n = rng.randint(2, 5)
    kinds = [rng.choice([0, 9, 9, 9, 1, 2, 3, 4, 5, 6, 7]) for _ in range(n)]
    if not any(k in (0, 9, 1) for k in kinds): kinds[0] = 9
    owners, used0 = [], 0
    for k in kinds:
        recs = [make_rec(rng, k, flavour) for _ in range(rng.randint(1, 2))]
        pos = (grid(rng, -1, 1), grid(rng, -1, 1), grid(rng, -1, 1))
        prev = tuple(f32(p + rng.choice([-1.0, 0.0, 0.0, 0.5, 1.0, 2.0])) for p in pos)
        oid = rng.randint(1, 6)
        if k == 0:
            used0 += 1
            oid = used0  # distinct ids so the position-history stand-in is unambiguous
        owners.append(dict(kind=k, flags=rng.choice([0, 0, 0, 0x20, 0x80, 0xA0]), range=100.0, id=oid,
                           atk=rng.choice([1, 2, 5]), hp=rng.choice([3, 10, 50]), pos=pos, prev=prev,
                           yaw=rng.choice([0, 0, 0x4000, 0x2000]) if flavour >= 2 else 0, recs=recs))
    return dict(owners=owners)


def put(c, scene):
    addrs = []
    counts = [0] * 10
    c.prev_by_id = {}
    for n, o in enumerate(scene["owners"]):
        a = OWNER_BASE + 0x400 * n
        addrs.append(a)
        H.clear(c, a, 0x90)
        c.mem[a + 1] = o["kind"]
        c.mem[a + 4], c.mem[a + 5] = (o["atk"] >> 8) & 255, o["atk"] & 255
        c.mem[a + 6], c.mem[a + 7] = (o["hp"] >> 8) & 255, o["hp"] & 255
        c.mem[a + 8], c.mem[a + 9] = o["flags"] >> 8, o["flags"] & 255
        c.mem[a + 0xA], c.mem[a + 0xB] = 0, len(o["recs"])
        c.wf(a + 0xC, o["range"])
        c.w32(a + 0x10, a + REC_OFF)
        for i in range(8): c.mem[a + 0x14 + 8 * i + 1] = 0xFF
        for j in range(3):
            c.wf(a + 0x60 + 4 * j, o["pos"][j])
            c.wf(a + 0x7C + 4 * j, o["prev"][j])
        c.w32(a + 0x70, o["yaw"])
        c.w32(a + 0x6C, o.get("ax", 0)); c.w32(a + 0x74, o.get("az", 0))
        c.w32(a + 0x78, o["id"])
        if o["kind"] == 0: c.prev_by_id[o["id"]] = o["prev"]
        for r, rec in enumerate(o["recs"]):
            ra = a + REC_OFF + 0x30 * r
            H.clear(c, ra, 0x30)
            c.mem[ra + 1], c.mem[ra + 2], c.mem[ra + 3] = rec["form"], rec["push"], rec["dmg"]
            c.w32(ra + 4, rec["w4"])
            for j in range(3):
                c.wf(ra + 8 + 4 * j, rec["center"][j])
                c.wf(ra + 0x14 + 4 * j, rec["dims"][j])
            c.w32(ra + 0x28, rec["yaw"])
            c.w32(ra + 0x24, rec.get("ax", 0)); c.w32(ra + 0x2C, rec.get("az", 0))
        k = o["kind"]
        c.w32(S.KINDS[k][0] + 4 * counts[k], a)
        counts[k] += 1
    for k in range(10): c.w32(S.counter_addr(S.KINDS[k][1]), counts[k] << 16)
    return addrs


# global word 0x8042C1A0 (r13-27584): axis mode read by 9/6, 9/4 and 9/1; the only store in the DOL writes 3.
# PAIR_AXIS_MODE selects the value the interpreter runs with (default 0 = zeroed image, as the original goldens).
AXIS_MODE_ADDR = 0x8042C1A0
AXIS_MODE = int(os.environ.get("PAIR_AXIS_MODE", "0"))


def make_cpu(dol):
    c = L.C(dol)
    L.DOL = dol
    v.gen_sin_table(c)
    for i, t in enumerate(SKIP): c.w32(L.T_ADDR + 4 * i, t)
    for h in NOOP: c.hooks[h] = lambda cc: None
    c.w32(AXIS_MODE_ADDR, AXIS_MODE)

    def lookup_prev(cc):
        prev = cc.prev_by_id.get(cc.r[3] + 1)  # handlers pass owner id - 1 as the table index
        if prev is None:
            cc.r[3] = 0
            return
        if cc.r[5]:
            for j in range(3): cc.wf(cc.r[5] + 4 * j, prev[j])
        cc.r[3] = 1
    c.hooks[0x8003E2E4] = lookup_prev
    c.hooks[0x801991F4] = lambda cc: cc.f.__setitem__(1, v.f32(math.sqrt(cc.f[1])) if cc.f[1] > 0 else 0.0)
    c.hooks[0x80199248] = lambda cc: cc.f.__setitem__(1, v.f32(1.0 / math.sqrt(cc.f[1])) if cc.f[1] > 0 else 0.0)
    c.hooks[0x801C9278] = lambda cc: cc.f.__setitem__(1, math.tan(cc.f[1]))
    c.hooks[0x801C8948] = lambda cc: cc.f.__setitem__(1, float(math.ceil(cc.f[1])))
    return c


def run_scene(dol, scene):
    c = make_cpu(dol)
    addrs = put(c, scene)
    c.call(FRAME, [], limit=30000000)
    index = {a: i for i, a in enumerate(addrs)}
    out = []
    for i, (a, o) in enumerate(zip(addrs, scene["owners"])):
        ents = []
        for k in range(8):
            e = a + 0x14 + 8 * k
            if c.rb(e + 1) != 0xFF: ents.append((c.rb(e), c.rb(e + 1), index.get(c.r32(e + 4), -1)))
        out.append(dict(flags=H.h16(c, a + 8), hits=H.h16(c, a + 2), hp=H.s16(H.h16(c, a + 6)),
                        pos=tuple(c.rf(a + 0x60 + 4 * j) for j in range(3)),
                        dmg=[c.rb(a + REC_OFF + 0x30 * r + 3) for r in range(len(o["recs"]))], hits_list=ents))
    return out


def quirk_scene():
    """L1 stale target store: kind-0 owner id 1 collects targets, then kind-0 id 9 stores through the
    leftover pointer. Targetable (0x40) kind-3 owners, id 5, all within 400 units."""
    inert = lambda: [dict(form=0, push=0, dmg=0, w4=0x10, center=(0., 0., 0.), dims=(1., 1., 1.), yaw=0)]  # word4 0x10: never paired
    owners = [dict(kind=0, flags=0, range=1.0, id=1, atk=1, hp=1, pos=(0., 0., 0.), prev=(0., 0., 0.), yaw=0, recs=inert()),
              dict(kind=0, flags=0, range=1.0, id=9, atk=1, hp=1, pos=(10., 0., 0.), prev=(10., 0., 0.), yaw=0, recs=inert())]
    for i in range(3):
        owners.append(dict(kind=3, flags=0x40, range=1.0, id=5, atk=1, hp=1, pos=(20. * (i + 1), 0., 0.), prev=(0., 0., 0.), yaw=0, recs=inert()))
    return dict(owners=owners)


def run_quirk(dol):
    sc = quirk_scene()
    c = make_cpu(dol)
    addrs = put(c, sc)
    c.call(FRAME, [], limit=30000000)
    index = {a: i for i, a in enumerate(addrs)}
    n = (c.rb(0x802AD040) << 8) | c.rb(0x802AD041)
    ents = []
    for i in range(n + 4):
        e = 0x8029EBC0 + 8 * i
        ents.append(index.get(c.r32(e), -1))
    return sc, n, ents


def check(dol, count=80):
    scenes = [("seed%d" % s, random_scene(s)) for s in range(count)]
    return [(nm, sc, run_scene(dol, sc)) for nm, sc in scenes]


def fmt(out, nm, sc, res):
    out.write("scene %s\n" % nm)
    for i, o in enumerate(sc["owners"]):
        out.write("owner %d kind %d flags %x range %.9g id %d atk %d hp %d pos %s prev %s yaw %d nrec %d\n" % (
            i, o["kind"], o["flags"], o["range"], o["id"], o["atk"], o["hp"],
            " ".join("%.9g" % x for x in o["pos"]), " ".join("%.9g" % x for x in o["prev"]), o["yaw"], len(o["recs"])))
        if o.get("ax", 0) or o.get("az", 0): out.write("otilt %d %d %d\n" % (i, o.get("ax", 0), o.get("az", 0)))
        for j, r in enumerate(o["recs"]):
            out.write("rec %d %d form %d push %d dmg %d w4 %x center %s dims %s yaw %d\n" % (
                i, j, r["form"], r["push"], r["dmg"], r["w4"], " ".join("%.9g" % x for x in r["center"]),
                " ".join("%.9g" % x for x in r["dims"]), r["yaw"]))
            if r.get("ax", 0) or r.get("az", 0): out.write("rtilt %d %d %d %d\n" % (i, j, r.get("ax", 0), r.get("az", 0)))
    for i, r in enumerate(res):
        out.write("final %d flags %x hits %d hp %d pos %s dmg %s\n" % (
            i, r["flags"], r["hits"], r["hp"], " ".join("%.9g" % x for x in r["pos"]), ",".join(map(str, r["dmg"])) or "-"))
        for k, (s, os_, oo) in enumerate(r["hits_list"]):
            out.write("hit %d %d slot %d other_slot %d other_owner %d\n" % (i, k, s, os_, oo))


def emit(dol, path):
    cpu = S.ProbeCpu(dol)
    team_map = H.build_team_table(cpu)
    tbl = [cpu.rb(H.TABLE_DMG + k) for k in range(12)]
    results = check(dol)
    qs, qn, qents = run_quirk(dol)
    with Path(path).open("w", newline="\n") as f:
        f.write("# Synthetic expectations: whole collision frames (real fn_800215A8, dispatcher fn_80026490,\n")
        f.write("# handlers, hit recording and damage) run in the Gekko interpreter by scripts/probe_pair_engine.py.\n")
        f.write("# Synthetic interpreter numbers, not retail parity. Scenes are small synthetic descriptions (fixed seeds); no retail data.\n")
        f.write("skip " + " ".join("%x" % t for t in SKIP) + "\n")
        f.write("kindmask " + " ".join("%d" % t for t in tbl) + "\n")
        f.write("team " + " ".join("%d:%d" % (k, team_map[k]) for k in sorted(team_map)) + "\n")
        if AXIS_MODE: f.write("mode %d\n" % AXIS_MODE)
        for nm, sc, res in results: fmt(f, nm, sc, res)
        f.write("quirk owners %s\n" % " ".join("%d:%d:%d" % (o["kind"], o["id"], int(o["flags"] & 0x40 != 0)) for o in qs["owners"]))
        f.write("quirk near0 count %d entries %s\n" % (qn, ",".join(map(str, qents))))
    print("wrote", path, len(results), "scenes")


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "check"
    if mode == "emit":
        emit(dol, sys.argv[3])
        if len(sys.argv) > 4:
            import subprocess
            r = subprocess.run([sys.argv[4], sys.argv[3]], capture_output=True, text=True)
            print(r.stdout.strip()); print(r.stderr.strip())
            sys.exit(r.returncode)
    else:
        results = check(dol, 8)
        print("ran %d scenes in the interpreter" % len(results))


if __name__ == "__main__":
    main()
