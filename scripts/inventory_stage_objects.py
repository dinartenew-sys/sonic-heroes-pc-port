#!/usr/bin/env python3
"""Lists the SET object types a stage layout uses, with their class names from the pinned reconstruction.

Reads the SET layout files of one stage selection (0x30-byte slots, object id = big-endian u16 at +0x28; a zero id
is an unused slot; docs/SET_LAYOUT.md) and the 279 `upstream/src/rel/*_register.cpp` records, whose
`unk1C` (ObjectEntry +0x1C) is the SET object id (docs/COLLISION_SHAPES.md, SET object ownership). Prints one line
per object id: count per file, class file stem and the module the register comment names. Ids without a register
record are reported as unknown. Static reading only: counts are placements, not spawned objects.

The output names original object classes and counts placements, so it stays in build/local-reports/.

Usage: python -I scripts/inventory_stage_objects.py UPSTREAM_DIR LAYOUT.bin [LAYOUT.bin ...]
"""
import re, struct, sys
from collections import Counter
from pathlib import Path

SLOTS, SLOT = 2048, 0x30


def register_table(upstream):
    table = {}
    for f in sorted(Path(upstream, "src", "rel").glob("*_register.cpp")):
        text = f.read_text(errors="replace")
        m = re.search(r"unk1C = ([0-9A-Fa-fx]+);", text)
        if not m: continue
        oid = int(m.group(1), 0)
        mod = re.search(r"Only (\w+) carries", text)
        table.setdefault(oid, []).append((f.stem[: -len("_register")], mod.group(1) if mod else "shared"))
    return table


def layout_ids(path):
    data = Path(path).read_bytes()
    ids = Counter()
    for i in range(min(SLOTS, len(data) // SLOT)):
        oid = struct.unpack_from(">H", data, i * SLOT + 0x28)[0]
        if oid: ids[oid] += 1
    return ids


def main():
    upstream, layouts = sys.argv[1], sys.argv[2:]
    table = register_table(upstream)
    per_file = {Path(p).name: layout_ids(p) for p in layouts}
    total = Counter()
    for c in per_file.values(): total.update(c)
    names = list(per_file)
    print("id     total  " + "  ".join(f"{n:>10}" for n in names) + "  class (module)")
    for oid, n in sorted(total.items()):
        cls = "; ".join(f"{s} ({m})" for s, m in table.get(oid, [])) or "unknown (no register record)"
        print(f"0x{oid:04X} {n:6d}  " + "  ".join(f"{per_file[k][oid]:10d}" for k in names) + f"  {cls}")
    print(f"{len(total)} object types, {sum(total.values())} placements")


if __name__ == "__main__":
    main()
