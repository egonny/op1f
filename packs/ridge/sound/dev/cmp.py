import os, sys, ctypes, json
sys.path.insert(0, os.getcwd())
import numpy as np
from scipy.signal import resample_poly
from demo6 import KEYS, D, CEN, VS, AN, N, SR, R7, R20, R39, real, feat2, d2, rms, LV, swing, Aat, HA, Hc
from v6 import EQ6
from v8 import voice8
from perceptual import compare_pair

LEVEL = 0.75
VG = lambda v: 0.15 + 0.85 * v
P8 = {int(k): q for k, q in json.load(open('v8.json')).items()}
for k, q in P8.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(np.interp(v, have, a) if have[0] < v < have[-1] else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))))

so = ctypes.CDLL('./dev/host.so')
def raw(k, v, n, off=10 ** 6):
    b = int(np.ceil(n / 64)) + 1; o = np.zeros(b * 128, np.int32)
    so.note(int(440 * 2 ** ((k - 69) / 12) * 2 ** 32 / 88200), int(round(v * 127)), b, off, o.ctypes.data_as(ctypes.POINTER(ctypes.c_int)))
    return o / 2 ** 31

def dev(k, v, n):
    return (resample_poly(raw(k, v, n + 64), 1, 2)[:n]) * VG(v) / LEVEL

def late8(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def new8_key(k, v, n):
    p = P8[k]
    t0 = p['pull'] * np.mean([late8(p, vv) for vv in VS]) if k < 59 else 0.0
    y = voice8(440 * 2 ** ((k - 69) / 12), n, p, v, (R7[k], R20[k], R39[k]), -p['pull'] if k < 59 else 0, t0, os=2, E=EQ6)
    return y * LV(k, v) / rms(y)

if __name__ == "__main__":
    a = []; pk = 0
    for k in KEYS:
        z = []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]; y = dev(k, v, N); x = new8_key(k, v, N); r = real(k, v, N)
            pk = max(pk, abs(raw(k, v, N)).max())
            F_ = feat2(r / rms(r))
            pm_u = compare_pair(r, y, single_note=True)['score']
            pm_m = compare_pair(r, x, single_note=True)['score']
            z.append((d2(feat2(x / rms(x)), feat2(y / rms(y))), d2(F_, feat2(x / rms(x))), d2(F_, feat2(y / rms(y))), 20 * np.log10(rms(y) / rms(x)), pm_m, pm_u))
        a.append(np.mean(z, 0))
        print('DV', k, 'unit-model %.2f | model-real %.2f | unit-real %.2f | level %+.1f dB | perc(m/u) %.1f/%.1f' % tuple(a[-1]))
    print('DV mean', np.round(np.mean(a, 0), 2), 'loudest', round(pk, 2))
