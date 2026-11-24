"""Compare native switch transitions with local revision-0 scalar PPC code.

Executes switchUpdate with modeled collision answers, no-op sound, and a safe
draw-mode sink. Group queries execute original scalar code against explicit
linked records. Does not validate original collision, graphics or full parity.
"""
import argparse
import json
import struct
import sys
from pathlib import Path
from stage_ring_reference import load_machine, require


def compare(args):
    m, base, uc, reg = load_machine(args)
    obj, frame, manager, node, work = 0x81100000, 0x81101000, 0x81102000, 0x81103000, 0x81104000
    hit, draw, stop = 0x81105000, 0x81106000, 0x81500000
    word = lambda address, value: m.mem_write(address, struct.pack('>I', value & 0xffffffff))
    read = lambda address: struct.unpack('>i', m.mem_read(address, 4))[0]
    m.reg_write(reg.UC_PPC_REG_1, 0x81700000)
    m.reg_write(reg.UC_PPC_REG_2, 0x80434fa0)
    m.reg_write(reg.UC_PPC_REG_13, 0x80432d60)
    word(0x8042c298, manager)
    word(0x8042c388, 0)  # No sound service supplied.
    word(obj+0x28, frame)
    word(frame+0x30, work)
    m.mem_write(frame+0x2a, bytes([10]))
    word(manager+0x30+10*4, node)
    m.mem_write(node+0x28, struct.pack('>H', 5))
    word(node+0x30, work+0x100)
    word(node+0x38, 0)
    word(hit+4, 1)
    contact = blocked = 0

    def service(cpu, address, size, user):
        if address == 0x80020bd8:
            kind = cpu.reg_read(reg.UC_PPC_REG_4)
            cpu.reg_write(reg.UC_PPC_REG_3, hit if (kind == 1 and blocked == 1) or (kind == 0x13 and blocked == 2) else 0)
        elif address == 0x800211a8:
            cpu.reg_write(reg.UC_PPC_REG_3, hit if contact else 0)
        elif address == 0x8005f490:
            cpu.reg_write(reg.UC_PPC_REG_3, draw)
        cpu.reg_write(reg.UC_PPC_REG_PC, cpu.reg_read(reg.UC_PPC_REG_LR))

    for address in (0x80021824, 0x80020bd8, 0x800211a8, 0x8005f490):
        m.hook_add(uc.UC_HOOK_CODE, service, begin=address, end=address)

    def execute(offset, argument):
        m.reg_write(reg.UC_PPC_REG_3, argument)
        m.reg_write(reg.UC_PPC_REG_LR, stop)
        m.emu_start(base[2]+offset, stop, timeout=1_000_000, count=10000)
        require(m.reg_read(reg.UC_PPC_REG_PC) == stop, 'Original scalar routine did not return')
        return m.reg_read(reg.UC_PPC_REG_3)

    rows = json.loads(args.report.read_text())
    require(len(rows) == 288, 'Incomplete native transition vectors')
    for kind, state, pressed, contact, active, blocked, expected, expected_press in rows:
        word(obj+0xbc, state)
        m.mem_write(obj+0xc0, bytes([kind, pressed]))
        word(work+0x10, state)
        word(work+0x110, active)
        execute(0x321c, obj)
        require(read(obj+0xbc) == expected and m.mem_read(obj+0xc1, 1)[0] == expected_press,
                f'Switch transition differs: {[kind, state, pressed, contact, active, blocked]}')
        require(read(work+0x10) == expected, 'Switch published work differs')

    groups = 0
    for kind in (0, 1, 3, 4, 5, 6, 7, 8, 0x1103, 0x1104, 0x1105, 0xffff):
        for state in (None, -1, 0, 1, 2, 3):
            m.mem_write(node+0x28, struct.pack('>H', kind))
            word(node+0x30, work if state is not None else 0)
            if state is not None:
                word(work+0x10, state)
            switch = kind in (5, 6, 7, 0x1104)
            expected = (not switch or state == 2,
                        not switch or state is not None and state != 0,
                        not switch or state is None or state == 0)
            actual = tuple(execute(offset, 10) != 0 for offset in (0x2fd0, 0x3064, 0x30f8))
            require(actual == expected, f'Group rules differ: {kind}/{state}')
            groups += 1
    word(manager+0x30+10*4, 0)
    require(tuple(execute(offset, 10) != 0 for offset in (0x2fd0, 0x3064, 0x30f8)) == (False, False, True),
            'Empty group rules differ')
    print(f'{len(rows)} native switch transitions match original switchUpdate; {groups+1} original group-query cases passed. Collision/draw services modeled.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('dol', 'module', 'config', 'unicorn-dir', 'report'):
        parser.add_argument('--'+name, type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.unicorn_dir.resolve()))
    compare(args)
