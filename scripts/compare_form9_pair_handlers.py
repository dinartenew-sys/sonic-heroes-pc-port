#!/usr/bin/env python3
"""Pattern census of the form-9 pair handlers in the reference DOL.

Usage: python -I scripts/compare_form9_pair_handlers.py DOL [REPORT.json]
Counts are static instruction patterns, not behaviour. Report goes under an
ignored path such as build/pairs/.
"""
import collections, hashlib, json, re, struct, subprocess, sys
from pathlib import Path

SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
HANDLERS = {
    "9/0": (0x800308F0, 0x8DC), "9/1 push": (0x80039D48, 0xA68),
    "9/1 nopush": (0x8002FD44, 0xBAC), "9/2": (0x80037490, 0xF14),
    "9/3": (0x800361FC, 0x1294), "9/4": (0x800383A4, 0x19A4),
    "9/5": (0x800342CC, 0xF24), "9/6": (0x800311CC, 0x1344),
    "9/7": (0x80032ADC, 0x17F0), "9/8": (0x8002C4C4, 0xE74),
    "9/9": (0x8003A7B0, 0x84C), "9/10": (0x800282DC, 0x434),
    "9/11": (0x8002B11C, 0x13A8), "9/12": (0x800351F0, 0x100C),
    "9/13": (0x80032510, 0x5CC),
}
HIT = "0x8003b7c8"


def main():
    dol = Path(sys.argv[1])
    data = dol.read_bytes()
    if hashlib.sha1(data).hexdigest() != SHA1:
        sys.exit("wrong DOL hash")
    lister = Path(__file__).with_name("ppc_dol_disasm.py")
    rows = {}
    for name, (addr, size) in HANDLERS.items():
        out = subprocess.run([sys.executable, "-I", str(lister), str(dol),
                              hex(addr), hex(addr + size)],
                             capture_output=True, text=True, check=True).stdout
        lines = out.splitlines()
        offset_writes = sum(bool(re.search(r"stfs f\d+,(96|100|104)\(r\d+\)", l)) and "(r1)" not in l for l in lines)
        table_writes = sum(bool(re.search(r"stfs f\d+,(72|76|80)\(r3\)", l)) for l in lines)
        hits = sum(f" bl {HIT}" in l for l in lines)
        rot = sum(" bl 0x80195790" in l for l in lines)
        flags = collections.Counter(re.search(r"ori r0,r0,(0x\w+)", l)[1] for l in lines if "ori r0,r0," in l)
        rows[name] = dict(addr=hex(addr), hits=hits, offset_stores=offset_writes,
                          object_table_stores=table_writes, rotation_calls=rot,
                          flag_ors=dict(flags))
    for n, r in rows.items():
        print(f"{n:11s} hits={r['hits']:2d} offset_stores={r['offset_stores']:2d} "
              f"table_stores={r['object_table_stores']:2d} rot={r['rotation_calls']:2d} flags={r['flag_ors']}")
    if len(sys.argv) > 2:
        Path(sys.argv[2]).parent.mkdir(parents=True, exist_ok=True)
        Path(sys.argv[2]).write_text(json.dumps(rows, indent=1))


main()
