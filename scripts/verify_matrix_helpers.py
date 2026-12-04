#!/usr/bin/env python3
"""Run the Gekko matrix/vector helpers from the reference DOL in a tiny
interpreter and compare them with an analytic rotation model.

Usage: python -I scripts/verify_matrix_helpers.py DOL [REPORT.json]

Only the instruction subset used by these helpers is implemented; any other
instruction aborts the run. The DOL is read, never copied or written.
"""
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

DOL_SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
R2 = 0x80434FA0
SIN_TABLE = 0x803A7028
AXES = {"X": 0x80239978, "Y": 0x80239984, "Z": 0x80239990}
STOP = 0xDEAD0000


def f32(x):
    try:
        return struct.unpack(">f", struct.pack(">f", x))[0]
    except OverflowError:
        return math.copysign(math.inf, x)


def s16(v):
    return v - 0x10000 if v & 0x8000 else v


def s32(v):
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v & 0x80000000 else v


def mask(mb, me):
    m = 0
    i = mb
    while True:
        m |= 1 << (31 - i)
        if i == me:
            break
        i = (i + 1) % 32
    return m


class Cpu:
    def __init__(self, dol):
        self.mem = {}
        hdr = dol
        for i in range(18):
            off, addr, size = (struct.unpack(">I", hdr[o + 4 * i:o + 4 * i + 4])[0]
                               for o in (0, 0x48, 0x90))
            if size:
                for k in range(size):
                    self.mem[addr + k] = hdr[off + k]
        self.r = [0] * 32
        self.f = [0.0] * 32
        self.ps1 = [0.0] * 32
        self.lr = STOP
        self.ctr = 0
        self.cr = [0, 0, 0, 0, 0, 0, 0, 0]
        self.r[2] = R2
        self.r[13] = 0x80432D60
        self.steps = 0
        self.hooks = {}

    def rb(self, a):
        return self.mem.get(a, 0)

    def r32(self, a):
        return (self.rb(a) << 24) | (self.rb(a + 1) << 16) | (self.rb(a + 2) << 8) | self.rb(a + 3)

    def w32(self, a, v):
        v &= 0xFFFFFFFF
        for i in range(4):
            self.mem[a + i] = (v >> (24 - 8 * i)) & 0xFF

    def rf(self, a):
        return struct.unpack(">f", struct.pack(">I", self.r32(a)))[0]

    def wf(self, a, x):
        self.w32(a, struct.unpack(">I", struct.pack(">f", f32(x)))[0])

    def rd(self, a):
        return struct.unpack(">d", struct.pack(">II", self.r32(a), self.r32(a + 4)))[0]

    def wd(self, a, x):
        hi, lo = struct.unpack(">II", struct.pack(">d", x))
        self.w32(a, hi)
        self.w32(a + 4, lo)

    def ea(self, ra, d):
        return ((self.r[ra] if ra else 0) + d) & 0xFFFFFFFF

    def cmp(self, crf, a, b):
        self.cr[crf] = 8 if a < b else (4 if a > b else 2)

    def call(self, addr, ints=(), floats=(), limit=20000):
        for i, v in enumerate(ints):
            self.r[3 + i] = v & 0xFFFFFFFF
        for i, v in enumerate(floats):
            self.f[1 + i] = v
        self.r[1] = 0x81000000
        self.lr = STOP
        pc = addr
        self.steps = 0
        while pc != STOP:
            self.steps += 1
            if pc in self.hooks:
                self.hooks[pc](self)
                pc = self.lr
                continue
            if self.steps > limit:
                raise RuntimeError("step limit")
            pc = self.step(pc)
        return self.r[3]

    def psq_addr(self, w, ps):
        ra = (w >> 16) & 31
        d = w & 0xFFF
        if d & 0x800:
            d -= 0x1000
        return ra, d

    def step(self, pc):
        w = self.r32(pc)
        op = w >> 26
        rd = (w >> 21) & 31
        ra = (w >> 16) & 31
        rb = (w >> 11) & 31
        d = s16(w & 0xFFFF)
        nxt = pc + 4
        R, F = self.r, self.f
        if op == 14:
            R[rd] = ((R[ra] if ra else 0) + d) & 0xFFFFFFFF
        elif op == 15:
            R[rd] = (((R[ra] if ra else 0)) + ((w & 0xFFFF) << 16)) & 0xFFFFFFFF
        elif op == 25:
            R[ra] = R[rd] | ((w & 0xFFFF) << 16)
        elif op == 27:
            R[ra] = R[rd] ^ ((w & 0xFFFF) << 16)
        elif op == 26:
            R[ra] = R[rd] ^ (w & 0xFFFF)
        elif op == 7:
            R[rd] = (s32(R[ra]) * d) & 0xFFFFFFFF
        elif op == 24:
            R[ra] = R[rd] | (w & 0xFFFF)
        elif op == 28 or op == 29:
            # andi. / andis.: always record into cr0
            R[ra] = R[rd] & ((w & 0xFFFF) << (16 if op == 29 else 0))
            self.cmp(0, s32(R[ra]), 0)
        elif op == 32:
            R[rd] = self.r32(self.ea(ra, d))
        elif op == 33:
            a = self.ea(ra, d)
            R[rd] = self.r32(a)
            R[ra] = a
        elif op == 34:
            R[rd] = self.rb(self.ea(ra, d))
        elif op == 40:
            a = self.ea(ra, d)
            R[rd] = (self.rb(a) << 8) | self.rb(a + 1)
        elif op == 42:
            a = self.ea(ra, d)
            R[rd] = s16((self.rb(a) << 8) | self.rb(a + 1)) & 0xFFFFFFFF
        elif op == 36:
            self.w32(self.ea(ra, d), R[rd])
        elif op == 37:
            a = self.ea(ra, d)
            self.w32(a, R[rd])
            R[ra] = a
        elif op == 38:
            self.mem[self.ea(ra, d)] = R[rd] & 0xFF
        elif op == 44:
            a = self.ea(ra, d)
            self.mem[a] = (R[rd] >> 8) & 0xFF
            self.mem[a + 1] = R[rd] & 0xFF
        elif op == 48:
            F[rd] = self.rf(self.ea(ra, d))
        elif op == 49:
            a = self.ea(ra, d)
            F[rd] = self.rf(a)
            R[ra] = a
        elif op == 50:
            F[rd] = self.rd(self.ea(ra, d))
        elif op == 52:
            self.wf(self.ea(ra, d), F[rd])
        elif op == 53:
            a = self.ea(ra, d)
            self.wf(a, F[rd])
            R[ra] = a
        elif op == 54:
            self.wd(self.ea(ra, d), F[rd])
        elif op == 11:
            self.cmp((rd >> 2) & 7, s32(R[ra]), d)
        elif op == 10:
            self.cmp((rd >> 2) & 7, R[ra], w & 0xFFFF)
        elif op == 21:
            sh = (w >> 11) & 31
            mb = (w >> 6) & 31
            me = (w >> 1) & 31
            v = R[rd] & 0xFFFFFFFF
            rot = ((v << sh) | (v >> (32 - sh))) & 0xFFFFFFFF if sh else v
            R[ra] = rot & mask(mb, me)
        elif op == 18:
            li = w & 0x03FFFFFC
            if li & 0x02000000:
                li -= 0x04000000
            if w & 1:
                self.lr = pc + 4
            nxt = (li if w & 2 else pc + li) & 0xFFFFFFFF
        elif op == 16:
            bo = rd
            bi = ra
            bd = w & 0xFFFC
            if bd & 0x8000:
                bd -= 0x10000
            take = True
            if not (bo & 4):
                self.ctr -= 1
                take = (self.ctr != 0) != bool(bo & 2)
            if not (bo & 16):
                bit = (self.cr[bi >> 2] >> (3 - (bi & 3))) & 1
                take = take and (bit == ((bo >> 3) & 1))
            if w & 1:
                self.lr = pc + 4
            if take:
                nxt = bd if w & 2 else pc + bd
        elif op == 19:
            xo = (w >> 1) & 0x3FF
            if xo == 16:
                # blr and conditional returns (bnelr and similar); ctr forms are not used
                take = True
                if not (rd & 16):
                    bit = (self.cr[ra >> 2] >> (3 - (ra & 3))) & 1
                    take = bit == ((rd >> 3) & 1)
                if take:
                    nxt = self.lr
            elif xo == 528:
                nxt = self.ctr
            elif xo == 193:
                pass  # crxor (crclr), condition bits unused here
            elif xo == 449:
                def getb(i):
                    return (self.cr[i >> 2] >> (3 - (i & 3))) & 1
                v = getb(ra) | getb(rb)
                m = 1 << (3 - (rd & 3))
                self.cr[rd >> 2] = (self.cr[rd >> 2] & ~m) | (m if v else 0)
            else:
                raise NotImplementedError("op19 %d at %08x" % (xo, pc))
        elif op == 31:
            xo = (w >> 1) & 0x3FF
            if xo == 339:
                spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
                R[rd] = self.lr if spr == 8 else self.ctr
            elif xo == 467:
                spr = ((w >> 16) & 31) | (((w >> 11) & 31) << 5)
                if spr == 8:
                    self.lr = R[rd]
                elif spr == 9:
                    self.ctr = R[rd]
                # GQR writes (912..919) are ignored: default quantisation
            elif xo == 444:
                R[ra] = R[rd] | R[rb]
            elif xo == 28:
                R[ra] = R[rd] & R[rb]
                if w & 1:
                    self.cmp(0, s32(R[ra]), 0)
            elif xo == 19:
                R[rd] = sum((self.cr[i] & 15) << (28 - 4 * i) for i in range(8))
            elif xo == 26:
                v = R[rd] & 0xFFFFFFFF
                R[ra] = 32 - v.bit_length()
            elif xo == 266:
                R[rd] = (R[ra] + R[rb]) & 0xFFFFFFFF
            elif xo == 40:
                R[rd] = (R[rb] - R[ra]) & 0xFFFFFFFF
            elif xo == 535:
                F[rd] = self.rf(self.ea(ra, 0) + R[rb] if ra else R[rb])
            elif xo == 0:
                self.cmp((rd >> 2) & 7, s32(R[ra]), s32(R[rb]))
            elif xo == 459:
                R[rd] = (R[ra] // R[rb]) & 0xFFFFFFFF if R[rb] else 0
            elif xo == 824:
                R[ra] = (s32(R[rd]) >> rb) & 0xFFFFFFFF
            elif xo == 24:
                R[ra] = (R[rd] << (R[rb] & 63)) & 0xFFFFFFFF if not R[rb] & 32 else 0
            elif xo == 536:
                R[ra] = (R[rd] >> (R[rb] & 63)) if not R[rb] & 32 else 0
            elif xo == 60:
                R[ra] = R[rd] & ~R[rb] & 0xFFFFFFFF
            elif xo == 124:
                R[ra] = ~(R[rd] | R[rb]) & 0xFFFFFFFF
            elif xo == 104:
                R[rd] = (-R[ra]) & 0xFFFFFFFF
            elif xo == 87:
                R[rd] = self.rb(R[rb] + (R[ra] if ra else 0))
            elif xo == 23:
                R[rd] = self.r32(R[rb] + (R[ra] if ra else 0))
            elif xo == 32:
                self.cmp((rd >> 2) & 7, R[ra], R[rb])
            elif xo == 954:
                R[ra] = (R[rd] & 0xFF) - 256 if R[rd] & 0x80 else R[rd] & 0xFF
                R[ra] &= 0xFFFFFFFF
            elif xo == 922:
                R[ra] = s16(R[rd] & 0xFFFF) & 0xFFFFFFFF
            else:
                raise NotImplementedError("op31 %d at %08x" % (xo, pc))
        elif op == 59 or op == 63:
            xo5 = (w >> 1) & 31
            xo10 = (w >> 1) & 0x3FF
            rc = (w >> 6) & 31
            a, b, c = F[ra], F[rb], F[rc]
            rn = f32 if op == 59 else (lambda x: x)
            if op == 63 and xo10 in (72, 40, 264, 12, 0, 32, 15):
                if xo10 == 12:
                    F[rd] = f32(b)
                elif xo10 in (0, 32):
                    if a != a or b != b:
                        self.cr[(rd >> 2) & 7] = 1
                    else:
                        self.cmp((rd >> 2) & 7, a, b)
                elif xo10 == 15:
                    F[rd] = struct.unpack(">d", struct.pack(">q", int(b)))[0]
                else:
                    F[rd] = {72: b, 40: -b, 264: abs(b)}[xo10]
            elif op == 63 and xo5 == 26:
                F[rd] = 1.0 / math.sqrt(b) if b > 0 else math.inf
            elif op == 63 and xo5 == 23:
                F[rd] = c if a >= 0 else b
            elif xo5 == 25:
                F[rd] = rn(a * c)
            elif xo5 == 20:
                F[rd] = rn(a - b)
            elif xo5 == 21:
                F[rd] = rn(a + b)
            elif xo5 == 29:
                F[rd] = rn(a * c + b)
            elif xo5 == 28:
                F[rd] = rn(a * c - b)
            elif xo5 == 30:
                F[rd] = rn(-(a * c - b))
            elif xo5 == 31:
                F[rd] = rn(-(a * c + b))
            elif xo5 == 18:
                F[rd] = rn(a / b) if b else math.copysign(math.inf, a) if a else math.nan
            else:
                raise NotImplementedError("op%d xo %d at %08x" % (op, xo5, pc))
        elif op in (56, 57, 60, 61):
            self.psq(op, w, pc)
        elif op == 4:
            self.ps_op(w, pc)
        else:
            raise NotImplementedError("op %d at %08x (%08x)" % (op, pc, w))
        return nxt & 0xFFFFFFFF

    def psq(self, op, w, pc):
        rd = (w >> 21) & 31
        ra = (w >> 16) & 31
        wbit = (w >> 15) & 1
        gqr = (w >> 12) & 7
        d = w & 0xFFF
        if d & 0x800:
            d -= 0x1000
        if gqr != 0:
            raise NotImplementedError("psq with GQR%d at %08x" % (gqr, pc))
        a = self.ea(ra, d)
        update = op in (57, 61)
        if op in (56, 57):
            self.f[rd] = self.rf(a)
            self.ps1[rd] = 1.0 if wbit else self.rf(a + 4)
        else:
            self.wf(a, self.f[rd])
            if not wbit:
                self.wf(a + 4, self.ps1[rd])
        if update:
            self.r[ra] = a

    def ps_op(self, w, pc):
        rd = (w >> 21) & 31
        ra = (w >> 16) & 31
        rb = (w >> 11) & 31
        rc = (w >> 6) & 31
        xo10 = (w >> 1) & 0x3FF
        xo5 = (w >> 1) & 31
        F, P = self.f, self.ps1
        a0, a1, b0, b1, c0, c1 = F[ra], P[ra], F[rb], P[rb], F[rc], P[rc]
        if xo10 in (528, 560, 592, 624):
            sel = (xo10 - 528) // 32
            lo = a0 if sel < 2 else a1
            hi = b0 if sel % 2 == 0 else b1
            F[rd], P[rd] = lo, hi
        elif xo10 == 72:
            F[rd], P[rd] = b0, b1
        elif xo10 == 40:
            F[rd], P[rd] = -b0, -b1
        elif xo10 == 264:
            F[rd], P[rd] = abs(b0), abs(b1)
        elif xo5 == 12:
            F[rd], P[rd] = f32(a0 * c0), f32(a1 * c0)
        elif xo5 == 13:
            F[rd], P[rd] = f32(a0 * c1), f32(a1 * c1)
        elif xo5 == 14:
            F[rd], P[rd] = f32(a0 * c0 + b0), f32(a1 * c0 + b1)
        elif xo5 == 15:
            F[rd], P[rd] = f32(a0 * c1 + b0), f32(a1 * c1 + b1)
        elif xo5 == 10:
            F[rd], P[rd] = f32(a0 * 1 + b1) if False else f32(a0 + b1), c1
        elif xo5 == 11:
            F[rd], P[rd] = c0, f32(a0 + b1)
        elif xo5 == 20:
            F[rd], P[rd] = f32(a0 - b0), f32(a1 - b1)
        elif xo5 == 21:
            F[rd], P[rd] = f32(a0 + b0), f32(a1 + b1)
        elif xo5 == 25:
            F[rd], P[rd] = f32(a0 * c0), f32(a1 * c1)
        elif xo5 == 28:
            F[rd], P[rd] = f32(a0 * c0 - b0), f32(a1 * c1 - b1)
        elif xo5 == 29:
            F[rd], P[rd] = f32(a0 * c0 + b0), f32(a1 * c1 + b1)
        elif xo5 == 30:
            F[rd], P[rd] = f32(-(a0 * c0 - b0)), f32(-(a1 * c1 - b1))
        elif xo5 == 31:
            F[rd], P[rd] = f32(-(a0 * c0 + b0)), f32(-(a1 * c1 + b1))
        else:
            raise NotImplementedError("ps xo %d/%d at %08x" % (xo10, xo5, pc))


def gen_sin_table(cpu):
    for i in range(65536):
        cpu.wf(SIN_TABLE + 4 * i, math.sin(3.141592025756836 * (2 * i) / 65536.0))


def rot_model(axis, angle_units):
    """Rodrigues matrix for a unit axis; 65536 units per turn."""
    t = angle_units * 2 * math.pi / 65536.0
    c, s = math.cos(t), math.sin(t)
    x, y, z = axis
    A = 1 - c
    return [
        [c + x * x * A, x * y * A - z * s, x * z * A + y * s],
        [y * x * A + z * s, c + y * y * A, y * z * A - x * s],
        [z * x * A - y * s, z * y * A + x * s, c + z * z * A],
    ]


def read_mat(cpu, a):
    return [[cpu.rf(a + 16 * i + 4 * j) for j in range(4)] for i in range(3)]


def write_mat(cpu, a, m):
    for i in range(3):
        for j in range(4):
            cpu.wf(a + 16 * i + 4 * j, m[i][j])


def maxdiff(a, b):
    """Compare the 3x3 block; the DOL stores row vectors (v*M), so a is
    compared with the transpose of the column-vector model b."""
    return max(abs(a[i][j] - b[j][i]) for i in range(3) for j in range(3))


def main():
    dol_path = Path(sys.argv[1])
    dol = dol_path.read_bytes()
    sha = hashlib.sha1(dol).hexdigest()
    if sha != DOL_SHA1:
        sys.exit("unexpected DOL hash " + sha)
    cpu = Cpu(dol)
    gen_sin_table(cpu)
    report = {"dol_sha1": sha, "checks": {}}

    # sin/cos accessors
    worst = 0.0
    for ang in (0, 1, 1000, 8192, 16384, 32768, 49152, 65535, 70000, -5):
        s = cpu.call(0x800D7B00, [ang])  # result in f1
        sv = cpu.f[1]
        cpu.call(0x800D7AE4, [ang])
        cv = cpu.f[1]
        t = (ang & 0xFFFF) * 2 * math.pi / 65536.0
        worst = max(worst, abs(sv - math.sin(t)), abs(cv - math.cos(t)))
    report["checks"]["sin_cos_table"] = {"max_abs_error": worst}

    # axis-angle builder, mode 0 (set)
    M = 0x82000000
    worst = 0.0
    for name, av in AXES.items():
        axis = [cpu.rf(av), cpu.rf(av + 4), cpu.rf(av + 8)]
        for ang in (0, 4096, 8192, 16384, 21845, 32768, 50000, 65000):
            t = ang * 2 * math.pi / 65536.0
            cpu.call(0x80195790, [M, av, 0], [1 - math.cos(t), math.sin(t)])
            worst = max(worst, maxdiff(read_mat(cpu, M), rot_model(axis, ang)))
    report["checks"]["axis_builder_mode0_vs_rodrigues"] = {"max_abs_error": worst}

    # composition modes: 0 = set, 1 = premultiply, 2 = postmultiply; mode 3
    # and above reach the assertion path at 0x80195A2C and are not executed.
    def build(mode_a, axis_a, ang_a, mode_b, axis_b, ang_b):
        for mode, ax, ang in ((mode_a, axis_a, ang_a), (mode_b, axis_b, ang_b)):
            t = ang * 2 * math.pi / 65536.0
            cpu.call(0x80195790, [M, AXES[ax], mode], [1 - math.cos(t), math.sin(t)])
        return read_mat(cpu, M)

    def mm(a, b):
        return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]

    def axis_of(n):
        a = AXES[n]
        return [cpu.rf(a), cpu.rf(a + 4), cpu.rf(a + 8)]

    comp = {}
    for mode in (1, 2):
        worst_n = worst_t = 0.0
        for ax1, a1, ax2, a2 in (("Y", 12000, "Z", 7000), ("X", 30000, "Y", 5000),
                                 ("Z", 20000, "X", 40000)):
            got = build(0, ax1, a1, mode, ax2, a2)
            R1 = rot_model(axis_of(ax1), a1)
            R2m = rot_model(axis_of(ax2), a2)
            pre, post = mm(R2m, R1), mm(R1, R2m)
            worst_n = max(worst_n, maxdiff(got, pre))   # new * old
            worst_t = max(worst_t, maxdiff(got, post))  # old * new
        comp["mode%d" % mode] = {"err_vs_new_times_old": worst_n,
                                 "err_vs_old_times_new": worst_t}
    report["checks"]["composition"] = comp

    # affine vector transform and rotation-only transform
    m = [[0.0] * 4 for _ in range(3)]
    cpu.call(0x80195790, [M, AXES["Y"], 0],
             [1 - math.cos(1.0), math.sin(1.0)])
    t = 9000 * 2 * math.pi / 65536.0
    cpu.call(0x80195790, [M, AXES["Y"], 0], [1 - math.cos(t), math.sin(t)])
    mat = read_mat(cpu, M)
    trans = (3.0, -2.0, 5.0)
    for j in range(3):
        cpu.wf(M + 0x30 + 4 * j, trans[j])
    src, dst = 0x82001000, 0x82002000
    vecs = [(1.0, 2.0, 3.0), (-4.0, 0.5, 7.25)]
    for i, v in enumerate(vecs):
        for j in range(3):
            cpu.wf(src + 12 * i + 4 * j, v[j])
    worst_a = worst_r = 0.0
    for fn, aff in ((0x8019941C, True), (0x8019947C, False)):
        cpu.call(fn, [dst, src, len(vecs), M])
        for i, v in enumerate(vecs):
            got = [cpu.rf(dst + 12 * i + 4 * j) for j in range(3)]
            exp = [sum(v[r] * mat[r][c] for r in range(3)) + (trans[c] if aff else 0.0)
                   for c in range(3)]
            err = max(abs(got[k] - exp[k]) for k in range(3))
            if aff:
                worst_a = max(worst_a, err)
            else:
                worst_r = max(worst_r, err)
    report["checks"]["vector_transform_affine"] = {"max_abs_error": worst_a}
    report["checks"]["vector_transform_rotation_only"] = {"max_abs_error": worst_r}

    # translation setup: mode 0 sets identity rotation plus translation
    pos = 0x82003000
    for j, v in enumerate((1.5, -2.5, 4.0)):
        cpu.wf(pos + 4 * j, v)
    cpu.call(0x80196050, [M, pos, 0])
    full = [[cpu.rf(M + 16 * i + 4 * j) for j in range(4)] for i in range(4)]
    report["checks"]["translation_setup_0x80196050"] = {
        "rows_at_stride_16": [[round(x, 6) for x in row] for row in full],
        "translation_at_0x30": full[3][:3] == [1.5, -2.5, 4.0]}

    print(json.dumps(report, indent=2))
    if len(sys.argv) > 2:
        out = Path(sys.argv[2])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
