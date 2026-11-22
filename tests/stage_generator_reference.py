"""Compare steady-leader Win32 generator frames with the local revision-0 PowerPC scan.

Run the original registrars and table lookup for supported factories. At those
calls, model SetInit. Unported factory requests stop at the lookup boundary.
The frame comparison expects supported tasks to stay alive throughout the trial.
"""

import argparse
import hashlib
import json
import re
import struct
import sys
from pathlib import Path


SHARED_MODULES = {f"stage{n:02}D" for n in (1, 3, 5, 7, 9, 11, 13, 26, 27, 28, 31, 32, 33)}


def require(ok, what):
    if not ok:
        raise ValueError(what)


def word(machine, address):
    return int.from_bytes(machine.mem_read(address, 4), "big")


def store(machine, address, value):
    machine.mem_write(address, struct.pack(">I", value))


def registry(machine, path, config, execute, reg):
    # REL sections in the thirteen shared modules. Apply the address relocations
    # consumed by the first three registrations, their tables and function pointers.
    data = path.read_bytes()
    expected = {name: sha1 for sha1, name in
                (line.split() for line in (config / "build.sha1").read_text().splitlines())}
    key = f"build/G9SE8P/{path.stem}/{path.name}"
    require(path.stem in SHARED_MODULES and hashlib.sha1(data).hexdigest() == expected.get(key),
            "Expected a revision-0 REL using the shared stage registry")
    symbols = (config / path.stem / "symbols.txt").read_text()
    base = {2: 0x80600000, 3: 0x80900000, 4: 0x80910000, 5: 0x80920000, 6: 0x80A00000, 7: 0x80C00000}
    sections = {"text": 2, "ctors": 3, "data": 6, "bss": 7}

    def symbol(name):
        match = re.search(rf"^{name} = \.(\w+):0x([0-9a-fA-F]+);", symbols, re.M)
        require(match, f"Missing stage symbol {name}")
        return base[sections[match[1]]] + int(match[2], 16)

    def u32(offset):
        return struct.unpack_from(">I", data, offset)[0]

    for section, address in base.items():
        off, size = struct.unpack_from(">II", data, u32(16) + section * 8)
        if off and size:
            off &= ~1
            machine.mem_write(address, data[off:off + size])
    for entry in range(u32(0x28), u32(0x28) + u32(0x2c), 8):
        module, pos = struct.unpack_from(">II", data, entry)
        offset, section = 0, 0
        while True:
            delta, kind, target, addend = struct.unpack_from(">HBBI", data, pos)
            pos += 8
            offset += delta
            if kind == 203:
                break
            if kind == 202:
                section, offset = target, 0
            elif kind in (1, 4, 5, 6) and section in base:
                require(module in (0, u32(0)), "Unexpected cross-module address")
                value = addend if module == 0 else base[target] + addend
                dest = base[section] + offset
                if kind == 1:
                    store(machine, dest, value)
                else:
                    upper = (value + (0x8000 if kind == 6 else 0)) >> 16
                    machine.mem_write(dest, struct.pack(">H", (value if kind == 4 else upper) & 0xffff))

    table = symbol("stageSlotB")
    known = {}
    for index, (stem, object_id) in enumerate((("systemObject1", 0xfff0), ("sample1", 0xffff), ("sample2", 0xfffe))):
        entry, ctor, create = (symbol(stem + suffix) for suffix in ("Entry", "Register", "Create"))
        require(word(machine, table + 4 * index) == entry, "Unexpected registry order")
        ctor_table = base[3]
        ctor_bytes = u32(u32(16) + 3 * 8 + 4)
        require(ctor in struct.unpack(f">{ctor_bytes // 4}I", machine.mem_read(ctor_table, ctor_bytes)),
                f"Missing static registration for {stem}")
        stop = 0x81500000
        machine.reg_write(reg.UC_PPC_REG_LR, stop)
        execute(ctor, stop)
        require(word(machine, entry + 12) == create and
                int.from_bytes(machine.mem_read(entry + 28, 2), "big") == object_id,
                f"Registration result differs for {stem}")
        if stem != "sample1":
            known[create] = ("TObjSystem1" if stem == "systemObject1" else "TObjSample2", object_id)
    return table, known


def compare(args):
    import unicorn as uc
    from unicorn import ppc_const as reg

    require(uc.__version__ == "2.1.4", "Expected Unicorn 2.1.4")
    machine = uc.Uc(uc.UC_ARCH_PPC, uc.UC_MODE_PPC32 | uc.UC_MODE_BIG_ENDIAN)
    machine.mem_map(0x80000000, 0x01800000)
    dol = args.dol.read_bytes()
    require(hashlib.sha1(dol).hexdigest() == "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8", "Unexpected DOL")
    for off, addr, size in zip(*(struct.unpack_from(">18I", dol, n) for n in (0, 0x48, 0x90))):
        if size:
            machine.mem_write(addr, dol[off:off + size])
    machine.reg_write(reg.UC_PPC_REG_1, 0x81700000)
    machine.reg_write(reg.UC_PPC_REG_2, 0x80434FA0)
    machine.reg_write(reg.UC_PPC_REG_13, 0x80432D60)
    machine.reg_write(reg.UC_PPC_REG_MSR, machine.reg_read(reg.UC_PPC_REG_MSR) | 0x2000)

    def execute(start, end):
        machine.emu_start(start, end, timeout=10_000_000, count=5_000_000)
        require(machine.reg_read(reg.UC_PPC_REG_PC) == end, f"PPC stopped before {end:08x}")

    table, known = registry(machine, args.module, args.config, execute, reg)
    require(bool(args.layout_report) == bool(args.generator_report), "Supply both native reports for a scan comparison")
    if not args.layout_report:
        print(f"{args.module.stem}: three original registrars and ordered entries verified")
        return
    layout = json.loads(args.layout_report.read_bytes())
    report = json.loads(args.generator_report.read_bytes())
    require(layout["format"] == "sonic-heroes-windows-stage-set-v1" and
            report["format"] == "sonic-heroes-windows-stage-generator-v1", "Unexpected report format")
    require(len(layout["records"]) == len(report["slots"]) <= 2048, "Inconsistent native slot count")
    require(1 <= len(report["frames"]) <= 32 and len(report["leaders"]) in (1, 2) and
            all(len(point) == 3 for point in report["leaders"]), "Invalid frame count or leader input")
    objects, generator, mode = 0x802D63A0, 0x81000000, 0x81100000
    for index, row in enumerate(layout["records"]):
        address = objects + 64 * index
        machine.mem_write(address, bytes(row["serialized_bytes"]))
        machine.mem_write(address + 24, struct.pack(">4I", *row["condition_words"]))
    store(machine, 0x8042C280, table)
    store(machine, 0x8042C180, mode)
    store(machine, 0x8042C2A0, 0x81101000)  # Existing ordinary load-time companion task.
    store(machine, generator + 0xa40, 2)
    machine.mem_write(mode + 5, bytes([report["game_byte_05"]]))
    machine.reg_write(reg.UC_PPC_REG_29, generator)
    dual = len(report["leaders"]) == 2
    for i, leader in enumerate(report["leaders"]):
        for axis, x in enumerate(leader):
            bits = int.from_bytes(struct.pack(">d", struct.unpack(">f", struct.pack(">f", x))[0]), "big")
            machine.reg_write(reg.UC_PPC_REG_FPR31 - 3 * i - axis, bits)
    requests = []
    supported = {value[1] for value in known.values()}

    def before_lookup(cpu, address, size, user):
        current = word(cpu, 0x8042C290)
        object_id = int.from_bytes(cpu.mem_read(current + 40, 2), "big")
        if object_id not in supported:
            requests.append([(current - objects) // 64, object_id, None])
            cpu.reg_write(reg.UC_PPC_REG_PC, hooks[address])

    def factory(cpu, address, size, user):
        current = word(cpu, 0x8042C290)
        name, registered = known[address]
        require(int.from_bytes(cpu.mem_read(current + 40, 2), "big") == registered, "Factory ID mismatch")
        requests.append([(current - objects) // 64, registered, name])
        # Constructor boundary: model SetInit. Original object code is not part
        # of this scan oracle; steady-leader cases keep each bound task alive.
        store(cpu, current + 24, (word(cpu, current + 24) | 2) & ~4)
        cpu.reg_write(reg.UC_PPC_REG_PC, cpu.reg_read(reg.UC_PPC_REG_LR))

    hooks = {0x80059AC8: 0x80059B2C, 0x80059C80: 0x80059CE4} if dual else {0x8005A1A0: 0x8005A204}
    for address in hooks:
        machine.hook_add(uc.UC_HOOK_CODE, before_lookup, begin=address, end=address)
    for address in known:
        machine.hook_add(uc.UC_HOOK_CODE, factory, begin=address, end=address)
    attempts = 0
    bound = {}
    for number, frame in enumerate(report["frames"], start=1):
        requests.clear()
        execute(0x80059678 if dual else 0x80059E20, 0x80059D44 if dual else 0x8005A264)
        require(frame["number"] == number and frame["delay"] == word(machine, generator + 0xa40),
                "Frame number or countdown mismatch")
        require(frame["visited"] == (0 if number <= 2 else 2048), "Incomplete native frame")
        require(frame["requests"] == requests, f"Request order, slot, ID or selected factory differs at frame {number}")
        for slot, _, name in requests:
            if name is not None:
                require(slot not in bound, "Steady trial requested the same supported slot twice")
                bound[slot] = (name, number)
        attempts += len(requests)
    for i, slot in enumerate(report["slots"]):
        actual = struct.unpack(">4I", machine.mem_read(objects + i * 64 + 24, 16))
        require(tuple(slot["conditions"]) == actual, f"Final flags differ at slot {i}")
        name, first = bound.get(i, (None, len(report["frames"]) + 1))
        require(slot["task"] == name and slot["exec_calls"] == len(report["frames"]) + 1 - first,
                f"Unexpected native task lifetime or Exec count at slot {i}")
    require(report["shutdown_clean"] is True, "Native stage shutdown did not complete")
    print(f"{args.module.stem}: {len(report['frames'])} frames, {attempts} ordered requests, "
          f"supported creations: {len(bound)}, matched PPC")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, required=True)
    parser.add_argument("--module", type=Path, required=True)
    parser.add_argument("--config", type=Path, default=Path("upstream/config/G9SE8P"))
    parser.add_argument("--layout-report", type=Path)
    parser.add_argument("--generator-report", type=Path)
    parser.add_argument("--unicorn-dir", type=Path)
    args = parser.parse_args()
    if args.unicorn_dir:
        sys.path.insert(0, str(args.unicorn_dir.resolve()))
    compare(args)
