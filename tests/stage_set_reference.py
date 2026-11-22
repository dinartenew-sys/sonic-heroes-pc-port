"""Compare a native stage import report with the pinned G9SE8P import loop.

Optional local reference check. Requires Unicorn 2.1.4 and the user's DOL.
Only counts go to stdout. No original code or asset data is written.
"""

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path


DOL_SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
OBJECTS, SETTINGS = 0x802D63A0, 0x802F63A0
GENERATOR, INPUT = 0x81000000, 0x81100000


def check(ok, description):
    if not ok:
        raise ValueError(description)


def word(machine, address):
    return struct.unpack(">I", machine.mem_read(address, 4))[0]


def compare(dol, paths, report, prefix, team, mode):
    import unicorn as uc
    from unicorn import ppc_const as reg

    check(uc.__version__ == "2.1.4", "Expected Unicorn 2.1.4")
    check(hashlib.sha1(dol).hexdigest() == DOL_SHA1, "Unexpected G9SE8P DOL")
    check(report["format"] == "sonic-heroes-windows-stage-set-v1", "Unexpected report format")
    machine = uc.Uc(uc.UC_ARCH_PPC, uc.UC_MODE_PPC32 | uc.UC_MODE_BIG_ENDIAN)
    machine.mem_map(0x80000000, 0x01800000)
    offsets, addresses, sizes = (struct.unpack_from(">18I", dol, start) for start in (0, 0x48, 0x90))
    for offset, address, size in zip(offsets, addresses, sizes):
        if size:
            machine.mem_write(address, dol[offset:offset + size])
    # Enter the caller after name-table setup. Its own code zeroes the object
    # table, initializes settings IDs and seeds both write cursors.
    machine.reg_write(reg.UC_PPC_REG_29, GENERATOR)
    machine.reg_write(reg.UC_PPC_REG_13, 0x80432D60)
    machine.reg_write(reg.UC_PPC_REG_1, 0x81700000)

    def execute(begin, end):
        machine.emu_start(begin, end, timeout=5_000_000, count=1_000_000)
        check(machine.reg_read(reg.UC_PPC_REG_PC) == end, "PPC execution did not reach the boundary")

    execute(0x8005A9C0, 0x8005AA2C)
    if prefix is not None:
        # Observe the filename arguments at the original file import calls.
        # The caller uses a short stage token; resolve its directory on the host.
        token, team_addr, mode_addr = 0x81200000, 0x81201000, 0x81202000
        machine.mem_write(token, b"stage\0")
        machine.mem_write(0x80303DC8, struct.pack(">I", team_addr if team is not None else 0))
        machine.mem_write(0x8042C180, struct.pack(">I", mode_addr))
        machine.mem_write(mode_addr + 0x28, bytes([mode]))
        machine.mem_write(team_addr + 0x34, struct.pack(">i", team or 0))
        machine.reg_write(reg.UC_PPC_REG_30, token)

        def c_string(address):
            return bytes(machine.mem_read(address, 24)).split(b"\0", 1)[0]

        def format_filename(cpu, address, size, context):
            fmt = c_string(cpu.reg_read(reg.UC_PPC_REG_4))
            check(fmt.startswith(b"%s_"), "Unexpected filename format from PPC")
            name = fmt % c_string(cpu.reg_read(reg.UC_PPC_REG_5))
            cpu.mem_write(cpu.reg_read(reg.UC_PPC_REG_3), name + b"\0")
            cpu.reg_write(reg.UC_PPC_REG_3, len(name))
            cpu.reg_write(reg.UC_PPC_REG_PC, cpu.reg_read(reg.UC_PPC_REG_LR))

        def record_filename(cpu, address, size, context):
            name = c_string(cpu.reg_read(reg.UC_PPC_REG_4))
            check(name.startswith(b"stage_"), "Unexpected stage token from PPC")
            paths.append(prefix.with_name(prefix.name + name[5:].decode("ascii")))
            cpu.reg_write(reg.UC_PPC_REG_PC, cpu.reg_read(reg.UC_PPC_REG_LR))

        fmt_hook = machine.hook_add(uc.UC_HOOK_CODE, format_filename, begin=0x801C0664, end=0x801C0664)
        load_hook = machine.hook_add(uc.UC_HOOK_CODE, record_filename, begin=0x8005ACF0, end=0x8005ACF0)
        execute(0x8005AA2C, 0x8005AB84)
        machine.hook_del(fmt_hook)
        machine.hook_del(load_hook)
    check(1 <= len(paths) <= 3 and len(paths) == report["layout_count"], "Layout count mismatch")
    machine.reg_write(reg.UC_PPC_REG_31, GENERATOR)
    machine.mem_write(0x8042C284, struct.pack(">I", INPUT))
    source_slots = []

    def on_record(cpu, address, size, context):
        source_slots.append(word(cpu, GENERATOR + 0x830))

    machine.hook_add(uc.UC_HOOK_CODE, on_record, begin=0x8005ADE0, end=0x8005ADE0)
    records = report["records"]
    verified = 0
    for layout_index, path in enumerate(paths):
        present = path.is_file()
        check(report["files_present"][layout_index] is present, "Layout presence mismatch")
        if not present and prefix is None:
            raise ValueError("Missing explicit reference layout")
        data = path.read_bytes() if present else bytes(0x21000)
        check(0x18000 <= len(data) <= 0x42000 and (len(data) - 0x18000) % 36 == 0,
              "Layout outside the supported input format")
        # Bound the retail routine's unchecked writes and references before entry.
        slots = [i for i in range(2048) if data[i * 48 + 0x1b] & 1]
        indices = [struct.unpack_from(">I", data, i * 48 + 0x2c)[0] for i in slots]
        check(verified + len(slots) <= 2048, "Reference object table would overflow")
        check(word(machine, GENERATOR + 0xa3c) + sum(i != 0 for i in indices) <= 1024,
              "Reference settings table would overflow")
        check(all(i == 0 or (i + 1) * 36 <= len(data) - 0x18000 for i in indices),
              "Reference input has an invalid settings index")
        machine.mem_write(INPUT, data)
        source_slots.clear()
        # File I/O and scratch ownership belong to the host. The full slot
        # traversal and its calls to the DOL's own memcpy execute on PPC.
        execute(0x8005AD54, 0x8005AF88)
        check(word(machine, GENERATOR + 0x830) == 2048, "PPC did not visit the full file")
        check(word(machine, GENERATOR + 0xa38) == verified + len(source_slots), "PPC cursor mismatch")
        for file_slot in source_slots:
            row = records[verified]
            label = f"runtime slot {verified}, file {layout_index}, source slot {file_slot}"
            check((row["slot"], row["layout_index"], row["file_slot"]) == (verified, layout_index, file_slot),
                  f"Provenance mismatch at {label}")
            raw = data[file_slot * 48:(file_slot + 1) * 48]
            actual = bytes(machine.mem_read(OBJECTS + verified * 64, 64))
            check(bytes(row["serialized_bytes"]) == raw, f"Original bytes mismatch at {label}")
            check(actual[:24] == raw[:24] and actual[40:44] == raw[40:44], f"Placement or ID mismatch at {label}")
            check(row["object_id"] == int.from_bytes(actual[40:42], "big"), f"Object ID mismatch at {label}")
            check(tuple(row["condition_words"]) == struct.unpack_from(">4I", actual, 24), f"Flags mismatch at {label}")
            check(actual[48:] == bytes(16), f"Unexpected work or runtime links at {label}")
            ptr = struct.unpack_from(">I", actual, 44)[0]
            if ptr:
                misc_slot = row["misc_slot"]
                check(1 <= misc_slot < 1024 and ptr == SETTINGS + misc_slot * 36 + 4, f"Settings ID mismatch at {label}")
                check(bytes(row["misc_payload"]) == bytes(machine.mem_read(ptr, 32)), f"Settings payload mismatch at {label}")
            else:
                check(row["misc_slot"] == 0 and row["misc_payload"] is None, f"Unexpected settings at {label}")
            verified += 1
    misc_count = word(machine, GENERATOR + 0xa3c) - 1
    check(verified == len(records) == report["object_count"], "Final native object count mismatch")
    check(misc_count == report["misc_count"], "Final native settings count mismatch")
    print(f"Matched PPC import: {len(paths)} layout(s), {verified} records, {misc_count} settings payloads.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--unicorn-dir", type=Path, help="Local extracted Unicorn wheel, if needed")
    parser.add_argument("--stage-prefix", type=Path, help="Execute PPC file selection for this stage prefix")
    parser.add_argument("--team-index", type=int, choices=range(4), help="Index supplied to the PPC caller")
    parser.add_argument("--stage-mode", type=int, default=0)
    parser.add_argument("layouts", nargs="*", type=Path, help="Explicit SET paths in native import order")
    args = parser.parse_args()
    if args.unicorn_dir:
        sys.path.insert(0, str(args.unicorn_dir.resolve()))
    if bool(args.layouts) == bool(args.stage_prefix) or not 0 <= args.stage_mode <= 255:
        parser.error("Supply explicit paths or a stage prefix and a valid byte mode")
    compare(args.dol.read_bytes(), args.layouts, json.loads(args.report.read_text(encoding="utf-8")),
            args.stage_prefix, args.team_index, args.stage_mode)
