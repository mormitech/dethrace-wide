#!/usr/bin/env python3
"""netmeasure.py <folder of net.sh>: how well the copies agree. For every player, what each other copy shows is compared with what the player's own
copy shows at the same moment of the race: the distance in metres, and how much the shown car jerks compared with the real one."""
import csv, glob, math, os, sys
from bisect import bisect_left

D = sys.argv[1]
START = float(sys.argv[2]) * 1000 if len(sys.argv) > 2 else 2000
copies = {}
for name in sorted(glob.glob(os.path.join(D, '*.csv.net'))):
    rows = {}
    for r in csv.DictReader(open(name)):
        try:
            rows.setdefault(r['player'], []).append({k: (v if k == 'player' else float(v)) for k, v in r.items()})
        except (TypeError, ValueError):
            pass  # the last line of a copy that was stopped
    copies[os.path.basename(name).split('.')[0]] = rows
own = {p: rows for c in copies.values() for p, rows in c.items() if rows and rows[0]['here'] >= 0}


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p))] if v else float('nan')


def jerk(rows):
    """metres by which a frame's place differs from going on evenly"""
    out = []
    for a, b, c in zip(rows, rows[1:], rows[2:]):
        d1, d2 = b['race_ms'] - a['race_ms'], c['race_ms'] - b['race_ms']
        if 5 < d1 < 60 and 5 < d2 < 60:
            out.append(math.hypot(*(c[k] - b[k] - (b[k] - a[k]) * d2 / d1 for k in 'xz')))
    return out


print('player   seen by  frames | distance m: middle  95%%    worst | turn deg 95%% | jerk cm 99%%: real shown | news/s  age ms  corrected m: avg worst  jumps' % ())
for p, real in own.items():
    real = [r for r in real if r['race_ms'] >= START and not r['disabled']]
    t = [r['race_ms'] for r in real]
    for c, rows in copies.items():
        seen = [r for r in rows.get(p, []) if r['race_ms'] >= START and not r['disabled']]
        if not seen or seen[0]['here'] >= 0 or not t:
            continue
        dist, turn = [], []
        for r in seen:
            i = bisect_left(t, r['race_ms'])
            if 0 < i < len(t) and t[i] - t[i - 1] < 200:
                a, b = real[i - 1], real[i]
                f = (r['race_ms'] - t[i - 1]) / max(1e-9, t[i] - t[i - 1])
                dist.append(math.sqrt(sum((a[k] + (b[k] - a[k]) * f - r[k]) ** 2 for k in 'xyz')))
                turn.append(abs((b['yaw'] - r['yaw'] + 180) % 360 - 180))
        s, e = seen[0], seen[-1]
        secs = max(.001, (e['race_ms'] - s['race_ms']) / 1000)
        cor = [r['corrected'] for r in seen]
        print('%-9s copy %s  %6d |           %7.2f %7.2f %7.2f |      %7.1f |        %7.1f %7.1f     |  %5.1f  %5.0f   %7.2f %7.2f %5d' % (
            p, c, len(seen), pct(dist, .5), pct(dist, .95), pct(dist, 1), pct(turn, .95), pct(jerk(real), .99) * 100, pct(jerk(seen), .99) * 100,
            (e['news'] - s['news']) / secs, pct([r['age'] for r in seen], .5), sum(cor) / len(cor), max(cor), e['jumps'] - s['jumps']))
