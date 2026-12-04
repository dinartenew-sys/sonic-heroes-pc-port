#!/usr/bin/env python3
"""Polygon-attribute (collision "material") predicates of the reference DOL run
in the Gekko interpreter on synthetic POLYDATA, compared with the Python model
the host header port/surface_material.hpp mirrors.

The game has no material enum: POLYDATA +0x18 is an opaque bit field and each
query accepts or rejects it with its own mask. This script covers only the
callbacks that are pure functions of that word (the interpreter runs the real
instructions); how a hit is then consumed (water splash, death octree, object
octree forcing attribute 0x2) is static reading and is not exercised here.

Usage: python -I scripts/probe_material_mapping.py DOL [check|emit OUT.txt]
Synthetic inputs only; not retail parity. Output (emit) stays under tests/data.
"""
import hashlib, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v

P = 0x82100000
# (name, DOL address, python model of the returned boolean)
CALLBACKS = [
    ("death_query",      0x80056C38, lambda a: (a & 0x10000) != 0),
    ("water_query",      0x80056C50, lambda a: (a & 0x2) != 0),
    ("support_reject",   0x80089490, lambda a: (a & 0x8002) == 0),
    ("support_reject_b", 0x8008FDF4, lambda a: (a & 0x8002) == 0),
    ("not_water",        0x8008FE08, lambda a: (a & 0x2) == 0),
    ("sphere_reject",    0x801354A4, lambda a: (a & 0x8080) == 0),
    ("triangle_jump",    0x8007DC44, lambda a: (a & 0xC002) == 0 and (a & 0x80000) != 0),
    ("body_reject",      0x800EBAF4, lambda a: (a & 0x8000) == 0),
]


def attributes(seed=12345, n=600):
    rng = random.Random(seed)
    out = [0] + [1 << b for b in range(32)]
    out += [0x8002, 0xC002, 0x8080, 0x80002, 0x90000, 0x8000 | 0x2, 0xFFFFFFFF]
    out += [rng.getrandbits(32) for _ in range(n)]
    # dense low-bit sweep: the masks of interest live in bits 0..19
    out += [rng.getrandbits(20) for _ in range(n)]
    seen, uniq = set(), []
    for a in out:
        if a not in seen:
            seen.add(a); uniq.append(a)
    return uniq


def run(cpu, addr, attr):
    cpu.w32(P + 0x18, attr)
    for off in (0xC, 0x10, 0x14):
        cpu.wf(P + off, 0.0)
    return cpu.call(addr, [P]) & 1


def check(dol):
    cpu = v.Cpu(dol)
    bad, rows = 0, []
    for a in attributes():
        got = [run(cpu, addr, a) for _, addr, _ in CALLBACKS]
        exp = [int(m(a)) for _, _, m in CALLBACKS]
        if got != exp:
            bad += 1
            if bad <= 6:
                print("MISMATCH %08x got %s exp %s" % (a, got, exp))
        rows.append((a, got))
    print("%d attributes x %d callbacks, %d mismatching attributes" % (len(rows), len(CALLBACKS), bad))
    return bad, rows


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    mode = sys.argv[2] if len(sys.argv) > 2 else "check"
    bad, rows = check(dol)
    if mode == "emit":
        out = Path(sys.argv[3])
        with out.open("w", newline="\n") as f:
            f.write("# Synthetic expectations from polygon-attribute callbacks run in the Gekko interpreter\n")
            f.write("# (scripts/probe_material_mapping.py). Not retail parity.\n")
            f.write("# attribute | " + " ".join(n for n, _, _ in CALLBACKS) + "\n")
            for a, got in rows[:400]:
                f.write("%08x | %s\n" % (a, " ".join(map(str, got))))
        print("wrote", out)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
