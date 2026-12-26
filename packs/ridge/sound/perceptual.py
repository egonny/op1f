"""
Perceptual comparison framework for Ridgeback Rhodes synth vs real jRhodes3d recordings.

Implements a psychoacoustically faithful, phase-invariant auditory model (Zwicker/Moore-Glasberg + ViSQOL NSIM):
  1. Outer/middle ear transfer weighting (Terhardt / ISO-226 approximation)
  2. Multi-resolution Gammatone/ERB auditory filterbank (48 critical bands, 35 Hz - 14 kHz)
  3. Basilar membrane simultaneous masking / excitation spreading across ERB bands
  4. Zwicker temporal loudness integration (~30 ms smoothing for sustained loudness cochleagram,
     eliminating phase-drift artifacts from 43 Hz bass zero-crossings while preserving musical timing;
     unsmoothed 6 ms cochleagram used specifically for 0-60 ms attack transient fidelity and
     phase-invariant envelope modulation / roughness spectrum 1.5 - 120 Hz)
  5. Stevens/Zwicker specific loudness compression (E^0.23) above auditory masking floor (-52 dB)
  6. ViSQOL-style NSIM (Neurogram Similarity Index Measure) on smoothed loudness & attack cochleagrams
  7. Phase-segmented perceptual ERB dB error: Attack (0-60ms), Bark (60-350ms), Sustain (350ms+)
  8. Spectral balance bias & RMS across 5 perceptual registers (Bass, LoMid, Bark, Bell, Air)
  9. Attack transient sharpness & envelope modulation/roughness distance
 10. Composite Perceptual Closeness Score (0-100, calibrated against real-vs-real anchors)
"""
import numpy as np
from scipy.ndimage import uniform_filter, uniform_filter1d
from scipy.fft import dct

SR = 44100

def hz_to_erb(f):
    return 21.4 * np.log10(0.00437 * f + 1.0)

def erb_to_hz(e):
    return (10.0 ** (e / 21.4) - 1.0) / 0.00437

def outer_middle_ear_db(f):
    """Terhardt (1979) outer+middle ear transfer function in dB (relative to 1 kHz)."""
    f_khz = np.maximum(f, 20.0) / 1000.0
    tq = (3.64 * (f_khz ** -0.8)
          - 6.5 * np.exp(-0.6 * (f_khz - 3.3) ** 2)
          + 1e-3 * (f_khz ** 4))
    tq_1k = 3.64 - 6.5 * np.exp(-0.6 * (1.0 - 3.3) ** 2) + 1e-3
    return np.clip(-(tq - tq_1k), -24.0, 8.0)

def make_multires_erb(sr=SR, n_bands=48, fmin=35.0, fmax=14000.0):
    erbs = np.linspace(hz_to_erb(fmin), hz_to_erb(fmax), n_bands)
    fc = erb_to_hz(erbs)
    bw = 24.7 * (0.00437 * fc + 1.0)

    win_per_band = np.where(fc < 220.0, 2048, np.where(fc < 1200.0, 512, 256))
    banks = {}
    for W in (2048, 512, 256):
        freqs = np.fft.rfftfreq(W, 1.0 / sr)
        df = sr / W
        ear_pow = 10.0 ** (outer_middle_ear_db(freqs) / 10.0)
        b_idx = np.where(win_per_band == W)[0]
        fb = np.zeros((len(b_idx), len(freqs)), dtype=np.float64)
        for j, i in enumerate(b_idx):
            w = max(0.5095 * bw[i], 0.75 * df)
            r = (freqs - fc[i]) / w
            h2 = (1.0 + r * r) ** -4.0
            h2[np.abs(r) > 6.0] = 0.0
            s = h2.sum()
            if s > 0:
                fb[j] = (h2 / s) * ear_pow
        banks[W] = (b_idx, fb)

    # Basilar membrane simultaneous masking spreading matrix
    d_erb = erbs[:, None] - erbs[None, :]
    spread_db = np.where(d_erb >= 0, -14.0 * d_erb, 28.0 * d_erb)
    spread = 10.0 ** (np.maximum(spread_db, -60.0) / 10.0)
    spread /= spread.sum(axis=1, keepdims=True)
    return banks, spread, fc, erbs

_MR_CACHE = None
def get_mr_erb():
    global _MR_CACHE
    if _MR_CACHE is None:
        _MR_CACHE = make_multires_erb()
    return _MR_CACHE

def auditory_cochleagram(x, hop=220, smooth_ms=30.0, n_bands=48, peak_ref=None):
    """
    Compute cochlear excitation & Zwicker specific loudness.
    If smooth_ms > 0, applies temporal power integration (~30 ms) to match short-term
    auditory loudness integration and eliminate sub-cycle phase-drift artifacts on low notes.
    """
    x = np.asarray(x, dtype=np.float64)
    banks, spread, fc, _ = get_mr_erb()
    centers = np.arange(0, len(x), hop)
    T = len(centers)
    band_pow = np.zeros((T, n_bands), dtype=np.float64)

    for W, (b_idx, fb) in banks.items():
        half = W // 2
        xp = np.pad(x, (half, half))
        win = np.hanning(W)
        scale = 2.0 / win.sum()
        frames = xp[centers[:, None] + np.arange(W)] * win
        power = (np.abs(np.fft.rfft(frames, W, axis=1)) * scale) ** 2
        band_pow[:, b_idx] = power @ fb.T

    exc_raw = band_pow @ spread.T
    if smooth_ms > 0:
        k_frames = max(1, int(round(smooth_ms / 1000.0 * SR / hop)))
        exc = uniform_filter1d(exc_raw, size=k_frames, axis=0, mode='nearest')
    else:
        exc = exc_raw

    peak_exc = peak_ref if peak_ref is not None else max(exc.max(), 1e-12)
    floor = peak_exc * 10.0 ** (-5.2)  # -52 dB masking floor
    exc_f = exc + floor
    ex_db = 10.0 * np.log10(exc_f / peak_exc)
    loud = (exc_f / peak_exc) ** 0.23 - (floor / peak_exc) ** 0.23
    return loud, ex_db, fc, peak_exc, exc_raw

def nsim_2d(ref_mat, deg_mat, win=(5, 5)):
    scale = max(ref_mat.max(), 1e-9)
    r = ref_mat / scale
    d = deg_mat / scale
    C1 = (0.01) ** 2
    C2 = (0.03) ** 2
    mu_r = uniform_filter(r, size=win, mode='nearest')
    mu_d = uniform_filter(d, size=win, mode='nearest')
    sig_r2 = np.maximum(uniform_filter(r * r, size=win, mode='nearest') - mu_r * mu_r, 0.0)
    sig_d2 = np.maximum(uniform_filter(d * d, size=win, mode='nearest') - mu_d * mu_d, 0.0)
    sig_rd = uniform_filter(r * d, size=win, mode='nearest') - mu_r * mu_d
    lum = (2.0 * mu_r * mu_d + C1) / (mu_r * mu_r + mu_d * mu_d + C1)
    strc = (sig_rd + C2) / (np.sqrt(sig_r2 * sig_d2) + C2)
    w = np.maximum(mu_r, mu_d) + 0.015
    return float(np.sum(lum * strc * w) / np.sum(w))

def erb_mfcc(ex_db, n_ceps=14):
    return dct(ex_db, type=2, axis=1, norm='ortho')[:, 1:n_ceps + 1]

def modulation_spectrum_dist(exc_raw_r, exc_raw_d, hop_sec, loud_r, loud_d):
    """Phase-invariant modulation/roughness spectrum distance (1.5 - 95 Hz) across ERB bands."""
    T = min(exc_raw_r.shape[0], exc_raw_d.shape[0])
    if T < 32:
        return 0.0
    # Use compressed envelope (E^0.23) before modulation FFT
    pk = max(exc_raw_r.max(), 1e-12)
    er = (exc_raw_r[:T] / pk + 1e-6) ** 0.23
    ed = (exc_raw_d[:T] / pk + 1e-6) ** 0.23
    nfft = 1 << int(np.ceil(np.log2(T)))
    w = np.hanning(T)[:, None]
    Mr = np.abs(np.fft.rfft((er - er.mean(0, keepdims=True)) * w, nfft, axis=0))
    Md = np.abs(np.fft.rfft((ed - ed.mean(0, keepdims=True)) * w, nfft, axis=0))
    fm = np.fft.rfftfreq(nfft, hop_sec)
    mask = (fm >= 1.5) & (fm <= min(95.0, 0.45 / hop_sec))
    if not mask.any():
        return 0.0
    bw = (loud_r[:T].mean(0) + loud_d[:T].mean(0)) * 0.5
    bw /= (bw.sum() + 1e-12)
    pm = max(Mr[mask].max(), 1e-9)
    lr = 20.0 * np.log10(Mr[mask] / pm + 1e-3)
    ld = 20.0 * np.log10(Md[mask] / pm + 1e-3)
    return float(np.sqrt(np.sum(((lr - ld) ** 2).mean(0) * bw)))

REGISTERS = [
    ("Bass", 35, 130),
    ("LoMid", 130, 400),
    ("Bark", 400, 1500),
    ("Bell", 1500, 4000),
    ("Air", 4000, 12000),
]

def compare_pair(ref, deg, align_rms=True, single_note=False, onsets=None):
    L = min(len(ref), len(deg))
    r = np.asarray(ref[:L], dtype=np.float64)
    d = np.asarray(deg[:L], dtype=np.float64)
    if align_rms:
        r = r / (np.sqrt(np.mean(r * r)) + 1e-12)
        d = d / (np.sqrt(np.mean(d * d)) + 1e-12)

    hop = 220  # 5 ms grid
    # 30 ms temporal loudness integration -> phase-invariant even at 43 Hz!
    lr, dbr, fc, pk, raw_r = auditory_cochleagram(r, hop=hop, smooth_ms=30.0)
    ld, dbd, _, _, raw_d = auditory_cochleagram(d, hop=hop, smooth_ms=30.0, peak_ref=pk)

    nsim = nsim_2d(lr, ld, win=(5, 5))

    def w_db(a_l, b_l, a_db, b_db, sl=slice(None)):
        w = (a_l[sl] + b_l[sl]) * 0.5
        diff = np.minimum(np.abs(b_db[sl] - a_db[sl]), 30.0)
        return float(np.sqrt(np.sum((diff ** 2) * w) / (w.sum() + 1e-12)))

    err_db = w_db(lr, ld, dbr, dbd)

    # Fine-grained attack evaluation
    T = lr.shape[0]
    if single_note:
        na = min(L, int(0.065 * SR))
        lr_a, dbr_a, _, pka, _ = auditory_cochleagram(r[:na], hop=88, smooth_ms=8.0)
        ld_a, dbd_a, _, _, _ = auditory_cochleagram(d[:na], hop=88, smooth_ms=8.0, peak_ref=pka)
        nsim_att = nsim_2d(lr_a, ld_a, win=(3, 5))
        att_db = w_db(lr_a, ld_a, dbr_a, dbd_a)
        sl_brk = slice(min(T - 1, int(0.06 * SR / hop)), min(T, max(2, int(0.35 * SR / hop))))
        sl_sus = slice(min(T - 1, int(0.35 * SR / hop)), T)
        brk_db = w_db(lr, ld, dbr, dbd, sl_brk)
        sus_db = w_db(lr, ld, dbr, dbd, sl_sus)
        dr_pos = np.maximum(np.diff(lr_a.sum(1), prepend=0), 0)
        dd_pos = np.maximum(np.diff(ld_a.sum(1), prepend=0), 0)
        sharp_db = float(20.0 * np.log10((dd_pos.max() + 1e-9) / (dr_pos.max() + 1e-9)))
    else:
        # 12 ms smoothing preserves attack transients without triggering on 43 Hz cycle ripples
        lr_u, dbr_u, _, pku, _ = auditory_cochleagram(r, hop=hop, smooth_ms=12.0)
        ld_u, dbd_u, _, _, _ = auditory_cochleagram(d, hop=hop, smooth_ms=12.0, peak_ref=pku)
        att_mask = np.zeros(T, dtype=bool)
        if onsets is not None and len(onsets) > 0:
            for t0 in onsets:
                a = max(0, int(t0 * SR / hop))
                b = min(T, int((t0 + 0.065) * SR / hop))
                att_mask[a:b] = True
        else:
            env_r = lr.sum(1)
            flux = np.maximum(np.diff(env_r, prepend=env_r[0]), 0.0)
            thr = np.percentile(flux, 88)
            att_mask = flux >= thr
            att_mask = att_mask | np.roll(att_mask, 1)
        att_db = w_db(lr_u[att_mask], ld_u[att_mask], dbr_u[att_mask], dbd_u[att_mask]) if att_mask.any() else err_db
        sus_mask = ~att_mask
        sus_db = w_db(lr[sus_mask], ld[sus_mask], dbr[sus_mask], dbd[sus_mask]) if sus_mask.any() else err_db
        brk_db = err_db
        nsim_att = nsim_2d(lr_u[att_mask], ld_u[att_mask], win=(3, 5)) if att_mask.sum() >= 5 else nsim
        dr_pos = np.maximum(np.diff(lr_u.sum(1), prepend=0), 0)
        dd_pos = np.maximum(np.diff(ld_u.sum(1), prepend=0), 0)
        sharp_db = float(20.0 * np.log10((np.percentile(dd_pos, 99.0) + 1e-9) / (np.percentile(dr_pos, 99.0) + 1e-9)))

    cr, cd = erb_mfcc(dbr), erb_mfcc(dbd)
    fw = (lr.sum(1) + ld.sum(1)) * 0.5
    mcd = float(np.sum(np.sqrt(np.sum((cr - cd) ** 2, axis=1)) * fw) / (fw.sum() + 1e-12))

    reg_bias = {}
    reg_rms = {}
    for name, lo, hi in REGISTERS:
        m = (fc >= lo) & (fc < hi)
        if m.any():
            w = (lr[:, m] + ld[:, m]) * 0.5
            ws = w.sum() + 1e-12
            diff = np.clip(dbd[:, m] - dbr[:, m], -30.0, 30.0)
            reg_bias[name] = float(np.sum(diff * w) / ws)
            reg_rms[name] = float(np.sqrt(np.sum((diff ** 2) * w) / ws))

    mod_db = modulation_spectrum_dist(raw_r, raw_d, hop / SR, lr, ld)

    # Calibrated 0..100 Perceptual Score
    score = (
        40.0 * np.clip((nsim - 0.6) / 0.4, 0.0, 1.0)
        + 25.0 * np.exp(-err_db / 3.0)
        + 15.0 * np.exp(-att_db / 4.0)
        + 12.0 * np.exp(-mcd / 14.0)
        + 8.0 * np.exp(-mod_db / 7.0)
    )

    return dict(
        score=float(score),
        nsim=nsim,
        nsim_att=nsim_att,
        err_db=err_db,
        att_db=att_db,
        brk_db=brk_db,
        sus_db=sus_db,
        mcd=mcd,
        sharp_db=sharp_db,
        mod_db=mod_db,
        reg_bias=reg_bias,
        reg_rms=reg_rms,
    )

def fmt_report(label, m):
    rb = " ".join(f"{k}:{m['reg_bias'][k]:+4.1f}" for k, _, _ in REGISTERS)
    return (f"{label:18s} | Score {m['score']:5.1f} | NSIM {m['nsim']:.3f} (att {m['nsim_att']:.3f}) | "
            f"ERB dB(all/att/sus) {m['err_db']:4.2f}/{m['att_db']:4.2f}/{m['sus_db']:4.2f} | "
            f"MCD {m['mcd']:4.1f} | Shrp {m['sharp_db']:+4.1f} | Mod {m['mod_db']:3.1f} | {rb}")

if __name__ == "__main__":
    import inspect, glob
    import demo4
    from demo5 import *
    exec(open('dev/cmp.py').read().split('if __name__')[0])

    src = inspect.getsource(demo4)
    i = src.index("    b=60/76; Z=[]"); j = src.index("    O='")
    ns = dict(globals()); exec("\n".join(l[4:] for l in src[i:j].splitlines()), ns)
    SETS = (('phrase', ns['Z']), ('chords', ns['SL']), ('notes', ns['S']), ('bass', ns['B']))

    def unit_fn(k, v, n):
        q = min(KEYS, key=lambda z: abs(z - k)); ve = CEN[lay(q, v)]
        return dev(k, ve, n) * LV(k, v) / LV(k, ve)

    prev_v = {0.24: 0.24, 0.47: 0.24, 0.66: 0.47, 0.81: 0.66, 0.94: 0.81}
    def real_softer(k, v, n):
        return real(k, prev_v[snap(v)], n)

    def real_other_anchor(k, v, n):
        q0 = min(KEYS, key=lambda z: abs(z - k))
        idx_q = KEYS.index(q0)
        q = KEYS[idx_q + 1] if idx_q < len(KEYS) - 1 else KEYS[idx_q - 1]
        l = piano.layer(v)
        if f'{q}_{l}' not in D: l = {3: 4, 1: 2}[l]
        x, idx = piano._c.setdefault((q, l), load(glob.glob(f'w/A_{q:03d}__*_{l}.wav')[0]))
        s = 2 ** ((k - 69) / 12) * 440 / D[f'{q}_{l}']['f']
        p = max(0, idx - 8) + np.arange(n) * s
        y = np.interp(p, np.arange(len(x)), x, right=0)
        return y * rms(piano.model(k, v, int(0.4 * SR))) / (rms(y) + 1e-12)

    print("=== ZWICKER/ERB PHASE-INVARIANT PERCEPTUAL BENCHMARK (baseline) ===")
    agg = {}
    for nm, sc in SETS:
        print(f"\n--- {nm.upper()} ---")
        yr = score(sc, real)
        onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
        for label, fn in [
            ("real (identical)", real),
            ("real (adj anchor)", real_other_anchor),
            ("real (1-vel soft)", real_softer),
            ("v4 (before)", new4),
            ("v5 (full model)", new5),
            ("v5 (Blackfin C++)", unit_fn),
        ]:
            y = yr if label == "real (identical)" else score(sc, fn)
            m = compare_pair(yr, y, align_rms=True, single_note=False, onsets=onsets)
            print(fmt_report(label, m))
            agg.setdefault(label, []).append(m['score'])

    print("\n=== MEAN PERCEPTUAL SCORE ACROSS ALL 4 MUSICAL SETS ===")
    for label, scs in agg.items():
        print(f"  {label:20s}: {np.mean(scs):5.1f}  (phrase={scs[0]:.1f}, chords={scs[1]:.1f}, notes={scs[2]:.1f}, bass={scs[3]:.1f})")

    print("\n=== PER-KEY PERCEPTUAL BREAKDOWN (v5 full model vs real) ===")
    key_scores = []
    for k in KEYS:
        ms = []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]
            yr = real(k, v, N)
            ym = new5(k, v, N)
            ms.append(compare_pair(yr, ym, align_rms=True, single_note=True))
        mean_m = {
            key: float(np.mean([x[key] for x in ms]))
            for key in ('score', 'nsim', 'nsim_att', 'err_db', 'att_db', 'brk_db', 'sus_db', 'mcd', 'sharp_db', 'mod_db')
        }
        mean_m['reg_bias'] = {rk: float(np.mean([x['reg_bias'][rk] for x in ms])) for rk, _, _ in REGISTERS}
        key_scores.append(mean_m['score'])
        print(fmt_report(f"Key {k:2d} ({len(ms)}v)", mean_m))
    print(f"Mean per-key score: {np.mean(key_scores):.1f}")
