"""Compare native ring arrangements with local revision-0 PPC placement code.

The original constructor's parameter block and ring Reset execute in Unicorn.
Three RenderWare matrix APIs are modeled at their call boundaries, with float
stores. This checks placement control flow/formulas, not original matrix code,
rendering, collision, timing, or full console parity. No extracted code is saved.
"""
import argparse
import hashlib
import json
import math
import struct
import sys
from pathlib import Path


def require(ok, message):
    if not ok:
        raise ValueError(message)


def load_machine(args):
    import unicorn as uc
    from unicorn import ppc_const as reg
    require(uc.__version__ == "2.1.4", "Expected Unicorn 2.1.4")
    m = uc.Uc(uc.UC_ARCH_PPC, uc.UC_MODE_PPC32 | uc.UC_MODE_BIG_ENDIAN)
    m.mem_map(0x80000000, 0x01800000)
    dol = args.dol.read_bytes()
    require(hashlib.sha1(dol).hexdigest() == "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8", "Unexpected DOL")
    for off, addr, size in zip(*(struct.unpack_from(">18I", dol, n) for n in (0, 0x48, 0x90))):
        if size:
            m.mem_write(addr, dol[off:off+size])
    data = args.module.read_bytes()
    expected = {name: sha for sha, name in (line.split() for line in (args.config/"build.sha1").read_text().splitlines())}
    require(args.module.name == "stage01D.rel" and hashlib.sha1(data).hexdigest() ==
            expected.get("build/G9SE8P/stage01D/stage01D.rel"), "Unexpected stage01D REL")
    u32 = lambda off: struct.unpack_from(">I", data, off)[0]
    base = {2: 0x80600000, 3: 0x80900000, 4: 0x80910000, 5: 0x80920000, 6: 0x80A00000, 7: 0x80C00000}
    for section, address in base.items():
        off, size = struct.unpack_from(">II", data, u32(16)+section*8)
        if off and size:
            m.mem_write(address, data[(off & ~1):(off & ~1)+size])
    for entry in range(u32(0x28), u32(0x28)+u32(0x2c), 8):
        module, pos = struct.unpack_from(">II", data, entry)
        offset = section = 0
        while True:
            delta, kind, target, addend = struct.unpack_from(">HBBI", data, pos)
            pos += 8
            offset += delta
            if kind == 203:
                break
            if kind == 202:
                section, offset = target, 0
            elif kind in (1, 4, 5, 6, 10) and section in base:
                require(module in (0, u32(0)), "Unexpected cross-module relocation")
                value = addend if module == 0 else base[target]+addend
                dest = base[section]+offset
                if kind == 1:
                    m.mem_write(dest, struct.pack(">I", value))
                elif kind == 10:
                    old = struct.unpack(">I", m.mem_read(dest, 4))[0]
                    m.mem_write(dest, struct.pack(">I", (old & 0xfc000003) | ((value-dest) & 0x03fffffc)))
                else:
                    upper = (value+(0x8000 if kind == 6 else 0)) >> 16
                    m.mem_write(dest, struct.pack(">H", (value if kind == 4 else upper) & 0xffff))

    return m, base, uc, reg


def compare(args):
    m, base, uc, reg = load_machine(args)

    def read_floats(address, count):
        return struct.unpack(f">{count}f", m.mem_read(address, count*4))

    def write_floats(address, values):
        m.mem_write(address, struct.pack(f">{len(values)}f", *values))

    def r(n):
        return m.reg_read(reg.UC_PPC_REG_0+n)

    def matrix(address):
        return [list(read_floats(address+i*16, 3)) for i in range(4)]

    def store_matrix(address, rows):
        for i, row in enumerate(rows):
            write_floats(address+i*16, row)

    def transform(vector, rows, point=True):
        return [sum(vector[k]*rows[k][axis] for k in range(3)) + (rows[3][axis] if point else 0) for axis in range(3)]

    def product(first, second):
        return [transform(row, second, i == 3) for i, row in enumerate(first)]

    def identity():
        return [[1., 0., 0.], [0., 1., 0.], [0., 0., 1.], [0., 0., 0.]]

    def matrix_api(cpu, address, size, user):
        if address == 0x80195A74:
            axis = read_floats(r(4), 3)
            angle = struct.unpack(">d", struct.pack(">Q", cpu.reg_read(reg.UC_PPC_REG_FPR1)))[0]
            sine, cosine = math.sin(math.radians(angle)), math.cos(math.radians(angle))
            x, y, z = axis
            rows = [[cosine+x*x*(1-cosine), x*y*(1-cosine)+z*sine, x*z*(1-cosine)-y*sine],
                    [x*y*(1-cosine)-z*sine, cosine+y*y*(1-cosine), y*z*(1-cosine)+x*sine],
                    [x*z*(1-cosine)+y*sine, y*z*(1-cosine)-x*sine, cosine+z*z*(1-cosine)], [0, 0, 0]]
            require(r(5) in (0, 2), "Unexpected rotation combine")
            store_matrix(r(3), rows if r(5) == 0 else product(matrix(r(3)), rows))
        elif address == 0x80196050:
            require(r(5) in (0, 2), "Unexpected translation combine")
            rows = identity() if r(5) == 0 else matrix(r(3))
            rows[3] = [a+b for a, b in zip(rows[3], read_floats(r(4), 3))]
            store_matrix(r(3), rows)
        else:
            require(r(5) == 1, "Unexpected transform count")
            write_floats(r(3), transform(read_floats(r(4), 3), matrix(r(6))))
        cpu.reg_write(reg.UC_PPC_REG_PC, cpu.reg_read(reg.UC_PPC_REG_LR))

    for address in (0x80195A74, 0x80196050, 0x8019941C):
        m.hook_add(uc.UC_HOOK_CODE, matrix_api, begin=address, end=address)
    # Paired-single callee saves accompany ordinary stfd/lfd saves. No paired
    # arithmetic is used in this bounded scalar routine; skip only those saves.
    def paired_save(cpu, address, size, user):
        instruction = struct.unpack(">I", cpu.mem_read(address, 4))[0]
        require(instruction >> 26 in (56, 60), "Unexpected instruction at paired save")
        cpu.reg_write(reg.UC_PPC_REG_PC, address+4)
    for off in (0x95c4, 0x95cc, 0x95d4, 0x9b9c, 0x9ba4, 0x9bac):
        m.hook_add(uc.UC_HOOK_CODE, paired_save, begin=base[2]+off, end=base[2]+off)

    m.reg_write(reg.UC_PPC_REG_1, 0x81700000)
    m.reg_write(reg.UC_PPC_REG_2, 0x80434FA0)
    m.reg_write(reg.UC_PPC_REG_13, 0x80432D60)
    m.reg_write(reg.UC_PPC_REG_MSR, m.reg_read(reg.UC_PPC_REG_MSR) | 0x2000)
    group, ring, frame, params, stop = 0x81100000, 0x81200000, 0x81300000, 0x81400000, 0x81500000
    def word(address, value):
        m.mem_write(address, struct.pack(">I", value))
    def execute(start, end):
        m.emu_start(start, end, timeout=1_000_000, count=100_000)
        require(m.reg_read(reg.UC_PPC_REG_PC) == end, "PPC did not finish placement routine")
    word(group+0x50, frame)
    word(frame+0x2c, params)
    word(ring+0xd4, group)
    rings = 0
    largest = 0
    rows = json.loads(args.report.read_text())
    require(rows, "Empty ring report")
    for row in rows:
        require(row["kind"] in range(4) and row["count"] in range(128), "Unsupported ring report")
        write_floats(group+0x2c, row["origin"])
        m.mem_write(frame+12, struct.pack(">3i", *row["angles"]))
        m.mem_write(params, struct.pack(">hhff", row["kind"], row["count"], row["length"], row["radius"]))
        m.reg_write(reg.UC_PPC_REG_31, group)
        # Bounded constructor parameter copy/count clamp, before allocation.
        execute(base[2]+0xb0bc, base[2]+0xb188)
        count = m.mem_read(group+0x28, 1)[0]
        require(count == len(row["positions"]), "Original constructor ring count differs")
        for index, native in enumerate(row["positions"]):
            m.mem_write(ring+0xc9, bytes([index]))
            m.reg_write(reg.UC_PPC_REG_3, ring)
            m.reg_write(reg.UC_PPC_REG_LR, stop)
            execute(base[2]+0x95b4, stop)
            original = read_floats(ring+0x90, 3)
            error = max(abs(a-b) for a, b in zip(original, native))
            largest = max(largest, error)
            require(error <= .02, f"Ring geometry differs: kind {row['kind']}, index {index}, {original} vs {native}")
            rings += 1
    print(f"{len(rows)} groups, {rings} ring positions match original scalar placement code with modeled matrix APIs; max error {largest:.6f}")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--dol", type=Path, required=True)
    p.add_argument("--module", type=Path, required=True)
    p.add_argument("--config", type=Path, required=True)
    p.add_argument("--unicorn-dir", type=Path, required=True)
    p.add_argument("--report", type=Path, required=True)
    args = p.parse_args()
    sys.path.insert(0, str(args.unicorn_dir.resolve()))
    compare(args)
