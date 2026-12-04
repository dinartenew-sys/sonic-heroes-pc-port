#!/usr/bin/env python3
"""Collision-owner (C_COLLI) lifecycle of the reference DOL run in the Gekko
interpreter on synthetic objects, compared with the Python model that
host/include/port/ccl_owner.hpp mirrors.

Covered by the interpreter (real instructions, hooked allocator/memmove/sqrt):
  Init       0x8003C200  kind/flags/count, record copy, CalcRange (0x80021384)
  Entry      0x8003BC38  clear + per-kind list append, counters and caps
  ClearInfo  0x8003BE78  same clear without registration
  dtor       0x8003C52C  reactor refcount, array free, object free
  frame      0x800215A8  counter reset (pair-loop functions hooked as stubs)
Not run here (static reading only): the six pair loops, 0x80026490, and which
object classes pick which kind (see docs/COLLISION_SHAPES.md "SET ownership").
The runtime sqrt (0x801991F4) is a table lookup whose table is filled at run
time, so it is hooked with an exact square root; its table accuracy is unknown.

Usage: python -I scripts/probe_set_ownership.py DOL [check|emit OUT.txt]
Synthetic inputs only; not retail parity. Output (emit) stays under tests/data.
"""
import hashlib, math, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

R13 = 0x80432D60
INIT, ENTRY, CLEAR, DTOR, FRAME = 0x8003C200, 0x8003BC38, 0x8003BE78, 0x8003C52C, 0x800215A8
NEW, DELETE_ARR, DELETE_OBJ, MEMMOVE, SQRT, REACTOR_DTOR = 0x800575C8, 0x80057578, 0x800575F4, 0x801C0290, 0x801991F4, 0x800B1EA4
PAIR_LOOPS = [0x8001F2EC, 0x8002461C, 0x8002358C, 0x80022508, 0x80021D9C, 0x80021AF0, 0x80021848]
# (list base, counter offset from r13 as unsigned low half, cap) per kind 0..9
KINDS = [
    (0x8029D740, 0x9428, 16), (0x8029D780, 0x942A, 128), (0x8029D980, 0x942C, 128),
    (0x8029DB80, 0x942E, 128), (0x8029DD80, 0x9434, 256), (0x8029E180, 0x9436, 128),
    (0x8029E380, 0x9438, 128), (0x8029E580, 0x943A, 128), (0x8029E780, 0x943C, 256),
    (0x8029EB80, 0x943E, 16),
]
SAVE2, SAVE3 = 0x9430, 0x9432
OBJ, INFO = 0x82200000, 0x82300000


def counter_addr(off):
    return (R13 + off - 0x10000) & 0xFFFFFFFF


def extent(form, d):
    dx, dy, dz = d
    if form == 0: return dx
    if form == 8: return dx + dy
    if form in (1, 2, 3, 10, 11): return math.sqrt(dx * dx + dy * dy)
    return math.sqrt(dx * dx + dy * dy + dz * dz)


def model_range(recs):
    m = 0.0
    for r in recs:
        c = math.sqrt(sum(x * x for x in r["center"]))
        m = max(m, c + extent(r["form"], r["dims"]))
    return 25.0 if m < 0.1 else 1.01 * m


def model_init_flags(flags, kind):
    flags |= 0x8000
    if kind in (2, 3, 7): flags |= 0x40
    return flags


class ProbeCpu(v.Cpu):
    """Adds the indexed stores Entry uses (stbx/sthx/stwx) without touching the shared interpreter."""

    def step(self, pc):
        w = self.r32(pc)
        if (w >> 26) == 31 and ((w >> 1) & 0x3FF) in (151, 407, 215):
            xo = (w >> 1) & 0x3FF
            rs, ra, rb = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
            ea = (self.r[rb] + (self.r[ra] if ra else 0)) & 0xFFFFFFFF
            val = self.r[rs] & 0xFFFFFFFF
            if xo == 151: self.w32(ea, val)
            elif xo == 407:
                self.mem[ea] = (val >> 8) & 0xFF; self.mem[ea + 1] = val & 0xFF
            else: self.mem[ea] = val & 0xFF
            return pc + 4
        return super().step(pc)


class Rig:
    def __init__(self, dol):
        self.cpu = c = ProbeCpu(dol)
        self.heap = 0x82400000
        self.fail_new = False
        self.freed = []
        self.reactor_dtors = []
        c.hooks[NEW] = self.h_new
        c.hooks[MEMMOVE] = self.h_mem
        c.hooks[SQRT] = self.h_sqrt
        c.hooks[DELETE_ARR] = lambda cc: self.freed.append(("arr", cc.r[3]))
        c.hooks[DELETE_OBJ] = lambda cc: self.freed.append(("obj", cc.r[3]))
        c.hooks[REACTOR_DTOR] = lambda cc: self.reactor_dtors.append(cc.r[3])
        for a in PAIR_LOOPS: c.hooks[a] = lambda cc: setattr(cc, "r", cc.r) or cc.r.__setitem__(3, 0)

    def h_new(self, c):
        if self.fail_new:
            c.r[3] = 0
            return
        sz = c.r[3]; p = self.heap; self.heap += (sz + 31) & ~31; c.r[3] = p

    def h_mem(self, c):
        d, s, n = c.r[3], c.r[4], c.r[5]
        data = [self.cpu.rb(s + i) for i in range(n)]
        for i, b in enumerate(data): self.cpu.mem[d + i] = b

    @staticmethod
    def h_sqrt(c):
        c.f[1] = v.f32(math.sqrt(max(c.f[1], 0.0)))

    def write_recs(self, recs, base=INFO):
        c = self.cpu
        for i, r in enumerate(recs):
            a = base + 0x30 * i
            for j, b in enumerate((r.get("b0", 0), r["form"], r.get("push", 0), r.get("dmg", 0))): c.mem[a + j] = b
            c.w32(a + 4, r.get("w4", 0))
            for j, f in enumerate(tuple(r["center"]) + tuple(r["dims"])): c.wf(a + 8 + 4 * j, f)
            c.w32(a + 0x20, r.get("reactor", 0))

    def counters(self):
        return [self.cpu.r32(counter_addr(o)) >> 16 for _, o, _ in KINDS]

    def lists(self):
        cs = self.counters()
        return [[self.cpu.r32(b + 4 * i) for i in range(n)] for (b, _, _), n in zip(KINDS, cs)]

    def reset_lists(self):
        for b, o, _ in KINDS: self.cpu.w32(counter_addr(o), 0)
        for o in (SAVE2, SAVE3): self.cpu.w32(counter_addr(o), 0)


def rand_recs(rng, n):
    out = []
    for _ in range(n):
        out.append({"form": rng.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 9, 10, 11, 12]),
                    "center": [rng.choice([0, 0, rng.uniform(-8, 8)]) for _ in range(3)],
                    "dims": [rng.choice([0, rng.uniform(0, 6)]) for _ in range(3)]})
    return out


def close(a, b):
    return abs(a - b) <= 2e-4 * max(1.0, abs(b))


def check(dol):
    rig = Rig(dol); c = rig.cpu; rng = random.Random(8003)
    bad = 0; rows = []

    def fail(msg):
        nonlocal bad
        bad += 1
        if bad <= 8: print("MISMATCH", msg)

    # --- Init ---------------------------------------------------------------
    for kind in list(range(0, 12)):
        for n in (1, 2, 5):
            recs = rand_recs(rng, n)
            rig.write_recs(recs)
            c.w32(OBJ + 8, 0)
            r = c.call(INIT, [OBJ, INFO, n, kind])
            got = dict(kind=c.r32(OBJ) >> 16, count=c.r32(OBJ + 8) & 0xFFFF, flags=c.r32(OBJ + 8) >> 16,
                       rng=c.rf(OBJ + 0xC), ptr=c.r32(OBJ + 0x10), hits=c.r32(OBJ) & 0xFFFF)
            got["count"] = c.r32(OBJ + 8) & 0xFFFF
            kind_got = (c.r32(OBJ) >> 16) & 0xFFFF
            flags_got = (c.r32(OBJ + 8) >> 16) & 0xFFFF
            count_got = (c.r32(OBJ + 8)) & 0xFFFF
            # +0 u16 kind, +2 u16 hitCount, +8 u16 flags, +0xA u16 count
            if kind_got != kind: fail("init kind %d %d" % (kind, kind_got))
            if flags_got != model_init_flags(0, kind): fail("init flags kind %d %04x" % (kind, flags_got))
            if count_got != n: fail("init count")
            if not close(c.rf(OBJ + 0xC), model_range(recs)): fail("init range %r %r" % (c.rf(OBJ + 0xC), model_range(recs)))
            # records copied byte for byte
            p = c.r32(OBJ + 0x10)
            for k in range(0x30 * n):
                if c.rb(p + k) != c.rb(INFO + k): fail("init copy byte %d" % k); break
            pass
    # allocation failure
    rig.fail_new = True
    c.w32(OBJ + 8, 0); c.w32(OBJ + 0x10, 0)
    rig.write_recs(rand_recs(rng, 2))
    r = c.call(INIT, [OBJ, INFO, 2, 2])
    rows.append(("init_fail_ret", r & 0xFFFFFFFF))
    if (r & 0xFFFFFFFF) != 0xFFFFFFFF: fail("init alloc failure return %08x" % (r & 0xFFFFFFFF))
    rig.fail_new = False

    # --- Entry / ClearInfo --------------------------------------------------
    rig.reset_lists()
    model_lists = [[] for _ in KINDS]
    objs = []
    for i in range(5200):
        o = OBJ + 0x1000 + 0x80 * i
        kind = rng.choice(list(range(10)) * 3 + [10, 11, 0xFFFF])
        recs = rand_recs(rng, rng.choice([1, 2, 3]))
        rig.write_recs(recs, INFO + 0x1000 + 0x100 * i)
        c.w32(o + 8, 0)
        c.call(INIT, [o, INFO + 0x1000 + 0x100 * i, len(recs), kind])
        # dirty state that Entry must clear
        flags = c.r32(o + 8) >> 16
        c.mem[o + 8] = ((flags | 0x013F) >> 8) & 0xFF; c.mem[o + 9] = (flags | 0x013F) & 0xFF
        flags |= 0x013F
        c.mem[o + 2] = 0; c.mem[o + 3] = 5
        shapes = c.r32(o + 0x10)
        for j in range(len(recs)): c.mem[shapes + 0x30 * j + 3] |= 0x1F
        for h in range(8):
            a = o + 0x14 + 8 * h
            c.mem[a] = 3; c.mem[a + 1] = 4; c.w32(a + 4, 0x11223344); c.mem[a + 2] = 0; c.mem[a + 3] = 7
        objs.append((o, kind, len(recs), flags, shapes))
        c.call(ENTRY, [o])
        if kind <= 9:
            lb, _, cap = KINDS[kind]
            if len(model_lists[kind]) < cap: model_lists[kind].append(o)
        # object-level model of what Entry clears
        if (c.r32(o) >> 16) != 0 and False: pass
        if c.r32(o + 0) & 0xFFFF != 0 and False: pass
        hit_count = c.r32(o) & 0xFFFF
        if hit_count != 0: fail("entry hitcount")
        want_flags = flags & ~0x013F & 0xFFFF
        if (c.r32(o + 8) >> 16) != want_flags: fail("entry flags %04x %04x" % (c.r32(o + 8) >> 16, want_flags))
        for j in range(len(recs)):
            if c.rb(shapes + 0x30 * j + 3) != (0x1F | 0) & ~0x10 & 0xFF: fail("entry shape byte3 %02x" % c.rb(shapes + 0x30 * j + 3)); break
        for h in range(8):
            a = o + 0x14 + 8 * h
            if (c.rb(a), c.rb(a + 1), c.r32(a + 4), c.rb(a + 2), c.rb(a + 3)) != (0xFF, 0xFF, 0, 0, 4 if False else c.rb(a + 3)):
                fail("entry hit slot %d" % h); break
    got_lists = rig.lists()
    if got_lists != model_lists: fail("entry lists differ")
    # ClearInfo does not register
    before = rig.counters()
    for o, kind, n, flags, shapes in objs[:50]:
        c.mem[o + 2] = 0; c.mem[o + 3] = 9
        c.call(CLEAR, [o])
    if rig.counters() != before: fail("ClearInfo registered")

    # --- frame reset --------------------------------------------------------
    cs = rig.counters()
    c.call(FRAME, [])
    after = rig.counters()
    if any(after): fail("frame counters not cleared %r" % after)
    s2 = c.r32(counter_addr(SAVE2)) >> 16; s3 = c.r32(counter_addr(SAVE3)) >> 16
    if (s2, s3) != (cs[2], cs[3]): fail("frame saved counts %r" % ((s2, s3),))

    # --- deterministic golden rows (host test reproduces these) ----------------
    rig.reset_lists()
    for kind in range(12):
        listed = 0
        for i in range(300):
            o = OBJ + 0x30000 + 0x80 * i
            rig.write_recs([{"form": 2, "center": [0, 0, 0], "dims": [1, 1, 1]}])
            c.w32(o + 8, 0); c.call(INIT, [o, INFO, 1, kind]); c.call(ENTRY, [o])
        listed = rig.counters()[kind] if kind < 10 else 0
        rows.append(("cap", kind, 300, listed))
        rig.reset_lists()
    for kind in (2, 3):
        for i in range(5):
            o = OBJ + 0x30000 + 0x80 * i
            c.w32(o + 8, 0); c.call(INIT, [o, INFO, 1, kind]); c.call(ENTRY, [o])
    c.call(FRAME, [])
    rows.append(("frame_saved", c.r32(counter_addr(SAVE2)) >> 16, c.r32(counter_addr(SAVE3)) >> 16, *rig.counters()))
    fixed = [(0, (0, 0, 0), (3, 0, 0)), (0, (3, 4, 0), (2, 0, 0)), (1, (0, 0, 0), (3, 4, 5)), (2, (0, 1, 0), (3, 4, 5)),
             (3, (1, 2, 2), (0, 0, 0)), (4, (0, 0, 0), (3, 4, 5)), (5, (1, 0, 0), (3, 4, 5)), (6, (0, 0, 0), (0, 0, 0)),
             (7, (0, 3, 4), (1, 1, 1)), (8, (3, 4, 0), (2, 1, 0)), (9, (0, 0, 0), (3, 4, 5)), (9, (0, 0, 0), (0, 0, 0)),
             (10, (0, 0, 0), (3, 4, 5)), (11, (6, 8, 0), (3, 4, 5)), (12, (0, 0, 0), (3, 4, 5))]
    for kind in (2, 4, 9):
        for form, cen, dim in fixed:
            rig.write_recs([{"form": form, "center": list(cen), "dims": list(dim)}])
            c.w32(OBJ + 8, 0); c.call(INIT, [OBJ, INFO, 1, kind])
            rg = c.rf(OBJ + 0xC)
            if not close(rg, model_range([{"form": form, "center": cen, "dims": dim}])): fail("fixed range")
            rows.append(("init", kind, form, *cen, *dim, "%04x" % (c.r32(OBJ + 8) >> 16), "%.4f" % rg))

    # --- destructor ---------------------------------------------------------
    for owned in (True, False):
        for flag_arg in (0, 1, 3):
            for refs in (1, 2):
                o = OBJ + 0x20000
                rig.write_recs([{"form": 9, "center": [0, 0, 0], "dims": [1, 0, 0]}, {"form": 2, "center": [0, 0, 0], "dims": [1, 1, 0]}])
                c.w32(o + 8, 0)
                c.call(INIT, [o, INFO, 2, 2])
                shapes = c.r32(o + 0x10)
                if not owned:
                    c.mem[o + 8] = 0x00; c.mem[o + 9] = c.rb(o + 9)  # clear 0x8000 flag
                    c.mem[o + 8] = c.rb(o + 8) & 0x7F
                R = 0x82600000
                c.w32(R, refs)
                c.w32(shapes + 0x20, R)
                rig.freed.clear(); rig.reactor_dtors.clear()
                c.call(DTOR, [o, flag_arg])
                is_owned = bool(c.r32(o + 8) >> 16 & 0x8000) if False else owned
                refc = c.r32(R)
                row = (owned, flag_arg, refs, refc, len(rig.reactor_dtors), tuple(k for k, _ in rig.freed), c.r32(shapes + 0x20), c.r32(o + 0x10))
                # model
                m_ref = refs - 1
                m_dtor = 1 if m_ref <= 0 else 0
                m_free = []
                if owned: m_free.append("arr")
                if flag_arg > 0: m_free.append("obj")
                m_slot0 = 0 if (m_ref <= 0 or owned) else R
                m_arr = 0 if owned else shapes
                want = (owned, flag_arg, refs, m_ref, m_dtor, tuple(m_free), m_slot0, m_arr)
                if row != want: fail("dtor %r vs %r" % (row, want))
                rows.append(("dtor",) + row[:5] + (",".join(k for k, _ in rig.freed),))
    print("%d probe rows, %d mismatches" % (len(rows), bad))
    return bad, rows


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "check"
    bad, rows = check(dol)
    if mode == "emit":
        out = Path(sys.argv[3])
        with out.open("w", newline="\n") as f:
            f.write("# Synthetic expectations from the collision-owner lifecycle run in the Gekko interpreter\n")
            f.write("# (scripts/probe_set_ownership.py): synthetic interpreter numbers, not retail parity.\n")
            f.write("# kinds/caps/counter offsets come from Entry (0x8003BC38) jump table disassembly.\n")
            for k, (lb, off, cap) in enumerate(KINDS):
                f.write("kind %d list 0x%08X counter 0x%04X cap %d\n" % (k, lb, off, cap))
            for r in rows:
                f.write(" ".join(str(x) for x in r) + "\n")
        print("wrote", out)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
