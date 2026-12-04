"""SET record -> object entry lookup (the factory step), run in the Gekko interpreter on
the reference DOL (SHA-1 asserted) with synthetic tables. Source observation, not retail
parity: the stage RELs' real entry tables are not loaded here.

Segment under test: fn_800595BC at 0x80059AAC..0x80059B28 (the same loop is repeated at
0x80059C5C and 0x8005A17C). It clears two flag bits of the SET record (+0x18), stores the
record in the current-record global (r13-27344), walks the null-terminated entry-pointer
list at *(r13-27360) comparing each entry halfword +0x1C with the record halfword +0x28,
and calls entry+0xC through the index found (-1 when absent: the word before the list).

Usage: python -I scripts/probe_set_factory.py DOL check|emit [OUT]"""
import hashlib, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
START, CALL = 0x80059AAC, 0x80059B28
R13 = 0x80432D60
LIST_PTR = (R13 - 27360) & 0xFFFFFFFF   # pointer to the entry-pointer list
CUR_REC = (R13 - 27344) & 0xFFFFFFFF    # current SET record global
REC, TABLE, ENTRIES = 0x82200000, 0x82210000, 0x82220000
FLAG_CLEAR = 0x40 | 0x08000000
MASK32 = 0xFFFFFFFF


class ProbeCpu(v.Cpu):
    """lwzx with a 32-bit wrapped effective address (the shared interpreter does not wrap it,
    and the index -1 path adds 0xFFFFFFFC)."""

    def step(self, pc):
        w = self.r32(pc)
        if (w >> 26) == 31 and ((w >> 1) & 0x3FF) == 23:
            rd, ra, rb = (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
            ea = ((self.r[ra] if ra else 0) + self.r[rb]) & MASK32
            self.r[rd] = self.r32(ea)
            return pc + 4
        return super().step(pc)


class Rig:
    def __init__(self, dol):
        self.cpu = c = ProbeCpu(dol)
        c.hooks[CALL] = self.on_call
        self.called = None

    def on_call(self, c):
        self.called = (c.r[3], c.r[12])
        c.lr = v.STOP

    def run(self, ids, rec_id, rec_flags, sentinel_create=0x80123450):
        """ids: entry ids in list order. Returns dict of observations."""
        c = self.cpu
        # list of entry pointers, null terminated, with one sentinel entry word before it
        sentinel = ENTRIES + 0x1000
        c.w32(sentinel + 0xC, sentinel_create)
        c.w32(TABLE - 4, sentinel)
        for i, eid in enumerate(ids):
            e = ENTRIES + 0x30 * i
            c.mem[e + 0x1C] = (eid >> 8) & 0xFF
            c.mem[e + 0x1D] = eid & 0xFF
            c.w32(e + 0xC, 0x80200000 + 0x10 * i)
            c.w32(TABLE + 4 * i, e)
        c.w32(TABLE + 4 * len(ids), 0)
        c.w32(LIST_PTR, TABLE)
        c.w32(CUR_REC, 0)
        c.w32(REC + 0x18, rec_flags)
        c.mem[REC + 0x28] = (rec_id >> 8) & 0xFF
        c.mem[REC + 0x29] = rec_id & 0xFF
        c.r[31] = REC
        c.r[5] = TABLE
        self.called = None
        c.call(START, [], limit=5000)
        return {"called": self.called, "flags": c.r32(REC + 0x18), "cur": c.r32(CUR_REC)}


def model(ids, rec_id, rec_flags, sentinel_create=0x80123450):
    idx = next((i for i, e in enumerate(ids) if e == rec_id), -1)
    create = 0x80200000 + 0x10 * idx if idx >= 0 else sentinel_create
    return {"index": idx, "create": create, "flags": rec_flags & ~FLAG_CLEAR & MASK32, "cur": REC}


def check_one(rig, ids, rec_id, rec_flags):
    o = rig.run(ids, rec_id, rec_flags)
    m = model(ids, rec_id, rec_flags)
    assert o["called"] is not None, "call hook not reached"
    ok = (o["called"][1] == m["create"] and o["flags"] == m["flags"] and o["cur"] == m["cur"])
    if m["index"] >= 0:
        ok = ok and o["called"][0] == ENTRIES + 0x30 * m["index"]
    return ok, o, m


def main():
    dol_path, mode = sys.argv[1], sys.argv[2]
    dol = open(dol_path, "rb").read()
    assert hashlib.sha1(dol).hexdigest() == SHA1, "DOL hash mismatch"
    rig = Rig(dol)
    rng = random.Random(0x5E7F)
    rows, bad = [], 0
    fixed = [
        ([3, 1, 5, 0x207], 3), ([3, 1, 5, 0x207], 0x207), ([3, 1, 5, 0x207], 9),
        ([7, 7, 7], 7), ([], 4), ([0x909], 0x909), ([1, 2, 3, 4, 5, 6, 7, 8], 8),
    ]
    cases = [(ids, rid, 0xFFFFFFFF) for ids, rid in fixed]
    for _ in range(40):
        n = rng.randrange(0, 12)
        ids = [rng.choice([rng.randrange(0, 40), rng.randrange(0, 0x1500)]) for _ in range(n)]
        rid = rng.choice(ids) if ids and rng.random() < 0.7 else rng.randrange(0, 0x1500)
        cases.append((ids, rid, rng.getrandbits(32)))
    for ids, rid, fl in cases:
        ok, o, m = check_one(rig, ids, rid, fl)
        if not ok:
            bad += 1
            print("MISMATCH", ids, hex(rid), hex(fl), o, m)
        rows.append((ids, rid, fl, m))
    print(f"{len(rows)} rows, {bad} mismatches")
    if mode == "emit":
        out = Path(sys.argv[3])
        lines = ["# SET record -> object entry lookup, synthetic interpreter numbers, not retail parity.",
                 f"# DOL SHA-1 {SHA1}; fn_800595BC loop 0x80059AAC..0x80059B28.",
                 "# row: lookup <flags_in_hex> <record_id_hex> <found_index|-1> <flags_out_hex> <ids_hex...>"]
        for ids, rid, fl, m in rows[:len(fixed)]:
            lines.append(f"lookup {fl:08X} {rid:X} {m['index']} {m['flags']:08X} " + " ".join(f"{i:X}" for i in ids))
        out.write_text("\n".join(lines) + "\n")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
