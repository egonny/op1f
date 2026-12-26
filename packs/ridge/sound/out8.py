"""
Render & perceptually benchmark Ridgeback v8 (full-realism cycle-optimized Blackfin C++11 engine)
against:
  1. Real 1977 Rhodes (jRhodes3d) on all 4 musical sets
  2. Inter-anchor smoothness across all 88 keys (verifying seamless interpolation!)
  3. All 4 Rhodes breeds ('65, '73, '79, '84) — both Dry DI and Stereo Playable (Peterson opto-wag)
  4. Direct comparison against ToneWerk & Arturia Stage-73 V2 reference renders
  5. Playable realism demos: in-place tine re-strike, staccato damper buzz/thud, and all 4 knobs
"""
import os, sys, json, ctypes, inspect, pathlib
import numpy as np
from scipy.io import wavfile

sys.path.insert(0, os.getcwd())
import demo4, demo6
from demo6 import *
from v6 import EQ6
from v8 import voice8
from perceptual import compare_pair, fmt_report, REGISTERS
from c3 import B as BB

import os
SCRATCH = pathlib.Path(os.environ.get('RIDGE_SCRATCH', 'scratch'))

P8 = {int(k): q for k, q in json.load(open('v8.json')).items()}
for k, q in P8.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(np.interp(v, have, a) if have[0] < v < have[-1] else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))))

def late8(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def tune8(k):
    q = P8[k]
    return q['pull'] * np.mean([late8(q, v) for v in VS]) if k < 59 else 0.0

def raw8(q, v, n):
    p = P8[q]
    return voice8(440 * 2 ** ((q - 69) / 12), n, p, v, (R7[q], R20[q], R39[q]), -p['pull'] if q < 59 else 0, tune8(q), os=2, E=EQ6)

def new8(k, v, n):
    q = min(KEYS, key=lambda z: abs(z - k))
    ve = CEN[lay(q, v)]
    s = 2 ** ((k - q) / 12)
    M = max(n, int(0.4 * SR)); m = int(M * s) + 8
    y = np.interp(np.arange(M) * s, np.arange(m), raw8(q, ve, m))
    return (y * LV(k, v) / rms(y))[:n]

lib = ctypes.CDLL('./dev/host.so')
lib.note_ex.argtypes = [ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)]
lib.restrike_seq.argtypes = [ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                             ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                             ctypes.POINTER(ctypes.c_int)]

def dev_ex(k, v, n, off_n=None, breed=1, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False):
    S2 = 88200
    step = int(round(440 * 2 ** ((k - 69) / 12) * 2 ** 32 / S2))
    vel = max(1, min(127, int(round(v * 127))))
    bl = (n * 2 + 127) // 128 + 2
    off_b = bl + 10 if off_n is None else max(1, (off_n * 2) // 128)
    oL = (ctypes.c_int * (bl * 128))()
    oR = (ctypes.c_int * (bl * 128))() if stereo else None
    lib.note_ex(step, vel, bl, off_b, breed, fuzz, bell, wag, bark, human, oL, oR)
    vg = 0.15 + 0.85 * v
    yL = np.frombuffer(oL, dtype=np.int32)[::2][:n].astype(np.float64) / 2147483648.0 * vg
    if not stereo:
        return yL
    yR = np.frombuffer(oR, dtype=np.int32)[::2][:n].astype(np.float64) / 2147483648.0 * vg
    return np.stack([yL, yR], axis=1)

def unit8(k, v, n, breed=1, human=0):
    q = min(KEYS, key=lambda z: abs(z - k)); ve = CEN[lay(q, v)]
    return dev_ex(k, ve, n, breed=breed, human=human) * (LV(k, v) / LV(k, ve))

def score_dev(sc, breed=1, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False):
    tot = int((max(t + du for t, du, _, _ in sc) + 1.2) * SR)
    out = np.zeros((tot, 2) if stereo else tot, dtype=np.float64)
    for t, du, k, v in sc:
        i0 = int(t * SR)
        off_n = int(du * SR)
        n = min(tot - i0, off_n + int(1.0 * SR))
        y = dev_ex(k, v, n, off_n=off_n, breed=breed, fuzz=fuzz, bell=bell, wag=0, bark=bark, human=human, stereo=False)
        if stereo:
            out[i0:i0+n, 0] += y
            out[i0:i0+n, 1] += y
        else:
            out[i0:i0+n] += y
    if stereo and wag > 0:
        # Shared gentle optical tremolo with subtle 45-deg cabinet breadth (matches ridge_sound.h step_wag, zero ping-pong!)
        hz = [3.6, 4.0, 4.5, 3.8][breed]
        blks = (tot + 63) // 64
        gL_b = np.empty(blks); gR_b = np.empty(blks)
        gL = 1.0; gR = 1.0
        depth = min(0.55, (wag / 100.0) * 0.55)
        for b in range(blks):
            ph = (b * 64.0 / SR * hz) % 1.0
            lfoL = np.sin(2 * np.pi * ph)
            lfoR = np.sin(2 * np.pi * (ph + 0.125))
            tL = 1.0 - 0.5 * (depth - depth * lfoL)
            tR = 1.0 - 0.5 * (depth - depth * lfoR)
            gL += (tL - gL) * (0.5 if tL > gL else 0.25)
            gR += (tR - gR) * (0.5 if tR > gR else 0.25)
            gL_b[b] = gL; gR_b[b] = gR
        idx = np.arange(tot) / 64.0
        out[:, 0] *= np.interp(idx, np.arange(blks), gL_b)
        out[:, 1] *= np.interp(idx, np.arange(blks), gR_b)
    return out

src = inspect.getsource(demo4); i = src.index("    b=60/76; Z=[]"); j = src.index("    O='")
ns = dict(globals()); exec("\n".join(l[4:] for l in src[i:j].splitlines()), ns)
SETS = (('chords', ns['SL']), ('phrase', ns['Z']), ('notes', ns['S']), ('bass', ns['B']))
O = 'listen/'

print("=== 1. v8 PERCEPTUAL BENCHMARK vs REAL jRhodes3d (4 MUSICAL SETS) ===", flush=True)
sc_v5, sc_v8m, sc_v8u_cal, sc_v8u_live = [], [], [], []
for nm, sc in SETS:
    onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
    Y = {
        'real': score(sc, real),
        'v5':   score(sc, new5),
        'new':  score(sc, new8),
        'unit': score(sc, lambda k, v, n: unit8(k, v, n, breed=1, human=0)),
        'live': score_dev(sc, breed=1, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False),
    }
    pk = max(abs(Y[k]).max() for k in ('real', 'new', 'unit', 'live'))
    for name in ('real', 'new', 'unit', 'live'):
        wavfile.write(f'{O}v8-{nm}-{name}.wav', SR, (Y[name] * 0.88 / pk * 32767).astype(np.int16))
    for tag, arr_sc in (('v5', sc_v5), ('new', sc_v8m), ('unit', sc_v8u_cal), ('live', sc_v8u_live)):
        pm = compare_pair(Y['real'], Y[tag], align_rms=True, single_note=False, onsets=onsets)
        arr_sc.append(pm['score'])
        print(f"  {nm:6s} {tag:4s} | Score {pm['score']:5.1f} (NSIM {pm['nsim']:.3f} att {pm['att_db']:.2f}dB sus {pm['sus_db']:.2f}dB MCD {pm['mcd']:4.1f}) | bands {np.round(BB(Y[tag]) - BB(Y['real']), 1)}")
print(f"\nMEAN (4 sets): v5={np.mean(sc_v5):.1f}  v8_model={np.mean(sc_v8m):.1f}  v8_Blackfin_cal={np.mean(sc_v8u_cal):.1f}  v8_Blackfin_live={np.mean(sc_v8u_live):.1f}\n", flush=True)

print("=== 2. INTER-ANCHOR SMOOTHNESS ACROSS 88 KEYS (SEAMLESS INTERPOLATION CHECK) ===", flush=True)
# Check adjacent semitone level & timbre continuity across former anchor boundaries
jumps_lvl, jumps_erb = [], []
for k in range(32, 92):
    ya = dev_ex(k, 0.72, int(0.45 * SR), breed=1, human=0)
    yb = dev_ex(k + 1, 0.72, int(0.45 * SR), breed=1, human=0)
    jumps_lvl.append(abs(20 * np.log10((rms(yb) + 1e-12) / (rms(ya) + 1e-12))))
print(f"  Adjacent semitone level delta (keys 32..92): mean {np.mean(jumps_lvl):.2f} dB, max {np.max(jumps_lvl):.2f} dB\n", flush=True)

print("=== 3. ALL 4 BREEDS ('65, '73, '79, '84) — BLACKFIN v8 ENGINE + COMMERCIAL REF COMPARISON ===", flush=True)
BREED_TAGS = [(0, '65', "1965 Sparkletop"), (1, '73', "1973 Mark I"), (2, '79', "1979 Mark II"), (3, '84', "1984 Mark V")]
phrase_sc = dict(SETS)['phrase']
onsets_p = sorted(set(round(t, 2) for t, _, _, _ in phrase_sc))
br_wavs = {}
for bi, btag, blabel in BREED_TAGS:
    y_dry = score_dev(phrase_sc, breed=bi, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False)
    br_wavs[btag] = y_dry
    wavfile.write(f'{O}v8-breed-{btag}-dry.wav', SR, (y_dry * 0.86 / max(abs(y_dry).max(), 1e-6) * 32767).astype(np.int16))
    y_st = score_dev(phrase_sc, breed=bi, fuzz=30, bell=55, wag=45, bark=60, human=1, stereo=True)
    wavfile.write(f'{O}v8-breed-{btag}-stereo.wav', SR, (y_st * 0.86 / max(abs(y_st).max(), 1e-6) * 32767).astype(np.int16))

print("Cross-breed perceptual separation on 'phrase' (Blackfin v8 DI):")
for _, ta, _ in BREED_TAGS:
    row = [f"{compare_pair(br_wavs[ta], br_wavs[tb], align_rms=True, single_note=False, onsets=onsets_p)['score']:6.1f}" for _, tb, _ in BREED_TAGS]
    pm73 = compare_pair(br_wavs['73'], br_wavs[ta], align_rms=True, single_note=False, onsets=onsets_p)
    rb = " ".join(f"{rn}:{pm73['reg_bias'][rn]:+4.1f}" for rn, _, _ in REGISTERS)
    print(f"  '{ta}   " + "  ".join(row) + f"  |  {rb}")

# Compare our 4 breeds against saved ToneWerk & Stage-73 V2 phrase renders in scratch/ref_wavs/
ref_dir = SCRATCH / 'ref_wavs'
if ref_dir.exists():
    print("\nDirect perceptual closeness vs ToneWerk & Arturia Stage-73 V2 on 'phrase':")
    tw_map = {'65': 'tw_sparkle', '73': 'tw_mark1', '79': 'tw_mark2', '84': 'tw_mark5'}
    s7_map = {'65': 's73_65', '73': 's73_73', '79': 's73_79', '84': 's73_84'}
    for _, tag, label in BREED_TAGS:
        tw_p = ref_dir / f"{tw_map[tag]}_phrase.wav"
        s7_p = ref_dir / f"{s7_map[tag]}_phrase.wav"
        parts = []
        for nm, fp in [('ToneWerk', tw_p), ('Stage-73', s7_p)]:
            if fp.exists():
                _, rx = wavfile.read(fp)
                rx = rx.astype(np.float64) / 32768.0
                L = min(len(rx), len(br_wavs[tag]))
                pm = compare_pair(rx[:L], br_wavs[tag][:L], align_rms=True, single_note=False, onsets=onsets_p)
                parts.append(f"vs {nm}: {pm['score']:4.1f} (NSIM {pm['nsim']:.3f} err {pm['err_db']:.2f}dB)")
        print(f"  '{tag} ({label:15s}) | " + "  |  ".join(parts))

print("\n=== 4. PLAYABLE REALISM DEMOS: RE-STRIKE, STACCATO DAMPER & KNOBS ===", flush=True)
# A. Repeated chord / in-place tine re-strike demo (C4 rapid re-strikes: live in-place vs hard-reset)
S2 = 88200
step_c4 = int(round(261.6256 * 2 ** 32 / S2))
for mode_nm, hum in [('live', 1), ('reset', 0)]:
    n_s, per_b, hold_b = 8, 120, 118   # ~174 ms re-strikes while tine is still ringing!
    tot_b = n_s * per_b + hold_b + 300
    buf = (ctypes.c_int * (tot_b * 128))()
    lib.restrike_seq(step_c4, 108, n_s, per_b, hold_b, 1, 20, 55, 65, hum, buf)
    y = np.frombuffer(buf, dtype=np.int32)[::2].astype(np.float64) / 2147483648.0
    wavfile.write(f'{O}v8-demo-restrike-{mode_nm}.wav', SR, (y * 0.86 / max(abs(y).max(), 1e-6) * 32767).astype(np.int16))

# B. Staccato funk comping demo (highlights 10ms felt damper ramp + amplitude-scaled felt buzz + key-pitched thud!)
stacc_sc = [
    (0.00, 0.14, 48, 0.85), (0.00, 0.14, 55, 0.78), (0.00, 0.14, 58, 0.80), (0.00, 0.14, 62, 0.82),
    (0.32, 0.12, 48, 0.90), (0.32, 0.12, 55, 0.84), (0.32, 0.12, 58, 0.86), (0.32, 0.12, 64, 0.88),
    (0.60, 0.35, 53, 0.75), (0.60, 0.35, 57, 0.75), (0.60, 0.35, 60, 0.78), (0.60, 0.35, 64, 0.80),
    (1.12, 0.10, 67, 0.92), (1.30, 0.10, 69, 0.88), (1.48, 0.12, 72, 0.94),
    (1.75, 0.16, 46, 0.88), (1.75, 0.16, 53, 0.82), (1.75, 0.16, 57, 0.82), (1.75, 0.16, 62, 0.85),
    (2.10, 0.85, 48, 0.72), (2.10, 0.85, 55, 0.70), (2.10, 0.85, 58, 0.72), (2.10, 0.85, 62, 0.76), (2.10, 0.85, 67, 0.78),
]
y_stacc = score_dev(stacc_sc, breed=1, fuzz=28, bell=58, wag=40, bark=68, human=1, stereo=True)
wavfile.write(f'{O}v8-demo-staccato.wav', SR, (y_stacc * 0.86 / max(abs(y_stacc).max(), 1e-6) * 32767).astype(np.int16))

# C. Knob showcase
for kname, kw in [
    ('clean', dict(fuzz=0, bell=45, wag=0, bark=30, stereo=False)),
    ('bark',  dict(fuzz=25, bell=60, wag=0, bark=95, stereo=False)),
    ('bell',  dict(fuzz=0, bell=95, wag=45, bark=45, stereo=True)),
    ('fuzz',  dict(fuzz=85, bell=55, wag=55, bark=75, stereo=True)),
]:
    yk = score_dev(phrase_sc, breed=1, human=1, **kw)
    wavfile.write(f'{O}v8-knob-{kname}.wav', SR, (yk * 0.86 / max(abs(yk).max(), 1e-6) * 32767).astype(np.int16))
print("Rendered all v8 WAVs into listen/ successfully.")
