"""The compiled engine against the Rhodes V8 Pro recordings of all four eras, on fitted keys and on keys and strengths it never saw.

    v/bin/python score_eras.py [--json out.json] [--so dev/host.so] [--keys]     # lower is closer, but for the 0-100 score
"""
import argparse, ctypes, json, os
from multiprocessing import Pool
import numpy as np
from v8takes import *
from eval_v2 import harmonics_db, mr_stft_loss

VG = lambda v: .15 + .85 * v / 127
N = int(1.6 * SR)
_libs = {}


def lib(so):
    if so not in _libs:
        L = _libs[so] = ctypes.CDLL(os.path.abspath(so))
        P = ctypes.POINTER(ctypes.c_int)
        L.note_ex.argtypes = [ctypes.c_uint] + [ctypes.c_int] * 9 + [P, P]
    return _libs[so]


def engine(so, era, k, vel, seconds, hold=HOLD, human=0, bell=55):
    blocks = int(np.ceil(seconds * SR / 64)) + 1
    o = (ctypes.c_int * (blocks * 128))()
    lib(so).note_ex(int(round(hz(k) * 2 ** 32 / 88200)), vel, blocks, int(round(hold * SR / 64)), ERAS.index(era), 0, bell, 0, 60, human, o, None)
    return np.frombuffer(o, np.int32)[1::2].astype(float) / 2 ** 31 * VG(vel)


def curve(x, ts, w=.1):
    return db(np.array([rms(x[int(t * SR):int((t + w) * SR)]) for t in ts]))


LATE = (.15, .5, 1., 2., 3., 4.5)
LET = (HOLD - .1, HOLD + .02, HOLD + .06, HOLD + .13, HOLD + .25)


def one(a):
    so, era, kind, k, vel = a
    from perceptual import compare_pair
    r, e = take(era, kind, k, vel), engine(so, era, k, vel, HOLD + .5)
    f = hz(k); out = {}
    H = [], [], []
    for t0, t1 in ((.06, .30), (.40, 1.40)):
        hr, he = harmonics_db(r, f, t0, t1), harmonics_db(e, f, t0, t1)
        ok = (f * np.arange(1, 16) < 13000) & (np.maximum(hr, he) > -45)
        d = abs(he - hr)
        for h, (i, j) in zip(H, ((0, 1), (1, 6), (6, 15))):
            if ok[i:j].any(): h.append(d[i:j][ok[i:j]].mean())
    for n, h in zip(('h1', 'h2_6', 'h7_15'), H): out[n] = np.mean(h) if h else np.nan
    out['stft'] = mr_stft_loss(r[:N], e[:N])[0]
    out['attack'] = mr_stft_loss(r[:int(.08 * SR)], e[:int(.08 * SR)], (64, 256, 1024))[0]
    out['score'] = compare_pair(r[:N], e[:N], single_note=True)['score']
    c = [np.maximum(curve(x, LATE) - curve(x, LATE)[0], -45) for x in (r, e)]
    out['decay'] = abs(c[1] - c[0])[1:].mean()
    c = [np.maximum(curve(x, LET, .025) - db(rms(x[2205:19845])), -50) for x in (r, e)]    # under the note's own level, not under what is left of it
    out['release'] = abs(c[1] - c[0])[1:].mean()
    out['loud'] = float(db(rms(e[2205:19845])) - db(rms(r[2205:19845])))
    return (era, kind, k, vel), out


def table(so, pool=None, eras=ERAS):
    jobs = [(so, e, kind, k, v) for e in eras for kind, ks, vs in (('fit', KEYS, VELS), ('check', CHECK_KEYS, CHECK_VELS)) for k in ks for v in vs if good(e, k, v)]
    if pool: rows = pool.map(one, jobs, chunksize=4)
    else:
        with Pool() as p: rows = p.map(one, jobs, chunksize=4)
    for e in eras:                                         # each era's own overall level is free
        m = np.median([o['loud'] for q, o in rows if q[0] == e])
        for q, o in rows:
            if q[0] == e: o['loud'] = o['loud'] - m
    return rows


NAMES = ('h1', 'h2_6', 'h7_15', 'stft', 'attack', 'decay', 'release', 'loud', 'score')


def summary(rows, eras=ERAS):
    return {f'{e} {kind}': {n: round(float(np.nanmean([abs(o[n]) for q, o in rows if q[:2] == (e, kind)])), 2) for n in NAMES} for e in eras for kind in ('fit', 'check')}


def show(s):
    print(f"{'':10s}" + ' '.join(f'{n:>8s}' for n in NAMES))
    for k, r in s.items(): print(f'{k:10s}' + ' '.join(f'{r[n]:8.2f}' for n in NAMES))


if __name__ == '__main__':
    a = argparse.ArgumentParser(); a.add_argument('--json'); a.add_argument('--so', default='dev/host.so'); a.add_argument('--keys', action='store_true')
    a = a.parse_args()
    rows = table(a.so); s = summary(rows); show(s)
    if a.keys:
        for e in ERAS:
            print(e)
            for k in sorted(KEYS + CHECK_KEYS):
                m = [o for q, o in rows if q[0] == e and q[2] == k]
                if m: print(f'  {k:3d} ' + ' '.join(f'{np.nanmean([abs(o[n]) for o in m]):8.2f}' for n in NAMES))
    if a.json: json.dump(s, open(a.json, 'w'), indent=1)
