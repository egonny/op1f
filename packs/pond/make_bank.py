#!/usr/bin/env python3
"""Build pond.bin ("PND7"): 30 keys x 2 velocity layers (v09 mp + v13 f = 60 zones)
of Accurate-Salamander V6.3 studio recordings at native 44,100 Hz stereo Mid/Side
15-bit PCM (-94.3 dBFS floor) with onset phase-alignment and seamless natural-decay loops.

    python3 make_bank.py [samples_dir] [pond.bin]

Layout (compatible with PNDZ v7 squeezer & pond_unpack.h without changes):
  - head: magic="PND7", version=7, zones=60, total_bytes, shift=1, layers=2, 0, 0
  - zones 0..29 : v09 (mp) for KEYS = 21..108 step 3 (phase-aligned to v13)
  - zones 30..59: v13 (f)  for KEYS = 21..108 step 3
"""
import argparse, os, struct
import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

import salamander

RATE = 44100
BLOCK = 512
SHIFT = 2             # 14-bit linear PCM (-88.3 dBFS floor, >22 dB below mic room floor)
KEYS = list(range(21, 109, 3))
VELS = [9, 13]        # Layer 0 = v09 (mp), Layer 1 = v13 (f)
HEAD_WORDS = 8        # magic="PND7", version=7, zones, total_bytes, shift, layers, 0, 0
ZONE_WORDS = 8        # key, pitch_const, offset, frames, loop_start, loop_ratio_q15, level_q12, 0


def nominal(key):
    return 440.0 * 2 ** ((key - 69) / 12)


def seconds(key):
    # Sized so 60 zones (30 x 2 layers) unpack to ~15.1 MiB (< 16 MiB RAM limit)
    # and squeeze to ~3.4-3.8 MiB (< 4.00 MiB .pack limit).
    return float(np.interp(
        key,
        [21,   36,   48,   60,   72,   78,   84,   96,   108],
        [2.05, 2.25, 2.40, 2.10, 1.65, 1.25, 0.90, 0.65, 0.50],
    ))


def loop_points(x, max_blocks):
    """Search start and end (last 10 blocks) for an exact-phase, smooth crossfade loop."""
    span = int(0.08 * RATE)
    first = max(int(max_blocks * 0.52), (span // BLOCK) + 2)
    min_loop = max(int(0.42 * RATE / BLOCK), int(max_blocks * 0.24))
    if first + min_loop + 1 >= max_blocks:
        first = max((span // BLOCK) + 2, max_blocks // 2)
        min_loop = max(4, (max_blocks - first) // 2)
    best = (-9.0, first, max_blocks)
    for last in range(max(first + min_loop + 1, max_blocks - 10), max_blocks + 1):
        end = last * BLOCK
        tail = x[end - span : end]
        tn = float(np.linalg.norm(tail)) + 1e-12
        for start in range(first, last - min_loop):
            s = start * BLOCK
            a = x[s - span : s]
            match = float((a * tail).sum() / (float(np.linalg.norm(a)) * tn + 1e-12))
            score = match + 0.03 * (last - start) / max(1, max_blocks - first)
            if score > best[0]:
                best = (score, start, last)
    return best


def load_ms(folder, key, vel):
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
    mid = (x[:, 0] + x[:, 1]) * 0.5
    side = (x[:, 0] - x[:, 1]) * 0.5
    return np.stack([mid, side], 1)


def align_layer(ms_mp, ms_f):
    """Align v09 onset phase to v13 via cross-correlation over +/- 8 ms so blending/switching is phase-coherent."""
    win = min(int(0.18 * RATE), len(ms_mp) - 400, len(ms_f) - 400)
    max_lag = int(0.008 * RATE)
    a = ms_f[:win, 0]
    b = ms_mp[:win, 0]
    na = float(np.linalg.norm(a)) + 1e-12
    nb = float(np.linalg.norm(b)) + 1e-12
    c0 = float(np.dot(a, b) / (na * nb))

    best_lag, best_c = 0, c0
    for lag in range(-max_lag, max_lag + 1):
        if lag >= 0:
            s1 = ms_f[lag : lag + win, 0]
            s2 = ms_mp[:win, 0]
        else:
            s1 = ms_f[:win, 0]
            s2 = ms_mp[-lag : -lag + win, 0]
        c = float(np.dot(s1, s2) / (float(np.linalg.norm(s1)) * float(np.linalg.norm(s2)) + 1e-12))
        if c > best_c:
            best_c = c
            best_lag = lag

    if best_lag > 0:
        pad = np.zeros((best_lag, 2), dtype=np.float64)
        aligned = np.concatenate([pad, ms_mp], axis=0)
    elif best_lag < 0:
        aligned = ms_mp[-best_lag:].copy()
        aligned[:24] *= np.linspace(0.0, 1.0, 24)[:, None]
    else:
        aligned = ms_mp.copy()
    return aligned, best_lag, c0, best_c


def pack_zone(ms, length, gain_boost=1.0):
    max_blocks = max(16, int(length * RATE / BLOCK))
    need = max_blocks * BLOCK
    if len(ms) < need:
        ms = np.pad(ms, ((0, need - len(ms)), (0, 0)))
    ms = ms[:need].copy()

    score, start_b, blocks = loop_points(ms, max_blocks)
    frames = blocks * BLOCK
    loop_start = start_b * BLOCK
    ms = ms[:frames].copy()

    mixlen = min(int(0.22 * RATE), (frames - loop_start) // 2, loop_start)
    out_s = ms[frames - mixlen : frames].copy()
    in_raw = ms[loop_start - mixlen : loop_start].copy()
    rms_out = float(np.sqrt(np.mean(out_s ** 2))) + 1e-12
    rms_in = float(np.sqrt(np.mean(in_raw ** 2))) + 1e-12
    ratio = float(np.clip(rms_out / rms_in, 0.15, 0.992))
    loop_ratio = int(round(ratio * 32768.0))
    ratio_exact = loop_ratio / 32768.0

    into = in_raw * ratio_exact
    r = float(np.clip((into * out_s).sum() / (float(np.linalg.norm(into)) * float(np.linalg.norm(out_s)) + 1e-12), 0.0, 1.0))
    ramp = 0.5 - 0.5 * np.cos(np.pi * (np.arange(mixlen)[:, None] + 0.5) / mixlen)
    ms[frames - mixlen : frames] = (out_s * (1.0 - ramp) + into * ramp) / np.sqrt(
        (1.0 - ramp) ** 2 + ramp ** 2 + 2.0 * r * ramp * (1.0 - ramp)
    )

    peak = float(np.abs(ms).max()) + 1e-12
    step = 1 << SHIFT
    qmax = 32767 >> SHIFT
    qmin = -(32768 >> SHIFT)
    q = np.clip(np.round(ms / peak * (30000.0 / step)), qmin, qmax).astype(np.int32)
    pcm = (q << SHIFT).astype(np.int16)

    # 1 leading zero guard frame + N active frames + 4 loop-wrapped guard frames
    guard_pre = np.zeros((1, 2), dtype=np.int16)
    guard_post = np.clip(
        (pcm[loop_start : loop_start + 4].astype(np.int32) * loop_ratio + 16384) >> 15,
        -32768,
        32767,
    ).astype(np.int16)
    zone_pcm = np.concatenate([guard_pre, pcm, guard_post], axis=0)
    level_q12 = min(8192, max(1, int(round(peak * gain_boost * 1.05 * 4096.0))))
    return zone_pcm.astype("<i2").tobytes(), frames, loop_start, loop_ratio, level_q12, score


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("samples", nargs="?", default=salamander.DEFAULT_DIR,
                    help="Directory containing Accurate-Salamander V6.3 48 kHz recordings")
    ap.add_argument("out", nargs="?", default=os.path.join(here, "pond.bin"))
    args = ap.parse_args()

    pairs = [(k, v) for v in VELS for k in KEYS]
    salamander.prefetch(args.samples, pairs)

    # Load and phase-align v09 to v13 per key
    raw_mp, raw_f = {}, {}
    for key in KEYS:
        ms_f = load_ms(args.samples, key, 13)
        ms_mp = load_ms(args.samples, key, 9)
        ms_mp_al, lag, c0, c1 = align_layer(ms_mp, ms_f)
        raw_mp[key] = ms_mp_al
        raw_f[key] = ms_f
        print(f"align key {key:3d} ({salamander.note_name(key):3s}): lag={lag:+4d} smp  corr {c0:+.3f} -> {c1:+.3f}")

    total_zones = len(KEYS) * len(VELS)
    start_off = (HEAD_WORDS + total_zones * ZONE_WORDS) * 4
    zones = []
    data = bytearray()
    matches = []

    for layer_idx, vel in enumerate(VELS):
        gain_boost = 1.15 if vel == 9 else 1.0
        for key in KEYS:
            ms = raw_mp[key] if vel == 9 else raw_f[key]
            body, frames, loop_start, loop_ratio, level_q12, score = pack_zone(ms, seconds(key), gain_boost=gain_boost)
            off = start_off + len(data)
            data.extend(body)
            pitch_const = int(round(88200.0 * 65536.0 / nominal(key)))
            zones += [key, pitch_const, off, frames, loop_start, loop_ratio, level_q12, layer_idx]
            matches.append(score)

    total = start_off + len(data)
    head = struct.pack("<4s7I", b"PND7", 7, total_zones, total, SHIFT, len(VELS), 0, 0)
    with open(args.out, "wb") as f:
        f.write(head + struct.pack(f"<{len(zones)}I", *zones) + data)
    print(f"Wrote {args.out}: {total:,} bytes ({total / (1024 * 1024):.2f} MiB), {total_zones} zones, med_match={np.median(matches):.2f}")


if __name__ == "__main__":
    main()
