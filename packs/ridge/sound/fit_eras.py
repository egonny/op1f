"""Fit the engine's tine, pickup and tone curve to the Rhodes V8 Pro recordings, one era at a time.

    OMP_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1 [ALL_KEYS=1] v/bin/python fit_eras.py out.json [rounds]

What is fitted is the level of every overtone, from .1 to 4.3 s, at five strengths. Per era: the pickup's curve (free, through KNOTS) and
the tone curve. Per key: how far the tine swings at each strength, its rest place before the pickup, its bend (c2, c3), a tilt and its decay.
"""
import json, os, sys, time
from multiprocessing import Pool
import numpy as np
from scipy.interpolate import CubicSpline
from scipy.optimize import least_squares
from v8takes import *

TIMES = np.array([.10, .28, .7, 1.4, 2.6, 4.2])
HMAX = 24
TH = np.sin(np.linspace(0, 2 * np.pi, 128, endpoint=False))
KNOTS = np.sinh(np.linspace(-1, 1, 21) * np.arcsinh(6.)) # denser near the pickup's middle
YY = (np.arange(513) - 256) / 16.                          # the engine's own table
SHARED_FROM = 36                                           # lower keys fit worst and would bend the shared curve for all: they follow it
FLOOR = 55.                                                # dB under the loudest overtone where interest ends


def ear(f):
    """How much less a low or very high tone counts, dB (A-weighting, halved: chords and basses are heard loud)."""
    f2 = np.maximum(f, 10.) ** 2
    r = 12194. ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194. ** 2))
    return .5 * (20 * np.log10(r) + 2)


def overtones(x, k):
    f0, out = hz(k), []
    w = max(.12, 7 / f0)
    for t in TIMES:
        a = max(0, int((t - w / 2) * SR)); s = x[a:a + int(w * SR)]; h = np.hanning(len(s)); n = 1 << 16
        S = abs(np.fft.rfft(s * h, n)) * 2 / h.sum(); d = SR / n
        row = np.full(HMAX, -120.)
        for i in range(1, HMAX + 1):
            if f0 * i > 11500: break
            c, r = f0 * i / d, max(3, .012 * f0 * i / d)
            row[i - 1] = db(S[int(c - r):int(c + r) + 2].max())
        out.append(row)
    return np.array(out)


ALL = os.environ.get('ALL_KEYS') == '1'                    # also the keys kept for checking, for the tables that ship
strengths_of = lambda k: ('fit', VELS) if k in KEYS else ('check', CHECK_VELS)
FITTED = sorted(KEYS + CHECK_KEYS) if ALL else KEYS


def target(a):
    e, k = a; kind, vs = strengths_of(k)
    return a, {v: overtones(take(e, kind, k, v), k) for v in vs if good(e, k, v)}


bell_c = lambda f, Q, g: (np.tan(np.pi * f / SR), Q, 10 ** (g / 40))
def bell_h(f, Q, g, fr):
    t, Q, A = bell_c(f, Q, g); s = 1j * np.tan(np.pi * np.minimum(fr, SR * .49) / SR) / t; k = 1 / (Q * A)
    return 1 + k * (A * A - 1) * s / (s * s + k * s + 1)
def low_h(f, Q, fr):
    s = 1j * np.tan(np.pi * np.minimum(fr, SR * .49) / SR) / np.tan(np.pi * f / SR)
    return 1 / (s * s + s / Q + 1)


def tone(p, fr):
    """dB of the era's three bells and its final low-pass, with the engine's fixed parts."""
    H = 1.
    for i in range(3): H = H * bell_h(np.exp(p[3 * i]), np.exp(p[3 * i + 1]), p[3 * i + 2], fr)
    H = H * low_h(np.exp(p[9]), np.exp(p[10]), fr)
    al = 1 - np.exp(-2 * np.pi * 20. / SR); z = np.exp(-2j * np.pi * fr / SR)
    H = H * (1 - al / (1 - (1 - al) * z)) * np.cos(np.pi * fr / 88200) ** 2
    return db(abs(H))


TILT_A = 2 * np.pi * 900 / SR
def tilt_db(g, fr):
    z = np.exp(-2j * np.pi * fr / SR)
    return db(abs(1 + 2 * g * TILT_A / (1 - (1 - TILT_A) * z)))


def slope_table(c):
    """The curve's slope at the engine's 513 places, held beyond the outer knots."""
    return CubicSpline(KNOTS, c, bc_type='natural')(np.clip(YY, KNOTS[0], KNOTS[-1])) * np.exp(-np.maximum(abs(YY) - KNOTS[-1], 0) / 3)


FINE = np.linspace(-16, 16, 4097)
def flux(c):
    s = np.interp(FINE, YY, slope_table(c)); p = np.r_[0, np.cumsum((s[1:] + s[:-1]) / 2)] * (FINE[1] - FINE[0])
    return p - p[2048]


def swing_at(A, d0, c, t):
    a, b = max(1e-4, d0 / 8.686), max(0., 4 * c / 8.686); e = np.exp(-a * t)
    return a * A * e / (a + b * A * (1 - e))


# ---- a key's settings: log A (5), y0, c2, c3, tilt, log d0, log c
LO = np.r_[[np.log(.01)] * 5, .0, -.25, -.45, -.22, np.log(.05), np.log(.0005)]
HI = np.r_[[np.log(4.5)] * 5, 1.8, .25, .45, .6, np.log(80.), np.log(4.)]
SCALE = np.r_[[.3] * 5, .3, .08, .15, .1, .3, 1.]
LV = np.log(VELS)                                          # a key measured at three strengths has its five from the prior between them


def levels_of(q, k, fl, T, vs):
    """Overtone levels (strength, time, overtone), without the gain, which is set to fit afterwards."""
    A = np.exp(np.interp(np.log(vs), LV, q[:5]))
    a = np.array([swing_at(x, np.exp(q[9]), np.exp(q[10]), TIMES) for x in A])
    y = a[:, :, None] * TH
    y = y + q[6] / 8 * 2 * y * y / 2 + q[7] / 64 * y ** 3
    p = (np.clip(y + q[5], -15.9, 15.9) + 16) * 128; i = p.astype(int); f = p - i
    P = abs(np.fft.rfft(fl[i] * (1 - f) + fl[i + 1] * f))[:, :, 1:HMAX + 1] / 64
    h = np.arange(1, HMAX + 1) * hz(k)
    return db(P) + db(2 * np.sin(np.pi * np.minimum(h, SR * .48) / SR)) + T + tilt_db(q[8], h)


def misses(q, k, tg, fl, T, sums=False):
    vs = list(tg); M = levels_of(q, k, fl, T, vs); R = np.array([tg[v] for v in vs]); h = np.arange(1, HMAX + 1) * hz(k)
    use = h < 11500; E = ear(h)
    G = []
    out = []
    for i in range(len(vs)):
        r, m = R[i] + E, M[i] + E
        top = r.max()
        w = np.clip((r - top + FLOOR) / FLOOR, 0, 1)
        g = (w * w * (R[i] - M[i]))[:, use].sum() / ((w * w)[:, use].sum() + 1e-9)
        G.append(g); m = m + g
        w = np.clip((np.maximum(r, m) - top + FLOOR) / FLOOR, 0, 1)
        lim = top - FLOOR
        d = np.maximum(m, lim) - np.maximum(r, lim)
        out.append((w * d / (1 + (d / 25) ** 2) ** .25)[:, use])
    return (np.concatenate([o.ravel() for o in out]), np.array(G)) if not sums else (out, np.array(G))


def prior(q, near=None):
    s = [np.maximum(0, .12 - np.diff(q[:5])) * 6, np.diff(q[:5], 2) * .8, [q[6] * 4, q[7] * 2, q[8] * 1.5]]
    if near is not None: s.append((q - near)[[5, 6, 7, 8]] * np.array([2.5, 5, 2.5, 2.]))
    return np.concatenate(s)


def fit_key(a):
    e, k, tg, c, eq, starts, near = a
    fl, T = flux(c), tone(eq, np.arange(1, HMAX + 1) * hz(k)); best = None
    for q0 in starts:
        f = least_squares(lambda q: np.r_[misses(q, k, tg, fl, T)[0], prior(q, near)], np.clip(q0, LO + 1e-4, HI - 1e-4), bounds=(LO, HI), x_scale=SCALE, max_nfev=40)
        if best is None or f.cost < best.cost: best = f
    return k, best.x, best.cost


def bounds(e):                                             # the '65 is heard through a suitcase cabinet, the others straight
    lp = (4500, 7000) if e == '65' else (8000, 16000)
    return (np.r_[np.ravel([[np.log(a), np.log(.3), -9] for a in (50, 220, 1100)]), np.log(lp[0]), np.log(.5)],
            np.r_[np.ravel([[np.log(a), np.log(2.), 9] for a in (400, 2200, 10000)]), np.log(lp[1]), np.log(1.2)])


def fit_shared(e, tgs, Q, c, eq, c0, nfev=8):
    ks = [k for k in tgs if k >= SHARED_FROM]

    def err(z):
        c, eq = z[:len(KNOTS)], z[len(KNOTS):]; fl = flux(c)
        r = [misses(Q[k], k, tgs[k], fl, tone(eq, np.arange(1, HMAX + 1) * hz(k)))[0] for k in ks]
        return np.r_[np.concatenate(r), (c - c0) * 6, np.diff(c - c0, 2) * 14, eq[[2, 5, 8]] * .8, (c[10] - 1) * 50]
    z0 = np.r_[c, eq]
    lo, hi = bounds(e); lo, hi = np.r_[np.full(len(c), -3.), lo], np.r_[np.full(len(c), 3.), hi]
    f = least_squares(err, np.clip(z0, lo + 1e-4, hi - 1e-4), bounds=(lo, hi), x_scale=np.r_[np.full(len(c), .1), np.tile([.3, .3, 2.], 3), .3, .2], max_nfev=nfev)
    return f.x[:len(c)], f.x[len(c):]


def first_curve(e):
    p = json.load(open('v10_v8pro.json'))['breeds'][e]['config']['field']
    y = KNOTS; b = (1 - p['w2']) / (y * y + (1 + p['k_fs'] * y * y) ** 2) ** p['p1'] + p['w2'] / (1 + (p['a2'] * y) ** 2) + p['s_asym'] * y / (1 + y * y) ** 2
    return b


def mean_miss(tgs, Q, c, eq):
    fl = flux(c); rows = {}
    for k in tgs:
        o, _ = misses(Q[k], k, tgs[k], fl, tone(eq, np.arange(1, HMAX + 1) * hz(k)), True)
        rows[k] = float(np.sqrt(np.mean(np.concatenate([x.ravel() for x in o]) ** 2)))
    return rows


if __name__ == '__main__':
    t0 = time.time(); rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 8
    with Pool() as pool:
        TG = {e: {} for e in ERAS}
        for (e, k), tg in pool.map(target, [(e, k) for e in ERAS for k in FITTED if any(good(e, k, v) for v in strengths_of(k)[1])]): TG[e][k] = tg
        S = {}
        for e in ERAS:
            v = json.load(open('v10_v8pro.json'))['breeds'][e]['config']['eq_svf']
            eq = np.r_[np.ravel([[np.log(v[b][0]), np.log(v[b][1]), v[b][2]] for b in ('b1', 'b2', 'b3')]), np.log(v['lp'][0]), np.log(v['lp'][1])]
            S[e] = [first_curve(e), np.clip(eq, bounds(e)[0] + 1e-3, bounds(e)[1] - 1e-3), {}]
        first = {e: S[e][0].copy() for e in ERAS}
        for r in range(rounds):
            jobs = []
            for e in ERAS:
                c, eq, Q = S[e]
                for k in TG[e]:
                    if r == 0: starts = [np.r_[np.log(s * np.array([.15, .35, .7, 1.1, 1.6])), y, 0, 0, 0, np.log(2. + max(0, k - 60) * .25), np.log(.05)] for s in (.4, 1., 2.) for y in (.35, .8)]
                    else:
                        starts = [Q[k]] + [Q[j] for j in Q if j != k and abs(j - k) <= 6]
                    ks = sorted(Q); near = None
                    if r >= 2:
                        i = ks.index(k); nb = [Q[ks[j]] for j in (i - 1, i + 1) if 0 <= j < len(ks)]; near = np.mean(nb, 0)
                    jobs.append((e, k, TG[e][k], c, eq, starts, near))
            res = pool.map(fit_key, jobs, chunksize=1)
            for j, (k, q, _) in zip(jobs, res): S[j[0]][2][k] = q
            if r < rounds - 1:
                for e, (c, eq) in zip(ERAS, pool.starmap(fit_shared, [(e, TG[e], S[e][2], S[e][0], S[e][1], first[e]) for e in ERAS])): S[e][0], S[e][1] = c, eq
            print(f'round {r} {time.time() - t0:.0f} s: ' + '  '.join(f"'{e} {np.mean(list(mean_miss(TG[e], S[e][2], S[e][0], S[e][1]).values())):.2f}" for e in ERAS), flush=True)
    out = {}
    for e in ERAS:
        c, eq, Q = S[e]; m = mean_miss(TG[e], Q, c, eq); fl = flux(c)
        print(e, 'by key', {k: round(x, 1) for k, x in m.items()}); print('  curve', np.round(c, 2).tolist(), 'eq', np.round(np.r_[np.exp(eq[0]), eq[2], np.exp(eq[3]), eq[5], np.exp(eq[6]), eq[8], np.exp(eq[9])], 1).tolist())
        out[e] = {'curve': c.tolist(), 'eq': eq.tolist(), 'keys': {str(k): Q[k].tolist() for k in Q}}
    json.dump(out, open(sys.argv[1], 'w'), indent=1)
