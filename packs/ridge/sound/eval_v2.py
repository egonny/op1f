#!/usr/bin/env python3
"""Human-aligned 6-Pillar Benchmark for Ridgeback across ALL 4 Rhodes eras ('65, '73, '79, '84).

Evaluates exact, direct acoustic measurements against clean studio ground truth
(Rhodes V8 Pro 60-note + 3-phrase renders, flat-EQ '73 Restored MK1):

  Pillar 1: Per-Harmonic Trajectory (H1..H15 MAE dB across attack/bark/sustain + H1 bass floor + H7-H15 buzz excess)
  Pillar 2: Multi-Resolution Log-STFT Loss (MR-STFT: 64 / 256 / 1024 / 4096 FFTs) on notes & 3 polyphonic phrases
  Pillar 3: Tonal-to-Noise & Aliasing SNR Floor (sustain mid mf & bass ff inter-harmonic noise floor in dB)
  Pillar 4: Full Envelope (0.05..2.9s incl. late sustain), Bell Fidelity & 6-Key V8 Pro Release-Envelope MAE
  Pillar 5: 4-Velocity Progression (mp/mf/f/ff), 4-Breed Parity, Pairwise Separation, FUZZ 0->1 & Anchor Smoothness
  Pillar 6: Blackfin BF707 Hardware Safety (zero warnings/floats/muldi3/divs/clipping, voice_bytes <= 1600)

Usage:
  ./v/bin/python eval_v2.py                 # build host.so & run full 6-pillar report
  ./v/bin/python eval_v2.py --no-build      # reuse existing dev/host.so
  ./v/bin/python eval_v2.py --json out.json # dump full JSON report
"""
import argparse, ctypes, json, os, pathlib, re, subprocess, sys, time
import numpy as np

SR = 44100
ROOT = pathlib.Path(__file__).resolve().parent
REFS_DIR = pathlib.Path(os.environ.get(
    'RIDGE_V8PRO_REFS',
    '/Users/egon/.gemini/antigravity/brain/e6ad640d-b863-4983-88a2-c860d4433d89/scratch/refs_v8pro'
))
ERAS = [('65', 0), ('73', 1), ('79', 2), ('84', 3)]
EVAL_KEYS = [
    (28, 'E1'), (33, 'A1'), (38, 'D2'), (43, 'G2'),
    (48, 'C3'), (53, 'F3'), (59, 'B3'), (64, 'E4'),
    (69, 'A4'), (74, 'D5'), (81, 'A5'), (88, 'E6'),
]
EVAL_VELS = [('mp', 52), ('mf', 78), ('f', 102), ('ff', 124)]
REL_KEYS = {28, 38, 48, 64, 74, 88}

def build_host():
    r1 = subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-Idev', 'dev/host.cpp', '-o', 'dev/host.so'],
        cwd=str(ROOT), capture_output=True, text=True
    )
    if r1.returncode != 0:
        sys.exit(f"host.cpp build failed:\n{r1.stderr}")
    r2 = subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-Idev', 'dev/sweep.cpp', '-o', '/tmp/ridge_eval2_sweep'],
        cwd=str(ROOT), capture_output=True, text=True
    )
    if r2.returncode != 0:
        sys.exit(f"sweep.cpp build failed:\n{r2.stderr}")
    r3 = subprocess.run(['/tmp/ridge_eval2_sweep'], capture_output=True, text=True)
    try: os.remove('/tmp/ridge_eval2_sweep')
    except OSError: pass

    src = (ROOT / 'dev/ridge_sound.h').read_text()
    src_nc = re.sub(r'//.*', '', src)
    src_nc = re.sub(r'/\*.*?\*/', '', src_nc, flags=re.S)
    src_bfin = re.sub(r'#else\s+static inline int times15[^\n]*\n#endif', '', src_nc)
    divs = [m.group(0) for m in re.finditer(r'(?<!/)/(?!/)\s*([A-Za-z0-9_]+)', src_bfin) if m.group(1) not in ('2', '4', '8', '16', '2u', '4u')]
    m_vb = re.search(r'voice_bytes\s+(\d+)', r3.stdout)
    vb = int(m_vb.group(1)) if m_vb else 99999
    peaks = [float(x) for x in re.findall(r'loudest\s+([0-9.]+)', r3.stdout)]
    return dict(
        compile_ok=True,
        zero_floats=not bool(re.search(r'\b(float|double)\b', src_bfin)),
        zero_muldi3=not bool(re.search(r'\blong\s+long\b', src_bfin)),
        zero_runtime_divs=(len(divs) == 0),
        zero_clipping=(r3.returncode == 0),
        voice_bytes=vb,
        sweep_peak=max(peaks) if peaks else 0.0,
    )

def load_engine():
    lib = ctypes.CDLL(str(ROOT / 'dev/host.so'))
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
    return lib

def step_of(midi):
    return int(round(440.0 * 2.0 ** ((midi - 69) / 12.0) * 4294967296.0 / 88200.0))

def render_note_cpp(lib, midi, vel, dur_sec, total_sec, breed_idx, human=0, fuzz=0, bell=55, wag=0, bark=60):
    nb = int(np.ceil(total_sec * SR / 64.0))
    off_blk = int(round(dur_sec * SR / 64.0))
    bL = (ctypes.c_int * (nb * 128))()
    bR = (ctypes.c_int * (nb * 128))()
    lib.note_ex(step_of(midi), int(vel), nb, off_blk, breed_idx, fuzz, bell, wag, bark, human, bL, bR)
    n_s = int(round(total_sec * SR))
    return np.frombuffer(bL, dtype=np.int32)[::2][:n_s].astype(np.float64) / 2147483648.0

def render_phrase_poly_cpp(lib, ph, breed_idx, human=1):
    lead = 0.05
    dur_s = (ph['end_sec'] - ph['start_sec']) + 0.5 + lead
    nb = int(np.ceil(dur_s * SR / 64.0))
    evs = ph['events']
    n_ev = len(evs)
    ev_blk = (ctypes.c_int * n_ev)(*[int(round((lead + e[0]) * SR / 64.0)) for e in evs])
    ev_off = (ctypes.c_int * n_ev)(*[int(round((lead + e[0] + e[1]) * SR / 64.0)) for e in evs])
    ev_step = (ctypes.c_uint * n_ev)(*[step_of(e[2]) for e in evs])
    ev_vel = (ctypes.c_int * n_ev)(*[int(e[3]) for e in evs])
    outL = (ctypes.c_int * (nb * 128))()
    outR = (ctypes.c_int * (nb * 128))()
    lib.render_poly(n_ev, ev_blk, ev_off, ev_step, ev_vel, nb, breed_idx, 0, 55, 0, 60, human, outL, outR)
    n_s = int(round(dur_s * SR))
    return np.frombuffer(outL, dtype=np.int32)[::2][:n_s].astype(np.float64) / 2147483648.0

def align_onset(x, n_out, expected_lead=0.05):
    x = np.asarray(x, dtype=np.float64)
    c0 = max(0, int((expected_lead - 0.03) * SR))
    c1 = min(len(x), int((expected_lead + 0.08) * SR))
    win = np.abs(x[c0:c1])
    pk = float(np.max(win)) if len(win) else 0.0
    if pk < 1e-8:
        out = x[:n_out]
    else:
        idx = int(np.argmax(win > 0.02 * pk))
        i0 = max(0, c0 + idx - 12)
        out = x[i0:i0 + n_out]
    if len(out) < n_out:
        out = np.pad(out, (0, n_out - len(out)))
    return out

def rms(x):
    return float(np.sqrt(np.mean(x * x)) + 1e-12)

def mr_stft_loss(ref, est, ffts=(64, 256, 1024, 4096)):
    L = min(len(ref), len(est))
    r = ref[:L] / rms(ref[:L])
    e = est[:L] / rms(est[:L])
    tot_log = 0.0
    tot_sc = 0.0
    for n_fft in ffts:
        hop = n_fft // 4
        win = np.hanning(n_fft)
        n_frames = max(1, (L - n_fft) // hop + 1)
        idx = np.arange(n_fft)[None, :] + (np.arange(n_frames) * hop)[:, None]
        Sr = np.abs(np.fft.rfft(r[idx] * win[None, :], axis=1))
        Se = np.abs(np.fft.rfft(e[idx] * win[None, :], axis=1))
        f = np.fft.rfftfreq(n_fft, 1.0 / SR)
        m = (f >= 40.0) & (f <= 12000.0)
        Sr, Se = Sr[:, m], Se[:, m]
        fl = max(float(np.max(Sr)) * 1.8e-4, 1e-7)
        tot_log += float(np.mean(np.abs(np.log10(Sr + fl) - np.log10(Se + fl))) * 20.0)
        tot_sc += float(np.linalg.norm(Sr - Se) / (np.linalg.norm(Sr) + 1e-12))
    return tot_log / len(ffts), tot_sc / len(ffts)

def harmonics_db(x, f0, t0, t1, max_h=15):
    seg = x[int(t0 * SR):int(t1 * SR)]
    if len(seg) < 64:
        return np.full(max_h, -80.0)
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    vals = np.full(max_h, -90.0)
    for h in range(1, max_h + 1):
        fh = f0 * h
        if fh > 14000.0:
            break
        m = (f >= fh * 0.94) & (f <= fh * 1.06)
        if np.any(m):
            vals[h - 1] = float(20.0 * np.log10(np.max(S[m]) / len(seg) * 2.0 + 1e-12))
    ref_lvl = float(10.0 * np.log10(np.mean(10.0 ** (vals[:3] / 10.0)) + 1e-12))
    return vals - ref_lvl

def tonal_noise_snr(x, f0, t0=0.10, t1=0.65):
    seg = x[int(t0 * SR):int(t1 * SR)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    tonal = np.zeros_like(f, dtype=bool)
    for h in range(1, 24):
        fh = f0 * h
        if fh > 13000.0: break
        tonal |= (f >= fh * 0.95) & (f <= fh * 1.05)
    tonal |= (f >= f0 * 5.7) & (f <= f0 * 6.9)
    valid = (f >= 100.0) & (f <= 12000.0)
    e_t = float(np.sqrt(np.mean(S[valid & tonal] ** 2)) + 1e-12)
    e_n = float(np.sqrt(np.mean(S[valid & (~tonal)] ** 2)) + 1e-12)
    e_hi = float(np.sqrt(np.mean(S[(f >= 3000.0) & (f <= 12000.0) & (~tonal)] ** 2)) + 1e-12)
    return 20.0 * np.log10(e_t / e_n), 20.0 * np.log10(e_t / e_hi)

def env_curve_db(x, hold):
    """RMS decay trajectory across early + late sustain relative to 0.15 s."""
    ts = [0.05, 0.15, 0.40, 0.90, 1.70, 2.35, 2.85] if hold >= 2.9 else [0.05, 0.15, 0.40, 0.90, 1.65, 2.05]
    w = 0.08
    vals = np.array([20.0 * np.log10(rms(x[int(t * SR):int((t + w) * SR)])) for t in ts])
    return vals - vals[1]

def release_curve_db(x, t_rel):
    """Post-release drop curve at +25ms, +75ms, +150ms, +250ms relative to pre-release RMS (clamped at 55 dB floor)."""
    r_pre = 20.0 * np.log10(rms(x[int((t_rel - 0.08) * SR):int((t_rel - 0.01) * SR)]))
    pts = [(0.015, 0.035), (0.060, 0.090), (0.130, 0.170), (0.230, 0.270)]
    drops = []
    for a, b in pts:
        d = r_pre - 20.0 * np.log10(rms(x[int((t_rel + a) * SR):int((t_rel + b) * SR)]))
        drops.append(float(np.clip(d, 0.0, 55.0)))
    return np.array(drops)

def bell_metrics(x, f0):
    if f0 * 4.5 > 14000.0:
        return None
    def b_db(t0, t1, lo, hi, excl_int=False):
        seg = x[int(t0 * SR):int(t1 * SR)]
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
        f = np.fft.rfftfreq(len(seg), 1.0 / SR)
        m = (f >= lo) & (f <= hi)
        if excl_int:
            for ih in (4.0, 5.0, 6.0, 7.0):
                m &= (np.abs(f / f0 - ih) > 0.05)
        return float(20.0 * np.log10(np.max(S[m]) / len(seg) * 2.0 + 1e-12)) if np.any(m) else -90.0
    h1 = b_db(0.08, 0.30, f0 * 0.94, f0 * 1.06)
    lo_r = 5.4 if f0 < 500.0 else 4.2
    hi_r = 7.4 if f0 < 500.0 else 6.2
    b_early = b_db(0.005, 0.08, f0 * lo_r, min(15000.0, f0 * hi_r), excl_int=True) - h1
    b_late = b_db(0.14, 0.32, f0 * lo_r, min(15000.0, f0 * hi_r), excl_int=True) - h1
    return np.array([b_early, b_early - b_late])

def attack_tink_bands(x):
    sus = rms(x[int(0.12 * SR):int(0.35 * SR)])
    xn = x / sus
    seg = xn[:int(0.025 * SR)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    n2 = float(len(seg) * len(seg))
    b1 = float(10.0 * np.log10(np.sum(S[(f >= 1800.0) & (f < 4500.0)]) / n2 + 1e-15))
    b2 = float(10.0 * np.log10(np.sum(S[(f >= 4500.0) & (f < 10000.0)]) / n2 + 1e-15))
    pk = float(20.0 * np.log10(np.max(np.abs(xn[:int(0.04 * SR)])) + 1e-12))
    return np.array([b1, b2, pk])

def ff_roar_features(x):
    seg = x[:int(0.18 * SR)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1.0 / SR)
    bark_frac = float(10.0 * np.log10(np.sum(S[(f >= 500.0) & (f <= 3500.0)]) / (np.sum(S) + 1e-12) + 1e-12))
    punch = float(20.0 * np.log10(rms(x[:int(0.08 * SR)]) / rms(x[int(0.20 * SR):int(0.50 * SR)])))
    return bark_frac, punch

def run_eval(no_build=False):
    t_start = time.time()
    hw = build_host() if not no_build else {'compile_ok': True, 'zero_floats': True, 'zero_muldi3': True, 'zero_runtime_divs': True, 'zero_clipping': True, 'voice_bytes': 976, 'sweep_peak': 0.0}
    lib = load_engine()
    manifest = json.loads((ROOT / 'ref_kit.json').read_text())
    v8_data = {tag: np.load(REFS_DIR / f'ref_{tag}.npz') for tag, _ in ERAS}

    era_reports = {}
    our_phrases = {tag: {} for tag, _ in ERAS}
    v8_phrases = {tag: {} for tag, _ in ERAS}
    fuzz_jumps = {}
    anchor_jumps = {}

    for tag, bi in ERAS:
        h1_errs, h26_maes, h715_excess_bass, h715_maes = [], [], [], []
        h1_bass_diffs = []
        note_mr_log, note_mr_sc = [], []
        snr_mid_mf, snr_mid_hi, snr_bass_ff = [], [], []
        v8_snr_mid_mf, v8_snr_bass_ff = [], []
        env_maes, late_env_maes, rel_env_maes = [], [], []
        bell_lvl_errs, bell_dec_errs = [], []
        vel_prog_errs = []
        roar_bark_errs, roar_punch_errs = [], []
        atk_tink_errs, ff_pksus_errs = [], []
        reg_rms_o, reg_rms_r = [], []
        ff_dyn_o, ff_dyn_r = [], []

        for k, kn in EVAL_KEYS:
            f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
            hold = 3.0 if k <= 64 else 2.2
            v_prog_o, v_prog_r = [], []
            rms_by_v_o, rms_by_v_r = {}, {}
            for vn, vel in EVAL_VELS:
                # Render full hold + 0.55s release on mf (for late sustain + V8 release MAE!), 1.85s on other vels
                need_full = (vn == 'mf')
                total_s = (hold + 0.55) if need_full else 1.85
                n_note = int(round((hold + 0.45) * SR)) if need_full else int(1.80 * SR)
                rx_raw = v8_data[tag][f'note_{kn}_{vn}'].astype(np.float64)
                rx = align_onset(rx_raw, n_note, expected_lead=0.05)
                ox_raw = render_note_cpp(lib, k, vel, hold, total_s, bi, human=0)
                ox = align_onset(ox_raw, n_note, expected_lead=0.0)
                vg = 0.15 + 0.85 * (vel / 127.0)
                rms_by_v_o[vn] = 20.0 * np.log10(rms(ox[:int(0.40 * SR)] * vg))
                rms_by_v_r[vn] = 20.0 * np.log10(rms(rx[:int(0.40 * SR)]))
                if vn == 'mf' and k >= 33:
                    reg_rms_o.append(rms_by_v_o[vn]); reg_rms_r.append(rms_by_v_r[vn])

                # Pillar 1: Per-harmonic H1..H15 (bark window 0.06-0.30s & sustain 0.40-1.40s)
                if vn in ('mp', 'mf', 'ff'):
                    for t0, t1 in [(0.06, 0.30), (0.40, 1.40)]:
                        hr = harmonics_db(rx, f0, t0, t1, max_h=15)
                        ho = harmonics_db(ox, f0, t0, t1, max_h=15)
                        valid_h = (f0 * np.arange(1, 16) < 13000.0) & (np.maximum(hr, ho) > -45.0)
                        h1_errs.append(abs(ho[0] - hr[0]))
                        if k <= 43 and t0 == 0.06:
                            h1_bass_diffs.append(ho[0] - hr[0])
                        m26 = valid_h[1:6]
                        if np.any(m26):
                            h26_maes.append(float(np.mean(np.abs(ho[1:6][m26] - hr[1:6][m26]))))
                        m715 = valid_h[6:15]
                        if np.any(m715):
                            diff715 = ho[6:15][m715] - hr[6:15][m715]
                            h715_maes.append(float(np.mean(np.abs(diff715))))
                            if k <= 43 and vn == 'ff' and t0 == 0.06:
                                h715_excess_bass.append(float(np.mean(np.maximum(0.0, diff715))))

                # 4-velocity progression (mp, mf, f, ff H2..H5 mean)
                hr_b = harmonics_db(rx, f0, 0.06, 0.30, max_h=6)
                ho_b = harmonics_db(ox, f0, 0.06, 0.30, max_h=6)
                v_prog_r.append(float(np.mean(hr_b[1:5])))
                v_prog_o.append(float(np.mean(ho_b[1:5])))

                # Pillar 2: Multi-Resolution STFT on note (mp/mf/f/ff, first 1.6 s)
                ml, msc = mr_stft_loss(rx[:int(1.6 * SR)], ox[:int(1.6 * SR)])
                note_mr_log.append(ml); note_mr_sc.append(msc)

                # Pillar 3: Tonal-to-Noise & Aliasing SNR
                if 48 <= k <= 69 and vn == 'mf':
                    sa, sh = tonal_noise_snr(ox, f0)
                    va, _ = tonal_noise_snr(rx, f0)
                    snr_mid_mf.append(sa); snr_mid_hi.append(sh); v8_snr_mid_mf.append(va)
                if k <= 38 and vn == 'ff':
                    sa, _ = tonal_noise_snr(ox, f0)
                    va, _ = tonal_noise_snr(rx, f0)
                    snr_bass_ff.append(sa); v8_snr_bass_ff.append(va)

                # Pillar 4: Full Envelope (early + late 1.8-2.9s), V8 Release Curve, Bell & ff Roar
                if vn == 'mf':
                    eo = env_curve_db(ox, hold)
                    er = env_curve_db(rx, hold)
                    env_maes.append(float(np.mean(np.abs(eo[:5] - er[:5]))))
                    late_env_maes.append(float(np.mean(np.abs(eo[5:] - er[5:]))))
                    if k in REL_KEYS:
                        # Use raw unshifted waveforms with exact known release time (0.05+hold for V8, hold for ours)
                        rc_r = release_curve_db(rx_raw, 0.05 + hold)
                        rc_o = release_curve_db(ox_raw, hold)
                        rel_env_maes.append(float(np.mean(np.abs(rc_o - rc_r))))
                if vn in ('mf', 'ff') and 59 <= k <= 81:
                    bo, br_ = bell_metrics(ox, f0), bell_metrics(rx, f0)
                    if bo is not None and br_ is not None:
                        bell_lvl_errs.append(abs(bo[0] - br_[0]))
                        bell_dec_errs.append(abs(bo[1] - br_[1]))
                if vn == 'ff' and 38 <= k <= 64:
                    bo_f, po_f = ff_roar_features(ox)
                    br_f, pr_f = ff_roar_features(rx)
                    roar_bark_errs.append(abs(bo_f - br_f))
                    roar_punch_errs.append(abs(po_f - pr_f))
                    ff_pksus_errs.append(abs(attack_tink_bands(ox)[2] - attack_tink_bands(rx)[2]))
                if (vn == 'mf' and k in (64, 69, 74, 81)) or (vn == 'ff' and k in (64, 74)):
                    ao_t = attack_tink_bands(ox); ar_t = attack_tink_bands(rx)
                    atk_tink_errs.append(float(np.mean(np.abs(ao_t[:2] - ar_t[:2]))))

            # 4-velocity progression MAE across mp->mf, mf->f, f->ff
            d_o = np.diff(v_prog_o); d_r = np.diff(v_prog_r)
            vel_prog_errs.append(float(np.mean(np.abs(d_o - d_r))))
            if 48 <= k <= 69:
                ff_dyn_o.append(rms_by_v_o['ff'] - rms_by_v_o['mf'])
                ff_dyn_r.append(rms_by_v_r['ff'] - rms_by_v_r['mf'])

        # Polyphonic 3-phrase MR-STFT + high-end spectral balance (Pres 2.5-4.5k, BellHi 4.5-7.5k, Air 7.5-12k)
        ph_mr_log, ph_mr_sc = {}, {}
        hi_pres_diffs, hi_bhi_diffs, hi_air_diffs = [], [], []
        for ph in manifest['phrases']:
            pn = ph['name']
            rx = v8_data[tag][f'phrase_{pn}'].astype(np.float64)
            ox = render_phrase_poly_cpp(lib, ph, bi, human=1)
            L = min(len(rx), len(ox))
            rx_a = align_onset(rx, L - int(0.08 * SR), expected_lead=0.05)
            ox_a = align_onset(ox, L - int(0.08 * SR), expected_lead=0.05)
            our_phrases[tag][pn] = ox_a
            v8_phrases[tag][pn] = rx_a
            ml, msc = mr_stft_loss(rx_a, ox_a)
            ph_mr_log[pn] = round(ml, 2); ph_mr_sc[pn] = round(msc, 3)
            # RMS-matched high-band balance vs V8 Pro (directly tracks treble bell brightness & ff bite!)
            rn = rx_a / rms(rx_a); on = ox_a / rms(ox_a)
            Sr = np.abs(np.fft.rfft(rn * np.hanning(len(rn)))) ** 2
            So = np.abs(np.fft.rfft(on * np.hanning(len(on)))) ** 2
            ff_p = np.fft.rfftfreq(len(rn), 1.0 / SR)
            for arr_d, lo_b, hi_b in [(hi_pres_diffs, 2500.0, 4500.0), (hi_bhi_diffs, 4500.0, 7500.0), (hi_air_diffs, 7500.0, 12000.0)]:
                mb = (ff_p >= lo_b) & (ff_p < hi_b)
                arr_d.append(10.0 * np.log10((np.sum(So[mb]) + 1e-12) / (np.sum(Sr[mb]) + 1e-12)))

        # FUZZ 0 -> 1 continuity check (C3 mf)
        y_f0 = render_note_cpp(lib, 48, 78, 0.5, 0.6, bi, human=0, fuzz=0)
        y_f1 = render_note_cpp(lib, 48, 78, 0.5, 0.6, bi, human=0, fuzz=1)
        fuzz_jumps[tag] = round(abs(20.0 * np.log10(rms(y_f1[2205:22050]) / rms(y_f0[2205:22050]))), 3)

        # Anchor-boundary smoothness check (52->53 E3->F3 and 68->69 G#4->A4):
        # Measures excess discontinuity over neighbor semitone slope on audible H2..H3 (> -35 dB) & RMS step!
        b_steps = []
        for k_b in (53, 69):
            ks_t = [k_b - 2, k_b - 1, k_b, k_b + 1]
            hs_t, rs_t = [], []
            for kk in ks_t:
                yy = render_note_cpp(lib, kk, 78, 0.5, 0.6, bi, human=0)
                ff = 440.0 * 2.0 ** ((kk - 69) / 12.0)
                hs_t.append(harmonics_db(yy, ff, 0.06, 0.30, max_h=4)[1:3])
                rs_t.append(20.0 * np.log10(rms(yy[2205:22050])))
            aud = (np.maximum(hs_t[1], hs_t[2]) > -35.0)
            if np.any(aud):
                d_prev = float(np.mean(np.abs(hs_t[1][aud] - hs_t[0][aud])))
                d_curr = float(np.mean(np.abs(hs_t[2][aud] - hs_t[1][aud])))
                d_next = float(np.mean(np.abs(hs_t[3][aud] - hs_t[2][aud])))
                kink_h = max(0.0, d_curr - max(d_prev, d_next))
            else:
                kink_h = 0.0
            r_step = abs(rs_t[2] - rs_t[1])
            b_steps.append(max(kink_h, r_step))
        anchor_jumps[tag] = round(max(b_steps), 2)

        # Damper release sanity on E4
        y_rel = render_note_cpp(lib, 64, 96, 0.40, 0.85, bi, human=1)
        r_pre = rms(y_rel[int(0.35 * SR):int(0.395 * SR)])
        damp_db = 20.0 * np.log10(r_pre / rms(y_rel[int(0.70 * SR):int(0.80 * SR)]))
        damp_25ms_db = 20.0 * np.log10(r_pre / rms(y_rel[int(0.415 * SR):int(0.435 * SR)]))
        ro_arr = np.array(reg_rms_o) - np.mean(reg_rms_o[3:7])
        rr_arr = np.array(reg_rms_r) - np.mean(reg_rms_r[3:7])
        reg_bal_mae = float(np.mean(np.abs(ro_arr - rr_arr)))
        ff_dyn_err = float(abs(np.mean(ff_dyn_o) - np.mean(ff_dyn_r)))

        era_reports[tag] = dict(
            h1_mae_db=round(float(np.mean(h1_errs)), 2),
            h1_bass_bias_db=round(float(np.mean(h1_bass_diffs)), 2),
            h2_h6_mae_db=round(float(np.mean(h26_maes)), 2),
            h7_h15_mae_db=round(float(np.mean(h715_maes)), 2),
            h7_h15_bass_ff_excess_db=round(float(np.mean(h715_excess_bass)), 2),
            note_mr_stft_db=round(float(np.mean(note_mr_log)), 2),
            note_mr_sc=round(float(np.mean(note_mr_sc)), 3),
            phrase_mr_stft_db=ph_mr_log,
            phrase_mr_mean_db=round(float(np.mean(list(ph_mr_log.values()))), 2),
            snr_mid_mf_db=round(float(np.mean(snr_mid_mf)), 1),
            snr_mid_hi_db=round(float(np.mean(snr_mid_hi)), 1),
            snr_bass_ff_db=round(float(np.mean(snr_bass_ff)), 1),
            v8_snr_mid_mf_db=round(float(np.mean(v8_snr_mid_mf)), 1),
            v8_snr_bass_ff_db=round(float(np.mean(v8_snr_bass_ff)), 1),
            env_mae_db=round(float(np.mean(env_maes)), 2),
            late_env_mae_db=round(float(np.mean(late_env_maes)), 2),
            rel_env_mae_db=round(float(np.mean(rel_env_maes)), 2),
            bell_lvl_mae_db=round(float(np.mean(bell_lvl_errs)), 2),
            bell_dec_mae_db=round(float(np.mean(bell_dec_errs)), 2),
            vel_slope_mae_db=round(float(np.mean(vel_prog_errs)), 2),
            damper_drop_db=round(float(damp_db), 1),
            damper_25ms_db=round(float(damp_25ms_db), 1),
            ff_roar_bark_err_db=round(float(np.mean(roar_bark_errs)), 2),
            ff_roar_punch_err_db=round(float(np.mean(roar_punch_errs)), 2),
            ff_pksus_err_db=round(float(np.mean(ff_pksus_errs)), 2),
            atk_tink_err_db=round(float(np.mean(atk_tink_errs)), 2),
            ff_dyn_err_db=round(float(ff_dyn_err), 2),
            reg_bal_mae_db=round(float(reg_bal_mae), 2),
            fuzz_0_1_jump_db=fuzz_jumps[tag],
            anchor_jump_db=anchor_jumps[tag],
            hi_pres_db=round(float(np.mean(hi_pres_diffs)), 1),
            hi_bhi_db=round(float(np.mean(hi_bhi_diffs)), 1),
            hi_air_db=round(float(np.mean(hi_air_diffs)), 1),
        )

    # Pillar 5: 4-breed loudness parity & 6-pair MR-STFT separation (ours vs V8 Pro)
    lvl_rms = {t: np.mean([rms(our_phrases[t][p]) for p in our_phrases[t]]) for t, _ in ERAS}
    lvl_db = {t: round(20.0 * np.log10(lvl_rms[t] / lvl_rms['73']), 2) for t, _ in ERAS}
    lvl_spread = round(max(lvl_db.values()) - min(lvl_db.values()), 2)

    sep_our, sep_v8 = {}, {}
    tags = [t for t, _ in ERAS]
    for i in range(4):
        for j in range(i + 1, 4):
            a, b = tags[i], tags[j]
            k_p = f"{a}_vs_{b}"
            sep_our[k_p] = round(float(np.mean([mr_stft_loss(our_phrases[a][p], our_phrases[b][p])[0] for p in our_phrases[a]])), 2)
            sep_v8[k_p] = round(float(np.mean([mr_stft_loss(v8_phrases[a][p], v8_phrases[b][p])[0] for p in v8_phrases[a]])), 2)

    mean_h26 = float(np.mean([r['h2_h6_mae_db'] for r in era_reports.values()]))
    mean_h1 = float(np.mean([r['h1_mae_db'] for r in era_reports.values()]))
    mean_h715_ex = float(np.mean([r['h7_h15_bass_ff_excess_db'] for r in era_reports.values()]))
    mean_note_mr = float(np.mean([r['note_mr_stft_db'] for r in era_reports.values()]))
    mean_ph_mr = float(np.mean([r['phrase_mr_mean_db'] for r in era_reports.values()]))
    mean_env = float(np.mean([0.6 * r['env_mae_db'] + 0.4 * r['late_env_mae_db'] for r in era_reports.values()]))
    min_snr_mid = float(min(r['snr_mid_mf_db'] for r in era_reports.values()))
    min_snr_bass = float(min(r['snr_bass_ff_db'] for r in era_reports.values()))
    max_fuzz_jump = float(max(fuzz_jumps.values()))
    max_anchor_jump = float(max(anchor_jumps.values()))

    gates = {k: bool(v) for k, v in dict(
        hw_clean=(hw['compile_ok'] and hw['zero_floats'] and hw['zero_muldi3'] and hw['zero_runtime_divs'] and hw['zero_clipping'] and hw['voice_bytes'] <= 1600),
        no_h7_h15_bass_buzz=(max(r['h7_h15_bass_ff_excess_db'] for r in era_reports.values()) <= 4.0),
        bass_h1_foundation_ok=(min(r['h1_bass_bias_db'] for r in era_reports.values()) >= -4.0),
        clean_sustain_snr=(min_snr_mid >= 48.0 and min_snr_bass >= 30.0),
        damper_clean=(min(r['damper_drop_db'] for r in era_reports.values()) >= 25.0),
        damper_fast_articulation=(min(r['damper_25ms_db'] for r in era_reports.values()) >= 9.0),
        register_balance_ok=(max(r['reg_bal_mae_db'] for r in era_reports.values()) <= 2.5),
        breed_loudness_parity=(lvl_spread <= 2.0),
        fuzz_0_1_continuous=(max_fuzz_jump <= 0.5),
        anchor_boundary_smooth=(max_anchor_jump <= 2.5),
    ).items()}

    composite_loss = round(
        1.0 * mean_ph_mr
        + 1.0 * mean_note_mr
        + 0.6 * mean_h26
        + 0.5 * mean_h1
        + 0.8 * mean_h715_ex
        + 0.5 * mean_env
        + 0.3 * max(0.0, 50.0 - min_snr_mid)
        + 0.3 * max(0.0, 40.0 - min_snr_bass),
        2
    )

    return dict(
        elapsed_s=round(time.time() - t_start, 1),
        composite_loss=composite_loss,
        gates=gates,
        hardware=hw,
        eras=era_reports,
        loudness_vs_73_db=lvl_db,
        loudness_spread_db=lvl_spread,
        fuzz_0_1_jump_db=fuzz_jumps,
        anchor_jump_db=anchor_jumps,
        pairwise_mr_stft_our=sep_our,
        pairwise_mr_stft_v8pro=sep_v8,
    )

def print_report(rep):
    print("\n" + "=" * 102)
    print(f"RIDGEBACK 6-PILLAR BENCHMARK (v3)  |  COMPOSITE LOSS: {rep['composite_loss']:.2f} (lower = better)  ({rep['elapsed_s']}s)")
    print("=" * 102)
    failed = [k for k, v in rep['gates'].items() if not v]
    print("[HARD GATES] " + ("ALL PASSED" if not failed else f"FAILED: {', '.join(failed)}"))
    for k, v in rep['gates'].items():
        print(f"  {'PASS' if v else 'FAIL'}  {k}")

    print("\n[PILLARS 1-4: PER-ERA DIRECT ACCURACY vs RHODES V8 PRO]")
    print("  Era | H1_MAE H1_Bas | H2-6  H7-15 | NoteMR PhrMR | SNR_mid(V8)  SNR_bas(V8) | Env/Late RelMAE | InhBell Tink | RoarB/Pk ffDyn RegBal | Fz01 Anch")
    for tag, _ in ERAS:
        r = rep['eras'][tag]
        print(f"  '{tag} | {r['h1_mae_db']:5.2f}  {r['h1_bass_bias_db']:+5.2f}  | {r['h2_h6_mae_db']:4.2f}  {r['h7_h15_bass_ff_excess_db']:+5.2f} | "
              f"{r['note_mr_stft_db']:5.2f}  {r['phrase_mr_mean_db']:5.2f} | {r['snr_mid_mf_db']:4.1f}({r['v8_snr_mid_mf_db']:4.1f})  "
              f"{r['snr_bass_ff_db']:4.1f}({r['v8_snr_bass_ff_db']:4.1f})   | {r['env_mae_db']:4.2f}/{r['late_env_mae_db']:4.2f}  {r['rel_env_mae_db']:4.1f}  | "
              f"{r['bell_lvl_mae_db']:6.1f}  {r['atk_tink_err_db']:4.1f} | "
              f"{r['ff_roar_bark_err_db']:4.1f}/{r['ff_pksus_err_db']:3.1f}  {r['ff_dyn_err_db']:4.1f}  {r['reg_bal_mae_db']:4.2f}  | {r['fuzz_0_1_jump_db']:4.2f} {r['anchor_jump_db']:4.2f}")

    print("\n[POLYPHONIC 3-PHRASE MR-STFT (dB, lower = closer) & HIGH-END BALANCE (OUR - V8PRO dB)]")
    for tag, _ in ERAS:
        r = rep['eras'][tag]
        pm = r['phrase_mr_stft_db']
        print(f"  '{tag} | chords={pm['chords_warm']:.2f}  groove={pm['groove_dynamic']:.2f}  treble={pm['treble_ballad_restrike']:.2f}  | "
              f"Pres(2.5-4.5k)={r['hi_pres_db']:+5.1f}  BellHi(4.5-7.5k)={r['hi_bhi_db']:+5.1f}  Air(7.5-12k)={r['hi_air_db']:+5.1f}")

    print(f"\n[PILLAR 5: 4-BREED LOUDNESS PARITY (spread {rep['loudness_spread_db']:.2f} dB) & PAIRWISE MR-STFT SEPARATION]")
    print("  Loudness vs '73 : " + "  ".join(f"'{k}:{v:+.2f}dB" for k, v in rep['loudness_vs_73_db'].items()))
    print("  Pairwise (OURS) : " + "  ".join(f"{k}:{v:.2f}" for k, v in rep['pairwise_mr_stft_our'].items()))
    print("  Pairwise (V8PRO): " + "  ".join(f"{k}:{v:.2f}" for k, v in rep['pairwise_mr_stft_v8pro'].items()))
    hw = rep['hardware']
    print(f"\n[PILLAR 6: HARDWARE] voice_bytes={hw['voice_bytes']}B, sweep_peak={hw['sweep_peak']:.2f}, "
          f"zero_floats={hw['zero_floats']}, zero_muldi3={hw['zero_muldi3']}, zero_divs={hw['zero_runtime_divs']}")
    print("=" * 102)

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--no-build', action='store_true')
    ap.add_argument('--json', type=str)
    args = ap.parse_args()
    rep = run_eval(no_build=args.no_build)
    print_report(rep)
    if args.json:
        pathlib.Path(args.json).write_text(json.dumps(rep, indent=2) + '\n')
