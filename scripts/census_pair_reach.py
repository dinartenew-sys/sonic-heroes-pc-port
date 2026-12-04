"""Static census of the partner records that retail stage modules and the DOL pass to
C_COLLI::Init (0x8003C200), refined by the record fields that select the unmodelled pair
branches: word4 bits 0x04000000 / 0x10000000, nonzero angle words (+0x24/+0x28/+0x2C), and
dimension relations. Reuses the call-site resolver of scan_collision_init_forms.py. Reads the
ignored local inputs only and prints COUNTS only (no record bytes). Source observation, not
retail parity: static arrays only (index-addressed arrays are read until the first form > 13).
Usage: python -I scripts/census_pair_reach.py"""
import struct, glob, os, collections
dol = open('orig/G9SE8P/disc/sys/main.dol', 'rb').read()
_o = struct.unpack_from(">18I", dol, 0); _a = struct.unpack_from(">18I", dol, 0x48); _s = struct.unpack_from(">18I", dol, 0x90)
def rddol(a, n):
    for o, A, S in zip(_o, _a, _s):
        if S and A <= a and a + n <= A + S: return dol[o + a - A:o + a - A + n]
INIT = 0x8003C200
sg = lambda v: v - 65536 if v & 32768 else v
src = open('scripts/scan_collision_init_forms.py').read()
start = src.index("def parse"); end = src.index("forms = collections")
exec(src[start:end])
recs_by_form = collections.defaultdict(collections.Counter)   # form -> Counter of feature tuples
sites_by_form = collections.defaultdict(set)
total = collections.Counter()
for f in sorted(glob.glob('orig/G9SE8P/disc/files/*.rel')):
    d, secs, rel = parse(f)
    seen = set()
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
        if tbl is None or cnt is None: continue
        key = (os.path.basename(f), tbl)
        if key in seen: continue   # count each distinct array once per module
        seen.add(key)
        n = 16 if mulli else max(0, min(cnt, 16))
        if tbl[0] == 0: recs = rddol(tbl[2], 0x30 * n)
        else:
            so, sl, _ = secs[tbl[1]]; recs = d[so + tbl[2]:so + tbl[2] + 0x30 * n]
        if not recs: continue
        for i in range(len(recs) // 0x30):
            r = recs[i * 0x30:(i + 1) * 0x30]
            form = r[1]
            if form > 13: break
            w4 = struct.unpack_from(">I", r, 4)[0]
            dims = struct.unpack_from(">3f", r, 0x14)
            ang = struct.unpack_from(">3I", r, 0x24)
            feat = ("w4_04000000" if w4 & 0x04000000 else "") + ("|w4_10000000" if w4 & 0x10000000 else "") + \
                   ("|yaw24" if ang[0] else "") + ("|yaw28" if ang[1] else "") + ("|yaw2C" if ang[2] else "") + \
                   ("|w4_04" if w4 & 4 else "") + ("|w4_08" if w4 & 8 else "") + ("|w4_20" if w4 & 0x20 else "") + ("|w4_8000" if w4 & 0x8000 else "")
            recs_by_form[form][feat or "plain"] += 1
            total[form] += 1
print("distinct arrays x records by form:", sorted(total.items()))
for form in sorted(recs_by_form):
    print("form", form, "records", total[form])
    for feat, n in recs_by_form[form].most_common(): print("   %-45s %d" % (feat, n))
