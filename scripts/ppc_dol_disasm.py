"""Minimal static PowerPC listing of a DOL address range (common integer, load/
store, float and branch forms only; others print as raw words). Verifies the
reference DOL SHA-1. Usage: python -I scripts/ppc_dol_disasm.py DOL START END"""
import hashlib, struct, sys
SHA1 = "9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8"
d = open(sys.argv[1], "rb").read()
assert hashlib.sha1(d).hexdigest() == SHA1, "DOL hash mismatch"
off = struct.unpack_from(">18I", d, 0); adr = struct.unpack_from(">18I", d, 0x48); sz = struct.unpack_from(">18I", d, 0x90)
def w(a):
    for o, A, S in zip(off, adr, sz):
        if S and A <= a < A + S: return struct.unpack_from(">I", d, o + a - A)[0]
    return 0
SP = {0x2C: "lfs", 0x30: "lfs", 0x34: "stfs", 0x32: "lfd", 0x36: "stfd"}
def dis(pc, x):
    op = x >> 26; rd = (x >> 21) & 31; ra = (x >> 16) & 31; rb = (x >> 11) & 31
    si = x & 0xFFFF; s = si - 0x10000 if si & 0x8000 else si
    if op == 18:
        li = x & 0x3FFFFFC; li -= 0x4000000 if li & 0x2000000 else 0
        t = (li if x & 2 else pc + li) & 0xFFFFFFFF
        return ("bl " if x & 1 else "b ") + hex(t)
    if op == 16:
        t = (x & 0xFFFC); t -= 0x10000 if t & 0x8000 else 0
        return f"bc {rd},{ra},{hex(pc + t)}"
    if op == 19:
        xo = (x >> 1) & 0x3FF
        return {16: "blr/bclr", 528: "bctr/bcctr"}.get(xo, f"op19.{xo}")
    gp = {14: "addi", 15: "addis", 24: "ori", 25: "oris", 32: "lwz", 33: "lwzu", 34: "lbz", 36: "stw", 37: "stwu", 38: "stb",
          40: "lhz", 42: "lha", 44: "sth", 48: "lfs", 50: "lfd", 52: "stfs", 54: "stfd", 11: "cmpwi", 10: "cmplwi",
          12: "addic", 7: "mulli", 28: "andi."}
    if op in gp:
        if op in (11, 10): return f"{gp[op]} cr{rd>>2},r{ra},{s}"
        if op in (24, 25, 28): return f"{gp[op]} r{ra},r{rd},{hex(si)}"
        if op in (48, 50, 52, 54): return f"{gp[op]} f{rd},{s}(r{ra})"
        if op in (14, 15): return f"{gp[op]} r{rd},r{ra},{s if op == 14 else hex(si)}"
        return f"{gp[op]} r{rd},{s}(r{ra})"
    if op == 31:
        xo = (x >> 1) & 0x3FF
        n = {444: "or", 266: "add", 40: "subf", 0: "cmpw", 32: "cmplw", 23: "lwzx", 339: "mfspr", 467: "mtspr", 28: "and", 235: "mullw", 24: "slw", 536: "srw"}.get(xo, f"op31.{xo}")
        return f"{n} r{rd},r{ra},r{rb}"
    if op in (59, 63):
        xo = (x >> 1) & 0x1F; fd = rd; fa = ra; fb = rb; fc = (x >> 6) & 31
        n = {63: {18: "fdiv", 20: "fsub", 21: "fadd", 25: "fmul", 29: "fmadd", 28: "fmsub", 30: "fnmsub", 31: "fnmadd", 26: "frsqrte"}, 59: {18: "fdivs", 20: "fsubs", 21: "fadds", 25: "fmuls", 29: "fmadds", 28: "fmsubs", 30: "fnmsubs", 31: "fnmadds"}}[op].get(xo)
        if n is None:
            xo10 = (x >> 1) & 0x3FF
            n = {63: {72: "fmr", 40: "fneg", 264: "fabs", 12: "frsp", 0: "fcmpu", 32: "fcmpo", 14: "fctiw", 15: "fctiwz"}.get(xo10, f"fp63.{xo10}")}.get(op, f"fp59.{xo}")
            return f"{n} f{fd},f{fa},f{fb}"
        return f"{n} f{fd},f{fa},f{fb},f{fc}"
    return f"?op{op}"
a, e = int(sys.argv[2], 16), int(sys.argv[3], 16)
for pc in range(a, e, 4):
    x = w(pc); print(f"{pc:08x}  {x:08x}  {dis(pc, x)}")
