#!/usr/bin/env python3
"""Hit recording (fn_8003B7C8) and damage (fn_8003B97C) of the reference DOL run
in the Gekko interpreter on randomized synthetic owners/records, compared with
a Python model. These two routines are what the form-9 pair handlers call on
overlap; they are the only damage/hit state the collision code writes.

Usage: python -I scripts/probe_hit_damage.py DOL [check|emit OUT.txt]
Synthetic inputs only; not retail parity. Output (emit) stays under tests/data.
"""
import hashlib, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

HIT, DMG, TEAM = 0x8003B7C8, 0x8003B97C, 0x800419BC
OA, OB = 0x82100000, 0x82110000
RA, RB = 0x82101000, 0x82111000
TABLE_DMG = 0x80241370  # 12 bytes, by owner kind of the defender


def team_index(cpu, n):
    return v.s32(cpu.call(TEAM, [n & 0xFFFFFFFF]))


def build_team_table(cpu):
    return {n: team_index(cpu, n) for n in range(-3, 24)}


def clear(cpu, a, n):
    for k in range(n):
        cpu.mem[a + k] = 0


def put_owner(cpu, o, kind, flags, atk, hp, idx):
    clear(cpu, o, 0x90)
    cpu.mem[o] = kind >> 8; cpu.mem[o + 1] = kind & 255
    cpu.mem[o + 4] = (atk >> 8) & 255; cpu.mem[o + 5] = atk & 255
    cpu.mem[o + 6] = (hp >> 8) & 255; cpu.mem[o + 7] = hp & 255
    cpu.mem[o + 8] = (flags >> 8) & 255; cpu.mem[o + 9] = flags & 255
    cpu.w32(o + 0x78, idx)


def put_rec(cpu, r, push, dmg, word4):
    clear(cpu, r, 0x30)
    cpu.mem[r + 2] = push; cpu.mem[r + 3] = dmg
    cpu.w32(r + 4, word4)


def h16(cpu, a):
    return (cpu.rb(a) << 8) | cpu.rb(a + 1)


def s16(x):
    return x - 65536 if x & 0x8000 else x


# ---- Python model -------------------------------------------------------
def model_damage(tbl, team, kindA, kindB, flagsB, atkA, hpB, idxA, idxB, dmgA, dmgB, w4B):
    """One direction of fn_8003B97C: attacker (owner A, record A) against
    defender (owner B, record B). Returns (flagsB, dmgB, hpB)."""
    level = dmgA & 3
    defense = (dmgB & 0xC) >> 2
    if not (w4B & 0x400): return flagsB, dmgB, hpB
    if level <= defense: return flagsB, dmgB, hpB
    kb = kindB
    t = tbl[kb] if kb < 12 else 0
    if not (t & dmgA): return flagsB, dmgB, hpB   # table byte is sign-extended, 'and' with the full byte
    if kb <= 1 or kb == 9:
        # same team (index mapped by 0x800419BC) of two player-class owners is friendly
        if kindA in (0, 1, 9) and team(idxA) == team(idxB): return flagsB, dmgB, hpB
    if (flagsB & 0x80) and (flagsB & 0x20): return flagsB, dmgB, hpB   # skipped only when both are set
    flagsB |= 0x20
    dmgB |= 0x10
    if w4B & 0x20000: return flagsB, dmgB, hpB
    if w4B & 0x800: hpB = s16((hpB - 1) & 0xFFFF)
    else: hpB = s16((hpB - atkA) & 0xFFFF)
    return flagsB, dmgB, hpB


def random_case(rng):
    return dict(kindA=rng.randrange(0, 12), kindB=rng.randrange(0, 12),
                flagsA=rng.choice([0, 0x20, 0x80, 0xA0, 0x01, 0x11]),
                flagsB=rng.choice([0, 0x20, 0x80, 0xA0, 0x01, 0x11, 0x31]),
                atkA=rng.randrange(-5, 40), hpB=rng.randrange(-5, 100),
                idxA=rng.randrange(0, 12), idxB=rng.randrange(0, 12),
                dmgA=rng.choice([0, 1, 2, 3, 0x12, 0x13, 0x42, 0x81, 0xFF, rng.randrange(256)]),
                dmgB=rng.choice([0, 4, 8, 0xC, 0x10, 0x14, 0x18, rng.randrange(256)]),
                w4A=rng.choice([0, 0x400, 0x800, 0x4000]), w4B=rng.choice([0x400, 0xC00, 0x20400, 0x20C00, 0, 0x800, 0x4400]),
                pushA=rng.choice([0, 1, 0xFF]), pushB=rng.choice([0, 1, 0xFF]))


def run_damage(cpu, c):
    put_owner(cpu, OA, c["kindA"], c["flagsA"], c["atkA"], 50, c["idxA"])
    put_owner(cpu, OB, c["kindB"], c["flagsB"], 0, c["hpB"], c["idxB"])
    put_rec(cpu, RA, c["pushA"], c["dmgA"], c["w4A"])
    put_rec(cpu, RB, c["pushB"], c["dmgB"], c["w4B"])
    cpu.call(DMG, [0, OA, RA, OB, RB])
    return h16(cpu, OB + 8), cpu.rb(RB + 3), s16(h16(cpu, OB + 6)), h16(cpu, OA + 8), cpu.rb(RA + 3), s16(h16(cpu, OA + 6))


def make_cpu(dol):
    cpu = v.Cpu(dol)
    return cpu


def model_both(tbl, team, c):
    """fn_8003B97C handles both directions: A hits B, then B hits A."""
    fB, dB, hB = model_damage(tbl, team, c["kindA"], c["kindB"], c["flagsB"], c["atkA"], c["hpB"],
                              c["idxA"], c["idxB"], c["dmgA"], c["dmgB"], c["w4B"])
    fA, dA, hA = model_damage(tbl, team, c["kindB"], c["kindA"], c["flagsA"], 0, 50,
                              c["idxB"], c["idxA"], c["dmgB"], c["dmgA"], c["w4A"])
    return fB, dB, hB, fA, dA, hA


def check(dol, n=3000, seed=7):
    cpu = make_cpu(dol)
    team_map = build_team_table(cpu)
    team = lambda i: team_map[i if -3 <= i < 24 else 0]
    tbl = [cpu.rb(TABLE_DMG + k) for k in range(12)]
    tbl = [x - 256 if x & 0x80 else x for x in tbl]
    tbl = {k: (tbl[k] & 0xFF) for k in range(12)}
    rng = random.Random(seed)
    bad = 0; hits = 0; rows = []
    for _ in range(n):
        c = random_case(rng)
        got = run_damage(cpu, c)
        # B side receives from A; A side from B (attack of B is its +4)
        c2 = dict(c)
        exp = model_both(tbl, team, c)
        # direction B->A uses attack = owner B +4, which the driver left at zero
        if tuple(got) != tuple(exp):
            bad += 1
            if bad <= 5: print("MISMATCH", c, got, exp)
        elif exp[0] != c["flagsB"] or exp[2] != c["hpB"]: hits += 1
        rows.append((c, got))
    print("damage: %d cases, %d mismatches, %d with an effect" % (n, bad, hits))
    return bad, rows, tbl, team_map


def model_hit(w4A, w4B, flagsA, flagsB, countA, countB, listA, listB, idxA, idxB, ownA, ownB):
    """fn_8003B7C8: record the contact in each owner's 8-entry list (entry = slot
    in this owner's record array, slot in the other's, other owner). A free entry
    has second byte 0xFF. Flag +8 bit 0x01 is set even when the list is full."""
    listA = list(listA); listB = list(listB)
    if not (w4A & 8) and not (w4B & 4):
        flagsA |= 1
        for k in range(8):
            if listA[k] is None:
                listA[k] = (idxA, idxB, ownB); countA += 1; break
    if not (w4B & 8) and not (w4A & 4):
        flagsB |= 1
        for k in range(8):
            if listB[k] is None:
                listB[k] = (idxB, idxA, ownA); countB += 1; break
    return flagsA, flagsB, countA, countB, listA, listB


def run_hit(cpu, c):
    put_owner(cpu, OA, 2, c["flagsA"], 0, 0, 0); put_owner(cpu, OB, 3, c["flagsB"], 0, 0, 0)
    put_rec(cpu, RA, 0, 0, c["w4A"]); put_rec(cpu, RB, 0, 0, c["w4B"])
    # the record index comes from the pointer difference over 0x30
    arrA, arrB = RA - 0x30 * c["idxA"], RB - 0x30 * c["idxB"]
    cpu.w32(OA + 0x10, arrA); cpu.w32(OB + 0x10, arrB)
    cpu.mem[OA + 10] = 0; cpu.mem[OA + 11] = 8; cpu.mem[OB + 10] = 0; cpu.mem[OB + 11] = 8
    cpu.mem[OA + 2] = c["countA"] >> 8; cpu.mem[OA + 3] = c["countA"] & 255
    cpu.mem[OB + 2] = c["countB"] >> 8; cpu.mem[OB + 3] = c["countB"] & 255
    for o, lst in ((OA, c["listA"]), (OB, c["listB"])):
        for i in range(8):
            e = o + 0x14 + 8 * i
            if lst[i] is None: cpu.mem[e] = 0; cpu.mem[e + 1] = 0xFF; cpu.w32(e + 4, 0)
            else: cpu.mem[e] = lst[i][0]; cpu.mem[e + 1] = lst[i][1]; cpu.w32(e + 4, lst[i][2])
    cpu.call(HIT, [0, OA, RA, OB, RB])
    def rl(o):
        out = []
        for i in range(8):
            e = o + 0x14 + 8 * i
            out.append(None if cpu.rb(e + 1) == 0xFF else (cpu.rb(e), cpu.rb(e + 1), cpu.r32(e + 4)))
        return out
    return (h16(cpu, OA + 8), h16(cpu, OB + 8), h16(cpu, OA + 2), h16(cpu, OB + 2), rl(OA), rl(OB))


def check_hit(dol, n=1500, seed=11):
    cpu = make_cpu(dol)
    rng = random.Random(seed); bad = 0
    def rlist():
        k = rng.choice([0, 0, 1, 3, 7, 8])
        out = [(rng.randrange(0, 4), rng.randrange(0, 4), 0x82200000 + 0x100 * rng.randrange(0, 4)) if i < k else None for i in range(8)]
        return out
    for _ in range(n):
        c = dict(w4A=rng.choice([0, 4, 8, 12]), w4B=rng.choice([0, 4, 8, 12]), flagsA=rng.choice([0, 0x20]), flagsB=rng.choice([0, 0x10]),
                 countA=rng.randrange(0, 9), countB=rng.randrange(0, 9), idxA=rng.randrange(0, 5), idxB=rng.randrange(0, 5),
                 listA=rlist(), listB=rlist())
        exp = model_hit(c["w4A"], c["w4B"], c["flagsA"], c["flagsB"], c["countA"], c["countB"], c["listA"], c["listB"],
                        c["idxA"], c["idxB"], OA, OB)
        got = run_hit(cpu, c)
        if tuple(map(str, got)) != tuple(map(str, exp)):
            bad += 1
            if bad <= 4: print("HIT MISMATCH", c, got, exp)
    print("hit recording: %d cases, %d mismatches" % (n, bad))
    return bad


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "check"
    bad, rows, tbl, team_map = check(dol)
    bad += check_hit(dol)
    print('team map', team_map); print('table', tbl)
    if mode == "emit":
        out = Path(sys.argv[3])
        with out.open("w", newline="\n") as f:
            f.write("# Synthetic expectations from fn_8003B97C run in the Gekko interpreter\n")
            f.write("# (scripts/probe_hit_damage.py). Not retail parity.\n")
            f.write("# team " + " ".join("%d:%d" % kv for kv in sorted(team_map.items())) + "\n")
            f.write("# kindA kindB flagsA flagsB atkA hpB idxA idxB dmgA dmgB w4A w4B | flagsB dmgB hpB flagsA dmgA hpA\n")
            for c, g in rows[:1500]:
                f.write("%d %d %d %d %d %d %d %d %d %d %d %d | %d %d %d %d %d %d\n" % (
                    c["kindA"], c["kindB"], c["flagsA"], c["flagsB"], c["atkA"], c["hpB"], c["idxA"], c["idxB"],
                    c["dmgA"], c["dmgB"], c["w4A"], c["w4B"], *g))
        print("wrote", out)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
