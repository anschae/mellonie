#!/usr/bin/env python3
"""Generates the built-in generic pickup profiles (resources/pickups/*.json).

They are parametric approximations of the long-term average spectrum of a
strummed electric guitar (strings + pickup resonance + cable load), used when
the user has not run Pickup Learn. Run: python3 scripts/gen_pickups.py
"""
import json, math, os

def curve(slope, res_hz, res_db, res_q, roll_order, bass_db=0.0):
    pts = []
    for i in range(55):
        f = 30.0 * 2 ** (i / 6)
        db = 0.0
        if f > 150: db += slope * math.log2(f / 150)              # string/plucking spectrum
        db += -12 * max(0.0, math.log2(70 / f)) if f < 70 else 0    # low end falls below the low strings
        if f < 200: db += bass_db * (1 - math.log2(f / 30) / math.log2(200 / 30))
        x = math.log2(f / res_hz) * res_q * 2                       # pickup resonance
        db += res_db * math.exp(-x * x)
        if f > res_hz: db -= 6 * roll_order * math.log2(f / res_hz)  # rolloff above resonance
        pts.append(db)
    lo = [p for i, p in enumerate(pts) if 300 <= 30 * 2 ** (i / 6) <= 3000]
    m = sum(lo) / len(lo)
    return [round(p - m, 2) for p in pts]

profiles = {
    'generic':          ('Generic',          -5.0, 3000, 3.0, 1.2, 2, 0),
    'neck_humbucker':   ('Neck Humbucker',   -6.0, 2300, 4.0, 1.5, 2, 1.5),
    'neck_single_coil': ('Neck Single Coil', -4.5, 4500, 6.0, 2.0, 2, 1.0),
    'bridge_humbucker': ('Bridge Humbucker', -4.0, 3300, 5.0, 1.6, 2, -3.0),
}
here = os.path.dirname(os.path.abspath(__file__))
out = os.path.join(here, '..', 'resources', 'pickups')
os.makedirs(out, exist_ok=True)
for key, (name, slope, rh, rd, rq, ro, bass) in profiles.items():
    d = {'schema': 1, 'name': name,
         'freqs': [round(30 * 2 ** (i / 6), 1) for i in range(55)],
         'curveDb': curve(slope, rh, rd, rq, ro, bass),
         'humHz': 0, 'peakDb': -12, 'rmsDb': -30}
    open(os.path.join(out, key + '.json'), 'w').write(json.dumps(d, indent=2))
print('ok')
