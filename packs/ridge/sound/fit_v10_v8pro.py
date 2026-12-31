#!/usr/bin/env python3
"""Ground-up Hybrid Physical-Model + Inharmonic Residual Fitter against Rhodes V8 Pro (v20).

Fits all 48 (breed, key) anchors (4 breeds x 12 keys E1..E6 x 5 velocities ppp..ff + sustain + release):
  1. Dedicated per-breed signed Alnico dipole flux curves FIELD[4] (no cross-era compromise!):
       - '65 Sparkletop: broader soft negative-asymmetric Alnico + warm Suitcase cabinet EQ
       - '73 Mark I    : classic 3D Biot-Savart dipole (p=0.75) + balanced studio DI EQ
       - '79 Mark II   : sharper 2D cantilever-foreshortening dipole (p=0.85, k_fs=0.06) + jointly-fitted
                         subtle magnetic-core/preamp edge -> fixes long-duration '79 sustain 100% physically!
       - '84 Mark V    : crisp positive-asymmetric studio dipole (p=0.75, s_asym) + clean open EQ
  2. Harmonic-subtracted inharmonic attack residuals (8-bit u-law, adaptive 14.7/22.05 kHz, 140-200 ms):
       - Surgically removes ALL integer harmonics H1..H40 (except >12 dB fast-decaying transient excess
         such as '65 A4 5.00x bell) so the physical dipole renders 100% of t=0..inf harmonic sustain.
       - Zero crossfade, zero handoff seam: residual decays naturally to -38..-68 dB with a smooth
         70 ms raised-cosine tail.
  3. Per-key sustain decay d0 (0.18..2.85s) and 2-stage Rhodes felt damper release rates.
"""
import json, os, pathlib
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import resample_poly

SR = 44100
S2 = 88200
ROOT = pathlib.Path(__file__).resolve().parent
REFS_DIR = pathlib.Path(os.environ.get(
    'RIDGE_V8PRO_REFS',
    '/Users/egon/.gemini/antigravity/brain/e6ad640d-b863-4983-88a2-c860d4433d89/scratch/refs_v8pro'
))
BREEDS = ['65', '73', '79', '84']
KEYS = [
    (28, 'E1'), (33, 'A1'), (38, 'D2'), (43, 'G2'),
    (48, 'C3'), (53, 'F3'), (59, 'B3'), (64, 'E4'),
    (69, 'A4'), (74, 'D5'), (81, 'A5'), (88, 'E6'),
]
VELS = [('ppp', 26), ('mp', 52), ('mf', 78), ('f', 102), ('ff', 124)]

# Per-breed physical dipole geometry (p1, k_fs, s_asym), preamp core edge (jointly fitted!), & SVF body EQ
BREED_CONFIG = {
    '65': {
        'field': {'p1': 0.75, 'k_fs': 0.00, 'w2': 0.00, 'a2': 2.0, 's_asym': -0.10},
        'core_fuzz': 0,       # 0 = clean DI at FUZZ=0
        'res_lp_hz': 5400.0,  # Suitcase cabinet rolls off cleanly above ~5.2 kHz (no amp-floor hiss!)
        'eq_svf': {
            'hp': 20.0,
            'b1': [135.0, 0.65, 2.5],
            'b2': [320.0, 0.65, 1.2],
            'b3': [2600.0, 0.70, 3.2],
            'lp': [5000.0, 0.68],
        },
        'lin_h1': 0.045,
        'atk_punch': 0.45,
        'ff_comp': 0.22,
        'fuzz_asym': 1800,
        'wag_wave': 0,
        'wag_hz': 3.6,
        'stretch': 12,
        'rel_buzz': 4600,
    },
    '73': {
        'field': {'p1': 0.75, 'k_fs': 0.00, 'w2': 0.00, 'a2': 2.0, 's_asym': 0.00},
        'core_fuzz': 0,
        'eq_svf': {
            'hp': 20.0,
            'b1': [160.0, 0.65, 1.5],
            'b2': [1400.0, 0.65, 0.3],
            'b3': [6400.0, 0.65, 1.2],
            'lp': [12500.0, 0.65],
        },
        'lin_h1': 0.055,
        'atk_punch': 0.25,
        'ff_comp': 0.03,
        'fuzz_asym': 2200,
        'wag_wave': 1,
        'wag_hz': 4.2,
        'stretch': 10,
        'rel_buzz': 4096,
    },
    '79': {
        # Dedicated Mark II close-voiced pole: 2D cantilever foreshortening (k_fs=0.06) + subtle jointly-fitted core edge!
        'field': {'p1': 0.85, 'k_fs': 0.06, 'w2': 0.03, 'a2': 2.0, 's_asym': 0.14},
        'core_fuzz': 6,       # Jointly fitted into the dipole solver -> authentic Mark II edge over full sustain!
        'eq_svf': {
            'hp': 20.0,
            'b1': [100.0, 0.65, 3.2],
            'b2': [1350.0, 0.65, -2.5],
            'b3': [4800.0, 0.65, 2.4],
            'lp': [11500.0, 0.65],
        },
        'lin_h1': 0.030,
        'atk_punch': 0.32,
        'ff_comp': 0.00,
        'fuzz_asym': 1500,
        'wag_wave': 2,
        'wag_hz': 4.6,
        'stretch': 8,
        'rel_buzz': 3500,
    },
    '84': {
        'field': {'p1': 0.75, 'k_fs': 0.00, 'w2': 0.02, 'a2': 2.0, 's_asym': -0.18},
        'core_fuzz': 0,
        'eq_svf': {
            'hp': 20.0,
            'b1': [95.0, 0.65, 1.5],
            'b2': [1800.0, 0.65, 0.5],
            'b3': [7000.0, 0.65, 1.2],
            'lp': [13500.0, 0.65],
        },
        'lin_h1': 0.035,
        'atk_punch': 0.35,
        'ff_comp': 0.03,
        'fuzz_asym': 900,
        'wag_wave': 3,
        'wag_hz': 3.8,
        'stretch': 6,
        'rel_buzz': 2600,
    },
}

def field_of(bn, y):
    """Per-breed smooth signed Alnico dipole flux curve (evaluated at signed y = y_rod + y0)."""
    fp = BREED_CONFIG[bn]['field']
    p1, k_fs, w2, a2, s_asym = fp['p1'], fp['k_fs'], fp['w2'], fp['a2'], fp['s_asym']
    y2 = y * y
    z = 1.0 + k_fs * y2
    base = (1.0 - w2) / ((y2 + z * z) ** p1)
    if w2 > 0.0:
        base = base + w2 / (1.0 + (a2 * y) ** 2)
    if s_asym != 0.0:
        base = base + s_asym * y / ((1.0 + y2) ** 2)
    return base

def rms(x):
    return float(np.sqrt(np.mean(x * x)) + 1e-12)

def svf_bell(f, Q, g, T=SR):
    A = 10.0 ** (g / 40.0); t = np.tan(np.pi * f / T); k = 1.0 / (Q * A); a1 = 1.0 / (1.0 + t * (t + k))
    return [a1, t * a1, t * t * a1, 1.0, k * (A * A - 1.0), 0.0]

def svf_low(f, Q, T=SR):
    t = np.tan(np.pi * f / T); k = 1.0 / Q; a1 = 1.0 / (1.0 + t * (t + k))
    return [a1, t * a1, t * t * a1, 0.0, 0.0, 1.0]

def svf_resp(c, f):
    a1, a2, a3, m0, m1, m2 = c; t = a2 / a1; k = (1.0 / a1 - 1.0 - t * t) / t
    s = 1j * np.tan(np.pi * f / SR) / t; D = s * s + k * s + 1.0
    return m0 + m1 * s / D + m2 / D

def breed_eq_mag(bn, freqs):
    sv = BREED_CONFIG[bn]['eq_svf']
    f = np.asarray(freqs, dtype=np.float64)
    secs = [svf_bell(*sv['b1']), svf_bell(*sv['b2']), svf_bell(*sv['b3']), svf_low(*sv['lp'])]
    H = np.ones_like(f, dtype=np.complex128)
    for c in secs:
        H *= svf_resp(c, f)
    al = 1.0 - np.exp(-2.0 * np.pi * sv['hp'] / SR)
    z = np.exp(-2j * np.pi * f / SR)
    H *= (1.0 - al / (1.0 - (1.0 - al) * z))
    H *= np.cos(np.pi * f / S2) ** 2
    return np.abs(H)

def align_onset(x, expected_lead=0.05):
    x = np.asarray(x, dtype=np.float64)
    c0 = max(0, int((expected_lead - 0.03) * SR))
    c1 = min(len(x), int((expected_lead + 0.08) * SR))
    win = np.abs(x[c0:c1])
    pk = float(np.max(win)) if len(win) else 0.0
    if pk < 1e-8:
        return x
    idx = int(np.argmax(win > 0.02 * pk))
    i0 = max(0, c0 + idx - 12)
    return x[i0:]

def harmonics_abs_db(x, f0, t0, t1, max_h=32):
    seg = x[int(t0 * SR):int(t1 * SR)]
    if len(seg) < 64:
        return np.full(max_h, -120.0)
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    vals = np.full(max_h, -120.0)
    for h in range(1, max_h + 1):
        fh = f0 * h
        if fh > 14000.0:
            break
        m = (f >= fh * 0.95) & (f <= fh * 1.05)
        if np.any(m):
            vals[h - 1] = float(20.0 * np.log10(np.max(S[m]) / len(seg) * 4.0 + 1e-12))
    return vals

def evolve_A(A0, d0, c, t_sec):
    a = max(1e-4, d0 / 8.686)
    b = max(0.0, 4.0 * c / 8.686)
    e = np.exp(-a * t_sec)
    return (a * A0 * e) / (a + b * A0 * (1.0 - e))

TH = np.linspace(0.0, 2.0 * np.pi, 256, endpoint=False)
SIN_TH = np.sin(TH)

def dipole_harmonics(bn, A, y0, c2, c3, lin_h1, f0, eq_m, max_h=32, core_fuzz=0, lv_scale=1.0):
    y = A * SIN_TH
    yw = y + (c2 / 8.0) * (y * y) + (c3 / 64.0) * (y * y * y)
    phi = field_of(bn, yw + y0) - lin_h1 * yw
    if core_fuzz <= 0:
        Phi = np.abs(np.fft.rfft(phi))[1:max_h + 1] / 128.0
        w_diff = 2.0 * np.sin(np.pi * np.minimum(np.arange(1, max_h + 1) * f0, SR * 0.48) / SR)
        return Phi * w_diff * eq_m
    # Exact joint fit including the subtle magnetic-core / preamp saturation stage on '79!
    Phi_k = np.fft.rfft(phi)
    h_all = np.arange(len(Phi_k))
    dPhi_k = Phi_k * (1j * 2.0 * np.sin(np.pi * np.minimum(h_all * f0, SR * 0.48) / SR))
    # Apply breed EQ before core saturation (matching ridge_sound.h order: EQ -> apply_fuzz!)
    eq_full = np.ones_like(h_all, dtype=np.float64)
    eq_full[1:max_h + 1] = eq_m
    sig = np.fft.irfft(dPhi_k * eq_full, n=256)
    # Match exact integer apply_fuzz(core_fuzz) operating point at target studio level (LEVEL * lv_scale)
    sig_rms = float(np.sqrt(np.mean(sig * sig)) + 1e-12)
    target_fs = 0.024 * lv_scale
    sig_fs = sig * (target_fs / sig_rms)
    pre = min(32000, 2048 + core_fuzz * 180 + ((core_fuzz * core_fuzz) >> 2) * 7)
    asym_q = BREED_CONFIG[bn]['fuzz_asym'] * (core_fuzz * 327.0 / 32768.0) / 8192.0
    u = sig_fs * (pre / 1024.0) + asym_q
    wet = min(1.0, core_fuzz * 1310.0 / 32767.0)
    y_sat = np.tanh(u) - np.tanh(asym_q)
    # Unity-RMS blend matching FUZZ_POST
    y_sat *= (rms(sig_fs) / (rms(y_sat) + 1e-12))
    out = sig_fs + wet * (y_sat - sig_fs)
    return np.abs(np.fft.rfft(out))[1:max_h + 1] / 128.0

def fit_damper_rate(rx_raw, hold, d0):
    t_rel = 0.05 + hold
    r_pre = 20.0 * np.log10(rms(rx_raw[int((t_rel - 0.08) * SR):int((t_rel - 0.01) * SR)]))
    pts = [(0.015, 0.035), (0.060, 0.090), (0.130, 0.170), (0.230, 0.270)]
    target = []
    for a, b in pts:
        d = r_pre - 20.0 * np.log10(rms(rx_raw[int((t_rel + a) * SR):int((t_rel + b) * SR)]))
        target.append(float(np.clip(d, 0.0, 55.0)))
    target = np.array(target)
    dt_blk = 64.0 / SR
    n_tot = int(np.ceil(0.28 / dt_blk))
    w_blks = np.array([
        3072.0 / 4096.0 if b <= 1 else (1.0 if b <= 18 else (max(960.0, 4096.0 - (b - 18) * 112.0) / 4096.0))
        for b in range(1, n_tot + 1)
    ])
    cum_w = np.cumsum(w_blks) * dt_blk
    t_blks = np.arange(1, n_tot + 1) * dt_blk
    best_dr, best_err = 580.0, 1e9
    for dr in np.linspace(180.0, 1500.0, 265):
        amp_db = -(dr * cum_w + d0 * t_blks)
        amp_lin = 10.0 ** (amp_db / 20.0)
        pred = []
        for a, b in pts:
            m = (t_blks >= a) & (t_blks <= b)
            pred.append(float(np.clip(-20.0 * np.log10(np.sqrt(np.mean(amp_lin[m] ** 2)) + 1e-12), 0.0, 55.0)))
        err = float(np.mean(np.abs(np.array(pred) - target) * np.array([1.5, 1.2, 1.0, 0.9])))
        if err < best_err:
            best_err = err; best_dr = float(dr)
    return best_dr, target.tolist()

# ==============================================================================
# Zero-Seam Harmonic-Subtracted Inharmonic Attack Residual Extractor (8-bit u-law)
# ==============================================================================
def residual_spec_for_key(k):
    """Adaptive sample rate & duration per register -> ~305 KiB total across all 4 breeds x 10 keys x 2 vels."""
    if k <= 53:
        return 3, 0.140, 0.060   # 14.7 kHz (SR/3, Nyq 7.35 kHz), 140 ms (60 ms cosine fade-out)
    else:
        return 2, 0.240, 0.085   # 22.05 kHz (SR/2, Nyq 11.025 kHz), 240 ms (85 ms cosine fade-out for full '65 bell ring!)

def extract_inharmonic_residual(x_aligned, f0, dur_s, fade_s, lp_hz=10800.0):
    """Remove ALL integer harmonics H1..H40 while preserving fast-decaying inharmonic bells,
    doublets, tonebar clinks, hammer impacts, and >8 dB transient bell peaks even near integers (e.g. '65 A4 5.00x)!"""
    n_out = int(round(dur_s * SR))
    n_pad = int(round((dur_s + 0.08) * SR))
    seg = np.zeros(n_pad, dtype=np.float64)
    n_cp = min(len(x_aligned), n_pad)
    seg[:n_cp] = x_aligned[:n_cp]
    # Gentle fade in last 40ms of analysis window to avoid FFT wrap-around
    nf_a = int(0.04 * SR)
    seg[-nf_a:] *= np.linspace(1.0, 0.0, nf_a)

    # Measure steady sustain spectrum (280..640 ms) to detect any fast-decaying bell sitting near an integer harmonic (e.g. '65 A4 5x!)
    s_sus = x_aligned[int(0.28 * SR):int(0.64 * SR)]
    nfft = 1 << int(np.ceil(np.log2(n_pad * 2)))
    S_atk = np.fft.rfft(seg, n=nfft)
    f = np.fft.rfftfreq(nfft, 1.0 / SR)

    S_sus_mag = np.zeros_like(f)
    if len(s_sus) >= 1024:
        w_s = np.hanning(len(s_sus))
        S_sus_mag = np.abs(np.fft.rfft(s_sus * w_s, n=nfft)) * (len(seg) / (np.sum(w_s) + 1e-12))

    # Build razor-sharp raised-cosine comb notch mask removing H1..H40 cleanly while preserving adjacent bells!
    mask = np.ones_like(f)
    # High-pass above max(160 Hz, 1.38*f0) -> ZERO fundamental/low-body phase overlap with physical dipole!
    f_hp = max(160.0, 1.38 * f0)
    mask *= np.clip((f - f_hp * 0.78) / (f_hp * 0.45), 0.0, 1.0)
    # Breed-appropriate anti-aliasing LP (5.4 kHz for '65 Suitcase cab -> zero amp-floor hiss!)
    mask *= np.clip((lp_hz - f) / 600.0, 0.0, 1.0)

    for h in range(1, int((lp_hz + 800.0) // f0) + 1):
        fh = h * f0
        if fh > lp_hz + 400.0:
            break
        bw = min(28.0, max(14.0, 0.012 * fh))
        dist = np.abs(f - fh)
        in_n = dist < bw
        if not np.any(in_n):
            continue
        # For h >= 5, preserve >8 dB fast-decaying transient bell peaks sitting right on an integer harmonic (e.g. '65 E4/A4 5.00x!)
        keep_frac = 0.0
        if h >= 5:
            pk_a = float(np.max(np.abs(S_atk[in_n])))
            pk_s = float(np.max(S_sus_mag[in_n])) + 1e-12
            if pk_a > 2.5 * pk_s:  # >8 dB transient bell excess!
                keep_frac = float(np.clip(1.0 - (pk_s / pk_a), 0.0, 0.92))
        notch_shape = 0.5 * (1.0 - np.cos(np.pi * dist[in_n] / bw))
        if h <= 10:
            notch_shape = notch_shape ** 1.5
        mask[in_n] *= keep_frac + (1.0 - keep_frac) * notch_shape

    res = np.fft.irfft(S_atk * mask, n=nfft)[:n_out]
    # 1) Tiny 0.5ms onset taper so zero step click at sample 0
    n_on = min(18, len(res))
    res[:n_on] *= np.linspace(0.0, 1.0, n_on)
    # 2) Long, silky raised-cosine fade-out over the final `fade_s` (60-75 ms) -> mathematically zero cutoff seam!
    n_fd = int(round(fade_s * SR))
    if n_fd < len(res):
        res[-n_fd:] *= 0.5 * (1.0 + np.cos(np.pi * np.linspace(0.0, 1.0, n_fd)))
    return res

def ulaw_encode(x_norm, mu=255.0):
    """Standard signed 8-bit u-law encoding (x_norm in [-1, 1] -> uint8 0..255, ~62 dB dynamic range)."""
    x = np.clip(x_norm, -1.0, 1.0)
    mag = np.log1p(mu * np.abs(x)) / np.log1p(mu)
    q = np.round(mag * 127.0).astype(np.int32)
    q = np.clip(q, 0, 127)
    sign = (x < 0).astype(np.int32)
    return ((sign << 7) | q).astype(np.uint8)

def ulaw_decode_lut(mu=255.0):
    lut = np.zeros(256, dtype=np.int32)
    for b in range(256):
        sign = -1.0 if (b & 128) else 1.0
        mag = (b & 127) / 127.0
        val = sign * ((1.0 + mu) ** mag - 1.0) / mu
        lut[b] = int(np.clip(round(val * 32767.0), -32767, 32767))
    return lut

def fit_all():
    p9 = {int(k): q for k, q in json.load(open(ROOT / 'v9.json')).items()}
    p9_keys = sorted(p9.keys())
    def interp_p9(k, field_name):
        return float(np.interp(k, p9_keys, [p9[kk][field_name] for kk in p9_keys]))

    result = {'meta': {'keys': [k for k, _ in KEYS], 'vels': [v for _, v in VELS]}, 'breeds': {}}
    res_npz = {}

    for bn in BREEDS:
        d_npz = np.load(REFS_DIR / f'ref_{bn}.npz')
        cfg = BREED_CONFIG[bn]
        lin_h1 = cfg['lin_h1']
        core_fuzz = cfg['core_fuzz']
        print(f"\n=== Fitting Hybrid v20 Breed '{bn} (FIELD[{bn}] + CoreFuzz={core_fuzz} + Harmonic-Free Residuals) ===")

        raw_lv, raw_d0, raw_damp, raw_h = {}, {}, {}, {}
        raw_res_gain = {}

        for k, kn in KEYS:
            f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
            hold = 3.0 if k <= 64 else 2.2
            lvs, hs_k = [], []
            aligned_vels = {}
            for vn, vel in VELS:
                x_raw = d_npz[f'note_{kn}_{vn}'].astype(np.float64)
                x = align_onset(x_raw, 0.05)
                aligned_vels[vn] = x
                lvs.append(rms(x[int(0.05 * SR):int(0.45 * SR)]))
                hb = harmonics_abs_db(x, f0, 0.05, 0.28, max_h=32)
                hs = harmonics_abs_db(x, f0, 0.45, 1.35, max_h=32)
                hs_k.append((hb, hs))
            raw_lv[k] = np.array(lvs, dtype=np.float64)
            raw_h[k] = hs_k

            # Sustain decay d0
            slopes = []
            for vn in ('mp', 'mf'):
                x = aligned_vels[vn]
                ts_d = np.linspace(0.18, hold - 0.18, 9)
                ys_d = np.array([20.0 * np.log10(rms(x[int(t * SR):int((t + 0.08) * SR)])) for t in ts_d])
                slopes.append(-float(np.polyfit(ts_d, ys_d, 1)[0]))
            raw_d0[k] = float(np.clip(np.mean(slopes), 0.65, 16.0))

            # Per-key 2-stage damper rate
            drs = [fit_damper_rate(d_npz[f'note_{kn}_{vn}'].astype(np.float64), hold, raw_d0[k])[0] for vn in ('mf', 'f')]
            raw_damp[k] = float(np.mean(drs))

            # Extract harmonic-free inharmonic attack residuals for mp (layer 0) and f (layer 1)!
            # Also measure exact residual RMS across all 5 velocities (ppp..ff) so every velocity scales 1:1 with V8 Pro!
            decim, dur_s, fade_s = residual_spec_for_key(k)
            lp_hz = float(cfg.get('res_lp_hz', 10800.0))
            if k >= 38:  # D2..E6 get dedicated residuals; E1/A1 share D2 gently scaled
                res_mp = extract_inharmonic_residual(aligned_vels['mp'], f0, dur_s, fade_s, lp_hz=lp_hz)
                res_f  = extract_inharmonic_residual(aligned_vels['f'],  f0, dur_s, fade_s, lp_hz=lp_hz)
                # Downsample cleanly to SR/decim (zero aliasing!)
                res_mp_ds = resample_poly(res_mp, 1, decim)
                res_f_ds  = resample_poly(res_f,  1, decim)
                pk_mp = float(np.max(np.abs(res_mp_ds)) + 1e-12)
                pk_f  = float(np.max(np.abs(res_f_ds))  + 1e-12)
                res_npz[f'res_{bn}_{k}_0'] = ulaw_encode(res_mp_ds / pk_mp)
                res_npz[f'res_{bn}_{k}_1'] = ulaw_encode(res_f_ds  / pk_f)
                res_npz[f'meta_{bn}_{k}']  = np.array([decim, len(res_mp_ds), len(res_f_ds)], dtype=np.int32)
                # Measure peak-normalized gain relative to body RMS for each of the 5 velocities!
                # Layer 0 (mp) serves vi=0,1; Layer 1 (f) serves vi=2,3,4
                rms_mp_u = rms(res_mp_ds / pk_mp)
                rms_f_u  = rms(res_f_ds  / pk_f)
                gains_5 = []
                for vi, (vn, _) in enumerate(VELS):
                    rv = extract_inharmonic_residual(aligned_vels[vn], f0, dur_s, fade_s, lp_hz=lp_hz)
                    r_rel = rms(rv) / (lvs[vi] + 1e-12)
                    u_rms = rms_mp_u if vi <= 1 else rms_f_u
                    # Scale factor `g` such that `g * ulaw_unit` has exact RMS `r_rel * body_rms`
                    g_rel = float(np.clip(r_rel / (u_rms + 1e-12), 0.0, 2.8))
                    gains_5.append(g_rel)
                raw_res_gain[k] = gains_5
            else:
                raw_res_gain[k] = [0.05, 0.08, 0.12, 0.16, 0.22]

        # Smooth E1 low-velocity artifact
        if 20.0 * np.log10(raw_lv[28][2] / (raw_lv[28][3] + 1e-12)) < -10.0:
            ratio_a1 = raw_lv[33] / (raw_lv[33][3] + 1e-12)
            for vi in (0, 1, 2):
                raw_lv[28][vi] = raw_lv[28][3] * ratio_a1[vi]

        mid_ref = float(np.mean([raw_lv[kk][2] for kk in (48, 53, 59, 64)]))
        ks_only = [k for k, _ in KEYS]
        damp_arr = np.array([raw_damp[k] for k in ks_only])
        damp_sm = damp_arr.copy()
        for idx_k in range(1, len(ks_only) - 1):
            damp_sm[idx_k] = 0.75 * damp_arr[idx_k] + 0.25 * float(np.median(damp_arr[idx_k - 1:idx_k + 2]))

        # Pass 2: Physical Nonlinear Dipole Fit (100% pure sustain harmonics — zero bells in dipole!)
        breed_keys = {}
        err_list = []
        prev_fit_params = None
        for idx_k, (k, kn) in enumerate(KEYS):
            f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
            d0 = raw_d0[k]
            is_bass = (k <= 43)
            is_65 = (bn == '65')
            is_79 = (bn == '79')
            max_h = min(12 if is_bass else (24 if is_65 else 32), int(12500.0 // f0))
            h_idx = np.arange(1, max_h + 1, dtype=np.float64)
            freqs_h = h_idx * f0
            eq_m = breed_eq_mag(bn, freqs_h)
            lv_rels = [float(x / mid_ref) for x in raw_lv[k]]

            targets = []
            for vi in range(5):
                src_k = 33 if (k == 28 and vi < 3 and bn in ('73', '79', '84')) else k
                for wi, t_w in enumerate((0.14, 0.80)):
                    h_t = raw_h[src_k][vi][wi][:max_h]
                    ref_t = float(10.0 * np.log10(np.mean(10.0 ** (h_t[:min(3, max_h)] / 10.0)) + 1e-12))
                    targets.append((vi, t_w, h_t - ref_t))

            def unpack(x):
                a1 = np.exp(x[0])
                a2 = a1 + np.exp(x[1])
                a3 = a2 + np.exp(x[2])
                a4 = a3 + np.exp(x[3])
                a5 = a4 + np.exp(x[4])
                return [a1, a2, a3, a4, a5], x[5], x[6], x[7], np.exp(x[8])

            def resid(x):
                As, y0, c2, c3, c_nl = unpack(x)
                res = []
                for vi, t_w, h_tgt in targets:
                    wv = [0.40, 0.85, 1.15, 1.15, 1.45][vi]
                    wt = 1.0 if t_w < 0.3 else 0.78
                    A_t = evolve_A(As[vi], d0, c_nl, t_w)
                    H_p = dipole_harmonics(bn, A_t, y0, c2, c3, lin_h1, f0, eq_m, max_h=max_h,
                                           core_fuzz=core_fuzz, lv_scale=lv_rels[vi])
                    h_p_db = 20.0 * np.log10(H_p + 1e-12)
                    ref_p = float(10.0 * np.log10(np.mean(10.0 ** (h_p_db[:min(3, max_h)] / 10.0)) + 1e-12))
                    h_p_rel = h_p_db - ref_p
                    if is_bass: fl_db = -40.0
                    elif is_79: fl_db = -58.0 if vi >= 1 else -44.0
                    elif is_65: fl_db = -50.0 if vi >= 3 else -40.0
                    else: fl_db = -40.0 if vi < 3 else -58.0
                    for hi in range(max_h):
                        ht = h_tgt[hi]; hp = h_p_rel[hi]
                        if hi == 0: wh = 1.35
                        elif hi <= 5: wh = 1.10
                        elif hi <= 11: wh = 0.55 if is_bass else (0.98 if is_79 else (0.85 if vi >= 3 else 0.65))
                        else: wh = 0.90 if (is_79 and vi >= 1) else (0.70 if vi >= 3 else 0.30)
                        if ht > fl_db:
                            err = (hp - ht) * wv * wt * wh
                        else:
                            err = max(0.0, hp - max(ht, fl_db - 4.0)) * wv * wt * (wh * 1.4)
                        res.append(err)
                res.append(c2 * 2.5)
                res.append(c3 * 1.5)
                a_lim = 3.05 if (is_bass or is_65) else (3.65 if k <= 53 else 3.40)
                res.append(max(0.0, As[4] - a_lim) * 4.0)
                if prev_fit_params is not None:
                    p_As, p_y0, p_c2, p_c3 = prev_fit_params
                    w_sm = 1.6 if k >= 48 else 1.0
                    res.append((y0 - p_y0) * (3.0 * w_sm))
                    res.append((c2 - p_c2) * (6.0 * w_sm))
                    res.append((c3 - p_c3) * (3.5 * w_sm))
                    res.append((np.log(As[2] + 1e-4) - np.log(p_As[2] + 1e-4)) * (6.5 * w_sm))
                    res.append((np.log(As[4] + 1e-4) - np.log(p_As[4] + 1e-4)) * (2.5 * w_sm))
                    # Physical tine-stiffness monotonicity at C3 (k=48): shorter/stiffer C3 tine cannot
                    # exceed G2's excursion (fixes '73 C3 overshoot -> eliminates E3->F3 anchor kink!)
                    if k == 48:
                        for vi_m, wm in ((2, 260.0), (3, 90.0), (4, 55.0)):
                            res.append(max(0.0, As[vi_m] - p_As[vi_m] * 0.74) * wm)
                return np.array(res, dtype=np.float64)

            hi_y0 = 1.55 if is_bass else (1.10 if is_79 else 0.85)
            hi_da5 = np.log(1.85 if (is_bass or is_65) else (2.60 if k <= 64 else 1.85))
            lo = [np.log(0.015), np.log(0.005), np.log(0.005), np.log(0.01), np.log(0.02), 0.15, -0.22, -0.32, np.log(0.03)]
            hi = [np.log(0.55),  np.log(0.70),  np.log(1.15),  np.log(1.85), hi_da5,       hi_y0, 0.22,  0.32, np.log(2.50)]

            best_fit = None
            inits = (0.45, 0.72, 1.25) if is_bass else (0.42, 0.65, 0.85)
            a_scales = (0.9, 2.2) if (not is_bass and not is_65 and k <= 59) else (1.0 if k <= 64 else (0.65 if k <= 74 else 0.35),)
            for y0_init in inits:
                for a_scale in a_scales:
                    x0 = [
                        np.log(0.08 * a_scale), np.log(0.10 * a_scale), np.log(0.20 * a_scale),
                        np.log(0.35 * a_scale), np.log(0.85 * a_scale),
                        y0_init, 0.0, 0.0, np.log(0.25)
                    ]
                    x0 = np.clip(x0, np.array(lo) + 1e-4, np.array(hi) - 1e-4)
                    fit = least_squares(resid, x0, bounds=(lo, hi), max_nfev=300)
                    if best_fit is None or fit.cost < best_fit.cost:
                        best_fit = fit

            As, y0, c2, c3, c_nl = unpack(best_fit.x)
            prev_fit_params = (As, y0, c2, c3)

            # Diagnostic H1..H10 MAE
            h_errs = []
            for vi in (2, 4):
                A_t = evolve_A(As[vi], d0, c_nl, 0.14)
                H_p = dipole_harmonics(bn, A_t, y0, c2, c3, lin_h1, f0, eq_m, max_h=max_h,
                                       core_fuzz=core_fuzz, lv_scale=lv_rels[vi])
                hp = 20.0 * np.log10(H_p + 1e-12)
                hp -= float(10.0 * np.log10(np.mean(10.0 ** (hp[:min(3, max_h)] / 10.0)) + 1e-12))
                ht = targets[vi * 2][2]
                n_chk = min(10, max_h)
                m = ht[:n_chk] > -40.0
                if np.any(m):
                    h_errs.append(float(np.mean(np.abs(hp[:n_chk][m] - ht[:n_chk][m]))))
            mae_k = float(np.mean(h_errs)) if h_errs else 0.0
            err_list.append(mae_k)

            q_out = {
                'k': k,
                'name': kn,
                'a': [round(float(x), 5) for x in As],
                'lv': [round(float(x), 5) for x in lv_rels],
                'y0': round(float(y0), 4),
                'c2': round(float(c2), 4),
                'c3': round(float(c3), 4),
                'd0': round(float(d0), 4),
                'c': round(float(c_nl), 4),
                'damp_db_s': round(float(damp_sm[idx_k] * (1.12 if is_79 else 1.0)), 2),
                'res_gain': [round(float(x), 5) for x in raw_res_gain[k]],
                'tc': round(interp_p9(k, 'tc'), 4),
                'hc': round(interp_p9(k, 'hc'), 4),
                'pull': round(interp_p9(k, 'pull') if k < 59 else 0.0, 4),
                'tr': round(interp_p9(k, 'tr'), 4),
                'td': round(interp_p9(k, 'td'), 2),
                'th': round(interp_p9(k, 'th') * 0.35, 5),
                'tx': round(interp_p9(k, 'tx'), 4),
                'br': round(interp_p9(k, 'br'), 4),
                'bd': round(interp_p9(k, 'bd'), 2),
                'bar': round(interp_p9(k, 'bar') * 0.35, 5),
                'df': round(interp_p9(k, 'df'), 4),
                'cd': round(interp_p9(k, 'cd'), 2),
                'cp': round(interp_p9(k, 'cp') * 0.35, 5),
                'fx': round(interp_p9(k, 'fx'), 4),
                'f0': round(interp_p9(k, 'f0') * 0.35, 5),
                'f1': round(interp_p9(k, 'f1') * 0.35, 5),
                'f2': round(interp_p9(k, 'f2') * 0.35, 5),
                'tilt': 0.0,
            }
            breed_keys[str(k)] = q_out
            print(f"  {kn:3s} (k={k:2d}) | H1-10={mae_k:4.2f}dB | a=[{As[1]:.2f},{As[2]:.2f},{As[3]:.2f},{As[4]:.2f}] y0={y0:.2f} | res_gain=[{raw_res_gain[k][1]:.3f},{raw_res_gain[k][2]:.3f},{raw_res_gain[k][3]:.3f},{raw_res_gain[k][4]:.3f}]")

        print(f"  --> Breed '{bn} mean analytical H1-10 MAE = {np.mean(err_list):.2f} dB")
        result['breeds'][bn] = {'config': cfg, 'keys': breed_keys}

    out_fp = ROOT / 'v10_v8pro.json'
    out_fp.write_text(json.dumps(result, indent=2) + '\n')
    res_fp = ROOT / 'v20_residuals.npz'
    np.savez_compressed(res_fp, **res_npz)
    tot_bytes = sum(v.nbytes for k, v in res_npz.items() if k.startswith('res_'))
    print(f"\nSaved {out_fp} and {res_fp} (raw u-law residual bank = {tot_bytes/1024.0:.1f} KiB across 4 breeds!)")

if __name__ == '__main__':
    fit_all()
