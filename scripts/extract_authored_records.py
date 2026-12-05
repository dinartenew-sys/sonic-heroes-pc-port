#!/usr/bin/env python3
"""Extracts the static collision record arrays (CCL_INFO, 0x30 bytes each) that the stage REL modules pass to
C_COLLI::Init (0x8003C200, Init(info=r4, count=r5, kind=r6)) and writes one line per record to OUT:

  rec src=MODULE:SITE idx=I kind=K form=F push=P dmg=D w4=W center=X,Y,Z dims=A,B,C ax=AX ay=AY az=AZ

Sites are found as in scan_collision_init_forms.py: the array is the nearest preceding address relocation, the
count a preceding 'li r5,N', the owner kind a preceding 'li r6,K' (-1 when r6 is not a visible constant).
Index-addressed sites (mulli 0x30, count unknown) are skipped, as are runtime-pointer sites. The output contains
original game data: write it to an ignored local path (build/local-reports/), never commit it.
Source observation, not retail parity.

Usage: python -I scripts/extract_authored_records.py ORIG_DISC_FILES_DIR MAIN_DOL OUT"""
import glob, os, struct, sys

INIT = 0x8003C200


def sg(v):
    return v - 65536 if v & 32768 else v


def main():
    files_dir, dol_path, out_path = sys.argv[1:4]
    dol = open(dol_path, 'rb').read()
    offs, addrs, sizes = (struct.unpack_from(">18I", dol, o) for o in (0, 0x48, 0x90))

    def rddol(a, n):
        for o, A, S in zip(offs, addrs, sizes):
            if S and A <= a and a + n <= A + S: return dol[o + a - A:o + a - A + n]
        return None

    lines, sites, skipped = [], 0, {}
    for f in sorted(glob.glob(os.path.join(files_dir, '*.rel'))):
        d = open(f, 'rb').read()
        nsec, secoff = struct.unpack_from(">II", d, 0xC)
        impoff, impsz = struct.unpack_from(">II", d, 0x28)
        secs = [(lambda o, l: (o & ~3, l))(*struct.unpack_from(">II", d, secoff + 8 * i)) for i in range(nsec)]
        rel = {}
        for i in range(impsz // 8):
            m, p = struct.unpack_from(">II", d, impoff + 8 * i)
            sec, off = None, 0
            while True:
                dlt, t, s, add = struct.unpack_from(">HBBI", d, p); p += 8
                if t == 203: break
                if t == 202: sec, off = s, 0; continue
                off += dlt
                if t != 201: rel.setdefault((sec, off), []).append((t, m, s, add))
        for (sec, off), lst in sorted(rel.items()):
            if not any(t == 10 and m == 0 and a == INIT for t, m, s, a in lst): continue
            base = secs[sec][0]
            tbl = cnt = kind = None
            mulli = False
            for q in range(off - 4, off - 120, -4):
                x = struct.unpack_from(">I", d, base + q)[0]
                op, rd, ra = x >> 26, (x >> 21) & 31, (x >> 16) & 31
                if op == 14 and ra == 0 and rd == 5 and cnt is None: cnt = sg(x & 0xFFFF)
                if op == 14 and ra == 0 and rd == 6 and kind is None: kind = sg(x & 0xFFFF)
                if op == 7 and (x & 0xFFFF) == 0x30: mulli = True
                if tbl is None:
                    for r in rel.get((sec, q + 2), []):
                        if r[0] in (4, 5, 6): tbl = (r[1], r[2], r[3])
            site = '%s:%d+%#x' % (os.path.basename(f), sec, off)
            if mulli: skipped['indexed'] = skipped.get('indexed', 0) + 1; continue
            if tbl is None or cnt is None or cnt <= 0 or cnt > 32:
                skipped['runtime'] = skipped.get('runtime', 0) + 1; continue
            if tbl[0] == 0: recs = rddol(tbl[2], 0x30 * cnt)
            else:
                so = secs[tbl[1]][0]; recs = d[so + tbl[2]:so + tbl[2] + 0x30 * cnt]
            if not recs or len(recs) < 0x30 * cnt:
                skipped['unmapped'] = skipped.get('unmapped', 0) + 1; continue
            sites += 1
            for i in range(cnt):
                r = recs[0x30 * i:0x30 * (i + 1)]
                _, form, push, dmg = r[0], r[1], r[2], r[3]
                w4 = struct.unpack_from(">I", r, 4)[0]
                c = struct.unpack_from(">3f", r, 8)
                dm = struct.unpack_from(">3f", r, 0x14)
                ax, ay, az = struct.unpack_from(">3I", r, 0x24)
                lines.append("rec src=%s idx=%d kind=%d form=%d push=%d dmg=%d w4=%#x center=%.9g,%.9g,%.9g "
                             "dims=%.9g,%.9g,%.9g ax=%#x ay=%#x az=%#x" % (site, i, -1 if kind is None else kind, form,
                                                                            push, dmg, w4, *c, *dm, ax, ay, az))
    with open(out_path, 'w') as fo:
        fo.write("\n".join(lines) + "\n")
    print("static sites %d, records %d, skipped %s" % (sites, len(lines), skipped))


if __name__ == "__main__":
    main()
