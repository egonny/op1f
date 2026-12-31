"""From the fit (fit_eras.py) and the recordings to what dev/bake.py wants: v21.json and v21_attacks.npz.   pack_eras.py <fit.json>"""
import json, sys
from multiprocessing import Pool
import numpy as np
from scipy.signal import resample_poly
from v8takes import *
from fit_eras import low_h, slope_table, swing_at, strengths_of, LV
from fit_v10_v8pro import extract_inharmonic_residual, fit_damper_rate, ulaw_encode

OLD = json.load(open('v10_v8pro.json'))['breeds']
FIT = json.load(open(sys.argv[1]))                        # by every worker too
ATTACK_KEYS = [35, 40, 45, 50, 55, 62, 71, 76, 86, 96]     # ten a piece: more would cost ROM that all packs share
LAYERS = [60, 103]                                         # strengths whose attacks are kept; the engine changes over at 82
TOP = {'65': 5400., '73': 10800., '79': 10800., '84': 10800.}


def shape(k):                                              # rate divider, length and fade in s
    return (3, .14, .06) if k <= 53 else (2, .24, .085) if k <= 81 else (2, .12, .05)


def attack(e, k, v, eq, kind='fit'):
    """What is not an overtone in the first moments, lifted by what the engine's last low-pass will take from it again."""
    d, dur, fade = shape(k)
    x = extract_inharmonic_residual(take(e, kind, k, v), hz(k) * 2 ** (cents_of(e, k, v, kind) / 1200), dur, fade, lp_hz=TOP[e])
    S = np.fft.rfft(x, 2 * len(x)); f = np.fft.rfftfreq(2 * len(x), 1 / SR)
    return np.fft.irfft(S * np.minimum(1 / abs(low_h(np.exp(eq[9]), np.exp(eq[10]), f)), 4), 2 * len(x))[:len(x)]


def pitch(x, f0, a, b):
    s = x[int(a * SR):int(b * SR)]; n = 1 << 19; S = abs(np.fft.rfft(s * np.hanning(len(s)), n)); f = np.fft.rfftfreq(n, 1 / SR)
    m = np.where(abs(np.log2(f[1:] / f0)) < .05)[0] + 1; i = m[S[m].argmax()]
    l, c, r = np.log(S[i - 1:i + 2] + 1e-12)
    return 1200 * np.log2((f[i] + (l - r) / (2 * (l - 2 * c + r)) * SR / n) / f0)


def cents_of(e, k, v, kind): return pitch(take(e, kind, k, v), hz(k), .5, 2.)


def slopes(x):
    ts = np.linspace(.2, 1.2, 6); return -np.polyfit(ts, [db(rms(x[int(t * SR):int((t + .08) * SR)])) for t in ts], 1)[0]


def one_key(a):
    e, k = a
    F = FIT[e]; ks = sorted(map(int, F['keys'])); src = min(ks, key=lambda j: abs(j - k)); q = np.array(F['keys'][str(src)])
    kind, vs = strengths_of(src); vs = [v for v in vs if good(e, src, v)]
    five = lambda y: [float(x) for x in np.interp(LV, np.log(vs), y) + np.where(LV < np.log(vs[0]), (LV - np.log(vs[0])) * (y[1] - y[0]) / np.log(vs[1] / vs[0]), 0)
                      + np.where(LV > np.log(vs[-1]), (LV - np.log(vs[-1])) * (y[-1] - y[-2]) / np.log(vs[-1] / vs[-2]), 0)]
    o = dict(k=k, src=src, a=np.exp(q[:5]).tolist(), y0=q[5], c2=q[6], c3=q[7], tilt=2 * q[8], d0=float(np.exp(q[9])), c=float(np.exp(q[10])))
    o['lv_db'] = five([level(e, kind, src, v) for v in vs])
    g = [np.log(rms(attack(e, src, v, F['eq'], kind))) - level(e, kind, src, v) * np.log(10) / 20 for v in vs]      # under the note's own level
    o['res_level'] = np.exp(np.minimum(five(g), .7)).tolist()
    o['damp_db_s'] = float(np.median([fit_damper_rate(raw(e, kind, src, v), HOLD, o['d0'])[0] for v in vs if v >= 60]))
    # its own tuning, and how much sharper it is while it swings far (basses only)
    T = [(.15, .55), (.5, 1.1), (1.2, 2.2)] if src < 59 else [(.5, 2.)]
    rows = [(1., (lambda A: A * A / (1 + A * A))(swing_at(float(np.exp(np.interp(np.log(v), LV, q[:5]))), o['d0'], o['c'], (s + t) / 2)), pitch(take(e, kind, src, v), hz(src), s, t)) for v in vs for s, t in T]
    M = np.array(rows)
    if src < 59:
        (o['cents'], p), *_ = np.linalg.lstsq(np.r_[M[:, :2], [[0, .3]]], np.r_[M[:, 2], 0], rcond=None); o['bend'] = float(np.clip(p, -5, 25)); o['cents'] = float(o['cents'])
    else: o['cents'], o['bend'] = float(np.median(M[:, 2])), 0.
    o['cents'] = float(np.clip(o['cents'], -14, 14))
    return e, k, o


def one_attack(a):
    e, k = a
    eq = FIT[e]['eq']; res = {}; d = shape(k)[0]; out = {}
    vs = [v for v in VELS if good(e, k, v)]
    for i, v in enumerate(LAYERS):
        x = attack(e, k, v, eq); y = resample_poly(x, 1, d); pk = abs(y).max() + 1e-12
        out[f'res_{e}_{k}_{i}'] = ulaw_encode(y / pk)
    out[f'meta_{e}_{k}'] = np.array([d])
    return e, k, out


if __name__ == '__main__':
    with Pool() as p:
        PLACES = sorted({29, 96} | {int(k) for e in ERAS for k in FIT[e]['keys']})
        K = p.map(one_key, [(e, k) for e in ERAS for k in PLACES])
        att = [(e, k) for e in ERAS for k in ATTACK_KEYS if all(good(e, k, v) for v in VELS)]
        R = p.map(one_attack, att)
    npz, breeds = {}, {}
    for e, k, out in R: npz.update(out)
    for e in ERAS:
        F, old = FIT[e], OLD[e]['config']; q = F['eq']
        cfg = {n: old[n] for n in ('fuzz_asym', 'wag_wave', 'wag_hz', 'stretch', 'rel_buzz')}
        cfg['eq_svf'] = {'hp': 20., 'b1': [np.exp(q[0]), np.exp(q[1]), q[2]], 'b2': [np.exp(q[3]), np.exp(q[4]), q[5]], 'b3': [np.exp(q[6]), np.exp(q[7]), q[8]], 'lp': [np.exp(q[9]), np.exp(q[10])]}
        cfg['slope'] = slope_table(F['curve']).tolist()
        rows = {}
        for a, k, o in K:
            if a != e: continue
            rows[k] = o
        # a key more than 2 dB out of line with those around it is the recording's own unevenness: taken halfway back
        for i in range(5):
            y = np.array([rows[k]['lv_db'][i] for k in PLACES]); s = y.copy()
            for j, k in enumerate(PLACES):
                m = [n for n in range(max(0, j - 2), min(len(PLACES), j + 3)) if n != j]; t = np.polyval(np.polyfit([PLACES[n] for n in m], y[m], 1), k)
                if abs(y[j] - t) > 2: s[j] = t + np.sign(y[j] - t) * (2 + .5 * (abs(y[j] - t) - 2))
            for j, k in enumerate(PLACES): rows[k]['lv_play_db'] = rows[k].get('lv_play_db', []) + [float(s[j])]
        ref = np.mean([10 ** (rows[k]['lv_play_db'][2] / 20) for k in (50, 55, 59, 62)])
        for o in rows.values(): o['lv'] = [10 ** (x / 20) / ref for x in o['lv_play_db']]
        breeds[e] = dict(config=cfg, keys={str(k): rows[k] for k in PLACES})
        print(e, 'cents', [round(rows[k]['cents'], 1) for k in PLACES], 'bend', [round(rows[k]['bend'], 1) for k in PLACES if k < 59], 'damper', [round(rows[k]['damp_db_s']) for k in PLACES])
    json.dump(dict(meta=dict(keys=PLACES, vels=VELS, about='Rhodes V8 Pro 1.1.3, by fit_eras.py and pack_eras.py'), breeds=breeds), open('v21.json', 'w'), indent=1)
    np.savez_compressed('v21_attacks.npz', **npz)
    print('attacks', sum(v.nbytes for k, v in npz.items() if k[0] == 'r') // 1024, 'KiB')
