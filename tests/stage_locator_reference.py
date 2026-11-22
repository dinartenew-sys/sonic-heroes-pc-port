"""Compare native stage-start selections with the user's pinned original DOL.

All table contents stay in memory. Only comparison counts are printed.
"""

import argparse
import hashlib
import itertools
from pathlib import Path
import struct
import subprocess


def read_table(dol, address, rows, teams):
    row_bytes = 4 + teams * 28
    sections = zip(*(struct.unpack_from(">18I", dol, offset) for offset in (0, 0x48, 0x90)))
    for offset, base, size in sections:
        if base <= address and address + rows * row_bytes <= base + size:
            start = offset + address - base
            break
    else:
        raise ValueError("Stage locator table falls outside DOL sections")
    table = {}
    for i in range(rows):
        row = start + row_bytes * i
        stage, = struct.unpack_from(">i", dol, row)
        if stage in table:
            raise ValueError("Duplicate stage ID in the pinned DOL table")
        table[stage] = [struct.unpack_from(">7I", dol, row + 4 + 28 * j) for j in range(teams)]
    return table


def compare(dol_path, executable):
    dol = dol_path.read_bytes()
    if hashlib.sha1(dol).hexdigest() != "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8":
        raise ValueError("Expected the pinned G9SE8P revision 0 DOL")
    single = read_table(dol, 0x8024FEB0, 39, 4)
    versus = read_table(dol, 0x8025240C, 23, 2)
    requests = []
    kinds = range(4)
    for stage in sorted(set(range(-1, 64)) | single.keys() | versus.keys()):
        for kind in kinds:
            fields = single[stage][kind] if stage in single else ()
            requests.append((stage, kind, -1, -1, int(bool(fields)), *fields))
            for slots in itertools.product(kinds, repeat=2):
                fields = versus[stage][slots.index(kind)] if stage in versus and kind in slots else ()
                requests.append((stage, kind, *slots, int(bool(fields)), *fields))
    stream = "".join(" ".join(map(str, row)) + "\n" for row in requests)
    result = subprocess.run([str(executable.resolve()), "--compare-input"],
                            input=stream, text=True, capture_output=True, check=True, timeout=30)
    expected = f"{len(requests)} DOL locator selections matched."
    if result.stdout.strip() != expected:
        raise ValueError("Native comparison did not consume all DOL requests")
    print(expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, required=True)
    parser.add_argument("--exe", type=Path, required=True)
    args = parser.parse_args()
    compare(args.dol, args.exe)
