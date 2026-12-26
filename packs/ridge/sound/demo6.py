import sys, json
import numpy as np
import demo5
from demo5 import *
from v6 import voice6, EQ6, FR3, FD3

P6 = {int(k): q for k, q in json.load(open('v6.json')).items()}
for k, q in P6.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(np.interp(v, have, a) if have[0] < v < have[-1] else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))))

def late6(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def tune6(k):
    q = P6[k]
    return q['pull'] * np.mean([late6(q, v) for v in VS]) if k < 59 else 0.0

def raw6(q, v, n):
    p = P6[q]
    return voice6(440 * 2 ** ((q - 69) / 12), n, p, v, (R7[q], R20[q], R39[q]), -p['pull'] if q < 59 else 0, tune6(q), os=2, E=EQ6)

def new6(k, v, n):
    q = min(KEYS, key=lambda z: abs(z - k))
    ve = CEN[lay(q, v)]
    s = 2 ** ((k - q) / 12)
    M = max(n, int(0.4 * SR))
    m = int(M * s) + 8
    y = np.interp(np.arange(M) * s, np.arange(m), raw6(q, ve, m))
    return (y * LV(k, v) / rms(y))[:n]
