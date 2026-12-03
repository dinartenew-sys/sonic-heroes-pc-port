"""Static census of the collision record forms passed to C_COLLI::Init (0x8003C200)
by the stage REL modules. Call sites are found from the relocation tables; the
record array is the nearest preceding address relocation (module-relative or
DOL-absolute). Sites whose array comes from a loaded pointer are reported as
runtime. Reads ignored local inputs only; prints form bytes, writes nothing.
Source observation, not retail parity.
Usage: python -I scripts/scan_collision_init_forms.py"""
import struct, glob, os, collections
dol = open('orig/G9SE8P/disc/sys/main.dol', 'rb').read()
_o = struct.unpack_from(">18I", dol, 0); _a = struct.unpack_from(">18I", dol, 0x48); _s = struct.unpack_from(">18I", dol, 0x90)
def rddol(a, n):
    for o, A, S in zip(_o, _a, _s):
        if S and A <= a and a + n <= A + S: return dol[o + a - A:o + a - A + n]
INIT = 0x8003C200
sg = lambda v: v - 65536 if v & 32768 else v
def parse(f):
    d = open(f, 'rb').read()
    nsec, secoff = struct.unpack_from(">II", d, 0xC)
    impoff, impsz = struct.unpack_from(">II", d, 0x28)
    secs = []
    for i in range(nsec):
        o, l = struct.unpack_from(">II", d, secoff + 8 * i); secs.append((o & ~3, l, o & 1))
    rel = {}
    for i in range(impsz // 8):
        m, ro = struct.unpack_from(">II", d, impoff + 8 * i)
        sec = None; off = 0; p = ro
        while True:
            dlt, t, s, add = struct.unpack_from(">HBBI", d, p); p += 8
            if t == 203: break
            if t == 202: sec = s; off = 0; continue
            off += dlt
            if t != 201: rel.setdefault((sec, off), []).append((t, m, s, add))
    return d, secs, rel
forms = collections.Counter(); status = collections.Counter(); f12 = []
for f in sorted(glob.glob('orig/G9SE8P/disc/files/*.rel')):
    d, secs, rel = parse(f)
    for (sec, off), lst in sorted(rel.items()):
        if not any(t == 10 and m == 0 and a == INIT for t, m, s, a in lst): continue
        base = secs[sec][0]; tbl = None; cnt = None; mulli = False
        for q in range(off - 4, off - 120, -4):
            x = struct.unpack_from(">I", d, base + q)[0]
            if (x >> 26) == 14 and ((x >> 21) & 31) == 5 and ((x >> 16) & 31) == 0 and cnt is None: cnt = sg(x & 0xFFFF)
            if (x >> 26) == 7 and (x & 0xFFFF) == 0x30: mulli = True
            if tbl is None:
                for r in rel.get((sec, q + 2), []):
                    if r[0] in (4, 5, 6): tbl = (r[1], r[2], r[3])
        if tbl is None or cnt is None: status['no array reloc (runtime pointer)'] += 1; print('runtime-pointer site:', os.path.basename(f), hex(off)); continue
        if tbl[0] == 0: recs = rddol(tbl[2], 0x30 * 8); where = 'dol%#x' % tbl[2]
        else:
            so, sl, _ = secs[tbl[1]]; recs = d[so + tbl[2]:so + tbl[2] + 0x30 * 8]; where = 'sec%d+%#x' % (tbl[1], tbl[2])
        if not recs: status['unmapped'] += 1; continue
        fs = [recs[i * 0x30 + 1] for i in range(len(recs) // 0x30)]
        use = fs if mulli else fs[:cnt]
        if mulli:   # index-addressed: array length unknown, stop at the first impossible form (>13)
            cut = next((i for i, v in enumerate(use) if v > 13), len(use)); use = use[:cut]
        status['indexed' if mulli else 'direct'] += 1
        forms.update(use)
        if any(v in (12, 13) for v in use): f12.append((os.path.basename(f), hex(off), where, use))
print('sites by kind:', dict(status))
print('forms (first records examined):', sorted(forms.items()))
print('arrays containing form 12/13:', f12)
