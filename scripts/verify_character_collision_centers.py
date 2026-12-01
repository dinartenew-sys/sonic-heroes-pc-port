"""Verify three original player collision-center write fragments.

Requires the locally supplied NA revision-0 DOL and Unicorn 2.1.4. The script
executes bounded original PPC instruction ranges with authored positions and
already-rotated offsets. It does not execute the rotation helper, complete
class updates, collision dispatch, or the game runtime. No DOL bytes or decoded
shape values are included in this source or its report.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
DOL_SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
UNICORN_VERSION = "2.1.4"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def run(dol_path, unicorn_path):
    data = dol_path.read_bytes()
    require(hashlib.sha1(data).hexdigest() == DOL_SHA1, "Reference DOL hash mismatch")

    sys.path.insert(0, str(unicorn_path))
    import unicorn as uc
    from unicorn import ppc_const as reg
    require(uc.__version__ == UNICORN_VERSION, "Requires the qualified Unicorn 2.1.4")

    machine = uc.Uc(uc.UC_ARCH_PPC, uc.UC_MODE_PPC32 | uc.UC_MODE_BIG_ENDIAN)
    machine.mem_map(0x80000000, 0x1800000)
    for offset, address, size in zip(*(struct.unpack_from(">18I", data, base)
                                       for base in (0x00, 0x48, 0x90))):
        if size == 0:
            continue
        require(offset + size <= len(data), "DOL section outside file")
        require(0x80000000 <= address < address + size <= 0x81800000,
                "DOL section outside emulated memory")
        machine.mem_write(address, data[offset:offset + size])

    machine.reg_write(reg.UC_PPC_REG_MSR, 0x2000)
    stack, action, shape = 0x81700000, 0x81500000, 0x81501000
    machine.reg_write(reg.UC_PPC_REG_1, stack)
    machine.reg_write(reg.UC_PPC_REG_29, action)
    machine.reg_write(reg.UC_PPC_REG_31, shape)

    paths = (
        ("power", 0x8006FA58, 0x8006FA88, 8),
        ("flight", 0x8007A338, 0x8007A380, 8),
        ("speed", 0x80086868, 0x800868B0, 0x14),
    )
    cases = 0
    for name, begin, end, offset in paths:
        path_cases = 0
        for position in ((0.0, 0.0, 0.0), (32.0, -16.0, 8.0),
                         (-128.5, 64.25, -32.75)):
            for x in (-4.0, 0.0, 8.0):
                for y in (-4.0, 0.0, 8.0):
                    for z in (-4.0, 0.0, 8.0):
                        vector = (x, y, z)
                        sentinel = bytes([0xA5]) * 48
                        machine.mem_write(shape, sentinel)
                        machine.mem_write(stack + offset, struct.pack(">3f", *vector))
                        machine.mem_write(action + 0x18, struct.pack(">3f", *position))
                        machine.emu_start(begin, end, count=32)
                        require(machine.reg_read(reg.UC_PPC_REG_PC) == end,
                                f"{name} stopped before its verified range ended")

                        actual = bytes(machine.mem_read(shape, 48))
                        expected = struct.pack(">3f", *(f32(a + b)
                            for a, b in zip(vector, position)))
                        require(actual[8:20] == expected,
                                f"{name} center differs from componentwise PPC float addition")
                        require(actual[:8] == sentinel[:8] and actual[20:] == sentinel[20:],
                                f"{name} changed bytes outside the center")
                        path_cases += 1
        cases += path_cases

    return {
        "passed": True,
        "component": "Original PPC final collision-center write fragments",
        "dol_sha1": DOL_SHA1,
        "unicorn": uc.__version__,
        "cases": cases,
        "paths": [
            {"class": name, "start": f"0x{begin:08x}", "end": f"0x{end:08x}",
             "checks": 81}
            for name, begin, end, _ in paths
        ],
        "limits": "Authored already-rotated offsets and positions. Excludes rotation math, "
        "action-dependent dimension selection, full class updates, collision response, "
        "rendering and whole-game execution.",
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, default=ROOT / "orig/G9SE8P/disc/sys/main.dol")
    parser.add_argument("--unicorn-path", type=Path,
                        default=ROOT / "local/tools/unicorn-2.1.4-win64")
    parser.add_argument("--report", type=Path,
                        default=ROOT / "build/character-collision-centers/report.json")
    args = parser.parse_args()

    report_path = args.report.resolve()
    require(any(report_path.is_relative_to((ROOT / folder).resolve())
                for folder in ("build", "out", "local/reports")),
            "Report must be under ignored build, out or local/reports")
    require(report_path != args.dol.resolve(), "Report cannot replace input")
    try:
        report = run(args.dol, args.unicorn_path)
    except Exception as error:
        report = {"passed": False, "error": str(error)}
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
