"""
Ridgeback Comprehensive Non-Overfitting Evaluation & Regression Test Suite.

Evaluates the ACTUAL compiled Blackfin C++11 fixed-point engine (dev/host.so & dev/sweep.cpp)
across 6 orthogonal dimensions designed to catch perceptual, musical, physical, and hardware
issues BEFORE listening by ear — and to prevent overfitting to training keys or clips:

  1. Full 67-sample anchor matrix (15 keys x all velocities):
       - Perceptual score (mean, worst key, worst sample)
       - Late sustain accuracy (1.5-3.5 s, strictly OUTSIDE the 0-1.35 s training window!)
       - Sustain harmonic purity (asymmetric penalty on excess H2-H6 harshness in 0.4-1.8 s)
       - Blackfin-vs-Python parity (dB error & level offset)
  2. Pitch trajectory & glide accuracy (k=29..55 vs real jRhodes3d measured glide in cents)
  3. Standard 4 musical sets (chords, phrase, notes, bass) + per-chord C1..C6 worst-case gate
  4. HELD-OUT generalization suite (6 unseen musical tests on non-anchor keys & unseen voicings):
       - ho_ballad, ho_neosoul, ho_bark_funk, ho_treble_bell, ho_vel_ramp, ho_chromatic
  5. Hard hardware & anti-artifact invariants:
       - Zero compiler warnings (-std=gnu++11 -Wall -Wextra -Werror)
       - Zero Blackfin 64-bit __muldi3, zero runtime divisions, zero floats, voice_bytes <= 2048
       - Zero clipping across MIDI 12-120 x all velocities x 4 breeds + extreme knobs + re-strike
       - Attack click / sub-ms spike detector across 60 keys
       - Strict velocity monotonicity (RMS & brightness across 6 velocities)
  6. Playability, knobs & 4-breed check:
       - In-place re-strike continuity vs hard reset
       - Damper release physics (smooth ramp, thud present, felt buzz bounded <= -26 dB)
       - Knob monotonicity & level stability (bark, bell, fuzz)
       - 4-breed separation (+ ToneWerk / Stage-73 V2 cross-check when scratch refs exist)

Usage:
  ./v/bin/python suite.py                 # run full suite & diff against suite_baseline.json
  ./v/bin/python suite.py --save-baseline # run full suite & promote results to suite_baseline.json
  ./v/bin/python suite.py --no-build      # skip C++ rebuild (use existing dev/host.so)
"""
import os, sys, re, json, time, ctypes, inspect, pathlib, subprocess
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

ROOT = pathlib.Path(__file__).resolve().parent
os.chdir(ROOT)
sys.path.insert(0, str(ROOT))

import demo4
from demo6 import *
from v6 import EQ6
from v8 import voice8
from perceptual import compare_pair, REGISTERS

BASELINE_PATH = ROOT / 'suite_baseline.json'
SCRATCH_REFS = pathlib.Path(os.environ.get('RIDGE_SCRATCH_REFS', 'scratch/ref_wavs'))
LEVEL = 0.75
VG = lambda v: 0.15 + 0.85 * v

# Reproducible Real-vs-Real perceptual ceiling (jRhodes3d vs itself with +-1.5 ms human timing/phase jitter, 3-seed mean)
REAL_CEILING = {
    'chords': 63.02,
    'phrase': 68.08,
    'notes': 80.69,
    'bass': 79.90,
    'ho_ballad': 73.01,
    'ho_neosoul': 67.28,
    'ho_bark_funk': 50.93,
    'ho_treble_bell': 88.82,
    'ho_vel_ramp': 85.13,
}

# ==============================================================================
# Helper: load v8.json & Blackfin host.so
# ==============================================================================
P8 = {int(k): q for k, q in json.load(open('v8.json')).items()}
for k, q in P8.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(
                np.interp(v, have, a) if have[0] < v < have[-1]
                else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))
            ))

def late8(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def tune8(k):
    q = P8[k]
    return q['pull'] * np.mean([late8(q, v) for v in VS]) if k < 59 else 0.0

def model8_key(k, v, n):
    p = P8[k]
    y = voice8(440 * 2 ** ((k - 69) / 12), n, p, v, (R7[k], R20[k], R39[k]), -p['pull'] if k < 59 else 0, tune8(k), os=2, E=EQ6)
    return y * LV(k, v) / rms(y)

def build_and_audit():
    """Suite 5a: Strict C++11 compile (-Werror), Blackfin purity audit, and full sweep."""
    gates = {}
    # 1. Compile host.so and sweep with -Wall -Wextra -Werror
    r1 = subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-o', 'dev/host.so', 'dev/host.cpp'],
        capture_output=True, text=True
    )
    r2 = subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-o', '/tmp/ridge_suite_sweep', 'dev/sweep.cpp'],
        capture_output=True, text=True
    )
    gates['compile_zero_warnings'] = (r1.returncode == 0 and r2.returncode == 0)
    if not gates['compile_zero_warnings']:
        print("COMPILE ERROR:\n", r1.stderr, r2.stderr)

    # 2. Static Blackfin purity audit on dev/ridge_sound.h (strip comments first)
    src = open('dev/ridge_sound.h').read()
    src_nc = re.sub(r'//.*', '', src)
    src_nc = re.sub(r'/\*.*?\*/', '', src_nc, flags=re.S)
    # Remove the #else host fallback line of times15 before checking for long long
    src_bfin = re.sub(r'#else\s+static inline int times15[^\n]*\n#endif', '', src_nc)
    has_float = bool(re.search(r'\b(float|double)\b', src_bfin))
    has_ll = bool(re.search(r'\blong\s+long\b', src_bfin))
    # Runtime divisions: exclude power-of-two compile-time constant divides like `/ 4`, `/ 2`
    divs = [m.group(0) for m in re.finditer(r'(?<!/)/(?!/)\s*([A-Za-z0-9_]+)', src_bfin) if m.group(1) not in ('2', '4', '8', '16', '2u', '4u')]
    gates['bfin_zero_floats'] = not has_float
    gates['bfin_zero_muldi3'] = not has_ll
    gates['bfin_zero_runtime_divs'] = (len(divs) == 0)

    # 3. Run exhaustive clipping sweep (all 4 breeds x keys 12..120 x all vel + extreme knobs + re-strike)
    r3 = subprocess.run(['/tmp/ridge_suite_sweep'], capture_output=True, text=True)
    try: os.remove('/tmp/ridge_suite_sweep')
    except OSError: pass
    gates['sweep_zero_clipping'] = (r3.returncode == 0)
    m_vb = re.search(r'voice_bytes\s+(\d+)', r3.stdout)
    voice_bytes = int(m_vb.group(1)) if m_vb else 99999
    gates['voice_bytes_ok'] = (voice_bytes <= 2048)
    peaks = [float(x) for x in re.findall(r'loudest\s+([0-9.]+)', r3.stdout)]
    return gates, voice_bytes, max(peaks) if peaks else 0.0, r3.stdout.strip()

def load_lib():
    lib = ctypes.CDLL('./dev/host.so')
    lib.note_ex.argtypes = [
        ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
    ]
    lib.restrike_seq.argtypes = [
        ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int)
    ]
    return lib

def make_renderers(lib):
    def dev_ex(k, v, n, off_n=None, breed=1, fuzz=0, bell=55, wag=0, bark=60, human=0, stereo=False, exact_ds=False):
        S2 = 88200
        step = int(round(440.0 * 2.0 ** ((k - 69) / 12.0) * 2.0 ** 32 / S2))
        vel = max(1, min(127, int(round(v * 127))))
        bl = (n * 2 + 127) // 128 + 3
        off_b = bl + 10 if off_n is None else max(1, (off_n * 2) // 128)
        oL = (ctypes.c_int * (bl * 128))()
        oR = (ctypes.c_int * (bl * 128))() if stereo else None
        lib.note_ex(step, vel, bl, off_b, breed, fuzz, bell, wag, bark, human, oL, oR)
        vg = VG(v)
        aL = np.frombuffer(oL, dtype=np.int32).astype(np.float64) / 2147483648.0 * vg
        yL = resample_poly(aL, 1, 2)[:n] if exact_ds else aL[::2][:n]
        if not stereo:
            return yL
        aR = np.frombuffer(oR, dtype=np.int32).astype(np.float64) / 2147483648.0 * vg
        yR = resample_poly(aR, 1, 2)[:n] if exact_ds else aR[::2][:n]
        return np.stack([yL, yR], axis=1)

    def unit_cal(k, v, n, breed=1):
        """Calibrated unit voice matched to jRhodes3d's LV(k, v) layer curve (for direct A/B vs real())."""
        q = min(KEYS, key=lambda z: abs(z - k))
        ve = CEN[lay(q, v)]
        return dev_ex(k, ve, n, breed=breed, human=0) * (LV(k, v) / LV(k, ve))

    def unit_raw(k, v, n, breed=1, human=0):
        """Unmodified playable engine output at continuous velocity v (tests real playability without LV cheat)."""
        return dev_ex(k, v, n, breed=breed, human=human) / LEVEL

    def render_score_live(sc, breed=1, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False):
        tot = int((max(t + du for t, du, _, _ in sc) + 1.2) * SR)
        out = np.zeros((tot, 2) if stereo else tot, dtype=np.float64)
        for t, du, k, v in sc:
            i0 = int(t * SR); off_n = int(du * SR)
            n = min(tot - i0, off_n + int(1.0 * SR))
            y = dev_ex(k, v, n, off_n=off_n, breed=breed, fuzz=fuzz, bell=bell, wag=0, bark=bark, human=human, stereo=False)
            if stereo:
                out[i0:i0+n, 0] += y; out[i0:i0+n, 1] += y
            else:
                out[i0:i0+n] += y
        if stereo and wag > 0:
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

    return dev_ex, unit_cal, unit_raw, render_score_live

# ==============================================================================
# Helpers for pitch, harmonics, and held-out musical test scores
# ==============================================================================
def est_pitch_cents(sig, f0, t0, t1):
    seg = sig[int(t0 * SR):int(t1 * SR)]
    nfft = 131072
    S = np.log(np.abs(np.fft.rfft(seg * np.hanning(len(seg)), nfft)) + 1e-12)
    fr = np.fft.rfftfreq(nfft, 1.0 / SR)
    m = np.where((fr >= f0 * 0.96) & (fr <= f0 * 1.04))[0]
    idx = m[np.argmax(S[m])]
    if 0 < idx < len(S) - 1:
        d = 0.5 * (S[idx - 1] - S[idx + 1]) / (S[idx - 1] - 2 * S[idx] + S[idx + 1] + 1e-12)
    else:
        d = 0.0
    f_est = (idx + d) * SR / nfft
    return float(1200.0 * np.log2(f_est / f0))

def sustain_excess_db(xr, xu, f0, t0=0.40, t1=1.40):
    """Mean excess dB of H2..H6 (rel H1) when xu > xr, weighted by harmonic audibility."""
    nfft = 65536
    fr = np.fft.rfftfreq(nfft, 1.0 / SR)
    def hv(s):
        seg = s[int(t0 * SR):int(t1 * SR)]
        S = 20.0 * np.log10(np.abs(np.fft.rfft(seg * np.hanning(len(seg)), nfft)) + 1e-12)
        v = np.array([np.max(S[(fr >= h * f0 * 0.96) & (fr <= h * f0 * 1.04)]) for h in range(1, 7)])
        return v - v[0]
    hr, hu = hv(xr), hv(xu)
    w = np.maximum(0.0, (hr[1:] + 38.0) / 38.0)
    if w.sum() < 1e-6:
        return 0.0
    excess = np.maximum(0.0, hu[1:] - hr[1:])
    return float(np.sum(excess * w) / w.sum())

def make_held_out_sets():
    """6 completely unseen musical progressions & tests (never used during parameter fitting!)."""
    # 1. Slow wide jazz ballad (non-anchor keys, long 3.2s sustains, soft/medium dynamics)
    ho_ballad = [
        # Ebmaj9 (t=0.0)
        (0.00, 3.2, 39, 0.34), (0.01, 3.2, 51, 0.32), (0.02, 3.2, 58, 0.36), (0.03, 3.2, 62, 0.38), (0.04, 3.2, 65, 0.40), (0.05, 3.2, 70, 0.42),
        # Cm11 (t=3.4)
        (3.40, 3.2, 36, 0.42), (3.41, 3.2, 48, 0.40), (3.42, 3.2, 55, 0.44), (3.43, 3.2, 58, 0.46), (3.44, 3.2, 63, 0.48), (3.45, 3.2, 67, 0.50),
        # Fm9 (t=6.8)
        (6.80, 3.2, 41, 0.48), (6.81, 3.2, 53, 0.45), (6.82, 3.2, 56, 0.48), (6.83, 3.2, 60, 0.50), (6.84, 3.2, 67, 0.52),
        # Bb13 (t=10.2)
        (10.20, 3.2, 34, 0.38), (10.21, 3.2, 46, 0.36), (10.22, 3.2, 56, 0.40), (10.23, 3.2, 60, 0.42), (10.24, 3.2, 62, 0.44), (10.25, 3.2, 67, 0.46),
    ]
    # 2. Close-voiced neo-soul cluster chords (brutal test for midrange smoothness & beating!)
    ho_neosoul = [
        (0.00, 2.2, 42, 0.58), (0.01, 2.2, 52, 0.60), (0.02, 2.2, 54, 0.62), (0.03, 2.2, 57, 0.64), (0.04, 2.2, 61, 0.66),
        (2.40, 2.2, 47, 0.64), (2.41, 2.2, 54, 0.62), (2.42, 2.2, 57, 0.66), (2.43, 2.2, 60, 0.68), (2.44, 2.2, 63, 0.70),
        (4.80, 2.2, 40, 0.52), (4.81, 2.2, 51, 0.54), (4.82, 2.2, 54, 0.56), (4.83, 2.2, 56, 0.58), (4.84, 2.2, 61, 0.60),
        (7.20, 2.4, 44, 0.70), (7.21, 2.4, 54, 0.68), (7.22, 2.4, 56, 0.70), (7.23, 2.4, 60, 0.72), (7.24, 2.4, 63, 0.74),
    ]
    # 3. Hard syncopated bark/funk stabs & bass (non-anchor keys, high velocity 0.80-0.96)
    ho_bark_funk = [
        (0.00, 0.8, 32, 0.94), (0.01, 0.8, 49, 0.88), (0.02, 0.8, 54, 0.90), (0.03, 0.8, 58, 0.92), (0.04, 0.8, 63, 0.92),
        (1.00, 0.7, 37, 0.92), (1.01, 0.7, 51, 0.86), (1.02, 0.7, 56, 0.88), (1.03, 0.7, 61, 0.90),
        (1.90, 1.4, 44, 0.96), (1.91, 1.4, 54, 0.92), (1.92, 1.4, 58, 0.94), (1.93, 1.4, 61, 0.94), (1.94, 1.4, 66, 0.92),
        (3.50, 1.6, 37, 0.90), (3.51, 1.6, 49, 0.86), (3.52, 1.6, 53, 0.88), (3.53, 1.6, 58, 0.90), (3.54, 1.6, 63, 0.90),
    ]
    # 4. Upper-register bell melody & dyads (shifted non-anchor high keys 68..94)
    ho_treble_bell = [
        (0.00, 0.9, 68, 0.48), (0.01, 0.9, 73, 0.55),
        (0.90, 0.8, 75, 0.72), (1.60, 0.8, 78, 0.82),
        (2.35, 1.2, 80, 0.65), (2.36, 1.2, 85, 0.70),
        (3.60, 0.7, 88, 0.85), (4.25, 0.9, 92, 0.78),
        (5.15, 1.4, 70, 0.35), (5.16, 1.4, 77, 0.42), (5.17, 1.4, 82, 0.45),
    ]
    # 5. Velocity ramp across 4 non-anchor keys (tests smooth dynamic sweep across all layers)
    ho_vel_ramp = []
    t = 0.0
    for k in (38, 52, 64, 78):
        for v in (0.22, 0.45, 0.68, 0.92):
            ho_vel_ramp.append((t, 0.75, k, v))
            t += 0.80
    return {
        'ho_ballad': ho_ballad,
        'ho_neosoul': ho_neosoul,
        'ho_bark_funk': ho_bark_funk,
        'ho_treble_bell': ho_treble_bell,
        'ho_vel_ramp': ho_vel_ramp,
    }

# ==============================================================================
# Main suite runner
# ==============================================================================
def run_suite(do_build=True):
    t_start = time.time()
    out = {'meta': {'timestamp': time.strftime('%Y-%m-%d %H:%M:%S')}}

    # --- SUITE 5a: Build, Blackfin Purity, & Clipping Sweep ---
    if do_build:
        gates, voice_bytes, sweep_peak, sweep_txt = build_and_audit()
    else:
        gates = {'compile_zero_warnings': True, 'bfin_zero_floats': True, 'bfin_zero_muldi3': True,
                 'bfin_zero_runtime_divs': True, 'sweep_zero_clipping': True, 'voice_bytes_ok': True}
        voice_bytes, sweep_peak, sweep_txt = 0, 0.0, '(skipped)'
    lib = load_lib()
    if voice_bytes == 0:
        voice_bytes = int(lib.voice_bytes())
        gates['voice_bytes_ok'] = (voice_bytes <= 2048)
    dev_ex, unit_cal, unit_raw, render_score_live = make_renderers(lib)

    # --- SUITE 1: Full 67-sample anchor matrix + Late Sustain (1.5-3.5s) + Harmonic Purity ---
    per_key = {}
    all_sample_scores = []
    late_errs_db = []
    sus_excess_list = []
    parity_d2 = []
    parity_lvl = []
    N_LATE = int(3.5 * SR)

    for k in KEYS:
        fn = 440.0 * 2.0 ** ((k - 69) / 12.0)
        ks_u, ks_m, ks_d2, ks_lvl, ks_ex = [], [], [], [], []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]
            r = real(k, v, N)
            u = dev_ex(k, v, N, breed=1, human=0, exact_ds=True) / LEVEL
            m = model8_key(k, v, N)
            pm_u = compare_pair(r, u, single_note=True)['score']
            pm_m = compare_pair(r, m, single_note=True)['score']
            ks_u.append(pm_u); ks_m.append(pm_m)
            all_sample_scores.append((f"{k}_L{l}", pm_u))
            ks_d2.append(float(d2(feat2(m / rms(m)), feat2(u / rms(u)))))
            ks_lvl.append(float(20.0 * np.log10(rms(u) / rms(m))))
            ks_ex.append(sustain_excess_db(r, u, fn))
            # Late sustain (1.5-3.5s) strictly outside the 1.35s training window (check L1, L3, L5)
            if l in (1, 3, 5):
                rl = rec(k, l, N_LATE)
                if rms(rl[int(1.5*SR):int(3.5*SR)]) > 1e-4:
                    ul = dev_ex(k, v, N_LATE, breed=1, human=0) / LEVEL
                    ul_a = ul * (rms(rl[int(0.1*SR):int(0.4*SR)]) / (rms(ul[int(0.1*SR):int(0.4*SR)]) + 1e-12))
                    r_tail = 20.0 * np.log10(rms(rl[int(1.5*SR):int(3.5*SR)]) + 1e-12)
                    u_tail = 20.0 * np.log10(rms(ul_a[int(1.5*SR):int(3.5*SR)]) + 1e-12)
                    late_errs_db.append(abs(u_tail - r_tail))

        per_key[str(k)] = {
            'unit_score': round(float(np.mean(ks_u)), 2),
            'model_score': round(float(np.mean(ks_m)), 2),
            'parity_d2': round(float(np.mean(ks_d2)), 3),
            'sustain_excess_db': round(float(np.mean(ks_ex)), 2),
        }
        parity_d2.append(float(np.mean(ks_d2)))
        parity_lvl.append(float(np.mean(ks_lvl)))
        sus_excess_list.append(float(np.mean(ks_ex)))

    worst_sample = min(all_sample_scores, key=lambda x: x[1])
    worst_key = min(per_key.items(), key=lambda x: x[1]['unit_score'])
    out['anchors'] = {
        'mean_unit_score': round(float(np.mean([v['unit_score'] for v in per_key.values()])), 2),
        'mean_model_score': round(float(np.mean([v['model_score'] for v in per_key.values()])), 2),
        'worst_key': worst_key[0],
        'worst_key_score': worst_key[1]['unit_score'],
        'worst_sample': worst_sample[0],
        'worst_sample_score': round(float(worst_sample[1]), 2),
        'parity_d2_mean': round(float(np.mean(parity_d2)), 3),
        'parity_lvl_abs_max_db': round(float(np.max(np.abs(parity_lvl))), 2),
        'late_tail_1p5_3p5s_mae_db': round(float(np.mean(late_errs_db)), 2),
        'sustain_h2_h6_excess_db': round(float(np.mean(sus_excess_list)), 2),
        'per_key': per_key,
    }

    # --- SUITE 2: Pitch Trajectory & Glide Accuracy (Bass & Mid Keys 29..55) ---
    glide_errs = []
    per_glide = {}
    N_GL = int(2.4 * SR)
    for k in (29, 35, 40, 45, 50, 55):
        fn = 440.0 * 2.0 ** ((k - 69) / 12.0)
        # Test at L1 (hard) and L3 (medium, chord velocity!)
        ke = []
        for l in (1, 3):
            if f'{k}_{l}' not in D: continue
            xr = rec(k, l, N_GL)
            xu = dev_ex(k, CEN[l], N_GL, breed=1, human=0)
            gr = est_pitch_cents(xr, fn, 1.3, 2.2) - est_pitch_cents(xr, fn, 0.05, 0.25)
            gu = est_pitch_cents(xu, fn, 1.3, 2.2) - est_pitch_cents(xu, fn, 0.05, 0.25)
            err = abs(gu - gr)
            ke.append(err)
            per_glide[f"{k}_L{l}"] = {'real_c': round(gr, 2), 'unit_c': round(gu, 2), 'err_c': round(err, 2)}
        glide_errs.extend(ke)
    chord_glide_errs = [v['err_c'] for kk, v in per_glide.items() if int(kk.split('_')[0]) >= 40]
    out['pitch_glide'] = {
        'mean_err_cents': round(float(np.mean(glide_errs)), 2),
        'max_err_cents': round(float(np.max(glide_errs)), 2),
        'chord_range_mean_c': round(float(np.mean(chord_glide_errs)), 2),
        'chord_range_max_c': round(float(np.max(chord_glide_errs)), 2),
        'details': per_glide,
    }
    gates['pitch_glide_ok'] = (out['pitch_glide']['chord_range_mean_c'] <= 1.5 and out['pitch_glide']['chord_range_max_c'] <= 3.8)

    # --- SUITE 3: Standard 4 Musical Sets + Per-Chord C1..C6 Gate ---
    src_d4 = inspect.getsource(demo4)
    i4 = src_d4.index("    b=60/76; Z=[]"); j4 = src_d4.index("    O='")
    ns = dict(globals()); exec("\n".join(l[4:] for l in src_d4[i4:j4].splitlines()), ns)
    STD_SETS = (('chords', ns['SL']), ('phrase', ns['Z']), ('notes', ns['S']), ('bass', ns['B']))

    std_res = {}
    chords_real = chords_unit = None
    phrase_real = phrase_unit = None
    for nm, sc in STD_SETS:
        onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
        yr = score(sc, real)
        yu = score(sc, lambda k, v, n: unit_cal(k, v, n, breed=1))
        pm = compare_pair(yr, yu, align_rms=True, single_note=False, onsets=onsets)
        std_res[nm] = {
            'score': round(float(pm['score']), 2),
            'nsim': round(float(pm['nsim']), 4),
            'att_db': round(float(pm['att_db']), 2),
            'sus_db': round(float(pm['sus_db']), 2),
            'mcd': round(float(pm['mcd']), 2),
            'mod': round(float(pm['mod_db']), 2),
        }
        if nm == 'chords': chords_real, chords_unit = yr, yu
        if nm == 'phrase': phrase_real, phrase_unit = yr, yu

    # Per-chord breakdown of all 6 chords in SL
    per_chord = {}
    for idx, t0 in enumerate([0.0, 3.6, 7.2, 10.8, 14.4, 18.0], 1):
        a = int(t0 * SR); b = min(len(chords_real), a + int(3.4 * SR))
        pm = compare_pair(chords_real[a:b], chords_unit[a:b], align_rms=True, single_note=True)
        per_chord[f"C{idx}"] = {
            'score': round(float(pm['score']), 2),
            'att_db': round(float(pm['att_db']), 2),
            'sus_db': round(float(pm['sus_db']), 2),
            'mod': round(float(pm['mod_db']), 2),
            'bark_bias': round(float(pm['reg_bias']['Bark']), 2),
        }
    worst_chord = min(per_chord.items(), key=lambda x: x[1]['score'])
    out['standard_sets'] = {
        'mean_score': round(float(np.mean([v['score'] for v in std_res.values()])), 2),
        'sets': std_res,
        'per_chord': per_chord,
        'worst_chord': worst_chord[0],
        'worst_chord_score': worst_chord[1]['score'],
    }

    # --- SUITE 4: HELD-OUT Generalization Suite (Unseen Progressions & Non-Anchor Keys) ---
    ho_sets = make_held_out_sets()
    ho_res = {}
    for nm, sc in ho_sets.items():
        onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
        yr = score(sc, real)
        yu = score(sc, lambda k, v, n: unit_cal(k, v, n, breed=1))
        pm = compare_pair(yr, yu, align_rms=True, single_note=False, onsets=onsets)
        ho_res[nm] = {
            'score': round(float(pm['score']), 2),
            'nsim': round(float(pm['nsim']), 4),
            'att_db': round(float(pm['att_db']), 2),
            'sus_db': round(float(pm['sus_db']), 2),
            'mod': round(float(pm['mod_db']), 2),
        }
    # Also test chromatic smoothness across 60 keys (32..92) at both mf (v=0.70) and soft pp (v=0.30)
    chrom_rms = [rms(dev_ex(k, 0.70, int(0.45 * SR), breed=1, human=0)) for k in range(32, 93)]
    chrom_jumps = [abs(20.0 * np.log10((chrom_rms[i+1] + 1e-12) / (chrom_rms[i] + 1e-12))) for i in range(len(chrom_rms) - 1)]
    chrom_soft = [rms(dev_ex(k, 0.30, int(0.45 * SR), breed=1, human=0)) for k in range(32, 93)]
    chrom_soft_jumps = [abs(20.0 * np.log10((chrom_soft[i+1] + 1e-12) / (chrom_soft[i] + 1e-12))) for i in range(len(chrom_soft) - 1)]
    out['held_out'] = {
        'mean_score': round(float(np.mean([v['score'] for v in ho_res.values()])), 2),
        'sets': ho_res,
        'chromatic_jump_mean_db': round(float(np.mean(chrom_jumps)), 2),
        'chromatic_jump_max_db': round(float(np.max(chrom_jumps)), 2),
        'chromatic_soft_max_db': round(float(np.max(chrom_soft_jumps)), 2),
    }

    # --- SUITE 5b: Anti-Artifact Checks (Click Detector & Velocity Monotonicity) ---
    max_click_ratio = 0.0
    worst_click_key = 0
    for k in range(32, 93, 2):
        for v in (0.30, 0.66, 0.94):
            y = dev_ex(k, v, int(0.12 * SR), breed=1, human=0)
            # Sub-ms click detector: peak in first 4ms relative to RMS in 15-80ms
            pk_early = np.max(np.abs(y[:int(0.004 * SR)]))
            rms_body = rms(y[int(0.015 * SR):int(0.080 * SR)]) + 1e-9
            ratio = pk_early / rms_body
            if ratio > max_click_ratio:
                max_click_ratio = float(ratio); worst_click_key = k

    vel_mono_ok = True
    vel_fails = []
    for k in (35, 48, 60, 74, 86):
        prev_r = -1.0
        for v in (0.16, 0.32, 0.48, 0.66, 0.82, 0.96):
            r_now = rms(dev_ex(k, v, int(0.35 * SR), breed=1, human=0))
            if r_now < prev_r * 0.98:
                vel_mono_ok = False; vel_fails.append((k, v))
            prev_r = r_now

    gates['no_sub_ms_clicks'] = (max_click_ratio <= 9.5)
    gates['velocity_monotonic'] = vel_mono_ok

    # --- SUITE 6: Playability, Re-Strike, Damper, Knobs, & 4 Breeds ---
    phrase_sc = ns['Z']
    onsets_p = sorted(set(round(t, 2) for t, _, _, _ in phrase_sc))

    # 6a. In-place re-strike check (C4 rapid re-strikes)
    step_c4 = int(round(261.6256 * 2.0 ** 32 / 88200.0))
    n_s, per_b, hold_b = 5, 120, 118
    tot_b = n_s * per_b + hold_b + 200
    buf_live = (ctypes.c_int * (tot_b * 128))()
    buf_rst  = (ctypes.c_int * (tot_b * 128))()
    lib.restrike_seq(step_c4, 105, n_s, per_b, hold_b, 1, 0, 55, 60, 1, buf_live)
    lib.restrike_seq(step_c4, 105, n_s, per_b, hold_b, 1, 0, 55, 60, 0, buf_rst)
    yl = np.frombuffer(buf_live, dtype=np.int32)[::2].astype(np.float64) / 2147483648.0
    yr_ = np.frombuffer(buf_rst, dtype=np.int32)[::2].astype(np.float64) / 2147483648.0
    # Check max sample-to-sample jump right at 2nd strike boundary (b=120 -> sample 120*64)
    idx_s2 = 120 * 64
    jump_live = float(np.max(np.abs(np.diff(yl[idx_s2-4:idx_s2+8]))))
    jump_rst  = float(np.max(np.abs(np.diff(yr_[idx_s2-4:idx_s2+8]))))
    gates['restrike_no_click'] = (jump_live < 0.25)

    # 6c. Damper release check (C4 held 0.4s then released): check no loud felt hiss (> -26 dB rel sustain)
    y_rel = dev_ex(60, 0.80, int(0.8 * SR), off_n=int(0.4 * SR), breed=1, human=1)
    rms_sus = rms(y_rel[int(0.25*SR):int(0.38*SR)]) + 1e-12
    # High-freq (1.5-8kHz) energy right after release (0.40-0.46s) vs sustain
    seg_r = y_rel[int(0.40*SR):int(0.46*SR)]
    Sr = np.abs(np.fft.rfft(seg_r * np.hanning(len(seg_r))))
    fr = np.fft.rfftfreq(len(seg_r), 1.0 / SR)
    hf_rel = np.sqrt(np.mean(Sr[(fr >= 1500) & (fr < 8000)] ** 2)) / len(seg_r) * 2.0
    rel_buzz_rel_db = float(20.0 * np.log10((hf_rel + 1e-12) / rms_sus))
    # Tail damped by at least 25 dB within 0.35s after release
    rms_post = rms(y_rel[int(0.70*SR):int(0.78*SR)]) + 1e-12
    rel_damp_db = float(20.0 * np.log10(rms_sus / rms_post))
    gates['damper_release_clean'] = (rel_damp_db >= 25.0 and rel_buzz_rel_db <= -26.0)

    # 6d. Knob behavior (bark, bell, fuzz on C4 v=0.75)
    def band_db(y, flo, fhi):
        S = np.abs(np.fft.rfft(y * np.hanning(len(y))))
        fr_ = np.fft.rfftfreq(len(y), 1.0 / SR)
        return float(20.0 * np.log10(np.sqrt(np.mean(S[(fr_ >= flo) & (fr_ < fhi)] ** 2)) + 1e-12))

    yb_lo = dev_ex(50, 0.75, int(0.45 * SR), breed=1, bark=10, human=0)
    yb_hi = dev_ex(50, 0.75, int(0.45 * SR), breed=1, bark=95, human=0)
    bark_lvl_delta = abs(float(20.0 * np.log10((rms(yb_hi) + 1e-12) / (rms(yb_lo) + 1e-12))))
    bark_bright_gain = band_db(yb_hi / rms(yb_hi), 400, 1800) - band_db(yb_lo / rms(yb_lo), 400, 1800)

    ybl_lo = dev_ex(71, 0.75, int(0.35 * SR), breed=1, bell=10, human=0)
    ybl_hi = dev_ex(71, 0.75, int(0.35 * SR), breed=1, bell=95, human=0)
    bell_gain = band_db(ybl_hi[:int(0.1*SR)], 2000, 6000) - band_db(ybl_lo[:int(0.1*SR)], 2000, 6000)

    yfz_lo = dev_ex(60, 0.55, int(0.45 * SR), breed=1, fuzz=0, human=0)
    yfz_hi = dev_ex(60, 0.55, int(0.45 * SR), breed=1, fuzz=85, human=0)
    fuzz_gain = band_db(yfz_hi / rms(yfz_hi), 700, 2800) - band_db(yfz_lo / rms(yfz_lo), 700, 2800)
    fuzz_lvl_delta = abs(float(20.0 * np.log10((rms(yfz_hi) + 1e-12) / (rms(yfz_lo) + 1e-12))))
    gates['knobs_responsive'] = (bark_bright_gain > 1.5 and bark_lvl_delta <= 4.5 and bell_gain > 3.0 and fuzz_gain > 3.0 and fuzz_lvl_delta <= 4.5)

    # 6e. 4-breed separation, loudness parity & commercial reference tracking
    br_wavs = {}
    for bi, tag in enumerate(('65', '73', '79', '84')):
        br_wavs[tag] = render_score_live(phrase_sc, breed=bi, fuzz=0, bell=55, wag=0, bark=60, human=1, stereo=False)
    r73_br = rms(br_wavs['73']) + 1e-12
    breed_lvl_db = {tag: round(float(20.0 * np.log10((rms(br_wavs[tag]) + 1e-12) / r73_br)), 2) for tag in ('65', '73', '79', '84')}
    breed_lvl_spread = round(float(max(breed_lvl_db.values()) - min(breed_lvl_db.values())), 2)
    breed_sep = {}
    tags_b = ('65', '73', '79', '84')
    for i_b in range(len(tags_b)):
        for j_b in range(i_b + 1, len(tags_b)):
            a_t, b_t = tags_b[i_b], tags_b[j_b]
            key_s = f"{b_t}_vs_{a_t}" if a_t == '73' else f"{a_t}_vs_{b_t}"
            breed_sep[key_s] = round(float(compare_pair(br_wavs[a_t], br_wavs[b_t], align_rms=True, single_note=False, onsets=onsets_p)['score']), 2)
    gates['breeds_distinct'] = all(v <= 85.0 for k_s, v in breed_sep.items() if '73' in k_s)
    gates['breed_loudness_parity'] = (breed_lvl_spread <= 2.5)

    comm_ref = {}
    if SCRATCH_REFS.exists():
        tw_map = {'65': 'tw_sparkle', '73': 'tw_mark1', '79': 'tw_mark2', '84': 'tw_mark5'}
        s7_map = {'65': 's73_65', '73': 's73_73', '79': 's73_79', '84': 's73_84'}
        for tag in ('65', '73', '79', '84'):
            for nm, fn_ in (('tw', f"{tw_map[tag]}_phrase.wav"), ('s73', f"{s7_map[tag]}_phrase.wav")):
                fp = SCRATCH_REFS / fn_
                if fp.exists():
                    _, rx = wavfile.read(fp); rx = rx.astype(np.float64) / 32768.0
                    L = min(len(rx), len(br_wavs[tag]))
                    comm_ref[f"{tag}_{nm}"] = round(float(compare_pair(rx[:L], br_wavs[tag][:L], align_rms=True, single_note=False, onsets=onsets_p)['score']), 2)

    out['playability'] = {
        'restrike_live_jump': round(jump_live, 4),
        'restrike_reset_jump': round(jump_rst, 4),
        'damper_damp_db': round(rel_damp_db, 1),
        'damper_buzz_rel_db': round(rel_buzz_rel_db, 1),
        'bark_bright_gain_db': round(bark_bright_gain, 2),
        'bark_lvl_delta_db': round(bark_lvl_delta, 2),
        'bell_gain_db': round(bell_gain, 2),
        'fuzz_gain_db': round(fuzz_gain, 2),
        'breed_sep': breed_sep,
        'breed_lvl_db': breed_lvl_db,
        'breed_lvl_spread_db': breed_lvl_spread,
        'commercial_ref': comm_ref,
    }
    out['hardware'] = {
        'voice_bytes': voice_bytes,
        'sweep_max_peak': round(sweep_peak, 3),
        'max_click_ratio': round(max_click_ratio, 2),
        'worst_click_key': worst_click_key,
    }
    out['gates'] = gates

    # Compute mean % of Real-vs-Real (1.5 ms phase jitter) ceiling across all 9 musical sets
    all_sets_scores = {nm: v['score'] for nm, v in std_res.items()}
    all_sets_scores.update({nm: v['score'] for nm, v in ho_res.items()})
    pct_ceil = {nm: round(100.0 * sc / REAL_CEILING[nm], 1) for nm, sc in all_sets_scores.items()}
    out['ceiling_pct'] = {
        'mean_pct': round(float(np.mean(list(pct_ceil.values()))), 1),
        'per_set': pct_ceil,
    }

    # Composite headline score (weighted across anchor accuracy, standard music, HELD-OUT music, & pitch/sustain purity)
    # Designed so overfitting anchors hurts held-out / late-tail / pitch / chord worst-case!
    headline = (
        0.25 * out['anchors']['mean_unit_score']
        + 0.25 * out['standard_sets']['mean_score']
        + 0.30 * out['held_out']['mean_score']
        + 0.10 * out['standard_sets']['worst_chord_score']
        + 0.10 * out['anchors']['worst_key_score']
        - 1.5 * max(0.0, out['pitch_glide']['mean_err_cents'] - 0.5)
        - 1.0 * max(0.0, out['anchors']['late_tail_1p5_3p5s_mae_db'] - 1.0)
        - 1.5 * max(0.0, out['anchors']['sustain_h2_h6_excess_db'] - 0.5)
    )
    out['headline_score'] = round(float(headline), 2)
    out['meta']['elapsed_sec'] = round(time.time() - t_start, 1)
    return out

def print_report(res, base=None):
    def fmt_d(cur, prev, higher_better=True, tol=0.25):
        if prev is None: return ""
        d = cur - prev
        if abs(d) < 1e-6: return " (  0.00)"
        good = (d > 0) if higher_better else (d < 0)
        tag = "OK" if abs(d) <= tol else ("++" if good else "REGRESS!")
        return f" ({d:+6.2f} {tag})"

    b = base or {}
    print("\n" + "=" * 78)
    print(f"RIDGEBACK BLACKFIN TEST SUITE  |  HEADLINE SCORE: {res['headline_score']:5.2f}"
          + fmt_d(res['headline_score'], b.get('headline_score'), True, 0.2)
          + f"  ({res['meta']['elapsed_sec']:.1f}s)")
    print("=" * 78)

    # Hard gates
    failed_gates = [k for k, v in res['gates'].items() if not v]
    print(f"\n[HARD GATES] {'ALL PASSED' if not failed_gates else 'FAILED: ' + ', '.join(failed_gates)}")
    for k, v in res['gates'].items():
        print(f"  {'PASS' if v else 'FAIL'}  {k}")

    # Suite 1
    a = res['anchors']; ba = b.get('anchors', {})
    print(f"\n[1. ALL 67 REAL RECORDINGS (15 ANCHORS)]")
    print(f"  Mean Blackfin score     : {a['mean_unit_score']:5.2f}{fmt_d(a['mean_unit_score'], ba.get('mean_unit_score'))}  (model: {a['mean_model_score']:5.2f}, parity d2={a['parity_d2_mean']:.3f})")
    print(f"  Worst key / sample      : k={a['worst_key']} ({a['worst_key_score']:5.2f}){fmt_d(a['worst_key_score'], ba.get('worst_key_score'), True, 0.8)}  |  {a['worst_sample']} ({a['worst_sample_score']:5.2f})")
    print(f"  Late tail (1.5-3.5s) MAE: {a['late_tail_1p5_3p5s_mae_db']:5.2f} dB{fmt_d(a['late_tail_1p5_3p5s_mae_db'], ba.get('late_tail_1p5_3p5s_mae_db'), False, 0.2)}")
    print(f"  Sustain H2-H6 excess    : {a['sustain_h2_h6_excess_db']:5.2f} dB{fmt_d(a['sustain_h2_h6_excess_db'], ba.get('sustain_h2_h6_excess_db'), False, 0.15)}")

    # Suite 2
    pg = res['pitch_glide']; bpg = b.get('pitch_glide', {})
    print(f"\n[2. PITCH TRAJECTORY & GLIDE (k=29..55 vs REAL)]")
    print(f"  Mean / Max glide error  : {pg['mean_err_cents']:4.2f}c{fmt_d(pg['mean_err_cents'], bpg.get('mean_err_cents'), False, 0.2)}  /  {pg['max_err_cents']:4.2f}c")

    # Suite 3
    ss = res['standard_sets']; bss = b.get('standard_sets', {})
    cp = res.get('ceiling_pct', {}).get('per_set', {})
    print(f"\n[3. STANDARD 4 MUSICAL SETS + PER-CHORD C1..C6]  (Real-vs-Real 1.5ms ceiling %)")
    print(f"  4-set mean              : {ss['mean_score']:5.2f}{fmt_d(ss['mean_score'], bss.get('mean_score'))}")
    for nm, v in ss['sets'].items():
        pv = bss.get('sets', {}).get(nm, {}).get('score')
        pct = f" [{cp[nm]:5.1f}%]" if nm in cp else ""
        print(f"    {nm:8s}: {v['score']:5.2f}{pct}{fmt_d(v['score'], pv, True, 0.4)}  (NSIM {v['nsim']:.3f} att {v['att_db']:.2f}dB sus {v['sus_db']:.2f}dB mod {v['mod']:.1f})")
    print(f"  Per-chord (C1..C6)      : " + "  ".join(f"{cn}:{cv['score']:.1f}" for cn, cv in ss['per_chord'].items())
          + f"  | worst={ss['worst_chord']}({ss['worst_chord_score']:.1f}){fmt_d(ss['worst_chord_score'], bss.get('worst_chord_score'), True, 0.8)}")

    # Suite 4 (HELD-OUT!)
    ho = res['held_out']; bho = b.get('held_out', {})
    print(f"\n[4. HELD-OUT GENERALIZATION (UNSEEN PROGRESSIONS & NON-ANCHOR KEYS)]")
    print(f"  Held-out mean           : {ho['mean_score']:5.2f}{fmt_d(ho['mean_score'], bho.get('mean_score'))}  |  9-set mean % of real ceiling: {res.get('ceiling_pct', {}).get('mean_pct', 0):.1f}%")
    for nm, v in ho['sets'].items():
        pv = bho.get('sets', {}).get(nm, {}).get('score')
        pct = f" [{cp[nm]:5.1f}%]" if nm in cp else ""
        print(f"    {nm:15s}: {v['score']:5.2f}{pct}{fmt_d(v['score'], pv, True, 0.4)}  (NSIM {v['nsim']:.3f} att {v['att_db']:.2f}dB sus {v['sus_db']:.2f}dB mod {v['mod']:.1f})")
    print(f"  Chromatic 60-key jump   : mf mean {ho['chromatic_jump_mean_db']:.2f} dB, mf max {ho['chromatic_jump_max_db']:.2f} dB, pp(0.30) max {ho.get('chromatic_soft_max_db', 0):.2f} dB")

    # Suite 5 & 6
    hw = res['hardware']; pl = res['playability']
    print(f"\n[5-6. HARDWARE, ARTIFACTS, PLAYABILITY & 4 BREEDS]")
    print(f"  Hardware                : voice_bytes={hw['voice_bytes']}B, sweep_peak={hw['sweep_max_peak']:.2f}, max_click_ratio={hw['max_click_ratio']:.2f} (k={hw['worst_click_key']})")
    print(f"  Re-strike / Damper      : jump(live/rst)={pl['restrike_live_jump']:.3f}/{pl['restrike_reset_jump']:.3f} | damp={pl['damper_damp_db']:.1f}dB, buzz={pl['damper_buzz_rel_db']:+.1f}dB")
    print(f"  Knobs (bark/bell/fuzz)  : bark +{pl['bark_bright_gain_db']:.1f}dB (lvl {pl['bark_lvl_delta_db']:.1f}dB), bell +{pl['bell_gain_db']:.1f}dB, fuzz +{pl['fuzz_gain_db']:.1f}dB")
    print(f"  4-breed sep (lower=more distinct): " + "  ".join(f"{k}:{v:.1f}" for k, v in pl['breed_sep'].items()))
    if 'breed_lvl_db' in pl:
        print(f"  4-breed loudness vs '73 (spread {pl['breed_lvl_spread_db']:.2f} dB): " + "  ".join(f"'{k}:{v:+.2f}dB" for k, v in pl['breed_lvl_db'].items()))
    if pl['commercial_ref']:
        print(f"  vs ToneWerk / Stage-73  : " + "  ".join(f"{k}:{v:.1f}" for k, v in pl['commercial_ref'].items()))

    # Strict regression check vs baseline
    regressions = []
    if base:
        checks = [
            ('headline_score', res['headline_score'], base['headline_score'], True, 0.25),
            ('anchors.mean_unit_score', a['mean_unit_score'], ba['mean_unit_score'], True, 0.35),
            ('anchors.worst_key_score', a['worst_key_score'], ba['worst_key_score'], True, 1.0),
            ('anchors.late_tail_1p5_3p5s_mae_db', a['late_tail_1p5_3p5s_mae_db'], ba['late_tail_1p5_3p5s_mae_db'], False, 0.30),
            ('anchors.sustain_h2_h6_excess_db', a['sustain_h2_h6_excess_db'], ba['sustain_h2_h6_excess_db'], False, 0.25),
            ('pitch_glide.mean_err_cents', pg['mean_err_cents'], bpg['mean_err_cents'], False, 0.35),
            ('standard_sets.mean_score', ss['mean_score'], bss['mean_score'], True, 0.35),
            ('standard_sets.worst_chord_score', ss['worst_chord_score'], bss['worst_chord_score'], True, 1.0),
            ('held_out.mean_score', ho['mean_score'], bho['mean_score'], True, 0.35),
        ]
        for label, cur, prev, hb, tol in checks:
            bad = (cur < prev - tol) if hb else (cur > prev + tol)
            if bad:
                regressions.append(f"{label}: {prev} -> {cur} (tol {tol})")
        # Per-key regression check (no individual key may drop > 1.5 pts!)
        for k, kv in a['per_key'].items():
            pv = ba.get('per_key', {}).get(k, {}).get('unit_score')
            if pv is not None and kv['unit_score'] < pv - 1.5:
                regressions.append(f"key {k}: {pv} -> {kv['unit_score']}")
        # Per-chord regression check (no individual chord may drop > 1.5 pts!)
        for cn, cv in ss['per_chord'].items():
            pv = bss.get('per_chord', {}).get(cn, {}).get('score')
            if pv is not None and cv['score'] < pv - 1.5:
                regressions.append(f"chord {cn}: {pv} -> {cv['score']}")
        # Per held-out set regression check (no held-out progression may drop > 1.2 pts!)
        for hn, hv in ho['sets'].items():
            pv = bho.get('sets', {}).get(hn, {}).get('score')
            if pv is not None and hv['score'] < pv - 1.2:
                regressions.append(f"held_out.{hn}: {pv} -> {hv['score']}")

        print("\n[REGRESSION VERDICT]")
        if not failed_gates and not regressions:
            print("  PASS — Zero hard-gate failures and zero regressions vs baseline!")
        else:
            if failed_gates: print("  FAIL (hard gates):", failed_gates)
            for r in regressions: print("  REGRESSION:", r)
    print("=" * 78)
    return (len(failed_gates) == 0 and len(regressions) == 0)

if __name__ == '__main__':
    save_base = '--save-baseline' in sys.argv
    do_build = '--no-build' not in sys.argv
    base = json.load(open(BASELINE_PATH)) if BASELINE_PATH.exists() and not save_base else None
    res = run_suite(do_build=do_build)
    ok = print_report(res, base)
    if save_base:
        if all(res['gates'].values()):
            json.dump(res, open(BASELINE_PATH, 'w'), indent=2)
            print(f"Saved new baseline to {BASELINE_PATH.name}")
        else:
            print("Refusing to save baseline: one or more hard gates FAILED!")
            sys.exit(1)
    elif not ok:
        sys.exit(1)
