#!/usr/bin/env python3
"""stutter.py <drive.csv>: looks for stutter in a drive saved in the game (Save drive), and says what each one was.
late    the computer showed a frame late (the game's movement can be fine)
camera  the camera turned unevenly while the car did not
car     the car itself turned unevenly: a bump, a crash, or the physics"""
import csv, math, statistics as st, sys

def wrap(d):
    return (d + 180) % 360 - 180

def yaw(r, n):
    return math.degrees(math.atan2(float(r[n + '.0']), float(r[n + '.2'])))

for f in sys.argv[1:]:
    lines = open(f).read().splitlines()
    head = dict(l[2:].split(' ', 1) for l in lines if l.startswith('# ') and ' ' in l[2:])
    rows = list(csv.DictReader(l for l in lines if not l.startswith('#')))
    print('%s: version %s, track %s, car %s, %d frames, %.0f s' % (f, head.get('version'), head.get('track'), head.get('car_file'), len(rows),
        (int(rows[-1]['game_ms']) - int(rows[0]['game_ms'])) / 1000))
    real = [float(b['real_ms']) - float(a['real_ms']) for a, b in zip(rows, rows[1:])]
    typical = st.median(real)
    rate = {}
    for n in ('drawn_axis', 'cam_axis'):
        rate[n] = [wrap(yaw(b, n) - yaw(a, n)) * 1000 / max(1, int(b['frame_ms'])) for a, b in zip(rows, rows[1:])]
    print('frames: typical %.2f ms, slowest %.1f ms' % (typical, max(real)))
    found = []
    for i in range(6, len(real) - 6):
        off = {n: abs(rate[n][i] - st.median(rate[n][i - 6:i + 7])) for n in rate}
        late = real[i] > 1.6 * typical and real[i] > typical + 3
        speed = abs(float(rows[i + 1]['speedo'])) * 15525
        kind = 'late' if late else 'car' if off['drawn_axis'] > 8 else 'camera' if off['cam_axis'] > 8 else None
        if kind:
            t = (int(rows[i + 1]['game_ms']) - int(rows[0]['game_ms'])) / 1000
            if found and found[-1][1] == kind and t - found[-1][2] < 0.25:
                found[-1][2] = t
                found[-1][3] = max(found[-1][3], real[i] if late else max(off.values()))
            else:
                found.append([t, kind, t, real[i] if late else max(off.values()), speed, float(rows[i + 1]['pad_axis.0']), int(rows[i + 1]['collided'])])
    for a, kind, b, much, speed, stick, hit in found:
        print('  %6.2f - %6.2f s  %-6s %6.1f %s  %4.0f mph  stick %5.2f%s' % (a, b, kind, much, 'ms' if kind == 'late' else 'deg/s off', speed, stick, '  touching something' if hit else ''))
    if not found:
        print('  nothing found')
