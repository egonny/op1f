#!/usr/bin/env python3
"""Fit Ridgeback's 4 eras ('65 Sparkletop, '73 Mark I, '79 Mark II, '84 Mark V) directly
against captured Rhodes V8 Pro reference bundles (ref_{65,73,79,84}.npz).

Strategy:
  - Keep '73 Mark I strictly locked to our real-jRhodes3d-calibrated neutral core.
  - For each target era e in {'65', '79', '84'}, measure the EXACT perceptual, spectral,
    attack-transient, bark-harmonic (H2/H3 across velocities), metallic-bell, and sustain-decay
    DELTAS of (Rhodes V8 Pro era e - Rhodes V8 Pro '73) across 60 notes + 3 phrases.
  - Optimize all 22 physical BreedSpec levers (including bell_d_mul, c3_mul, vel_curve,
    m7_detune, dry_warm, tc_mul, d0_mul, pw_mul, y0_mul, and 7-band EQ delta) via CMA-ES so
    our engine's (breed e - breed '73) reproduces the real Rhodes V8 Pro era deltas accurately!
"""
import os, sys, json, time, pathlib
import numpy as np
import cma
from multiprocessing import Pool

ROOT = pathlib.Path(__file__).resolve().parent
os.chdir(ROOT)
sys.path.insert(0, str(ROOT))

from demo6 import *
from v6 import EQ6, fast_coch
from v8 import voice8
from fit_breeds import apply_breed, breed_eq, render_key_breed, NEUTRAL_SPEC, EQ_FREQS_7

REFS_DIR = pathlib.Path(os.environ.get(
    'RIDGE_V8PRO_REFS',
    '/Users/egon/.gemini/antigravity/brain/e6ad640d-b863-4983-88a2-c860d4433d89/scratch/refs_v8pro'
))

# 8 well-spaced keys across the full 73-key Rhodes x 3 velocities (mp=52, mf=78, ff=124) -> 24 note comparisons per eval!
FIT_KEYS = [
    (28, 'E1'), (38, 'D2'), (48, 'C3'), (59, 'B3'),
    (64, 'E4'), (69, 'A4'), (74, 'D5'), (81, 'A5'),
]
FIT_VELS = [('mp', 52 / 127.0), ('mf', 78 / 127.0), ('ff', 124 / 127.0)]
NB_FIT = int(1.6 * SR)  # 1.6 s captures attack (0-60ms), bark (60-280ms), bell decay, and sustain (0.4-1.5s)!

BANDS = [(50,120), (120,250), (250,500), (500,1000), (1000,2000), (2000,4000), (4000,8000), (8000,14000)]

def band_db(x, f0, f1):
    if len(x) < 64: return -120.0
    S = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    f = np.fft.rfftfreq(len(x), 1.0 / SR)
    m = (f >= f0) & (f < f1)
    if not np.any(m): return -120.0
    return float(20.0 * np.log10(np.sqrt(np.mean(S[m] ** 2)) / len(x) * 2.0 + 1e-12))

def harm_db(x, f0, h):
    fh = f0 * h
    if fh >= SR * 0.45: return -120.0
    return band_db(x, fh * 0.93, fh * 1.07)

def extract_note_features(x, k):
    """Compact, noise-robust perceptual + physical feature vector for a single note (aligned to onset at t=0)."""
    f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
    r = np.sqrt(np.mean(x[:int(0.8 * SR)] ** 2)) + 1e-12
    xn = x / r
    # 1. Attack (0-60 ms) cochleagram mean & broad spectral bands
    att = xn[:int(0.060 * SR)]
    att_bands = np.array([band_db(att, a, b) for a, b in BANDS[1:]])  # 120..14kHz (7 bands)
    # 2. Early bark (60-260 ms): H1, H2, H3, H4 relative to H1 + mid-high bands
    early = xn[int(0.060 * SR):int(0.260 * SR)]
    h1 = harm_db(early, f0, 1)
    harms = np.array([harm_db(early, f0, h) - h1 for h in (2, 3, 4)])
    early_bands = np.array([band_db(early, a, b) for a, b in BANDS])  # 8 bands
    # 3. Bell overtone (~6.25x f0) early (10-120 ms) and mid (140-360 ms) -> captures bell level AND decay!
    if f0 * 6.8 < 15000:
        bell_e = band_db(xn[int(0.01 * SR):int(0.12 * SR)], f0 * 5.6, f0 * 6.9) - h1
        bell_l = band_db(xn[int(0.14 * SR):int(0.36 * SR)], f0 * 5.6, f0 * 6.9) - h1
    else:
        bell_e = bell_l = -80.0
    # 4. Sustain (0.35-1.45 s): spectral bands + fundamental decay slope (0.35s -> 1.45s)
    sus = xn[int(0.35 * SR):int(1.45 * SR)]
    sus_bands = np.array([band_db(sus, a, b) for a, b in BANDS[:7]])  # 50..8kHz
    e1 = np.sqrt(np.mean(xn[int(0.28 * SR):int(0.50 * SR)] ** 2)) + 1e-12
    e2 = np.sqrt(np.mean(xn[int(1.20 * SR):int(1.50 * SR)] ** 2)) + 1e-12
    dec_db = float(20.0 * np.log10(e1 / e2))
    return dict(
        att_bands=att_bands, harms=harms, early_bands=early_bands,
        bell=np.array([bell_e, bell_l]), sus_bands=sus_bands, dec_db=dec_db,
    )

def apply_dry_warm_py(x, dry_warm, asym_q12):
    if dry_warm <= 0:
        return x
    # Matches apply_fuzz() in ridge_sound.h approximately for Python fitting
    drv = 1.0 + (dry_warm * 140.0 + ((dry_warm * dry_warm) / 4.0) * 5.0) / 4096.0
    asym = (asym_q12 / 4096.0) * 0.08 * min(1.0, dry_warm / 30.0)
    y = np.tanh(x * drv + asym) - np.tanh(asym)
    return y / (drv ** 0.55)

def trim_v8_note(raw):
    """Align Rhodes V8 Pro note (which has 50 ms lead) to exact onset sample."""
    lead = int(0.05 * SR)
    seg = raw[max(0, lead - 220):lead + NB_FIT + 440].astype(np.float64)
    # Find first sample crossing 1% of peak in the onset window
    pk = np.max(np.abs(seg[:int(0.12 * SR)])) + 1e-12
    idx = np.argmax(np.abs(seg[:int(0.12 * SR)]) > 0.015 * pk)
    i0 = max(0, int(idx) - 8)
    out = seg[i0:i0 + NB_FIT]
    if len(out) < NB_FIT:
        out = np.pad(out, (0, NB_FIT - len(out)))
    return out

def render_our_note(k, v, spec, asym_q12):
    y = render_key_breed(k, v, spec, NB_FIT)
    if spec.get('dry_warm', 0) > 0:
        y = apply_dry_warm_py(y, spec['dry_warm'], asym_q12)
    return y

# Parameter layout for CMA-ES (25 parameters per era!)
LOG_KEYS = [
    'drv_lo', 'drv_mid', 'drv_hi', 'pw_mul', 'y0_mul', 'c2_mul', 'c3_mul',
    'tc_mul', 'm7_lo', 'm7_hi', 'm7f_mul', 'm20_mul', 'bell_d_mul',
    'body_mul', 'd0_mul', 'nz_mul', 'nf_mul', 'kn_mul',
]
# Linear params: hc_add (1), vel_curve (1), m7_detune_off (1), eq_d (7) = 10 -> total 28 params!
LO_LOG = np.log([
    0.45, 0.45, 0.50, 0.55, 0.45, 0.25, 0.25,
    0.45, 0.25, 0.25, 0.20, 0.20, 0.45,
    0.35, 0.55, 0.20, 0.45, 0.25,
])
HI_LOG = np.log([
    1.85, 1.85, 1.85, 1.75, 1.75, 2.20, 2.50,
    2.20, 3.20, 3.60, 3.50, 3.20, 2.20,
    1.75, 1.65, 2.20, 2.00, 1.75,
])
LO_LIN = np.array([-1.0, -0.60, -0.025, -8.0, -7.0, -7.0, -6.0, -8.0, -11.0, -18.0])
HI_LIN = np.array([ 2.5,  0.60,  0.025,  6.0,  6.0,  7.0, 11.0, 13.0,  12.0,  10.0])

ERA_META = {
    '65': dict(
        asym=1800, dry_warm=10,
        prior_log=[1.35, 1.15, 0.95, 1.10, 0.85, 1.35, 1.10, 1.55, 0.50, 0.45, 0.45, 0.40, 1.55, 1.25, 0.72, 0.55, 0.65, 1.15],
        prior_lin=[-0.5, -0.25, -0.008, -4.5, 0.8, 0.5, 1.2, 4.0, -6.5, -15.5],
    ),
    '79': dict(
        asym=1400, dry_warm=0,
        prior_log=[0.85, 0.95, 1.25, 1.05, 0.95, 0.95, 1.25, 0.68, 1.90, 2.60, 2.20, 1.90, 0.78, 0.85, 0.92, 1.35, 1.45, 0.85],
        prior_lin=[1.0, -0.10, 0.005, 0.8, 0.2, -0.8, 3.2, 5.5, 5.8, 3.8],
    ),
    '84': dict(
        asym=900, dry_warm=0,
        prior_log=[0.82, 0.95, 1.20, 0.92, 0.78, 0.80, 1.80, 0.65, 2.40, 1.85, 2.50, 2.20, 0.72, 0.62, 0.95, 0.80, 1.65, 0.70],
        prior_lin=[1.2, 0.28, 0.010, -4.0, -2.0, 1.5, 8.5, 10.5, 9.5, 5.5],
    ),
}

def vec_to_spec(x, dry_warm):
    sp = {k: float(np.exp(v)) for k, v in zip(LOG_KEYS, x[:len(LOG_KEYS)])}
    lin = x[len(LOG_KEYS):]
    sp['hc_add'] = float(lin[0])
    sp['vel_curve'] = float(lin[1])
    sp['m7_detune'] = float(1.0 + lin[2])
    sp['dry_warm'] = int(dry_warm)
    sp['eq_d'] = [float(v) for v in lin[3:10]]
    return sp

# Shared global context for multiprocessing workers (initialized explicitly for macOS spawn!)
G = {}

def init_worker(era, our_73, v8_delta):
    G['era'] = era
    G['our_73'] = our_73
    G['v8_delta'] = v8_delta

def eval_candidate(x):
    era = G['era']
    meta = ERA_META[era]
    sp = vec_to_spec(x, meta['dry_warm'])
    asym = meta['asym']
    base_f = G['our_73']
    targ_d = G['v8_delta']

    loss_att = 0.0
    loss_early = 0.0
    loss_sus = 0.0
    loss_harm = 0.0
    loss_bell = 0.0
    loss_dec = 0.0
    n_pairs = 0

    for k, kn in FIT_KEYS:
        for vn, vv in FIT_VELS:
            tag = f"{kn}_{vn}"
            y = render_our_note(k, vv, sp, asym)
            f = extract_note_features(y, k)
            b = base_f[tag]
            t = targ_d[tag]

            # Clamp extreme deltas (> 18 dB) so silent noise floors don't dominate
            da = np.clip(f['att_bands'] - b['att_bands'], -20, 20)
            ta = np.clip(t['att_bands'], -20, 20)
            de = np.clip(f['early_bands'] - b['early_bands'], -20, 20)
            te = np.clip(t['early_bands'], -20, 20)
            ds = np.clip(f['sus_bands'] - b['sus_bands'], -20, 20)
            ts = np.clip(t['sus_bands'], -20, 20)

            loss_att += float(np.mean((da - ta) ** 2))
            loss_early += float(np.mean((de - te) ** 2))
            loss_sus += float(np.mean((ds - ts) ** 2))

            dh = np.clip(f['harms'] - b['harms'], -16, 16)
            th = np.clip(t['harms'], -16, 16)
            w_h = 1.5 if vn == 'ff' else (1.0 if vn == 'mf' else 0.5)
            loss_harm += w_h * float(np.mean((dh - th) ** 2))

            if k <= 74:
                db = np.clip(f['bell'] - b['bell'], -20, 20)
                tb = np.clip(t['bell'], -20, 20)
                loss_bell += float(np.mean((db - tb) ** 2))

            dd = np.clip(f['dec_db'] - b['dec_db'], -8, 8)
            td = np.clip(t['dec_db'], -8, 8)
            loss_dec += float((dd - td) ** 2)
            n_pairs += 1

    # Mild smoothness regularization on EQ curve so it stays physically realizable by 3 SVF bells + LP
    eq_d = np.array(sp['eq_d'])
    eq_smooth = float(np.mean(np.diff(eq_d, 2) ** 2)) * 0.08
    # Very light prior anchor to keep unobservable params sensible without squashing era character!
    x0 = np.r_[np.log(meta['prior_log']), meta['prior_lin']]
    prior_pen = float(np.mean((x[:len(LOG_KEYS)] - x0[:len(LOG_KEYS)]) ** 2)) * 0.35

    total = (
        1.20 * (loss_att / n_pairs)
        + 1.60 * (loss_early / n_pairs)
        + 1.30 * (loss_sus / n_pairs)
        + 0.90 * (loss_harm / n_pairs)
        + 0.45 * (loss_bell / max(1, n_pairs - 3))
        + 0.80 * (loss_dec / n_pairs)
        + eq_smooth
        + prior_pen
    )
    return total

def fit_era(era, our_73, v8_data):
    t0 = time.time()
    print(f"\n=== Fitting breed '{era}' against Rhodes V8 Pro deltas (24 notes x full spectrum/harmonics/bell/decay) ===", flush=True)
    v8_73 = v8_data['73']
    v8_e = v8_data[era]
    v8_delta = {}
    for k, kn in FIT_KEYS:
        for vn, _ in FIT_VELS:
            tag = f"{kn}_{vn}"
            f73 = extract_note_features(trim_v8_note(v8_73[f'note_{tag}']), k)
            fe = extract_note_features(trim_v8_note(v8_e[f'note_{tag}']), k)
            v8_delta[tag] = {
                'att_bands': fe['att_bands'] - f73['att_bands'],
                'early_bands': fe['early_bands'] - f73['early_bands'],
                'sus_bands': fe['sus_bands'] - f73['sus_bands'],
                'harms': fe['harms'] - f73['harms'],
                'bell': fe['bell'] - f73['bell'],
                'dec_db': fe['dec_db'] - f73['dec_db'],
            }

    G['era'] = era
    G['our_73'] = our_73
    G['v8_delta'] = v8_delta

    meta = ERA_META[era]
    x0 = np.r_[np.log(meta['prior_log']), meta['prior_lin']]
    lo = np.r_[LO_LOG, LO_LIN]
    hi = np.r_[HI_LOG, HI_LIN]
    x0 = np.clip(x0, lo + 1e-4, hi - 1e-4)

    init_loss = eval_candidate(x0)
    print(f"  Initial prior loss: {init_loss:.2f}", flush=True)

    # Scale coordinates so CMA-ES explores log-params (~0.25) and EQ dB (~2.5 dB) evenly
    scale = np.r_[np.full(len(LOG_KEYS), 0.25), [0.4, 0.15, 0.006], np.full(7, 2.2)]
    es = cma.CMAEvolutionStrategy(
        x0, 1.0,
        {
            'CMA_stds': scale.tolist(),
            'bounds': [lo.tolist(), hi.tolist()],
            'popsize': 20,
            'maxiter': 55,
            'seed': 42 + int(era),
            'verbose': -9,
        }
    )
    n_cpu = min(8, os.cpu_count() or 4)
    with Pool(n_cpu, initializer=init_worker, initargs=(era, our_73, v8_delta)) as pool:
        it = 0
        while not es.stop():
            xs = es.ask()
            vals = pool.map(eval_candidate, xs)
            es.tell(xs, vals)
            it += 1
            if it % 10 == 0 or it == 1:
                print(f"  iter {it:2d}: best={es.result.fbest:.2f}  cur={min(vals):.2f}", flush=True)

    best_x = es.result.xbest
    best_sp = vec_to_spec(best_x, meta['dry_warm'])
    print(f"  Done '{era}' in {time.time() - t0:.1f}s: loss {init_loss:.2f} -> {es.result.fbest:.2f}", flush=True)
    print(f"    tc={best_sp['tc_mul']:.2f} d0={best_sp['d0_mul']:.2f} bell_d={best_sp['bell_d_mul']:.2f} "
          f"m7=({best_sp['m7_lo']:.2f},{best_sp['m7_hi']:.2f}) c2={best_sp['c2_mul']:.2f} c3={best_sp['c3_mul']:.2f} "
          f"vel_c={best_sp['vel_curve']:+.2f} dry_w={best_sp['dry_warm']}", flush=True)
    print(f"    eq_d={[round(v, 1) for v in best_sp['eq_d']]}", flush=True)
    return best_sp

def main():
    print(f"Loading Rhodes V8 Pro reference bundles from {REFS_DIR}...", flush=True)
    v8_data = {e: np.load(REFS_DIR / f'ref_{e}.npz') for e in ('65', '73', '79', '84')}

    print("Precomputing our '73 baseline note features...", flush=True)
    our_73 = {}
    for k, kn in FIT_KEYS:
        for vn, vv in FIT_VELS:
            tag = f"{kn}_{vn}"
            our_73[tag] = extract_note_features(render_key_breed(k, vv, NEUTRAL_SPEC, NB_FIT), k)

    out = {
        '73': {**NEUTRAL_SPEC, 'eq_d': [0.0] * 7},
    }
    for era in ('65', '79', '84'):
        out[era] = fit_era(era, our_73, v8_data)

    out_path = ROOT / 'breeds_v8.json'
    out_path.write_text(json.dumps(out, indent=2) + '\n')
    print(f"\nWrote fitted 4-era specs -> {out_path}", flush=True)

if __name__ == '__main__':
    main()
