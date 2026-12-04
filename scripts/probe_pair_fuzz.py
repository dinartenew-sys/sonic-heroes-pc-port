#!/usr/bin/env python3
"""Focused fuzz scenes for the pair engine: two owners, a form-9 body (kind 0 or 9) against one
partner record of a chosen form, positions near contact, on the same 0.25 grid as
probe_pair_engine.py. The real fn_800215A8 frame runs in the Gekko interpreter; the golden has the
same format as pair_engine_expectations.txt so tests/ccl_engine_tests.cpp compares it unchanged.
Synthetic interpreter numbers, not retail parity.

Usage: python -I scripts/probe_pair_fuzz.py DOL emit OUT.txt [per_form]
PAIR_FUZZ_BASE (default 7000) shifts the seeds to draw scenes beyond the fitted set.
"""
import hashlib, os, random, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_matrix_helpers as v
import probe_pair_engine as P
import probe_set_ownership as S
import probe_hit_damage as H

# partner kind per form (the pair loops route by owner kind; kind 1 carries form 1)
FORMS = {1: [1, 2, 3, 4, 5, 6, 7], 2: [2], 3: [3], 4: [4], 5: [5], 6: [6], 7: [7], 8: [2, 3, 4], 11: [2, 3, 4], 12: [2, 3, 4], 13: [2, 3, 4]}


def scene(form, k, per):
    rng = random.Random(int(os.environ.get("PAIR_FUZZ_BASE", "7000")) + form * 1000 + k)
    kinds_p = FORMS[form]
    ang = rng.random() < 0.0
    d9 = (rng.choice([0.5, 0.75, 1.0]), rng.choice([0.5, 1.0, 1.5]), rng.choice([0.5, 1.0]))
    if form == 1:
        dp = (rng.choice([0.5, 1.0, 1.5]), rng.choice([1.0, 2.0, 3.0]), rng.choice([0.5, 1.0]))
    else:
        dp = (rng.choice([1.0, 1.5, 2.0, 3.0]), rng.choice([1.0, 2.0, 3.0]), rng.choice([1.0, 2.0, 3.0]))
    reach = d9[0] + max(dp) + 0.5
    w4p = rng.choice([0, 0, 0x400, 0x400, 0x800, 0x4, 0x8, 0x20400, 0x4000, 0x4400, 0x04000000, 0x04000400, 0x10000000, 0x2000, 0x1000, 0x100, 0x200, 0x40, 0x80])
    w49 = rng.choice([0, 0, 0x400, 0x400, 0x4000])
    push_p = rng.choice([0, 0, 1, 2, 3, 0xFF]) if form != 1 else rng.choice([0, 2, 0, 1, 3])
    recp = dict(form=form, push=push_p, dmg=rng.choice([0, 1, 2, 3, 0x12, 0x42, 0x0C]), w4=w4p,
                center=(0., 0., 0.), dims=dp, yaw=0)
    rec9 = dict(form=9, push=rng.choice([0, 1, 1, 2, 0xFF]), dmg=rng.choice([0, 1, 2, 3, 0x12, 0x13, 0x07]), w4=w49,
                center=(0., 0., 0.), dims=d9, yaw=0)
    g = lambda lim: P.grid(rng, -lim, lim)
    p9 = (g(reach), g(reach), g(reach))
    prev = tuple(P.f32(p + rng.choice([-2.0, -1.0, -0.5, 0.0, 0.0, 0.5, 1.0, 2.0, 4.0])) for p in p9)
    owners = [dict(kind=rng.choice([0, 9]), flags=rng.choice([0, 0, 0x20, 0x80]), range=100.0, id=1, atk=2, hp=10, pos=p9, prev=prev, yaw=0, recs=[rec9]),
              dict(kind=rng.choice(kinds_p), flags=rng.choice([0, 0, 0, 0x20]), range=100.0, id=rng.randint(2, 6), atk=1, hp=10,
                   pos=(0., 0., 0.), prev=(0., 0., 0.), yaw=0, recs=[recp])]
    return dict(owners=owners)


def main():
    dol = Path(sys.argv[1]).read_bytes()
    assert hashlib.sha1(dol).hexdigest() == v.DOL_SHA1
    out = sys.argv[3]
    per = int(sys.argv[4]) if len(sys.argv) > 4 else 40
    only = [int(x) for x in sys.argv[5].split(",")] if len(sys.argv) > 5 else sorted(FORMS)
    cpu = S.ProbeCpu(dol)
    team_map = H.build_team_table(cpu)
    tbl = [cpu.rb(H.TABLE_DMG + k) for k in range(12)]
    with Path(out).open("w", newline="\n") as f:
        f.write("# Synthetic fuzz expectations: two-owner frames, form-9 body against one partner form, run in the\n")
        f.write("# Gekko interpreter by scripts/probe_pair_fuzz.py. Synthetic interpreter numbers, not retail parity.\n")
        f.write("skip " + " ".join("%x" % t for t in P.SKIP) + "\n")
        f.write("kindmask " + " ".join("%d" % t for t in tbl) + "\n")
        f.write("team " + " ".join("%d:%d" % (k, team_map[k]) for k in sorted(team_map)) + "\n")
        if P.AXIS_MODE: f.write("mode %d\n" % P.AXIS_MODE)
        for form in only:
            for k in range(per):
                sc = scene(form, k, per)
                P.fmt(f, "f%d_%d" % (form, k), sc, P.run_scene(dol, sc))
    print("wrote", out)


if __name__=="__main__": main()
