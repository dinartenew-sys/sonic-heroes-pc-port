#!/usr/bin/env python3
"""Collision pair loops of the reference DOL run in the Gekko interpreter on
synthetic multi-owner scenes, compared with a Python model that
host/src/ccl_pairs.cpp mirrors.

Executed by the interpreter (real instructions): the six loop functions
  L1 0x8002461C  L2 0x8002358C  L3 0x80022508  L4 0x80021D9C  L5 0x80021AF0  L6 0x80021848
plus 0x800d71dc (distance), the id->slot helper 0x80041B64 and the player
predicate 0x800AB32C. Only the pair handler dispatcher 0x80026490 is hooked as a
logging stub, so handler writes (contacts, flags, positions, damage) are NOT
covered here. A second probe runs 0x80026490 itself with the handlers logged to
extract the (form A, form B) -> handler table.

Scene construction (stated, synthetic): every scene is a description (owners per
kind with flags, range, id, position, records' word4, the word4 skip table at
0x8024137C and the player slots read by the special-owner scan) that this script
writes into interpreter memory with the layout the loops read: owner kind u16 +0,
flags u16 +8, record count u16 +0xA, range f32 +0xC, record pointer +0x10, position
+0x60, id +0x78; record stride 0x30 with word4 at +4. Ranges, ids and positions are
small integers so squared distances are exact in single precision. Random scenes
use fixed seeds. Not retail data and not retail parity.

Usage: python -I scripts/probe_pair_loops.py DOL [check|emit OUT.txt]
"""
import hashlib, random, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_set_ownership as P

LOOPS = {  # name: (address, outer kind, same-list pass, inner kinds in order)
    "L1": (0x8002461C, 0, True, [2, 3, 4, 5, 6, 7, 8, 9]),
    "L2": (0x8002358C, 1, False, [0, 2, 3, 4, 5, 9]),
    "L3": (0x80022508, 9, True, [2, 3, 4, 5, 6, 7]),
    "L4": (0x80021D9C, 3, True, [4, 5]),
    "L5": (0x80021AF0, 4, False, [5]),
    "L6": (0x80021848, 5, True, []),
}
PAIR = 0x80026490
T_ADDR = 0x8024137C          # word4 skip table, stride 4, indexed by owner kind
PLAYERS = 0x802AD0F0         # player pointers, slot = id - 1 for ids 1..10
OWNER_BASE = 0x82200000
PLAYER_BASE = 0x82800000
RANGE_SQ_TARGET = 160000.0   # constant at 0x8042D06C
TARGET_REGIONS = ((0x802AD040, 0x802AD070), (0x8029EBC0, 0x802A7000), (0x802A9000, 0x802AD000))


class C(P.ProbeCpu):
    """ProbeCpu plus lhzx, which the loops use."""

    def step(self, pc):
        w = self.r32(pc)
        if (w >> 26) == 31 and ((w >> 1) & 0x3FF) == 279:
            rd, ra, rb = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
            ea = (self.r[rb] + (self.r[ra] if ra else 0)) & 0xFFFFFFFF
            self.r[rd] = (self.rb(ea) << 8) | self.rb(ea + 1)
            return pc + 4
        return super().step(pc)


def random_scene(seed, max_per_kind=3):
    """Seeds 0..39: kind-0 ids 1..6 and 0x40-flagged owners. Seeds 40..59: kind-0 ids 0..12 but no 0x40 flags.
    An L1 kind-0 owner whose id is outside 1..6 and that sees a 0x40-flagged owner in range still executes
    the target-entry store through a stale pointer (a reference quirk, not modelled), so the two cannot mix."""
    rng = random.Random(seed)
    quirk_free = seed >= 40
    owners = []
    for kind in range(10):
        for _ in range(rng.randint(0, max_per_kind)):
            recs = []
            for _ in range(rng.randint(1, 3)):
                w4 = 0
                for b in rng.sample([0x10, 0x20000000, 0x40000, 0x80000, 0x100000, 0x200000, 0x400000], rng.randint(0, 2)):
                    if rng.random() < .5: w4 |= b
                if rng.random() < .5: w4 = 0
                recs.append(w4)
            fl = 0
            if rng.random() < .2: fl |= 0x100
            if rng.random() < .5 and not quirk_free: fl |= 0x40
            oid = rng.randint(0, 12)
            if kind == 0 and not quirk_free: oid = rng.randint(1, 6)
            owners.append(dict(kind=kind, flags=fl, range=float(rng.choice([50, 100, 150])), id=oid,
                               pos=(float(rng.randint(0, 3) * 100), float(rng.randint(0, 2) * 50), float(rng.randint(0, 2) * 50)),
                               recs=recs))
    skip = [rng.choice([0, 0x40000, 0x80000, 0x100000, 0x200000, 0x400000, 0x40000 | 0x80000]) for _ in range(12)]
    players = [None if rng.random() < .3 else (rng.choice([0, 0, 1, 9, 9, 0xFF]), rng.choice([0, 1])) for _ in range(10)]
    return dict(owners=owners, skip=skip, players=players)


def stress_scene():
    """16 kind-0 owners are impossible (cap 16) but one is enough: a kind-0 owner with id 1 against
    300 flagged id-11 owners (kinds 2,3,4: 128+128+44) exceeds the 256-entry cap of that list."""
    owners = [dict(kind=0, flags=0, range=0.0, id=1, pos=(0., 0., 0.), recs=[])]
    for kind, n in ((2, 128), (3, 128), (4, 44)):
        for _ in range(n):
            owners.append(dict(kind=kind, flags=0x40, range=0.0, id=11, pos=(0., 0., 0.), recs=[]))
    return dict(owners=owners, skip=[0] * 12, players=[None] * 10)


def load(scene):
    """Builds an interpreter for a scene; returns (cpu, pair log, owner address list, owner by (addr))."""
    c = C(DOL)
    log = []
    c.hooks[PAIR] = lambda cc: log.append(tuple(cc.r[3:8]))
    for i, t in enumerate(scene["skip"]): c.w32(T_ADDR + 4 * i, t)
    for s, pl in enumerate(scene["players"]):
        if pl is None: continue
        a = PLAYER_BASE + 0x1000 * s
        c.w32(PLAYERS + 4 * s, a)
        c.mem[a + 0x761] = pl[0]; c.mem[a + 0x6A0] = pl[1]
    addrs = []
    counts = [0] * 10
    for n, o in enumerate(scene["owners"]):
        a = OWNER_BASE + 0x400 * n
        addrs.append(a)
        k = o["kind"]
        c.mem[a + 1] = k
        c.mem[a + 8] = o["flags"] >> 8; c.mem[a + 9] = o["flags"] & 255
        c.mem[a + 0xA] = 0; c.mem[a + 0xB] = len(o["recs"])
        c.wf(a + 0xC, o["range"])
        c.w32(a + 0x10, a + 0x200)
        c.w32(a + 0x78, o["id"])
        for j in range(3): c.wf(a + 0x60 + 4 * j, o["pos"][j])
        for r, w4 in enumerate(o["recs"]):
            ra = a + 0x200 + 0x30 * r
            c.mem[ra + 1] = 2
            c.w32(ra + 4, w4)
        lb = P.KINDS[k][0]
        c.w32(lb + 4 * counts[k], a)
        counts[k] += 1
    for k in range(10):
        c.w32(P.counter_addr(P.KINDS[k][1]), counts[k] << 16)
    return c, log, addrs


def read_targets(c):
    """Decoded target lists: {(list, slot): [(owner address, dist2), ...]} from interpreter memory."""
    out = {}
    for lst, ca, cap, base, stride in (("near", 0x802AD040, 656, 0x8029EBC0, 5256), ("id11", 0x802AD050, 256, 0x802A9000, 2056)):
        for s in range(8):
            n = (c.rb(ca + 2 * s) << 8) | c.rb(ca + 2 * s + 1)
            ents = []
            for i in range(n):
                e = base + s * stride + 8 * i
                ents.append((c.r32(e), struct.unpack(">f", struct.pack(">I", c.r32(e + 4)))[0]))
            if ents: out[(lst, s)] = ents
    return out


def run_loop(scene, name):
    c, log, addrs = load(scene)
    c.call(LOOPS[name][0], [0x1234], limit=20000000)
    index = {a: i for i, a in enumerate(addrs)}
    pairs = []
    for (_, A, ra, B, rb) in log:
        pairs.append((index[A], (ra - A - 0x200) // 0x30, index[B], (rb - B - 0x200) // 0x30))
    targets = {k: [(index[o], d) for o, d in vv] for k, vv in read_targets(c).items()}
    return pairs, targets


def model(scene, name):
    owners = scene["owners"]
    _a, ok, same, inner = LOOPS[name]
    lists = [[i for i, o in enumerate(owners) if o["kind"] == k] for k in range(10)]
    skip = scene["skip"]

    def pred(pl):
        b = pl[0] - 256 if pl[0] > 127 else pl[0]
        return b != 0 if b != 9 else pl[1] != 0

    special = None
    if name in ("L1", "L2"):
        for i in lists[0][:max(len(lists[0]) - 1, 0)]:
            id_ = owners[i]["id"]
            if 1 <= id_ <= 10 and scene["players"][id_ - 1] is not None and pred(scene["players"][id_ - 1]):
                special = i; break
    pairs, targets = [], {}

    def add_target(A, B, d):
        id_ = owners[A]["id"]
        if not 1 <= id_ <= 6: return
        lst, cap = ("id11", 256) if owners[B]["id"] == 11 else ("near", 656)
        ents = targets.setdefault((lst, id_ - 1), [])
        if len(ents) < cap: ents.append((B, d))

    def one(A, B):
        oa, ob = owners[A], owners[B]
        if (oa["flags"] | ob["flags"]) & 0x100: return
        d = sum((x - y) ** 2 for x, y in zip(oa["pos"], ob["pos"]))
        if name == "L1" and d < RANGE_SQ_TARGET and oa["kind"] == 0 and ob["flags"] & 0x40:
            add_target(A, B, d)
        s = oa["range"] + ob["range"]
        if not d < s * s: return
        for i, wa in enumerate(oa["recs"]):
            for j, wb in enumerate(ob["recs"]):
                if wb & skip[oa["kind"]] or wa & skip[ob["kind"]]: continue
                if wa & 0x10 or wb & 0x10: continue
                if special is not None and ((name == "L1" and A == special and ob["kind"] in (2, 3, 4, 5)) or
                                            (name == "L2" and B == special and ob["kind"] == 0)):
                    if (wa | wb) & 0x20000000: continue
                pairs.append((A, i, B, j))

    LA = lists[ok]
    if same:
        for x, A in enumerate(LA):
            for B in LA[x + 1:]: one(A, B)
    for A in LA:
        for k in inner:
            for B in lists[k]: one(A, B)
    return pairs, targets


def dispatch_table():
    """Runs 0x80026490 for every (form A, form B) and records the handler calls (bl targets) it makes."""
    class D(C):
        calls = None

        def step(self, pc):
            w = self.r32(pc)
            if (w >> 26) == 18 and (w & 1) and PAIR <= pc < PAIR + 0x500:
                t = w & 0x3FFFFFC
                if t & 0x2000000: t -= 0x4000000
                self.calls.append(((pc + t) & 0xFFFFFFFF, tuple(self.r[3:8])))
                return pc + 4
            return super().step(pc)

    rows = []
    for fa in range(14):
        for fb in range(14):
            c = D(DOL); c.calls = []
            A, B = OWNER_BASE, OWNER_BASE + 0x400
            for o, f in ((A, fa), (B, fb)):
                c.mem[o + 1] = 0; c.mem[o + 0xB] = 1; c.w32(o + 0x10, o + 0x200); c.mem[o + 0x201] = f
            c.call(PAIR, [0x1234, A, A + 0x200, B, B + 0x200], limit=50000)
            names = {A: "A", A + 0x200: "a", B: "B", B + 0x200: "b"}
            hs = [(t, "".join(names.get(x, "?") for x in args[1:5])) for t, args in c.calls if t not in (0x801B973C, 0x801B9788)]
            for t, order in hs:
                rows.append((fa, fb, t, "swap" if order == "BbAa" else "direct"))
    return rows


def check():
    bad = 0
    total = 0
    scenes = [("seed%d" % s, random_scene(s)) for s in range(60)] + [("stress", stress_scene())]
    results = []
    for nm, sc in scenes:
        for ln in LOOPS:
            got = run_loop(sc, ln)
            want = model(sc, ln)
            total += 1
            if got[0] != want[0] or got[1] != want[1]:
                bad += 1
                print("MISMATCH", nm, ln, len(got[0]), len(want[0]))
            results.append((nm, ln, got))
    print("%d scene/loop runs, %d mismatches" % (total, bad))
    return bad, scenes, results


def fmt_scene(nm, sc, results, out):
    out.write("scene %s\n" % nm)
    out.write("skip " + " ".join("%x" % t for t in sc["skip"]) + "\n")
    out.write("players " + " ".join("-" if p is None else "%d:%d" % p for p in sc["players"]) + "\n")
    for i, o in enumerate(sc["owners"]):
        out.write("owner %d kind %d flags %x range %g id %d pos %g %g %g recs %s\n" % (
            i, o["kind"], o["flags"], o["range"], o["id"], o["pos"][0], o["pos"][1], o["pos"][2],
            ",".join("%x" % w for w in o["recs"]) or "-"))
    for nm2, ln, (pairs, targets) in results:
        if nm2 != nm: continue
        out.write("loop %s pairs %d\n" % (ln, len(pairs)))
        for p in pairs: out.write("pair %d.%d %d.%d\n" % p)
        for (lst, s), ents in sorted(targets.items()):
            out.write("target %s %d count %d first %s\n" % (lst, s, len(ents), ",".join("%d:%g" % e for e in ents[:4])))
            out.write("target_last %s %d %d:%g\n" % (lst, s, ents[-1][0], ents[-1][1]))


def main():
    global DOL
    DOL = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(DOL).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "check"
    bad, scenes, results = check()
    if mode == "emit":
        with Path(sys.argv[3]).open("w", newline="\n") as f:
            f.write("# Synthetic expectations from the six collision pair loops run in the Gekko interpreter\n")
            f.write("# (scripts/probe_pair_loops.py): synthetic interpreter numbers, not retail parity.\n")
            f.write("# Handler 0x80026490 is a logging stub in the loop runs; handler effects are not covered.\n")
            f.write("# Scenes are small synthetic descriptions (fixed seeds); no retail data.\n")
            for ln, (a, ok, same, inner) in LOOPS.items():
                f.write("loopdef %s 0x%08X outer %d same %d inner %s\n" % (ln, a, ok, int(same), ",".join(map(str, inner)) or "-"))
            for rows in [dispatch_table()]:
                for fa, fb, t, order in rows:
                    f.write("dispatch %d %d 0x%08X %s\n" % (fa, fb, t, order))
            for nm, sc in scenes:
                if nm == "stress": continue
                fmt_scene(nm, sc, results, f)
            # stress scene is generated by the host test (one owner, 300 id-11 targets) and only summarised
            for nm2, ln, (pairs, targets) in results:
                if nm2 == "stress" and ln == "L1":
                    ents = targets[("id11", 0)]
                    f.write("stress L1 id11 count %d first %d last %d\n" % (len(ents), ents[0][0], ents[-1][0]))
        print("wrote", sys.argv[3])
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
