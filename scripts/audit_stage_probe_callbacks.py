"""Audit the moving-sphere polygon callbacks fn_800E59D0 and fn_800E57CC.

Reads the locally supplied NA revision-0 DOL (SHA-1 checked). It reports the
two callback constants and finds every lis/addi pointer load of each callback,
plus the next `bl` that follows it. Static byte inspection only: no code is
executed, and no DOL bytes are written to the report beyond addresses and the
two scalar constants. Usage: python -I scripts/audit_stage_probe_callbacks.py DOL [REPORT.json]
"""
import hashlib
import json
import struct
import sys
from pathlib import Path

DOL_SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
CALLBACKS = {"fn_800E59D0": 0x800E59D0, "fn_800E57CC": 0x800E57CC}
SWEEP = 0x80054900  # OCTREE::DetectMovingSphereCollisionWithPolygons
CONSTANTS = {"lbl_8042E254": 0x8042E254, "lbl_8042E278": 0x8042E278}


def main():
    path = Path(sys.argv[1])
    data = path.read_bytes()
    if hashlib.sha1(data).hexdigest() != DOL_SHA1:
        raise SystemExit("Reference DOL hash mismatch")
    off = struct.unpack_from(">18I", data, 0)
    adr = struct.unpack_from(">18I", data, 0x48)
    size = struct.unpack_from(">18I", data, 0x90)

    def word(a):
        for o, A, S in zip(off, adr, size):
            if S and A <= a < A + S:
                return struct.unpack_from(">I", data, o + a - A)[0]
        raise ValueError(hex(a))

    def bl_target(pc, w):
        if w >> 26 != 18 or not w & 1 or w & 2:
            return None
        li = w & 0x3FFFFFC
        if li & 0x2000000:
            li -= 0x4000000
        return (pc + li) & 0xFFFFFFFF

    report = {"dol_sha1": DOL_SHA1, "constants": {}, "sites": {}}
    for name, a in CONSTANTS.items():
        report["constants"][name] = struct.unpack(">f", struct.pack(">I", word(a)))[0]
    for name, target in CALLBACKS.items():
        hi, lo = target >> 16, target & 0xFFFF
        sites = []
        for o, A, S in zip(off[:7], adr[:7], size[:7]):
            for i in range(0, S - 4, 4):
                w = struct.unpack_from(">I", data, o + i)[0]
                n = struct.unpack_from(">I", data, o + i + 4)[0]
                if w >> 26 == 15 and w & 0xFFFF == hi and n >> 26 == 14 and n & 0xFFFF == lo:
                    pc = A + i
                    call = next((pc + 8 + 4 * k for k in range(8)
                                 if bl_target(pc + 8 + 4 * k, word(pc + 8 + 4 * k))), None)
                    sites.append({"load": hex(pc), "next_call": hex(call) if call else None,
                                  "call_target": hex(bl_target(call, word(call))) if call else None,
                                  "is_sweep": bool(call) and bl_target(call, word(call)) == SWEEP})
        report["sites"][name] = sites
    text = json.dumps(report, indent=2)
    print(text)
    if len(sys.argv) > 2:
        Path(sys.argv[2]).write_text(text)


main()
