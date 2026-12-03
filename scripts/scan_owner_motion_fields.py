#!/usr/bin/env python3
"""Static scan of the reference DOL for accesses to the form-9 pair owner motion
fields: position +0x60..0x68, angles +0x6C..0x74, previous position +0x7C..0x84.
Reports per function (split at blr) the load/store sites by displacement.
Usage: python -I scripts/scan_owner_motion_fields.py DOL [OUT.json]
Source observation only; the same displacement on another structure is a false hit."""
import hashlib, json, struct, sys
from collections import defaultdict
SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
d = open(sys.argv[1], "rb").read()
assert hashlib.sha1(d).hexdigest() == SHA1
off = struct.unpack_from(">18I", d, 0); adr = struct.unpack_from(">18I", d, 0x48); sz = struct.unpack_from(">18I", d, 0x90)
FIELDS = {0x60: "pos.x", 0x64: "pos.y", 0x68: "pos.z", 0x6C: "ang.x", 0x70: "ang.y", 0x74: "ang.z",
          0x7C: "prev.x", 0x80: "prev.y", 0x84: "prev.z"}
LS = {32: "lwz", 36: "stw", 48: "lfs", 52: "stfs", 40: "lhz", 44: "sth", 34: "lbz", 38: "stb"}
funcs = defaultdict(lambda: defaultdict(list))
for i in range(0, 8):  # text sections
    if not sz[i]: continue
    start = adr[i]; fn = start
    for a in range(start, start + sz[i], 4):
        x = struct.unpack_from(">I", d, off[i] + a - start)[0]
        op = x >> 26
        if op in LS:
            s = x & 0xFFFF; s = s - 0x10000 if s & 0x8000 else s
            if s in FIELDS:
                funcs[fn][FIELDS[s]].append((a, LS[op], (x >> 16) & 31, op in (36, 52, 44, 38)))
        if x == 0x4E800020: fn = a + 4
out = {}
for fn, fl in funcs.items():
    names = set(fl)
    if {"prev.x", "prev.y", "prev.z"} & names:
        out[hex(fn)] = {k: [(hex(a), m, "r%d" % r) for a, m, r, st in v] for k, v in fl.items()}
print(len(out), "functions touching prev.x/y/z (+0x7C..0x84)")
for k, v in sorted(out.items()):
    print(k, {n: len(s) for n, s in v.items()})
if len(sys.argv) > 2: open(sys.argv[2], "w").write(json.dumps(out, indent=1))
