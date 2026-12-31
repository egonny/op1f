#!/usr/bin/env python3
"""Pass 6 (v5): Direct Bit-Exact Compiled-C++ 4-Breed Optimizer against Rhodes V8 Pro ('65, '73, '79, '84).

v5 Ear-Driven Roar & Bell Physics Upgrade:
  - Decoupled magnetic-dipole `ff_roar` surge (0..2.8x pure dipole excursion above vel ~73, ZERO volume bloat!)
    -> unlocks true Rhodes A(ff)/A(mf) = 2.2-4.5x ratio: glass-clean mp/mf + explosive snarling H2..H10 ff roar!
  - Decoupled `atk_punch` (~18ms fast transient snap) + `ff_comp` (Suitcase compressor sustain squeeze for '65!)
  - Direct ear-aligned loss terms:
      * Explicit ff H2..H8 relative-to-H1 MAE across D2, G2, C3, F3, B3, E4 (0.04-0.20s & 0.20-0.50s)
      * Intermediate `f (vel=102)` progression on G2, C3, E4 alongside mp/mf/ff
      * Per-chord `groove_dynamic` loud-hit mid/lo & hi/lo bark + loud-soft dynamic contrast
      * Clean caps on shimmer (m20_mul <= 2.4), m7_lo (<= 3.0), nz_mul (<= 1.8), lin_h1 (<= 0.14), b2_gain (<= 5.0dB)
        so no breed can cheat harmonic bark with shrill shimmer or nasal EQ honk!
"""
import argparse, ctypes, json, os, pathlib, subprocess, sys, time
from multiprocessing import Pool
import numpy as np
import cma

ROOT = pathlib.Path(__file__).resolve().parent
os.chdir(ROOT)
sys.path.insert(0, str(ROOT))

import eval_v2 as ev

SR = ev.SR
S2 = 88200

WAG_META = {
    '65': (1800, 0, 3.6, 12, 4600),
    '73': (2200, 1, 4.0, 10, 4096),
    '79': (1400, 2, 4.5,  8, 3500),
    '84': ( 900, 3, 3.8,  6, 2600),
}
ERA_IDX = {'65': 0, '73': 1, '79': 2, '84': 3}

OPT_KEYS = [
    (33, 'A1'), (38, 'D2'), (43, 'G2'), (48, 'C3'),
    (53, 'F3'), (59, 'B3'), (64, 'E4'), (69, 'A4'),
    (74, 'D5'), (81, 'A5'),
]
OPT_VELS = [('mp', 52), ('mf', 78), ('ff', 124)]
F_VEL_KEYS = {(43, 'G2'), (48, 'C3'), (64, 'E4')}

q15 = lambda x: int(np.clip(round(x * 32768.0), -32768, 32767))
q12 = lambda x: int(np.clip(round(x * 4096.0), 0, 32767))

def svf_bell_q15(f, Q, g_db):
    A = 10.0 ** (g_db / 40.0)
    t = np.tan(np.pi * f / SR)
    k = 1.0 / (Q * A)
    a1 = 1.0 / (1.0 + t * (t + k))
    a2 = t * a1
    m1 = k * (A * A - 1.0)
    return [q15(a1), q15(a2), q15(a2 / a1), q15(m1 / 8.0)]

def svf_low_q15(f, Q):
    t = np.tan(np.pi * f / SR)
    k = 1.0 / Q
    a1 = 1.0 / (1.0 + t * (t + k))
    a2 = t * a1
    return [q15(a1), q15(a2), q15((a2 / a1) / 4.0), 0]

def harmonics_rel_h1(x, f0, t0, t1, max_h=9):
    """Exact harmonic spectrum H2..H_max in dB strictly relative to H1 (exposes ff roar deficit directly!)."""
    seg = x[int(t0 * SR):int(t1 * SR)]
    if len(seg) < 128:
        return np.full(max_h - 1, -60.0)
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    vals = np.full(max_h, -90.0)
    for h in range(1, max_h + 1):
        fh = f0 * h
        if fh > 13000.0:
            break
        m = (f >= fh * 0.94) & (f <= fh * 1.06)
        if np.any(m):
            vals[h - 1] = float(20.0 * np.log10(np.max(S[m]) / len(seg) * 2.0 + 1e-12))
    return vals[1:] - vals[0]

def groove_chord_features(x):
    """Extract loud-chord bark (mid/lo, hi/lo), peak/rms crest, and loud-soft dynamic contrast on groove_dynamic."""
    xn = x / ev.rms(x)
    feats = []
    # Loud chords at t=0.00, 0.75, 2.00, 3.25, 6.25s (window 0..250ms)
    for tc in (0.00, 0.75, 2.00, 3.25, 6.25):
        s = xn[int(tc * SR):int((tc + 0.25) * SR)]
        if len(s) < 512:
            continue
        S = np.abs(np.fft.rfft(s * np.hanning(len(s)))) ** 2
        f = np.fft.rfftfreq(len(s), 1.0 / SR)
        e_lo = float(np.sum(S[(f >= 80.0) & (f < 400.0)]) + 1e-15)
        e_mid = float(np.sum(S[(f >= 400.0) & (f < 1800.0)]) + 1e-15)
        e_hi = float(np.sum(S[(f >= 1800.0) & (f < 5000.0)]) + 1e-15)
        r_s = ev.rms(s)
        pk_rms = float(20.0 * np.log10((np.max(np.abs(s)) + 1e-12) / r_s))
        feats.append([10.0 * np.log10(e_mid / e_lo), 10.0 * np.log10(e_hi / e_lo), pk_rms])
    # Loud-soft dynamic range (6.25-6.75s loud vs 4.25-4.80s soft)
    dyn = float(20.0 * np.log10(ev.rms(xn[int(6.25 * SR):int(6.75 * SR)]) / ev.rms(xn[int(4.25 * SR):int(4.80 * SR)])))
    return np.array(feats), dyn

def precompute_stft(sig, ffts=(256, 1024, 4096)):
    r = sig / ev.rms(sig)
    L = len(r)
    out = []
    for n_fft in ffts:
        hop = n_fft // 4
        win = np.hanning(n_fft)
        n_frames = max(1, (L - n_fft) // hop + 1)
        idx = np.arange(n_fft)[None, :] + (np.arange(n_frames) * hop)[:, None]
        f = np.fft.rfftfreq(n_fft, 1.0 / SR)
        m = (f >= 40.0) & (f <= 12000.0)
        Sr = np.abs(np.fft.rfft(r[idx] * win[None, :], axis=1))[:, m]
        fl = max(float(np.max(Sr)) * 1.8e-4, 1e-7)
        log_Sr = np.log10(Sr + fl)
        norm_Sr = float(np.linalg.norm(Sr)) + 1e-12
        out.append((n_fft, win, idx, m, Sr, fl, log_Sr, norm_Sr))
    return out

def fast_mr_stft(est, pre):
    L = pre[0][2][-1, -1] + 1
    e = est[:L]
    if len(e) < L:
        e = np.pad(e, (0, L - len(e)))
    e = e / ev.rms(e)
    tot_log = 0.0
    tot_sc = 0.0
    for _, win, idx, m, Sr, fl, log_Sr, norm_Sr in pre:
        Se = np.abs(np.fft.rfft(e[idx] * win[None, :], axis=1))[:, m]
        tot_log += float(np.mean(np.abs(log_Sr - np.log10(Se + fl))) * 20.0)
        tot_sc += float(np.linalg.norm(Sr - Se) / norm_Sr)
    n = len(pre)
    return tot_log / n, tot_sc / n

# 40-D vector layout:
#  0..8 : drv_lo, drv_mid, drv_hi, pw_mul, y0_lo, y0_hi, c2_mul, c3_mul, tc_mul (all log)
#  9..15: m7_lo, m7_hi, m7f_mul, tink_mul, m20_mul, bell_d_mul (log), m7_detune (lin)
# 16..22: body_mul, d0_lo, d0_hi, nz_mul, kn_mul (log), vel_curve (lin), dry_warm (lin)
# 23..28: ff_roar (lin), log(ff_c_mul), ff_grit (lin), atk_punch (lin), ff_comp (lin), lin_h1 (lin)
# 29..39: b1(f,Q,g), b2(f,Q,g), b3(f,Q,g), lp(f,Q)
def bounds_for_era(tag):
    lp_min = 3800.0 if tag == '65' else (5600.0 if tag == '79' else 7200.0)
    g2_min = -6.0 if tag in ('65', '79') else -6.5
    g3_min = -8.5 if tag == '65' else -6.0
    comp_max = 0.62 if tag == '65' else 0.14
    atk_max = 1.65 if tag == '65' else 0.90
    lo = np.array([
        np.log(0.42), np.log(0.45), np.log(0.48), np.log(0.55),
        np.log(0.38), np.log(0.62), np.log(0.18), np.log(0.18), np.log(0.52),
        np.log(0.12), np.log(0.20), np.log(0.18), np.log(0.18), np.log(0.10), np.log(0.35), 0.92,
        np.log(0.25), np.log(0.35), np.log(0.35), np.log(0.15), np.log(0.20),
        -0.55, 0.0,
        0.0, np.log(0.35), 0.0, 0.0, 0.0, 0.0,
        np.log(50.0), np.log(0.35), -6.5,
        np.log(280.0), np.log(0.40), g2_min,
        np.log(1600.0), np.log(0.40), g3_min,
        np.log(lp_min), np.log(0.45),
    ])
    hi = np.array([
        np.log(1.85), np.log(1.85), np.log(1.85), np.log(2.35),
        np.log(1.70), np.log(1.75), np.log(2.50), np.log(2.50), np.log(1.80),
        np.log(3.00), np.log(3.80), np.log(3.50), np.log(3.80), np.log(2.40), np.log(2.50), 1.08,
        np.log(1.80), np.log(1.85), np.log(1.85), np.log(1.80), np.log(3.50),
        0.85, 18.0,
        2.60, np.log(3.80), 65.0, atk_max, comp_max, 0.14,
        np.log(240.0), np.log(1.6), 5.0,
        np.log(1800.0), np.log(1.6), 5.0,
        np.log(7800.0), np.log(1.6), 8.0,
        np.log(14500.0), np.log(1.25),
    ])
    return lo, hi

def vec_to_spec_and_eq(tag, x):
    drv_lo, drv_mid, drv_hi, pw_mul = np.exp(x[0:4])
    y0_lo, y0_hi, c2_mul, c3_mul, tc_mul = np.exp(x[4:9])
    m7_lo, m7_hi, m7f_mul, tink_mul, m20_mul, bell_d_mul = np.exp(x[9:15])
    m7_detune = float(x[15])
    body_mul, d0_lo, d0_hi, nz_mul, kn_mul = np.exp(x[16:21])
    vel_curve = float(x[21])
    dry_warm = float(x[22])
    ff_roar = float(x[23])
    ff_c_mul = float(np.exp(x[24]))
    ff_grit = float(x[25])
    atk_punch = float(x[26])
    ff_comp = float(x[27])
    lin_h1 = float(x[28])
    f1, Q1, g1 = float(np.exp(x[29])), float(np.exp(x[30])), float(x[31])
    f2, Q2, g2 = float(np.exp(x[32])), float(np.exp(x[33])), float(x[34])
    f3, Q3, g3 = float(np.exp(x[35])), float(np.exp(x[36])), float(x[37])
    flp, Qlp = float(np.exp(x[38])), float(np.exp(x[39]))
    hp_hz = 20.0

    asym, wwave, whz, stretch_q, rbuzz = WAG_META[tag]
    winc = int(round(whz * 64.0 / SR * 65536.0))
    still_q15 = int(round((1.0 - np.exp(-2.0 * np.pi * hp_hz / SR)) * 32768.0))
    vel_c_q12 = int(np.clip(round(vel_curve * 4096.0), -3200, 3500))
    dry_w = int(np.clip(round(dry_warm), 0, 40))

    eq16 = (
        svf_bell_q15(f1, Q1, g1)
        + svf_bell_q15(f2, Q2, g2)
        + svf_bell_q15(f3, Q3, g3)
        + svf_low_q15(flp, Qlp)
    )
    eq_g_est = float(np.clip(10.0 ** (-(g1 + g2 + g3) / 60.0), 0.35, 1.80))
    spec37 = [
        q12(drv_lo), q12(drv_mid), q12(drv_hi), q12(pw_mul),
        q12(y0_lo), q12(y0_hi), q12(c2_mul), q12(c3_mul), q12(1.0 / tc_mul),
        q12(m7_lo), q12(m7_hi), q12(m7f_mul), q12(tink_mul), q12(m20_mul),
        q12(bell_d_mul), q12(m7_detune),
        q12(body_mul), q12(d0_lo), q12(d0_hi),
        q12(nz_mul), q12(1.0), q12(kn_mul),
        vel_c_q12, dry_w,
        q12(ff_roar), q12(ff_c_mul), int(np.clip(round(ff_grit * 64.0), 0, 14000)),
        q12(atk_punch), q12(ff_comp),
        q15(lin_h1),
        q12(eq_g_est), still_q15, asym, wwave, winc, stretch_q, rbuzz,
    ]
    d = dict(
        drv_lo=float(drv_lo), drv_mid=float(drv_mid), drv_hi=float(drv_hi),
        pw_mul=float(pw_mul),
        y0_mul=float(np.sqrt(y0_lo * y0_hi)), y0_lo=float(y0_lo), y0_hi=float(y0_hi),
        c2_mul=float(c2_mul), c3_mul=float(c3_mul), tc_mul=float(tc_mul),
        m7_lo=float(m7_lo), m7_hi=float(m7_hi), m7f_mul=float(m7f_mul), tink_mul=float(tink_mul), m20_mul=float(m20_mul),
        bell_d_mul=float(bell_d_mul), m7_detune=float(m7_detune),
        body_mul=float(body_mul),
        d0_mul=float(np.sqrt(d0_lo * d0_hi)), d0_lo=float(d0_lo), d0_hi=float(d0_hi),
        nz_mul=float(nz_mul), nf_mul=1.0, kn_mul=float(kn_mul),
        vel_curve=float(vel_curve), dry_warm=int(dry_w),
        ff_roar=float(ff_roar), ff_c_mul=float(ff_c_mul), ff_grit=float(ff_grit),
        atk_punch=float(atk_punch), ff_comp=float(ff_comp),
        lin_h1=float(lin_h1),
        eq_svf=dict(hp=hp_hz, b1=[f1, Q1, g1], b2=[f2, Q2, g2], b3=[f3, Q3, g3], lp=[flp, Qlp]),
        eq_d=[0.0] * 7,
    )
    return d, (ctypes.c_short * 37)(*spec37), (ctypes.c_int * 16)(*eq16)

def initial_x(tag, lo, hi, resume=False):
    cur = json.loads((ROOT / 'breeds_v8.json').read_text()).get(tag, {})
    sv = cur.get('eq_svf', {})
    b1 = sv.get('b1', [110.0, 0.7, 2.0])
    b2 = sv.get('b2', [750.0, 0.7, -2.0])
    b3 = sv.get('b3', [3200.0, 0.7, 0.0])
    lp = sv.get('lp', [7500.0, 0.75])
    if resume and 'atk_punch' in cur and 'ff_comp' in cur:
        x = np.array([
            np.log(cur['drv_lo']), np.log(cur['drv_mid']), np.log(cur['drv_hi']), np.log(cur['pw_mul']),
            np.log(cur['y0_lo']), np.log(cur['y0_hi']), np.log(cur['c2_mul']), np.log(cur['c3_mul']), np.log(cur['tc_mul']),
            np.log(cur['m7_lo']), np.log(cur['m7_hi']), np.log(cur['m7f_mul']), np.log(cur['tink_mul']), np.log(cur['m20_mul']), np.log(cur['bell_d_mul']), cur['m7_detune'],
            np.log(cur['body_mul']), np.log(cur['d0_lo']), np.log(cur['d0_hi']), np.log(cur['nz_mul']), np.log(cur['kn_mul']),
            cur['vel_curve'], float(cur['dry_warm']),
            cur['ff_roar'], np.log(cur['ff_c_mul']), cur['ff_grit'], cur['atk_punch'], cur['ff_comp'], cur['lin_h1'],
            np.log(b1[0]), np.log(b1[1]), b1[2],
            np.log(b2[0]), np.log(b2[1]), b2[2],
            np.log(b3[0]), np.log(b3[1]), b3[2],
            np.log(lp[0]), np.log(lp[1]),
        ])
    else:
        # Physically tailored v6 starts: clean mf + register-tapered ff dipole roar + safe y0_hi >= 0.85 (zero octave-doubling!)
        roar_s = {'65': 0.85, '73': 1.15, '79': 0.85, '84': 1.05}[tag]
        vc_s   = {'65': 0.15, '73': 0.40, '79': 0.15, '84': 0.30}[tag]
        atk_s  = {'65': 1.05, '73': 0.45, '79': 0.30, '84': 0.35}[tag]
        cmp_s  = {'65': 0.48, '73': 0.10, '79': 0.08, '84': 0.08}[tag]
        lin_s  = {'65': 0.01, '73': 0.04, '79': 0.06, '84': 0.04}[tag]
        grit_s = {'65': 12.0, '73': 10.0, '79': 12.0, '84': 10.0}[tag]
        x = np.array([
            np.log(0.70 if tag in ('79', '84') else min(1.1, cur.get('drv_lo', 0.70))),
            np.log(0.95 if tag in ('79', '84') else min(1.2, cur.get('drv_mid', 0.85))),
            np.log(0.85 if tag in ('79', '84') else cur.get('drv_hi', 0.85)),
            np.log(1.25 if tag == '79' else (1.10 if tag == '84' else cur.get('pw_mul', 1.1))),
            np.log(1.15 if tag in ('79', '84') else np.clip(cur.get('y0_lo', 1.0), 0.45, 1.55)),
            np.log(0.95 if tag in ('79', '84') else np.clip(cur.get('y0_hi', 1.0), 0.70, 1.55)),
            np.log(1.20 if tag in ('79', '84') else min(1.6, cur.get('c2_mul', 1.0))),
            np.log(1.20 if tag in ('79', '84') else min(1.6, cur.get('c3_mul', 1.0))),
            np.log(cur.get('tc_mul', 0.85)),
            np.log(1.30 if tag in ('79', '84') else min(2.2, cur.get('m7_lo', 1.0))),
            np.log(1.50 if tag in ('79', '84') else min(2.2, cur.get('m7_hi', 1.2))),
            np.log(0.95 if tag in ('79', '84') else cur.get('m7f_mul', 0.8)),
            np.log(1.30 if tag in ('79', '84') else min(2.2, cur.get('tink_mul', 1.0))),
            np.log(1.20 if tag in ('79', '84') else min(1.6, cur.get('m20_mul', 1.0))),
            np.log(1.15 if tag in ('79', '84') else min(2.0, cur.get('bell_d_mul', 1.2))),
            np.clip(cur.get('m7_detune', 1.0), 0.94, 1.06),
            np.log(cur.get('body_mul', 0.5)), np.log(cur.get('d0_lo', 1.0)), np.log(cur.get('d0_hi', 1.0)),
            np.log(min(1.3, cur.get('nz_mul', 1.0))), np.log(min(2.0, cur.get('kn_mul', 1.0))),
            vc_s, min(12.0, float(cur.get('dry_warm', 4.0))),
            roar_s, np.log(1.10), grit_s, atk_s, cmp_s, lin_s,
            np.log(b1[0]), np.log(b1[1]), np.clip(b1[2], -4.5, 4.0),
            np.log(b2[0]), np.log(b2[1]), np.clip(b2[2], -5.0, 3.5),
            np.log(b3[0]), np.log(b3[1]), np.clip(b3[2], -6.5, 5.0),
            np.log(max(lp[0], 4200.0 if tag == '65' else 6200.0)), np.log(lp[1]),
        ])
    return np.clip(x, lo + 1e-4, hi - 1e-4)

def fit_one_era(args):
    tag, maxiter, popsize, resume = args
    t0 = time.time()
    bi = ERA_IDX[tag]
    lo, hi = bounds_for_era(tag)

    lib = ctypes.CDLL(str(ROOT / 'dev/host_mut.so'))
    lib.note_ex.argtypes = [
        ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
    ]
    lib.render_poly.argtypes = [
        ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_int),
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
    ]
    lib.set_breed_runtime.argtypes = [ctypes.c_int, ctypes.POINTER(ctypes.c_short), ctypes.POINTER(ctypes.c_int)]

    manifest = json.loads((ROOT / 'ref_kit.json').read_text())
    v8 = np.load(ev.REFS_DIR / f'ref_{tag}.npz')

    n_note = int(1.85 * SR)
    n_mr = int(1.15 * SR)
    gt_notes = {}
    for k, kn in OPT_KEYS:
        f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
        vels_k = list(OPT_VELS) + ([('f', 102)] if (k, kn) in F_VEL_KEYS else [])
        for vn, vel in vels_k:
            rx = ev.align_onset(v8[f'note_{kn}_{vn}'], n_note, expected_lead=0.05)
            gt_notes[(k, vn)] = dict(
                h_bark=ev.harmonics_db(rx, f0, 0.06, 0.30, 15),
                h_sus=ev.harmonics_db(rx, f0, 0.40, 1.40, 15),
                h_rel1_early=harmonics_rel_h1(rx, f0, 0.04, 0.20, 9) if (vn in ('mf', 'f', 'ff') and 38 <= k <= 64) else None,
                h_rel1_mid=harmonics_rel_h1(rx, f0, 0.20, 0.50, 9) if (vn == 'ff' and 38 <= k <= 64) else None,
                mr_pre=precompute_stft(rx[:n_mr]),
                env=ev.env_curve_db(rx) if vn == 'mf' else None,
                bell=ev.bell_metrics(rx, f0) if (vn in ('mf', 'ff') and 59 <= k <= 81) else None,
                roar=ev.ff_roar_features(rx) if (vn == 'ff' and 38 <= k <= 64) else None,
                tink=ev.attack_tink_bands(rx) if ((vn == 'mf' and k in (64, 69, 74, 81)) or (vn == 'ff' and 38 <= k <= 74)) else None,
                rms_db=20.0 * np.log10(ev.rms(rx[:int(0.40 * SR)])),
            )

    gt_phrases = []
    for ph in manifest['phrases']:
        pn = ph['name']
        rx = v8[f'phrase_{pn}'].astype(np.float64)
        L_ph = len(rx) - 3000
        rx_a = ev.align_onset(rx, L_ph, expected_lead=0.05)
        grv_gt = groove_chord_features(rx_a) if pn == 'groove_dynamic' else None
        gt_phrases.append((ph, pn, L_ph, precompute_stft(rx_a), grv_gt))

    def eval_vec(x):
        _, spec_c, eq_c = vec_to_spec_and_eq(tag, x)
        lib.set_breed_runtime(bi, spec_c, eq_c)

        h1_errs, h1_bass, h26_maes, h715_ex = [], [], [], []
        ff_rel1_errs, mf_rel1_errs = [], []
        note_mr, env_maes, bell_l, bell_d, vel_errs = [], [], [], [], []
        roar_b, roar_p, tink_e, pksus_e, ff_dyn_o, ff_dyn_r = [], [], [], [], [], []
        snr_pen = 0.0

        reg_o, reg_r = [], []
        for k, kn in OPT_KEYS:
            f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
            hold = 3.0 if k <= 64 else 2.2
            vo_p, vr_p = [], []
            r_v_o = {}
            vels_k = list(OPT_VELS) + ([('f', 102)] if (k, kn) in F_VEL_KEYS else [])
            for vn, vel in vels_k:
                ox = ev.align_onset(ev.render_note_cpp(lib, k, vel, hold, 2.0, bi, human=0), n_note, expected_lead=0.0)
                vg = 0.15 + 0.85 * (vel / 127.0)
                r_v_o[vn] = 20.0 * np.log10(ev.rms(ox[:int(0.40 * SR)] * vg))
                if vn == 'mf':
                    reg_o.append(r_v_o[vn])
                    reg_r.append(gt_notes[(k, 'mf')]['rms_db'])
                g = gt_notes[(k, vn)]

                # Direct H2..H9 relative-to-H1 roar accuracy (catches polite ff AND buzzy mf!)
                if g['h_rel1_early'] is not None:
                    ho_r = harmonics_rel_h1(ox, f0, 0.04, 0.20, 9)
                    hr_r = g['h_rel1_early']
                    # Focus on H2..H8 where either ref or est is audible (> -32 dB rel H1)
                    vm = (np.maximum(hr_r[:7], ho_r[:7]) > -32.0)
                    if np.any(vm):
                        # Extra weight on H2, H3, H4, H5 (the throaty Rhodes bark core!); Huber-cap single-harmonic Bessel nulls at 14 dB
                        w_h = np.array([1.6, 1.6, 1.2, 1.1, 0.8, 0.9, 0.7])[vm]
                        e_r = float(np.sum(w_h * np.minimum(14.0, np.abs(ho_r[:7][vm] - hr_r[:7][vm]))) / np.sum(w_h))
                        if vn == 'ff':
                            ff_rel1_errs.append(e_r)
                        elif vn == 'f':
                            ff_rel1_errs.append(0.8 * e_r)
                        else:
                            mf_rel1_errs.append(e_r)
                if g['h_rel1_mid'] is not None:
                    ho_m = harmonics_rel_h1(ox, f0, 0.20, 0.50, 9)
                    hr_m = g['h_rel1_mid']
                    vm = (np.maximum(hr_m[:6], ho_m[:6]) > -30.0)
                    if np.any(vm):
                        ff_rel1_errs.append(0.7 * float(np.mean(np.minimum(14.0, np.abs(ho_m[:6][vm] - hr_m[:6][vm])))))

                if vn == 'f':
                    ml, msc = fast_mr_stft(ox[:n_mr], g['mr_pre'])
                    note_mr.append(ml + 1.5 * msc)
                    continue

                for t0_, t1_, href in [(0.06, 0.30, g['h_bark']), (0.40, 1.40, g['h_sus'])]:
                    ho = ev.harmonics_db(ox, f0, t0_, t1_, 15)
                    if t0_ == 0.06:
                        vo_p.append(float(np.mean(ho[1:5])))
                        vr_p.append(float(np.mean(href[1:5])))
                    vh = (f0 * np.arange(1, 16) < 13000.0) & (np.maximum(href, ho) > -45.0)
                    h1_errs.append(abs(ho[0] - href[0]))
                    if k <= 43 and t0_ == 0.06:
                        h1_bass.append(ho[0] - href[0])
                    if np.any(vh[1:6]):
                        h26_maes.append(float(np.mean(np.abs(ho[1:6][vh[1:6]] - href[1:6][vh[1:6]]))))
                    if k <= 43 and vn == 'ff' and t0_ == 0.06 and np.any(vh[6:15]):
                        diff715 = ho[6:15][vh[6:15]] - href[6:15][vh[6:15]]
                        h715_ex.append(float(np.mean(np.maximum(0.0, diff715))))

                ml, msc = fast_mr_stft(ox[:n_mr], g['mr_pre'])
                note_mr.append(ml + 1.5 * msc)

                if vn == 'mf':
                    env_maes.append(float(np.mean(np.abs(ev.env_curve_db(ox) - g['env']))))
                    if k in (48, 59, 64):
                        sa, _ = ev.tonal_noise_snr(ox, f0)
                        if sa < 54.0:
                            snr_pen += (54.0 - sa) * 1.5
                if k == 38 and vn == 'ff':
                    sb, _ = ev.tonal_noise_snr(ox, f0)
                    if sb < 36.0:
                        snr_pen += (36.0 - sb) * 1.2
                if g['bell'] is not None:
                    bo = ev.bell_metrics(ox, f0)
                    if bo is not None:
                        bell_l.append(abs(bo[0] - g['bell'][0]))
                        bell_d.append(abs(bo[1] - g['bell'][1]))
                if g['roar'] is not None:
                    bf, pf = ev.ff_roar_features(ox)
                    roar_b.append(abs(bf - g['roar'][0]))
                    roar_p.append(abs(pf - g['roar'][1]))
                if g['tink'] is not None:
                    to_ = ev.attack_tink_bands(ox)
                    if (vn == 'mf' and k in (64, 69, 74, 81)) or (vn == 'ff' and k in (64, 74)):
                        tink_e.append(float(np.mean(np.abs(to_[:2] - g['tink'][:2]))))
                    if vn == 'ff' and 38 <= k <= 64:
                        pksus_e.append(abs(to_[2] - g['tink'][2]))

            vel_errs.append(abs((vo_p[-1] - vo_p[0]) - (vr_p[-1] - vr_p[0])))
            if 48 <= k <= 69:
                ff_dyn_o.append(r_v_o['ff'] - r_v_o['mf'])
                ff_dyn_r.append(gt_notes[(k, 'ff')]['rms_db'] - gt_notes[(k, 'mf')]['rms_db'])

        ph_mrs = []
        grv_bark_err = 0.0
        grv_dyn_err = 0.0
        for ph, pn, L_ph, pre_ph, grv_gt in gt_phrases:
            ox_ph = ev.render_phrase_poly_cpp(lib, ph, bi, human=1)
            ox_a = ev.align_onset(ox_ph, L_ph, expected_lead=0.05)
            ml, msc = fast_mr_stft(ox_a, pre_ph)
            w_p = 1.55 if pn == 'groove_dynamic' else (1.35 if pn == 'treble_ballad_restrike' else 1.0)
            ph_mrs.append(w_p * (ml + 1.5 * msc))
            if grv_gt is not None:
                o_feats, o_dyn = groove_chord_features(ox_a)
                r_feats, r_dyn = grv_gt
                # Match loud-chord mid/lo, hi/lo, and attack crest + loud-soft groove dynamic contrast!
                grv_bark_err = float(np.mean(np.abs(o_feats[:, 0] - r_feats[:, 0]))
                                     + 0.65 * np.mean(np.abs(o_feats[:, 1] - r_feats[:, 1]))
                                     + 0.45 * np.mean(np.abs(o_feats[:, 2] - r_feats[:, 2])))
                grv_dyn_err = abs(o_dyn - r_dyn)

        m_h1 = float(np.mean(h1_errs))
        m_h1b = float(np.mean(h1_bass))
        m_h26 = float(np.mean(h26_maes))
        m_h715 = float(np.mean(h715_ex)) if h715_ex else 0.0
        m_ffr1 = float(np.mean(ff_rel1_errs)) if ff_rel1_errs else 0.0
        m_mfr1 = float(np.mean(mf_rel1_errs)) if mf_rel1_errs else 0.0
        m_nmr = float(np.mean(note_mr))
        m_pmr = float(np.mean(ph_mrs))
        m_env = float(np.mean(env_maes))
        m_bl = float(np.mean(bell_l)) if bell_l else 0.0
        m_bd = float(np.mean(bell_d)) if bell_d else 0.0
        m_vel = float(np.mean(vel_errs))
        m_rb = float(np.mean(roar_b)) if roar_b else 0.0
        m_rp = float(np.mean(roar_p)) if roar_p else 0.0
        m_tk = float(np.mean(tink_e)) if tink_e else 0.0
        m_pk = float(np.mean(pksus_e)) if pksus_e else 0.0
        m_fdyn = abs(float(np.mean(ff_dyn_o)) - float(np.mean(ff_dyn_r)))

        pen_bass = max(0.0, -2.0 - m_h1b) * 3.0
        pen_buzz = max(0.0, m_h715 - 2.6) * 3.0
        reg_o_a = np.array(reg_o) - float(np.mean(reg_o[3:7]))
        reg_r_a = np.array(reg_r) - float(np.mean(reg_r[3:7]))
        m_reg = float(np.mean(np.abs(reg_o_a - reg_r_a)))
        pen_reg = max(0.0, m_reg - 1.8) * 3.5

        return (
            0.60 * m_h1
            + 0.55 * m_h26
            + 0.75 * m_ffr1
            + 0.35 * m_mfr1
            + 0.35 * m_h715
            + 1.40 * m_nmr
            + 2.80 * m_pmr
            + 0.65 * grv_bark_err
            + 0.55 * grv_dyn_err
            + 1.05 * m_env
            + 0.50 * m_bl
            + 0.18 * m_bd
            + 0.48 * m_tk
            + 0.55 * m_pk
            + 0.25 * m_vel
            + 0.75 * m_rb
            + 0.85 * m_rp
            + 0.50 * m_fdyn
            + 0.45 * m_reg
            + pen_bass + pen_buzz + pen_reg + snr_pen
        )

    x0 = initial_x(tag, lo, hi, resume=resume)
    init_loss = eval_vec(x0)
    print(f"  ['{tag}] init loss = {init_loss:.3f} (CMA-ES v5 maxiter={maxiter}, pop={popsize}, resume={resume})", flush=True)

    sc = 0.55 if resume else 0.90
    stds = sc * np.array([
        0.24, 0.24, 0.22, 0.22,
        0.26, 0.26, 0.28, 0.28, 0.20,
        0.38, 0.38, 0.35, 0.38, 0.35, 0.28, 0.030,
        0.22, 0.22, 0.22, 0.30, 0.32,
        0.24, 4.0,
        0.55, 0.35, 12.0, 0.32, 0.14, 0.035,
        0.24, 0.24, 2.0,
        0.24, 0.24, 2.0,
        0.24, 0.24, 2.4,
        0.22, 0.20,
    ])
    es = cma.CMAEvolutionStrategy(
        x0, 1.0,
        {'CMA_stds': stds.tolist(), 'bounds': [lo.tolist(), hi.tolist()], 'popsize': popsize, 'maxiter': maxiter, 'seed': (1600 if resume else 1500) + bi, 'verbose': -9}
    )
    it = 0
    while not es.stop():
        xs = es.ask()
        es.tell(xs, [eval_vec(x) for x in xs])
        it += 1
        if it % 10 == 0 or es.stop():
            print(f"  ['{tag}] iter {it:3d}/{maxiter} | best={es.result.fbest:.3f} ({time.time()-t0:.1f}s)", flush=True)

    best_dict, _, _ = vec_to_spec_and_eq(tag, es.result.xbest)
    print(f"  ['{tag}] DONE in {time.time()-t0:.1f}s | loss {init_loss:.3f} -> {es.result.fbest:.3f} | "
          f"roar={best_dict['ff_roar']:.2f} vc={best_dict['vel_curve']:+.2f} atk={best_dict['atk_punch']:.2f} cmp={best_dict['ff_comp']:.2f} "
          f"lin={best_dict['lin_h1']:.3f} grit={best_dict['ff_grit']:.0f} lp={best_dict['eq_svf']['lp'][0]:.0f}Hz", flush=True)
    return tag, best_dict

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--iters', type=int, default=65)
    ap.add_argument('--pop', type=int, default=16)
    ap.add_argument('--resume', action='store_true')
    ap.add_argument('--fresh-eras', nargs='*', default=[])
    ap.add_argument('--eras', nargs='+', default=['65', '73', '79', '84'])
    args = ap.parse_args()

    r = subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-DRIDGE_MUTABLE', '-Wall', '-Wextra', '-Werror',
         '-shared', '-fPIC', '-Idev', 'dev/host.cpp', '-o', 'dev/host_mut.so'],
        cwd=str(ROOT), capture_output=True, text=True
    )
    if r.returncode != 0:
        sys.exit(f"host_mut.so build failed:\n{r.stderr}")

    t_all = time.time()
    print(f"Direct Blackfin-exact C++ v6 optimization ({args.eras}, iters={args.iters}, pop={args.pop}, resume={args.resume}, fresh={args.fresh_eras})...", flush=True)
    tasks = [(tag, args.iters, args.pop, args.resume and (tag not in args.fresh_eras)) for tag in args.eras]
    with Pool(min(len(tasks), 4)) as pool:
        res = dict(pool.map(fit_one_era, tasks))

    p = ROOT / 'breeds_v8.json'
    data = json.loads(p.read_text()) if p.exists() else {}
    for tag, d in res.items():
        data[tag] = d
    p.write_text(json.dumps(data, indent=2) + '\n')
    print(f"\nSaved v5 optimized breeds -> {p} in {time.time()-t_all:.1f}s", flush=True)

if __name__ == '__main__':
    main()
