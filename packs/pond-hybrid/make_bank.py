#!/usr/bin/env python3
"""Build pond_hybrid.bin ("PND7" with embedded 05f waveguide + Bank-Valimaki bloom metadata):
  - 30 keys x 2 velocity layers (v09 mp phase-aligned to v13 f = 60 zones) of Accurate-Salamander V6.3
  - Adaptive register attack lengths (ZERO loops!):
      * Bass   (key <= 54): 789 ms (68 blocks, handoff 660..780 ms)
      * Mid    (55..71)   : 488 ms (42 blocks, handoff 380..480 ms)
      * Treble (key >= 72): 255 ms (22 blocks, handoff 185..250 ms)
  - Full 15-bit PCM (SHIFT = 1, -94.3 dBFS floor) -> ~5.5 MiB RAM, ~1.4 MiB squeezed!
  - Per-zone measured physical parameters (exact f1, 4-section stiffness allpass ap_a,
    calibrated loop_b, fundamental-band two-stage T60 prompt->late, wool-damper release,
    exact Q16 fractional delays D for delta in {-1, 0, +1}, and 5 in-place Bank-Valimaki
    unison bloom resonators + bass soundboard 0.5*f1 sub-mode with Magic-Circle coefficients).

    python3 make_bank.py [samples_dir] [pond_hybrid.bin]
"""
import argparse, math, os, struct
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

import salamander

RATE = 44100
BLOCK = 512
SHIFT = 1             # Full 15-bit linear PCM (-94.3 dBFS floor)
KEYS = list(range(21, 109, 3))
VELS = [9, 13]        # Layer 0 = v09 (mp), Layer 1 = v13 (f)
HEAD_WORDS = 8
ZONE_WORDS = 8
MAX_BLOOM = 6
N_AP = 4

HERE = os.path.dirname(os.path.abspath(__file__))
SHARED_SAMPLES = os.path.abspath(os.path.join(HERE, "..", "pond", ".accurate-salamander"))


def nominal(key):
    return 440.0 * 2 ** ((key - 69) / 12.0)


def attack_windows_for_zone(z):
    """Adaptive register attack lengths matching 05f (~1.4 MiB compressed total)."""
    if z <= 54:
        blocks = 68               # 34,816 frames = 789.5 ms
        n_atk = int(0.780 * RATE)
        seed  = int(0.660 * RATE)
    elif z <= 71:
        blocks = 42               # 21,504 frames = 487.6 ms
        n_atk = int(0.480 * RATE)
        seed  = int(0.380 * RATE)
    else:
        blocks = 22               # 11,264 frames = 255.4 ms
        n_atk = int(0.250 * RATE)
        seed  = int(0.185 * RATE)
    return blocks * BLOCK, n_atk, seed


def load_lr(folder, key, vel):
    sr, raw = wavfile.read(salamander.ensure_wav(folder, key, vel))
    x = raw.astype(np.float64) / 32768.0
    pk = float(np.max(np.abs(x))) + 1e-12
    at = int(np.argmax(np.max(np.abs(x), axis=1) > pk * 0.002))
    x = x[max(0, at - int(0.002 * sr)) :]
    if sr == 48000:
        x = resample_poly(x, 147, 160, axis=0)
    elif sr != RATE:
        raise ValueError(f"unexpected sample rate {sr}")
    x[:24] *= np.linspace(0.0, 1.0, 24)[:, None]
    return x


def align_layer(lr_mp, lr_f):
    """Align v09 onset phase to v13 over +/- 8 ms via Mid cross-correlation."""
    win = min(int(0.18 * RATE), len(lr_mp) - 400, len(lr_f) - 400)
    max_lag = int(0.008 * RATE)
    a = 0.5 * (lr_f[:win, 0] + lr_f[:win, 1])
    b = 0.5 * (lr_mp[:win, 0] + lr_mp[:win, 1])
    c0 = float(np.dot(a, b) / (float(np.linalg.norm(a)) * float(np.linalg.norm(b)) + 1e-12))

    best_lag, best_c = 0, c0
    mf = 0.5 * (lr_f[:, 0] + lr_f[:, 1])
    mm = 0.5 * (lr_mp[:, 0] + lr_mp[:, 1])
    for lag in range(-max_lag, max_lag + 1):
        if lag >= 0:
            s1, s2 = mf[lag : lag + win], mm[:win]
        else:
            s1, s2 = mf[:win], mm[-lag : -lag + win]
        c = float(np.dot(s1, s2) / (float(np.linalg.norm(s1)) * float(np.linalg.norm(s2)) + 1e-12))
        if c > best_c:
            best_c, best_lag = c, lag

    if best_lag > 0:
        aligned = np.concatenate([np.zeros((best_lag, 2), dtype=np.float64), lr_mp], axis=0)
    elif best_lag < 0:
        aligned = lr_mp[-best_lag:].copy()
        aligned[:24] *= np.linspace(0.0, 1.0, 24)[:, None]
    else:
        aligned = lr_mp.copy()
    return aligned, best_lag, c0, best_c


def exact_loop_delay_no_dc(f0, n_ap, ap_a, loop_b):
    """Exact fractional delay D (samples) so total loop phase at f0 equals exactly -2*pi."""
    w0 = 2.0 * np.pi * f0 / RATE
    z = np.exp(-1j * w0)
    H_ap = ((ap_a + z) / (1.0 + ap_a * z)) ** n_ap
    H_lp = (1.0 - loop_b) + loop_b * z
    # Phase of a single 1st-order allpass with a < 0 is in (-pi, 0), so sum per section cleanly
    phi_one = float(np.angle((ap_a + z) / (1.0 + ap_a * z)))
    if phi_one > 0:
        phi_one -= 2.0 * np.pi
    phi_lp = float(np.angle(H_lp))
    if phi_lp > 0:
        phi_lp -= 2.0 * np.pi
    pd = -(n_ap * phi_one + phi_lp) / w0
    D = RATE / f0 - pd
    return max(4.0, min(2040.0, float(D)))


def measure_zone_05f(x_f, key, seed_b):
    """Exact 05f acoustic parameter extraction: f1, 4-section ap_a, loop_b, fundamental-band T60_p & T60_l."""
    m = 0.5 * (x_f[:, 0] + x_f[:, 1])
    f_nom = nominal(key)

    N = 32768
    s0 = min(int(0.14 * RATE), max(0, len(m) - N))
    W = np.abs(np.fft.rfft(m[s0 : s0 + N] * np.hanning(N)))
    f = np.fft.rfftfreq(N, 1.0 / RATE)

    def pk_near(ft, bw=0.04):
        idx = np.where((f >= ft * (1.0 - bw)) & (f <= ft * (1.0 + bw)))[0]
        if len(idx) == 0:
            return ft, 0.0
        j = idx[np.argmax(W[idx])]
        if 0 < j < len(W) - 1:
            a, b, c = np.log(W[j - 1] + 1e-12), np.log(W[j] + 1e-12), np.log(W[j + 1] + 1e-12)
            d = float(np.clip(0.5 * (a - c) / (a - 2.0 * b + c + 1e-12), -0.5, 0.5))
            return float(f[j] + d * (f[1] - f[0])), float(W[j])
        return float(f[j]), float(W[j])

    f1, a1 = pk_near(f_nom, 0.04)
    f2, a2 = pk_near(2.0 * f_nom, 0.04)
    if key <= 40 and a2 > a1 * 2.5:
        f1 = f2 / 2.0005
    # Safety clamp so very extreme A0/C8 never jump an octave
    if not (0.95 * f_nom <= f1 <= 1.05 * f_nom):
        f1 = f_nom

    partials = []
    for n in range(2, 13):
        if n * f1 > 7500.0:
            break
        fn_g, an = pk_near(n * f1 * (1.0 + 0.00008 * n * n), 0.035)
        if an > max(a1, a2) * 0.025 and fn_g >= n * f1 * 0.996:
            partials.append((n, fn_g))

    w0 = 2.0 * np.pi * f1 / RATE
    best_a, best_err = -0.05, 1e9
    for a in np.linspace(-0.76, -0.01, 151):
        def ap_pd(w):
            z = np.exp(-1j * w)
            phi = float(np.angle((a + z) / (1.0 + a * z)))
            if phi > 0:
                phi -= 2.0 * np.pi
            return -phi / w
        D0 = RATE / f1 - N_AP * ap_pd(w0)
        if D0 < 4.0:
            continue
        err = 0.0
        for (n, fn_target) in partials:
            wn = 2.0 * np.pi * fn_target / RATE
            fn_got = n * RATE / (D0 + N_AP * ap_pd(wn))
            ce = 1200.0 * math.log2(fn_got / fn_target)
            err += (ce * ce) / math.sqrt(n)
        if err < best_err:
            best_err, best_a = err, float(a)
    if not partials:
        best_a = -0.02

    # Fundamental-band two-stage T60 measurement (05f)
    Nf = 16384
    win_f = np.hanning(Nf)
    ff = np.fft.rfftfreq(Nf, 1.0 / RATE)
    f_lo = max(22.0, f1 * 0.72)
    f_hi = f1 * (1.42 if key >= 42 else 2.25)
    msk = (ff >= f_lo) & (ff <= f_hi)

    def fdb(t):
        a0 = min(max(0, int(t * RATE)), max(0, len(m) - Nf - 1))
        seg = m[a0 : a0 + Nf]
        if len(seg) < Nf:
            seg = np.pad(seg, (0, Nf - len(seg)))
        P = np.abs(np.fft.rfft(seg * win_f)) ** 2
        return 10.0 * np.log10(P[msk].sum() + 1e-20)

    t0 = seed_b / float(RATE)
    if key >= 75:
        t1, t2 = t0 + 0.30, t0 + 0.85
        e0, e1, e2 = fdb(t0), fdb(t1), fdb(t2)
        t60_p = float(np.clip(60.0 / max(10.0, (e0 - e1) / (t1 - t0)), 0.75, 3.2))
        t60_l = float(np.clip(60.0 / max(6.0,  (e1 - e2) / (t2 - t1)), max(t60_p * 1.1, 1.4), 5.0))
    else:
        t1, t2 = t0 + 0.65, t0 + 2.10
        e0, e1, e2 = fdb(t0), fdb(t1), fdb(t2)
        t60_p = float(np.clip(60.0 / max(3.0, (e0 - e1) / (t1 - t0)), 1.5, 11.0))
        t60_l = float(np.clip(60.0 / max(2.2, (e1 - e2) / (t2 - t1)), max(t60_p * 1.15, 4.0), 18.0))

    # Calibrated 1-pole loop damping b (0.85x of raw upper-band rolloff, per 05f)
    def band_db(t_start, fl, fh):
        a0 = min(max(0, int(t_start * RATE)), max(0, len(m) - Nf - 1))
        seg = m[a0 : a0 + Nf]
        if len(seg) < Nf:
            seg = np.pad(seg, (0, Nf - len(seg)))
        P = np.abs(np.fft.rfft(seg * win_f)) ** 2
        return 10.0 * np.log10(P[(ff >= fl) & (ff < fh)].sum() + 1e-20)

    f_hi_b = min(6500.0, max(900.0, 4.5 * f1))
    extra_db_s = max(2.0, ((band_db(0.16, f_hi_b * 0.65, f_hi_b * 1.5) - band_db(0.75, f_hi_b * 0.65, f_hi_b * 1.5))
                           - (band_db(0.16, f1 * 0.7, f1 * 1.4) - band_db(0.75, f1 * 0.7, f1 * 1.4))) / 0.59)
    w_hi = 2.0 * np.pi * f_hi_b / RATE
    denom = max(1e-6, 8.686 * f1 * (1.0 - math.cos(w_hi)))
    b_est = extra_db_s / denom
    b_floor = float(np.interp(key, [21, 48, 60, 72, 84, 96], [0.08, 0.055, 0.040, 0.024, 0.015, 0.011]))
    b_ceil  = float(np.interp(key, [21, 48, 60, 72, 84, 96], [0.18, 0.130, 0.090, 0.055, 0.034, 0.024]))
    loop_b = float(np.clip(b_est, b_floor, b_ceil)) * 0.85

    return dict(f1=f1, ap_a=best_a, t60_p=t60_p, t60_l=t60_l, loop_b=loop_b)


def extract_bloom_05f(x_mp, x_f, key, f1, seed_end, t60_l, peak_mp, peak_f):
    """5 in-place Bank-Valimaki unison bloom resonators + 1 bass soundboard sub-mode (0.5*f1).
    Phasors are stored normalized to each layer's PCM scale (30000 = peak) so the voice applies
    the exact same level_q12 to both attack/waveguide and bloom!
    """
    win_half = max(int(0.028 * RATE), int(round(3.5 * RATE / f1)))
    win_half = min(win_half, seed_end - 16, len(x_f) - seed_end - 16, len(x_mp) - seed_end - 16)
    n_idx = np.arange(-win_half, win_half + 1, dtype=np.float64)
    win = np.hanning(len(n_idx))
    w_sum = float(np.sum(win))

    segL_m = x_mp[seed_end - win_half : seed_end + win_half + 1, 0] / peak_mp
    segR_m = x_mp[seed_end - win_half : seed_end + win_half + 1, 1] / peak_mp
    segL_f = x_f [seed_end - win_half : seed_end + win_half + 1, 0] / peak_f
    segR_f = x_f [seed_end - win_half : seed_end + win_half + 1, 1] / peak_f

    beat_hzs = [+0.31, -0.53, +0.71, -0.92, +1.18]
    scales   = [0.22,   0.25,  0.24,  0.22,  0.18]
    phases   = [1.9,    2.4,   1.5,   2.7,   1.8]
    tau_base = float(np.clip(t60_l / 6.908, 0.50, 2.2))

    modes = []
    for idx_n, n in enumerate([1, 2, 3, 4, 5]):
        fn = n * f1 * (1.0 + 0.00010 * n * n)
        if fn > 2400.0:
            continue
        wm = 2.0 * np.pi * fn / RATE
        ej = np.exp(-1j * wm * n_idx)
        cLm = (2.0 / w_sum) * np.sum(segL_m * win * ej)
        cRm = (2.0 / w_sum) * np.sum(segR_m * win * ej)
        cLf = (2.0 / w_sum) * np.sum(segL_f * win * ej)
        cRf = (2.0 / w_sum) * np.sum(segR_f * win * ej)

        wm_det = 2.0 * np.pi * (fn + beat_hzs[idx_n]) / RATE
        tau_n = tau_base / (1.0 + 0.34 * (n - 1))
        rm = math.exp(-1.0 / (tau_n * RATE))
        tau_d = float(np.interp(key, [21, 48, 72, 96], [0.15, 0.11, 0.08, 0.05])) / (1.0 + 0.15 * (n - 1))
        rdm = math.exp(-1.0 / (max(0.012, tau_d) * RATE))

        rot = np.exp(1j * phases[idx_n]) * scales[idx_n]
        cLm *= rot; cRm *= rot
        cLf *= rot; cRf *= rot
        modes.append((wm_det, rm, rdm, cLm, cRm, cLf, cRf))

    # Optional 6th mode: gentle bass soundboard sympathetic sub-fundamental (42 <= key <= 63)
    if 42 <= key <= 63 and len(modes) < MAX_BLOOM:
        f_sub = max(55.0, 0.5 * f1)
        wh = min(int(0.045 * RATE), seed_end - 16, len(x_f) - seed_end - 16, len(x_mp) - seed_end - 16)
        ni = np.arange(-wh, wh + 1, dtype=np.float64)
        w2 = np.hanning(len(ni))
        ws2 = float(np.sum(w2))
        wm = 2.0 * np.pi * f_sub / RATE
        ej = np.exp(-1j * wm * ni)
        cLm = (2.0 / ws2) * np.sum((x_mp[seed_end - wh : seed_end + wh + 1, 0] / peak_mp) * w2 * ej)
        cRm = (2.0 / ws2) * np.sum((x_mp[seed_end - wh : seed_end + wh + 1, 1] / peak_mp) * w2 * ej)
        cLf = (2.0 / ws2) * np.sum((x_f [seed_end - wh : seed_end + wh + 1, 0] / peak_f ) * w2 * ej)
        cRf = (2.0 / ws2) * np.sum((x_f [seed_end - wh : seed_end + wh + 1, 1] / peak_f ) * w2 * ej)
        rm = math.exp(-1.0 / (0.85 * RATE))
        rdm = math.exp(-1.0 / (0.14 * RATE))
        modes.append((wm, rm, rdm, cLm, cRm, cLf, cRf))

    return modes


def pack_attack_zone(lr, total_frames, gain_boost=1.0):
    """Quantize M/S attack PCM to 15-bit (SHIFT = 1), ZERO loops, matching PND7 guard layout."""
    if len(lr) < total_frames:
        lr = np.pad(lr, ((0, total_frames - len(lr)), (0, 0)))
    lr = lr[:total_frames]
    mid = 0.5 * (lr[:, 0] + lr[:, 1])
    side = 0.5 * (lr[:, 0] - lr[:, 1])
    ms = np.stack([mid, side], axis=1)

    peak = float(np.abs(ms).max()) + 1e-12
    step = 1 << SHIFT
    qmax = 32767 >> SHIFT
    qmin = -(32768 >> SHIFT)
    q = np.clip(np.round(ms / peak * (30000.0 / step)), qmin, qmax).astype(np.int32)
    pcm = (q << SHIFT).astype(np.int16)

    guard_pre = np.zeros((1, 2), dtype=np.int16)
    guard_post = np.zeros((4, 2), dtype=np.int16)
    zone_pcm = np.concatenate([guard_pre, pcm, guard_post], axis=0)
    level_q12 = min(8192, max(1, int(round(peak * gain_boost * 1.05 * 4096.0))))
    return zone_pcm.astype("<i2").tobytes(), peak, level_q12


def pack_hybrid_meta(key, n_atk, seed_b, zm, modes):
    """Pack HybridZoneMeta struct (384 bytes, little-endian, matching pond_sound.h bit-for-bit)."""
    ap_a_q15 = int(np.clip(round(zm["ap_a"] * 32768.0), -32000, 32000))
    loop_b = zm["loop_b"]
    loop_b_q15 = int(np.clip(round(loop_b * 32768.0), 0, 30000))
    damp_b = float(min(0.55, loop_b + 0.20))
    damp_b_q15 = int(np.clip(round(damp_b * 32768.0), 0, 30000))
    n_bloom = len(modes)

    buf = bytearray()
    buf += struct.pack("<IIiiiI", seed_b, n_atk, ap_a_q15, loop_b_q15, damp_b_q15, n_bloom)

    # 3 nearest semitones: delta = -1, 0, +1
    for delta in (-1, 0, +1):
        k_play = int(np.clip(key + delta, 21, 108))
        ratio = 2.0 ** (delta / 12.0)
        f0 = zm["f1"] * ratio
        w0 = 2.0 * np.pi * f0 / RATE
        mag_lp_f0 = abs((1.0 - loop_b) + loop_b * np.exp(-1j * w0))

        g_fast = float(min(0.99984, (10.0 ** (-3.0 / (f0 * zm["t60_p"]))) / max(0.92, mag_lp_f0)))
        g_slow = float(min(0.99990, (10.0 ** (-3.0 / (f0 * zm["t60_l"]))) / max(0.92, mag_lp_f0)))
        D = exact_loop_delay_no_dc(f0, N_AP, zm["ap_a"], loop_b)

        t60_damp = float(np.interp(k_play, [21, 48, 72, 96], [0.32, 0.23, 0.16, 0.11]))
        mag_d = abs((1.0 - damp_b) + damp_b * np.exp(-1j * w0))
        damp_g = float(np.clip((10.0 ** (-3.0 / (f0 * t60_damp))) / max(0.85, mag_d), 0.72, 0.988))

        D_q16 = int(round(D * 65536.0))
        loss_fast_q24 = int(np.clip(round((1.0 - g_fast) * (1 << 24)), 1, 16000000))
        loss_slow_q24 = int(np.clip(round((1.0 - g_slow) * (1 << 24)), 1, 16000000))
        loss_damp_q24 = int(np.clip(round((1.0 - damp_g) * (1 << 24)), 1, 16000000))
        n_atk_s = max(64, int(round(n_atk / ratio)))
        seed_s  = max(32, int(round(seed_b / ratio)))
        xfade_len = max(1, n_atk_s - seed_s)
        xfade_step_q16 = int(round((512.0 * 65536.0) / xfade_len))

        eps_arr = [0] * MAX_BLOOM
        r64_arr = [0] * MAX_BLOOM
        rd64_arr = [0] * MAX_BLOOM
        for m in range(n_bloom):
            wm, rm, rdm = modes[m][0] * ratio, modes[m][1] ** ratio, modes[m][2] ** ratio
            # Half-rate (22.05 kHz) Magic-Circle eps = 2*sin(w_44k) in Q15 (exact for all f <= 2600 Hz, < 22000!)
            eps = 2.0 * math.sin(wm)
            eps_arr[m] = int(np.clip(round(eps * 32768.0), 1, 32767))
            r64_arr[m] = int(np.clip(round((rm ** 64) * 32768.0), 0, 32767))
            rd64_arr[m] = int(np.clip(round((rdm ** 64) * 32768.0), 0, 32767))

        buf += struct.pack("<IiiiIII", D_q16, loss_fast_q24, loss_slow_q24, loss_damp_q24, seed_s, n_atk_s, xfade_step_q16)
        buf += struct.pack("<6I", *eps_arr)
        buf += struct.pack("<6I", *r64_arr)
        buf += struct.pack("<6I", *rd64_arr)

    # Initial Magic-Circle phasors for layer 0 (v09) and layer 1 (v13)
    # Exact Gordon-Smith Magic Circle: x_n = A*cos(w*n+phi), y_n = -A*sin(w*(n+0.5)+phi)
    # => x_0 = Re(c),  y_0 = -Im(c)*cos(w/2) - Re(c)*sin(w/2)
    for layer in (0, 1):
        reL = [0] * MAX_BLOOM
        imL = [0] * MAX_BLOOM
        reR = [0] * MAX_BLOOM
        imR = [0] * MAX_BLOOM
        for m in range(n_bloom):
            wm = modes[m][0]
            cL = modes[m][3] if layer == 0 else modes[m][5]
            cR = modes[m][4] if layer == 0 else modes[m][6]
            sw = math.sin(wm)
            cw = math.cos(wm)
            xL = cL.real
            yL = -cL.imag * cw - xL * sw
            xR = cR.real
            yR = -cR.imag * cw - xR * sw
            # Scale to 30000 (matching PCM normalization: 1.0 peak = 30000!)
            reL[m] = int(np.clip(round(xL * 30000.0), -32767, 32767))
            imL[m] = int(np.clip(round(yL * 30000.0), -32767, 32767))
            reR[m] = int(np.clip(round(xR * 30000.0), -32767, 32767))
            imR[m] = int(np.clip(round(yR * 30000.0), -32767, 32767))
        buf += struct.pack("<6h6h6h6h", *reL, *imL, *reR, *imR)

    assert len(buf) == 420, f"expected 420 B, got {len(buf)}"
    return bytes(buf)


def main():
    default_samples = SHARED_SAMPLES if os.path.isdir(SHARED_SAMPLES) else salamander.DEFAULT_DIR
    ap = argparse.ArgumentParser()
    ap.add_argument("samples", nargs="?", default=default_samples)
    ap.add_argument("out", nargs="?", default=os.path.join(HERE, "pond_hybrid.bin"))
    args = ap.parse_args()

    pairs = [(k, v) for v in VELS for k in KEYS]
    salamander.prefetch(args.samples, pairs)

    raw_mp, raw_f = {}, {}
    for key in KEYS:
        lr_f = load_lr(args.samples, key, 13)
        lr_mp = load_lr(args.samples, key, 9)
        lr_mp_al, lag, c0, c1 = align_layer(lr_mp, lr_f)
        raw_mp[key] = lr_mp_al
        raw_f[key] = lr_f

    total_zones = len(KEYS) * len(VELS)
    meta_offset = (HEAD_WORDS + total_zones * ZONE_WORDS) * 4
    meta_bytes = len(KEYS) * 420
    pcm_start = meta_offset + meta_bytes

    # Pack attacks first (measuring peaks for normalized bloom phasors)
    pcm_blobs = {}
    peaks = {}
    levels = {}
    frames_map = {}
    seed_map = {}
    natk_map = {}

    for key in KEYS:
        z_frames, n_atk, seed_b = attack_windows_for_zone(key)
        frames_map[key] = z_frames
        natk_map[key] = n_atk
        seed_map[key] = seed_b
        for vel in VELS:
            lr = raw_mp[key] if vel == 9 else raw_f[key]
            boost = 1.15 if vel == 9 else 1.0
            blob, pk, lvl = pack_attack_zone(lr, z_frames, gain_boost=boost)
            pcm_blobs[(vel, key)] = blob
            peaks[(vel, key)] = pk
            levels[(vel, key)] = lvl

    # Build HybridZoneMeta table for all 30 base keys
    meta_table = bytearray()
    for key in KEYS:
        n_atk, seed_b = natk_map[key], seed_map[key]
        zm = measure_zone_05f(raw_f[key], key, seed_b)
        modes = extract_bloom_05f(
            raw_mp[key], raw_f[key], key, zm["f1"], seed_b, zm["t60_l"],
            peaks[(9, key)], peaks[(13, key)],
        )
        meta_table += pack_hybrid_meta(key, n_atk, seed_b, zm, modes)
        print(
            f"key {key:3d} ({salamander.note_name(key):3s}) | atk={n_atk*1000//RATE:3d}ms "
            f"f1={zm['f1']:6.1f}Hz ap_a={zm['ap_a']:+.3f} b={zm['loop_b']:.3f} "
            f"T60={zm['t60_p']:4.2f}->{zm['t60_l']:4.2f}s bloom={len(modes)}"
        )

    zones = []
    data = bytearray()
    for layer_idx, vel in enumerate(VELS):
        for key in KEYS:
            blob = pcm_blobs[(vel, key)]
            off = pcm_start + len(data)
            data.extend(blob)
            pitch_const = int(round(88200.0 * 65536.0 / nominal(key)))
            zones += [key, pitch_const, off, frames_map[key], seed_map[key], 0, levels[(vel, key)], layer_idx]

    total = pcm_start + len(data)
    head = struct.pack("<4s7I", b"PND7", 7, total_zones, total, SHIFT, len(VELS), meta_offset, pcm_start)
    with open(args.out, "wb") as f:
        f.write(head + struct.pack(f"<{len(zones)}I", *zones) + meta_table + data)
    print(f"Wrote {args.out}: {total:,} bytes ({total / (1024 * 1024):.2f} MiB), {total_zones} attack zones + {len(meta_table):,} B waveguide metadata")


if __name__ == "__main__":
    main()
