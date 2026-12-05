#!/usr/bin/env python3
"""Replays stage_ccl_frame shadow-diff scenes (lines 'scene form=.. push=.. rpos=.. dims=.. centre=.. prev=..'
printed by tests/stage_ccl_frame_tests.cpp) through the real fn_800215A8 in the Gekko interpreter, with the
same owner layout as the shadow adapter: owner 0 = team body (kind 0, id 0, one form-9 record, radius 4,
push 1), owner 1 = the authored record (kind 0, id 1, record centre 0, position = record position).
Owner ranges are the ones Init's CalcRange (0x80021384, model in probe_set_ownership.py) would store, so the
owner-level range test of the pair loop runs as it would for real owners; --wide forces range 100 instead
(record-level handler behaviour only). Prints the interpreter's final body centre and flags. Synthetic
interpreter numbers, not retail parity.

With --dump, SCENES.txt is the file written by 'stage_ccl_frame_tests --dump PATH' (single, multi-record and
team scenes: bodies are owners 0.. with the dumped id, 0 or real player ids 1..3 for the 'real-' tags; records
follow with ids max(body id) + 1.., as in the shadow adapter), and every body's interpreter centre (tolerance
2e-3) and flags (masked to 0x013F) are compared with the engine's. The object pointer table 0x802AD0D0, which
the handlers index with id - 1 for owners with id >= 1 (9/0 redirects its push there; most others mirror their
push there as well as moving the owner), is pointed at zeroed scratch objects, and each body's scratch
+0x48..0x50 is compared with the engine's table delta (t=, all writes). Damage-sweep scenes also carry the body
side (push, dmg, w4), attack and hit points of every owner; the final hit points are compared too (ohp). Prints
mismatches and a tally.

Usage: python -I scripts/replay_shadow_scenes.py DOL SCENES.txt [--wide] [--dump] [--history-id0]
"""
import re, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import probe_pair_engine as P
import probe_set_ownership as O


# Owners of the scene being replayed, for the --history-id0 stand-in.
CURRENT = []
# 0x802AD0D0: object pointer table read by fn_800308F0 at index id - 1. Harness choice: one zeroed scratch object
# per id (the real table holds the player objects; only their +0x48..0x50 vector is touched here).
TABLE, SCRATCH = 0x802AD0D0, 0x82300000
_put = P.put


def put_with_table(c, scene):
    addrs = _put(c, scene)
    for o in scene["owners"]:
        if o["id"] >= 1:
            a = SCRATCH + 0x100 * (o["id"] - 1)
            P.H.clear(c, a, 0x100)
            c.w32(TABLE + 4 * (o["id"] - 1), a)
    LAST[0] = c
    return addrs


LAST = [None]
P.put = put_with_table


def vec(s):
    return tuple(P.f32(float(x)) for x in s.split(","))


def parse_dump(line):
    """'scene tag=T n=N | body c=.. p=.. | rec form=.. push=.. pos=.. dims=.. | out c=.. flags=..' (--dump output)."""
    parts = [p.strip() for p in line.split("|")]
    head = dict(re.findall(r"(\w+)=([^ ]+)", parts[0]))
    bodies, recs, outs = [], [], []
    for p in parts[1:]:
        kind, _, rest = p.partition(" ")
        kv = dict(re.findall(r"(\w+)=([^ ]+)", rest))
        (bodies if kind == "body" else recs if kind == "rec" else outs).append(kv)
    return head, bodies, recs, outs


def replay_dump(dol, path, wide):
    rng = lambda r: 100.0 if wide else P.f32(O.model_range([dict(form=r["form"], center=r["center"], dims=r["dims"])]))
    tally = {}
    t_moved = [0]
    for line in Path(path).read_text().splitlines():
        if not line.startswith("scene tag="): continue
        head, bodies, recs, outs = parse_dump(line)
        owners = []
        ids = [int(b.get("id", "0")) for b in bodies]
        first_rec = max(ids) + 1 if max(ids) > 0 else 1
        for b, oid in zip(bodies, ids):
            # push/dmg/w4/atk/hp are dumped since the damage sweep; older dumps default to the fixed body side.
            r = dict(form=9, push=int(b.get("push", "1")), dmg=int(b.get("dmg", "0")) & ~0x10, w4=int(b.get("w4", "0"), 16),
                     center=(0.0, 0.0, 0.0), dims=(4.0, 0.0, 0.0), yaw=0)
            owners.append(dict(kind=0, flags=0, range=rng(r), id=oid, atk=int(b.get("atk", "0")), hp=int(b.get("hp", "0")),
                               pos=vec(b["c"]), prev=vec(b["p"]), yaw=0, recs=[r]))
        for k, q in enumerate(recs):
            # kind/dmg/w4/yaw are dumped since the authored-record sweep; older dumps default to 0. The shadow puts the
            # partner yaw on the owner angle (+0x70), the record angle stays 0.
            # Init's ClearInfo clears damage-byte bit 0x10 of every record.
            r = dict(form=int(q["form"]), push=int(q["push"]), dmg=int(q.get("dmg", "0")) & ~0x10, w4=int(q.get("w4", "0"), 16),
                     center=(0.0, 0.0, 0.0), dims=vec(q["dims"]), yaw=0)
            pos = vec(q["pos"])
            kind = int(q.get("kind", "0"))
            # Init (0x8003C200) sets flag 0x40 for kinds 2, 3 and 7, as the engine's Owner::Init does.
            owners.append(dict(kind=kind, flags=0x40 if kind in (2, 3, 7) else 0, range=rng(r), id=k + first_rec,
                               atk=int(q.get("atk", "0")), hp=int(q.get("hp", "0")), pos=pos,
                               prev=pos, yaw=int(q.get("yaw", "0")), recs=[r]))
        CURRENT[:] = owners
        got = P.run_scene(dol, dict(owners=owners))
        t = tally.setdefault(head["tag"], [0, 0])
        t[0] += 1
        bad = []
        # Hit points (damage sweep): 'ohp' parts carry the engine's body hp, records carry ohp= on their own part.
        hps = [o for o in outs if "body" in o and "hp" in o and "c" not in o]
        outs = [o for o in outs if "c" in o]
        for h in hps:
            i = int(h["body"])
            if got[i]["hp"] != int(h["hp"]):
                bad.append(f"body {i} engine hp={h['hp']} interp hp={got[i]['hp']}")
        for k, q in enumerate(recs):
            if "ohp" in q and got[len(bodies) + k]["hp"] != int(q["ohp"]):
                bad.append(f"rec {k} engine hp={q['ohp']} interp hp={got[len(bodies) + k]['hp']}")
        for i, o in enumerate(outs):
            want_c, want_f = vec(o["c"]), int(o["flags"], 16)
            pos, flags = got[i]["pos"], got[i]["flags"] & 0x013F
            if flags != want_f or any(abs(a - b) > 2e-3 for a, b in zip(pos, want_c)):
                bad.append(f"body {i} engine c={o['c']} flags={want_f:x} interp c={pos[0]:.6g},{pos[1]:.6g},{pos[2]:.6g} flags={flags:x}")
            if "t" in o and ids[i] >= 1:
                want_t = vec(o["t"])
                a = SCRATCH + 0x100 * (ids[i] - 1)
                got_t = tuple(LAST[0].rf(a + 0x48 + 4 * j) for j in range(3))
                t_moved[0] += any(x != 0.0 for x in want_t)
                if any(abs(x - y) > 2e-3 for x, y in zip(got_t, want_t)):
                    bad.append(f"body {i} engine t={o['t']} interp t={got_t[0]:.6g},{got_t[1]:.6g},{got_t[2]:.6g}")
        if bad:
            t[1] += 1
            print(f"MISMATCH tag={head['tag']} n={head['n']}: " + "; ".join(bad))
    for tag, (n, bad) in tally.items():
        print(f"{tag}: {n} scenes, {bad} mismatch")
    print(f"bodies with a non-zero table delta: {t_moved[0]}")
    return sum(b for _, b in tally.values())


def main():
    dol, path = sys.argv[1], sys.argv[2]
    wide = "--wide" in sys.argv[3:]
    dol = Path(dol).read_bytes()
    assert P.hashlib.sha1(dol).hexdigest() == P.v.DOL_SHA1
    if "--history-id0" in sys.argv[3:]:
        # The shadow gives every body object id 0. The handlers that read the previous point through the
        # position-history lookup fn_8003E2E4 (9/3, 9/4, 9/6, 9/7) pass id - 1 = 0xFFFFFFFF, which the stand-in (keyed
        # by id) misses, so those handlers never see the body's previous point. This option resolves id 0 like any other
        # kind-0 id (the calling body's own previous point), i.e. it asks whether the engine is right given a working
        # history entry for every body.
        make = P.make_cpu
        def make_cpu(d):
            c = make(d)
            def lookup(cc):
                key = (cc.r[3] + 1) & 0xFFFFFFFF
                prev = cc.prev_by_id.get(key)
                if key == 0:
                    # Several bodies share id 0, so pick the calling one: r19 holds the form-9 owner's record pointer at
                    # this call in 9/3, 9/4, 9/6 and 9/7 (register scan of the interpreter, body first and body second).
                    n = (cc.r[19] - P.OWNER_BASE) // 0x400
                    o = CURRENT[n] if 0 <= n < len(CURRENT) else None
                    prev = o["prev"] if o and o["kind"] == 0 and o["id"] == 0 else None
                if prev is None:
                    cc.r[3] = 0
                    return
                if cc.r[5]:
                    for j in range(3): cc.wf(cc.r[5] + 4 * j, prev[j])
                cc.r[3] = 1
            c.hooks[0x8003E2E4] = lookup
            return c
        P.make_cpu = make_cpu
    if "--dump" in sys.argv[3:]:
        sys.exit(1 if replay_dump(dol, path, wide) else 0)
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
