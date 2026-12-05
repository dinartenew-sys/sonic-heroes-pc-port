#!/usr/bin/env python3
"""Replays stage_ccl_frame shadow-diff scenes (lines 'scene form=.. push=.. rpos=.. dims=.. centre=.. prev=..'
printed by tests/stage_ccl_frame_tests.cpp) through the real fn_800215A8 in the Gekko interpreter, with the
same owner layout as the shadow adapter: owner 0 = team body (kind 0, id 0, one form-9 record, radius 4,
push 1), owner 1 = the authored record (kind 0, id 1, record centre 0, position = record position).
Owner ranges are the ones Init's CalcRange (0x80021384, model in probe_set_ownership.py) would store, so the
owner-level range test of the pair loop runs as it would for real owners; --wide forces range 100 instead
(record-level handler behaviour only). Prints the interpreter's final body centre and flags. Synthetic
interpreter numbers, not retail parity.

Usage: python -I scripts/replay_shadow_scenes.py DOL SCENES.txt [--wide]
"""
import re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import probe_pair_engine as P
import probe_set_ownership as O


def vec(s):
    return tuple(P.f32(float(x)) for x in s.split(","))


def main():
    dol, path = sys.argv[1], sys.argv[2]
    wide = "--wide" in sys.argv[3:]
    dol = Path(dol).read_bytes()
    assert P.hashlib.sha1(dol).hexdigest() == P.v.DOL_SHA1
    for line in Path(path).read_text().splitlines():
        m = dict(re.findall(r"(\w+)=([^ ]+)", line))
        if "form" not in m: continue
        rec_body = dict(form=9, push=1, dmg=0, w4=0, center=(0.0, 0.0, 0.0), dims=(4.0, 0.0, 0.0), yaw=0)
        rec_part = dict(form=int(m["form"]), push=int(m["push"]), dmg=0, w4=0, center=(0.0, 0.0, 0.0),
                        dims=vec(m["dims"]), yaw=0)
        rpos = vec(m["rpos"])
        rng = lambda r: 100.0 if wide else P.f32(O.model_range([dict(form=r["form"], center=r["center"], dims=r["dims"])]))
        scene = dict(owners=[
            dict(kind=0, flags=0, range=rng(rec_body), id=0, atk=0, hp=0, pos=vec(m["centre"]), prev=vec(m["prev"]), yaw=0, recs=[rec_body]),
            dict(kind=0, flags=0, range=rng(rec_part), id=1, atk=0, hp=0, pos=rpos, prev=rpos, yaw=0, recs=[rec_part]),
        ])
        out = P.run_scene(dol, scene)
        b = out[0]
        print(f"form {m['form']} interp pos={b['pos'][0]:.6g},{b['pos'][1]:.6g},{b['pos'][2]:.6g} flags={b['flags']:x} "
              f"partner flags={out[1]['flags']:x} pos={out[1]['pos'][0]:.6g},{out[1]['pos'][1]:.6g},{out[1]['pos'][2]:.6g}")


if __name__ == "__main__":
    main()
