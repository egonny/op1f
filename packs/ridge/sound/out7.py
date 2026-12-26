"""
Render & perceptually benchmark Ridgeback v7 (Blackfin C++11 fixed-point engine + Python model)
across all 4 musical sets, all 15 anchor keys, all 4 Rhodes breeds ('65, '73, '79, '84), and
playable stereo knob showcase (fuzz, bell, wag, bark).
"""
import os, sys, json, ctypes, inspect
import numpy as np
from scipy.io import wavfile

sys.path.insert(0, os.getcwd())
import demo4, demo6
from demo6 import *
from v6 import EQ6
from v7 import voice7
from fit_breeds import NEUTRAL_SPEC, render_key_breed
from perceptual import compare_pair, fmt_report, REGISTERS
from c3 import B as BB

P7 = {int(k): q for k, q in json.load(open('v7.json')).items()}
for k, q in P7.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(np.interp(v, have, a) if have[0] < v < have[-1] else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))))

def late7(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def tune7(k):
    q = P7[k]
    return q['pull'] * np.mean([late7(q, v) for v in VS]) if k < 59 else 0.0

def raw7(q, v, n):
    p = P7[q]
    return voice7(440 * 2 ** ((q - 69) / 12), n, p, v, (R7[q], R20[q], R39[q]), -p['pull'] if q < 59 else 0, tune7(q), os=2, E=EQ6)

def new7(k, v, n):
    q = min(KEYS, key=lambda z: abs(z - k))
    ve = CEN[lay(q, v)]
    s = 2 ** ((k - q) / 12)
    M = max(n, int(0.4 * SR)); m = int(M * s) + 8
    y = np.interp(np.arange(M) * s, np.arange(m), raw7(q, ve, m))
    return (y * LV(k, v) / rms(y))[:n]

# Load Blackfin host.so
lib = ctypes.CDLL('./dev/host.so')
lib.note_ex.argtypes = [ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)]

def dev_ex(k, v, n, off_n=None, breed=1, fuzz=0, bell=55, wag=0, bark=60, stereo=False):
    S2 = 88200
    step = int(round(440 * 2 ** ((k - 69) / 12) * 2 ** 32 / S2))
    vel = max(1, min(127, int(round(v * 127))))
    bl = (n * 2 + 127) // 128 + 2
    off_b = bl + 10 if off_n is None else max(1, (off_n * 2) // 128)
    oL = (ctypes.c_int * (bl * 128))()
    oR = (ctypes.c_int * (bl * 128))() if stereo else None
    lib.note_ex(step, vel, bl, off_b, breed, fuzz, bell, wag, bark, oL, oR)
    vg = 0.15 + 0.85 * v   # OP-1 Field host voice velocity gain (matched by bake.py's / VG(v))
    yL = np.frombuffer(oL, dtype=np.int32)[::2][:n].astype(np.float64) / 2147483648.0 * vg
    if not stereo:
        return yL
    yR = np.frombuffer(oR, dtype=np.int32)[::2][:n].astype(np.float64) / 2147483648.0 * vg
    return np.stack([yL, yR], axis=1)

def unit7(k, v, n, breed=1, fuzz=0, bell=55, wag=0, bark=60):
    q = min(KEYS, key=lambda z: abs(z - k)); ve = CEN[lay(q, v)]
    return dev_ex(k, ve, n, breed=breed, fuzz=fuzz, bell=bell, wag=wag, bark=bark) * (LV(k, v) / LV(k, ve))

def score_dev(sc, breed=1, fuzz=0, bell=55, wag=0, bark=60, stereo=False):
    tot = int((max(t + du for t, du, _, _ in sc) + 1.2) * SR)
    out = np.zeros((tot, 2) if stereo else tot, dtype=np.float64)
    # Render using exact note-off timing (so key-off damper thump is heard!) + shared wag LFO phase
    for t, du, k, v in sc:
        i0 = int(t * SR)
        off_n = int(du * SR)
        n = min(tot - i0, off_n + int(1.0 * SR))
        y = dev_ex(k, v, n, off_n=off_n, breed=breed, fuzz=fuzz, bell=bell, wag=0, bark=bark, stereo=False)
        if stereo:
            out[i0:i0+n, 0] += y
            out[i0:i0+n, 1] += y
        else:
            out[i0:i0+n] += y
    if stereo and wag > 0:
        # Apply shared preamp stereo wag LFO (exact match to ridge_sound.h step_wag)
        hz = [4.1, 4.7, 5.4, 4.4][breed]
        t_ax = np.arange(tot) / SR
        ph = (t_ax * hz) % 1.0
        if breed in (0, 3):
            lfo = np.sin(2 * np.pi * ph)
        elif breed == 1:
            lfo = np.clip(2.0 * np.sin(2 * np.pi * ph), -1.0, 1.0)
        else:
            lfo = 2.0 * np.abs(2.0 * (ph - np.floor(ph + 0.5))) - 1.0
        depth = min(0.91, (wag / 100.0) * (0.90 if breed == 3 else 0.81))
        gL = 1.0 - 0.5 * (depth - depth * lfo)
        gR = 1.0 - 0.5 * (depth + depth * lfo)
        out[:, 0] *= gL
        out[:, 1] *= gR
    return out

src = inspect.getsource(demo4); i = src.index("    b=60/76; Z=[]"); j = src.index("    O='")
ns = dict(globals()); exec("\n".join(l[4:] for l in src[i:j].splitlines()), ns)
SETS = (('chords', ns['SL']), ('phrase', ns['Z']), ('notes', ns['S']), ('bass', ns['B']))

O = 'listen/'
print("=== 1. v7 PERCEPTUAL BENCHMARK vs REAL jRhodes3d (4 MUSICAL SETS) ===", flush=True)
sc_v5, sc_v6, sc_v7m, sc_v7u = [], [], [], []
for nm, sc in SETS:
    onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
    Y = {
        'real': score(sc, real),
        'v5':   score(sc, new5),
        'v6':   score(sc, new6),
        'new':  score(sc, new7),
        'unit': score(sc, lambda k, v, n: unit7(k, v, n, breed=1)),
    }
    pk = max(abs(y).max() for y in Y.values())
    for name in ('real', 'new', 'unit'):
        wavfile.write(f'{O}v7-{nm}-{name}.wav', SR, (Y[name] * 0.88 / pk * 32767).astype(np.int16))
    for tag, arr_sc in (('v5', sc_v5), ('v6', sc_v6), ('new', sc_v7m), ('unit', sc_v7u)):
        pm = compare_pair(Y['real'], Y[tag], align_rms=True, single_note=False, onsets=onsets)
        arr_sc.append(pm['score'])
        print(f"  {nm:6s} {tag:4s} | Score {pm['score']:5.1f} (NSIM {pm['nsim']:.3f} att {pm['att_db']:.2f}dB sus {pm['sus_db']:.2f}dB MCD {pm['mcd']:4.1f}) | bands {np.round(BB(Y[tag]) - BB(Y['real']), 1)}")
print(f"\nMEAN (4 sets): v5={np.mean(sc_v5):.1f}  v6={np.mean(sc_v6):.1f}  v7_model={np.mean(sc_v7m):.1f}  v7_Blackfin={np.mean(sc_v7u):.1f}\n", flush=True)

print("=== 2. ALL 4 BREEDS ('65, '73, '79, '84) — BLACKFIN C++ ENGINE ===", flush=True)
BREED_TAGS = [(0, '65', "1965 Sparkletop"), (1, '73', "1973 Mark I"), (2, '79', "1979 Mark II"), (3, '84', "1984 Mark V")]
phrase_sc = dict(SETS)['phrase']
onsets_p = sorted(set(round(t, 2) for t, _, _, _ in phrase_sc))
br_wavs = {}
for bi, btag, blabel in BREED_TAGS:
    # Dry DI (fuzz=0, wag=0)
    y_dry = score_dev(phrase_sc, breed=bi, fuzz=0, bell=55, wag=0, bark=60, stereo=False)
    br_wavs[btag] = y_dry
    pk = max(abs(y_dry).max(), 1e-6)
    wavfile.write(f'{O}v7-breed-{btag}-dry.wav', SR, (y_dry * 0.86 / pk * 32767).astype(np.int16))
    # Playable stereo (default OP-1 Field knobs: fuzz=30, bell=55, wag=45, bark=60)
    y_st = score_dev(phrase_sc, breed=bi, fuzz=30, bell=55, wag=45, bark=60, stereo=True)
    pks = max(abs(y_st).max(), 1e-6)
    wavfile.write(f'{O}v7-breed-{btag}-stereo.wav', SR, (y_st * 0.86 / pks * 32767).astype(np.int16))

# Also render a knob-showcase clip on '73 (clean vs heavy bark vs bright bell vs heavy fuzz+wag)
for kname, kw in [
    ('clean', dict(fuzz=0, bell=45, wag=0, bark=30, stereo=False)),
    ('bark',  dict(fuzz=25, bell=60, wag=0, bark=95, stereo=False)),
    ('bell',  dict(fuzz=0, bell=95, wag=45, bark=45, stereo=True)),
    ('fuzz',  dict(fuzz=85, bell=55, wag=55, bark=75, stereo=True)),
]:
    yk = score_dev(phrase_sc, breed=1, **kw)
    wavfile.write(f'{O}v7-knob-{kname}.wav', SR, (yk * 0.86 / max(abs(yk).max(), 1e-6) * 32767).astype(np.int16))

print("Cross-breed perceptual separation matrix on 'phrase' (Blackfin DI):")
print("        " + "  ".join(f"{t:>6s}" for _, t, _ in BREED_TAGS) + "  |  5-band bias vs '73 (Bass/LoMid/Bark/Bell/Air)")
for _, ta, _ in BREED_TAGS:
    row = []
    for _, tb, _ in BREED_TAGS:
        pm = compare_pair(br_wavs[ta], br_wavs[tb], align_rms=True, single_note=False, onsets=onsets_p)
        row.append(f"{pm['score']:6.1f}")
    pm73 = compare_pair(br_wavs['73'], br_wavs[ta], align_rms=True, single_note=False, onsets=onsets_p)
    rb = " ".join(f"{rn}:{pm73['reg_bias'][rn]:+4.1f}" for rn, _, _ in REGISTERS)
    print(f"  '{ta}   " + "  ".join(row) + f"  |  {rb}")
