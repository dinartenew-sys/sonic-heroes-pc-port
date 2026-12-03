"""Reproduce the initial per-character form-9 dimensions from the local DOL.

Reads the hash-verified reference DOL statically (no execution): the twelve
constructors' parameter-row indices, the 0x84-stride parameter table at
0x80241560 (+0x70/+0x80), and the two pooled factors used by the reset helper
fn_8003FBD8 (first record dims a, b, and c = k1 * (a * k2)). Values go only to
an ignored report. Usage: python -I scripts/audit_character_shape_parameters.py DOL REPORT.json
"""
import hashlib, json, struct, sys
from pathlib import Path

SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
CTORS = {0x80088ADC: 0, 0x80072610: 1, 0x8007CC84: 2, 0x8008873C: 3, 0x800721F0: 4, 0x8007C82C: 5,
         0x80088398: 6, 0x80071E04: 7, 0x8007C480: 8, 0x80087FE4: 9, 0x80071968: 10, 0x8007C0A4: 11}
NAMES = ["Sonic", "Knuckles", "Tails", "Shadow", "Omega", "Rouge", "Amy", "Big", "Cream", "Espio", "Vector", "Charmy"]
d = Path(sys.argv[1]).read_bytes()
assert hashlib.sha1(d).hexdigest() == SHA1, "DOL hash mismatch"
off = struct.unpack_from(">18I", d, 0); adr = struct.unpack_from(">18I", d, 0x48); sz = struct.unpack_from(">18I", d, 0x90)
def rd(a, n):
    for o, A, S in zip(off, adr, sz):
        if S and A <= a < A + S: return d[o + a - A:o + a - A + n]
    raise ValueError(hex(a))
f32 = lambda a: struct.unpack(">f", rd(a, 4))[0]
w32 = lambda a: struct.unpack(">I", rd(a, 4))[0]
r2 = 0x80434FA0
assert w32(0x800054F0) == 0x3C408043 and w32(0x800054F4) == 0x60424FA0
# reset helper shape: lfs f2,-32320(r2); lfs f0,-32316(r2)
assert w32(0x8003FC24) == 0xC04281C0 and w32(0x8003FC2C) == 0xC00281C4
k1, k2 = f32(r2 - 32320), f32(r2 - 32316)
rows = []
for ctor, idx in sorted(CTORS.items(), key=lambda kv: kv[1]):
    # constructors store `li r0,idx` then stb to +0x761 and +0x763
    hits = [a for a in range(ctor, ctor + 0x300, 4) if w32(a) == 0x38000000 | idx and w32(a + 4) == 0x981F0761 and w32(a + 8) == 0x981F0763]
    assert len(hits) == 1, (hex(ctor), idx)
    row = 0x80241560 + 0x84 * idx
    a, b = f32(row + 0x70), f32(row + 0x80)
    rows.append({"index": idx, "name": NAMES[idx], "constructor": hex(ctor), "dim_a": a, "dim_b": b, "dim_c": k1 * (a * k2)})
# Pooled constants read by the three class update functions (r2-relative).
CONST = {"flight_a_special": -30976, "flight_b_charmy_add": -30996, "speed_a_special": -30640,
         "power_a_special": -31308, "power_b_idx4_a": -31364, "power_b_idx7_a": -31332,
         "power_b_idx7_b": -31280, "power_b_idx10_a": -31308}
# Instruction words that define the reconstructed branch structure.
GUARDS = {0x8007A31C: 0xD01F0018, 0x8007A3C8: 0xD01F0014, 0x8007A3D4: 0xD01F0014,
          0x800868D4: 0xD01F0014, 0x800868E0: 0xD01F0014, 0x8006F8C4: 0xD01F0014,
          0x8006F8D0: 0xD01F0014, 0x8007A304: 0x2C00000B, 0x8006F928: 0x2C000007,
          0x8006F934: 0x2C000004, 0x8006F940: 0x2C00000A}
for a, w in GUARDS.items():
    assert w32(a) == w, hex(a)
update = {k: f32(r2 + v) for k, v in CONST.items()}
text = json.dumps({"dol_sha1": SHA1, "k1": k1, "k2": k2, "characters": rows, "update_constants": update}, indent=1)
if len(sys.argv) > 2: Path(sys.argv[2]).write_text(text)
print(f"{len(rows)} constructor rows verified; distinct (a,b) pairs: {len({(r['dim_a'], r['dim_b']) for r in rows})}")
