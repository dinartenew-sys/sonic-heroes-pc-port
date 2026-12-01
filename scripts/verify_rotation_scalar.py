"""Execute bounded original scalar rotation components against authored expectations.

Requires the user's ignored NA revision-0 DOL and locally installed Unicorn 2.1.4.
No original instructions, tables, assets or generated matrices are distributed.
This does not verify paired-single composition/transform or console parity.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
DOL_SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"


def require(condition, message):
    if not condition:
        raise ValueError(message)


def f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def verify(dol, unicorn_path):
    data = dol.read_bytes()
    require(hashlib.sha1(data).hexdigest() == DOL_SHA1, "Reference DOL hash mismatch")
    sys.path.insert(0, str(unicorn_path))
    import unicorn as uc
    from unicorn import ppc_const as reg
    require(uc.__version__ == "2.1.4", "Requires the qualified Unicorn 2.1.4")
    machine = uc.Uc(uc.UC_ARCH_PPC, uc.UC_MODE_PPC32 | uc.UC_MODE_BIG_ENDIAN)
    machine.mem_map(0x80000000, 0x1800000)
    sections = zip(*(struct.unpack_from(">18I", data, n) for n in (0, 0x48, 0x90)))
    for offset, address, size in sections:
        if not size:
            continue
        require(offset + size <= len(data), "DOL section outside file")
        require(0x80000000 <= address < address + size <= 0x81800000,
                "DOL section outside emulated memory")
        machine.mem_write(address, data[offset:offset + size])
    machine.reg_write(reg.UC_PPC_REG_MSR, 0x2000)
    stack, stop = 0x81700000, 0x81600000
    machine.reg_write(reg.UC_PPC_REG_1, stack)

    def run(begin, end, budget):
        machine.emu_start(begin, end, count=budget)
        require(machine.reg_read(reg.UC_PPC_REG_PC) == end,
                "Execution stopped before the expected boundary")

    def small_data(load_pc, constant_address):
        instruction = int.from_bytes(machine.mem_read(load_pc, 4), "big")
        base = (instruction >> 16) & 31
        displacement = instruction & 65535
        if displacement & 32768:
            displacement -= 65536
        require(base in (2, 13), "Unexpected small-data base register")
        machine.reg_write(getattr(reg, "UC_PPC_REG_" + str(base)),
                          (constant_address - displacement) & 0xffffffff)

    small_data(0x800D7B58, 0x8042E044)
    # Start after paired-single register saves; stop before register restores.
    # The loop and its original sin dependency execute without stubs.
    run(0x800D7B44, 0x800D7BA8, 50000000)
    values = struct.unpack(">65536f", machine.mem_read(0x803A7028, 65536 * 4))
    pi = struct.unpack(">f", machine.mem_read(0x8042E044, 4))[0]
    maximum = 0.0
    for index, actual in enumerate(values):
        expected = f32(math.sin(f32(f32(pi * (2 * index)) / 65536)))
        require(math.isfinite(actual) and abs(actual - expected) < 2e-7,
                "Initialized sine-table entry differs from independent calculation")
        maximum = max(maximum, abs(actual - expected))
    require(abs(values[16384] - 1) < 1e-6 and abs(values[49152] + 1) < 1e-6,
            "Sine-table extrema incorrect")
    lookup_count = 0
    for function, shift in ((0x800D7AE4, 16384), (0x800D7B00, 0)):
        for angle in (0, 1, 16, 8192, 16384, 32768, 49152, 65535,
                      -16384, 65536, 131071, -65537):
            machine.reg_write(reg.UC_PPC_REG_3, angle & 0xffffffff)
            machine.reg_write(reg.UC_PPC_REG_LR, stop)
            run(function, stop, 20)
            actual = struct.unpack(">d", struct.pack(">Q",
                machine.reg_read(reg.UC_PPC_REG_FPR1)))[0]
            require(actual == values[(angle + shift) & 65535], "Lookup wrap/phase mismatch")
            lookup_count += 1

    small_data(0x801957C0, 0x8042F694)
    matrix, axis_pointer = 0x81500000, 0x81501000
    matrix_count, matrix_error = 0, 0.0
    for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1), (0.6, 0.8, 0)):
        for angle in (-math.pi, -math.pi/2, -0.37, 0, 0.37, math.pi/2, math.pi):
            t, sine = f32(1 - math.cos(angle)), f32(math.sin(angle))
            machine.mem_write(matrix, bytes([0xa5]) * 64)
            machine.mem_write(axis_pointer, struct.pack(">3f", *axis))
            for register, value in ((reg.UC_PPC_REG_1, stack),
                    (reg.UC_PPC_REG_3, matrix), (reg.UC_PPC_REG_4, axis_pointer),
                    (reg.UC_PPC_REG_5, 0), (reg.UC_PPC_REG_LR, stop)):
                machine.reg_write(register, value)
            for register, value in ((reg.UC_PPC_REG_FPR1, t), (reg.UC_PPC_REG_FPR2, sine)):
                machine.reg_write(register, struct.unpack(">Q", struct.pack(">d", value))[0])
            run(0x80195790, stop, 300)
            require(machine.reg_read(reg.UC_PPC_REG_3) == matrix, "Wrong matrix return pointer")
            output = struct.unpack(">16f", machine.mem_read(matrix, 64))
            x, y, z = axis
            expected = (1-(1-x*x)*t, x*y*t+z*sine, x*z*t-y*sine,
                        x*y*t-z*sine, 1-(1-y*y)*t, y*z*t+x*sine,
                        x*z*t+y*sine, y*z*t-x*sine, 1-(1-z*z)*t)
            actual = [output[i] for i in (0, 1, 2, 4, 5, 6, 8, 9, 10)]
            require(all(math.isfinite(v) for v in actual), "Nonfinite matrix output")
            error = max(abs(a-b) for a, b in zip(actual, expected))
            require(error < 2e-6 and output[12:15] == (0, 0, 0), "Axis-angle matrix mismatch")
            matrix_error = max(matrix_error, error)
            matrix_count += 1
    return dict(passed=True, dol_sha1=DOL_SHA1, unicorn=uc.__version__,
                table_entries=65536, table_max_absolute_error=maximum,
                lookup_checks=lookup_count, matrix_checks=matrix_count,
                matrix_max_absolute_error=matrix_error,
                limits="Isolated original initializer body, lookups and replace-mode matrix builder. "
                "Initializer prologue/epilogue excluded. Matrix trig inputs authored. "
                "No paired-single composition/vector transform, whole game or retail parity verification.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, default=ROOT / "orig/G9SE8P/disc/sys/main.dol")
    parser.add_argument("--unicorn-path", type=Path, default=ROOT / "local/tools/unicorn-2.1.4-win64")
    parser.add_argument("--report", type=Path, default=ROOT / "build/rotation-scalar/report.json")
    args = parser.parse_args()
    report_path = args.report.resolve()
    require(any(report_path.is_relative_to((ROOT / folder).resolve())
                for folder in ("build", "out", "local/reports")),
            "Report must be under ignored build, out or local/reports")
    require(report_path != args.dol.resolve(), "Report cannot replace input")
    try:
        report = verify(args.dol, args.unicorn_path)
    except Exception as error:
        report = dict(passed=False, error=str(error))
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
