#!/usr/bin/env python3
"""Build pond.bin ("PND6"): 30 zones of Salamander Grand Piano v13 studio recordings,
stored as Mid/Side stereo with 8-bit signed 4-tap LPC and direct 12 kHz tails.

    python3 make_bank.py [salamander_dir] [pond.bin]

If salamander_dir is omitted (or missing files), the 30 needed v13 Salamander
recordings are fetched automatically into `.salamander/` and decoded via ffmpeg.
"""
import argparse, ctypes, os, struct, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile
from scipy.ndimage import maximum_filter1d
from scipy.signal import fftconvolve, firwin, resample_poly

import salamander

RATE = 24000
BLOCK = 480
HALF_BLOCK = 240
MARKED = 4
BLOCK_HEAD = 20
FINE = 6.5            # 8-bit LPC precision: ~2-3% audible noise even at felt=0
SHAPE = (0.8, 0.7)
KEYS = list(range(21, 109, 3))
FADE_DB = 0.375
HEAD_WORDS = 8        # magic="PND6", version=6, zones, total_bytes, 0, 0, 0, 0
ZONE_WORDS = 8        # key, pitch_const, offset, blocks, loop, slope, level, last_fade + 256*turn

LOW = firwin(63, 5000, fs=RATE)
PACK = None


def nominal(key):
    return 440.0 * 2 ** ((key - 69) / 12)


def tuning(x, sr, key):
    guess, n, size = nominal(key), min(len(x), int(sr * 1.6)), 1 << 19
    spectrum = np.abs(np.fft.rfft(x[:n] * np.hanning(n), size))
    best = (0.0, 0.0)
    for c in np.arange(-70, 70, 0.5):
        f, total = guess * 2 ** (c / 1200), 0.0
        for h in range(1, 5 if guess < 800 else 2):
            at = int(round(f * h * np.sqrt(1 + 0.0004 * h * h) * size / sr))
            if at < len(spectrum):
                total += spectrum[at] / h
        best = max(best, (total, c))
    return best[1]


def onset(x):
    return int(np.argmax(np.abs(x) > np.abs(x[: len(x) // 2]).max() * 0.05))


def fade_of(x, blocks):
    size = int(0.045 * RATE)
    wave = np.abs(x).max(1)
    top = maximum_filter1d(wave, size)
    top[: np.argmax(wave[: RATE // 4]) + 1] = wave[: RATE // 4].max()
    window = np.hanning(size)
    soft = np.convolve(np.pad(top, size, mode="edge"), window / window.sum(), "same")[size:-size]
    edges = np.minimum(np.arange(blocks + 1) * BLOCK, len(x) - 1)
    return 20 * np.log10(np.maximum(soft[edges], 1e-7))


def loop_points(x, first, max_blocks):
    """Search both start and end (last 8 blocks) for an exact-phase, long smooth loop."""
    span = int(0.12 * RATE)
    min_loop = int(min(1.05, max_blocks * 0.02 * 0.28) * RATE / BLOCK)
    best = (-9.0, first, max_blocks)
    for last in range(max(first + min_loop + 1, max_blocks - 8), max_blocks + 1):
        end = last * BLOCK
        tail = x[end - span:end]
        tn = np.linalg.norm(tail) + 1e-12
        for start in range(first, last - min_loop):
            a = x[start * BLOCK - span:start * BLOCK]
            match = float((a * tail).sum() / (np.linalg.norm(a) * tn + 1e-12))
            score = match + 0.04 * (last - start) / max(1, max_blocks - first)
            if score > best[0]:
                best = (score, start, last)
    return best


def no_highs(x):
    return np.stack([fftconvolve(x[:, ch], LOW, "same") for ch in range(2)], 1)


def turn_of(pcm, gain, start, key):
    """Earliest block after attack where >5 kHz energy is negligible, for clean 12 kHz tails."""
    if key >= 93:
        return len(pcm) // BLOCK
    wave = pcm * gain[:, None] / (np.abs(pcm).max() + 1e-12)
    diff = wave - no_highs(wave)
    peak_p = float(np.mean(wave[:RATE // 4] ** 2)) + 1e-12
    blocks = len(pcm) // BLOCK
    min_b = int(round(np.interp(key, [21, 48, 72, 90], [18, 22, 26, 30])))
    max_b = int(round(np.interp(key, [21, 48, 72, 90], [32, 42, 50, 60])))
    last_hi = min_b
    for b in range(min(blocks, max_b)):
        s = b * BLOCK
        w_blk = wave[s:s + BLOCK]
        d_blk = diff[s:s + BLOCK]
        p_w = float(np.mean(w_blk ** 2)) + 1e-18
        p_d = float(np.mean(d_blk ** 2)) + 1e-18
        if (p_d > p_w * 10 ** (-3.4)) and (p_d > peak_p * 10 ** (-5.2)):
            last_hi = max(last_hi, b + 1)
    turn = min(blocks, last_hi + 4, max_b)
    if turn > start:
        p_w = float(np.mean(wave[start * BLOCK:] ** 2)) + 1e-18
        p_d = float(np.mean(diff[start * BLOCK:] ** 2)) + 1e-18
        turn = start if p_d < p_w * 10 ** (-2.6) else blocks
    return turn


def packer():
    here = os.path.dirname(os.path.abspath(__file__))
    made = os.path.join(tempfile.mkdtemp(), "predict.so")
    subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", made, os.path.join(here, "predict.c"), "-lm"], check=True)
    return ctypes.CDLL(made).predict8


def pack_blocks(samples, block, shape, before):
    global PACK
    PACK = PACK or packer()
    blocks = len(samples) // block
    body = np.zeros((blocks, BLOCK_HEAD + 2 * block), np.uint8)
    pasts = np.zeros((blocks, 2, 4), "<i2")
    at = lambda a: a.ctypes.data_as(ctypes.c_void_p)
    for ch in range(2):
        ints = samples[:, ch].astype(np.int32).copy()
        first = before[:, ch].astype(np.int32).copy()
        heads = np.zeros((blocks, 5), "<i2")
        own = np.zeros((blocks, 4), "<i2")
        codes = np.zeros((blocks, block), np.int8)
        PACK(at(ints), blocks, block, ctypes.c_double(FINE), ctypes.c_double(shape), at(first), at(heads), at(own), at(codes))
        body[:, 8 * ch:8 * ch + 8] = heads[:, :4].copy().view(np.uint8)
        body[:, 16 + ch] = heads[:, 4]
        body[:, BLOCK_HEAD + ch * block:BLOCK_HEAD + (ch + 1) * block] = codes.view(np.uint8)
        pasts[:, ch] = own
    return body, pasts


def encode(pcm, fades, loop, turn):
    blocks = len(pcm) // BLOCK
    body, pasts = pack_blocks(pcm[: turn * BLOCK], BLOCK, SHAPE[0], np.zeros((4, 2)))
    body[:, 18] = fades[:turn]
    out = body.tobytes()
    if turn < blocks:
        ext = np.concatenate([pcm, pcm[loop * BLOCK:loop * BLOCK + BLOCK]])
        low = np.round(np.clip(no_highs(ext), -32768, 32767))[::2]
        first = turn * HALF_BLOCK
        before = low[first - 4:first][::-1] if first >= 4 else np.zeros((4, 2))
        body_h, more = pack_blocks(low[first:blocks * HALF_BLOCK], HALF_BLOCK, SHAPE[1], before)
        body_h[:, 18] = fades[turn:]
        out += body_h.tobytes()
        pasts = np.concatenate([pasts, more])
    return out + pasts[loop].tobytes() + pasts[::MARKED].tobytes()


def loudness(x):
    n = int(0.35 * RATE)
    spectrum = np.abs(np.fft.rfft(x[:n])) ** 2
    f = np.fft.rfftfreq(n, 1 / RATE) + 1e-3
    a = 12194 ** 2 * f ** 4 / ((f ** 2 + 20.6 ** 2) * np.sqrt((f ** 2 + 107.7 ** 2) * (f ** 2 + 737.9 ** 2)) * (f ** 2 + 12194 ** 2))
    return 10 * np.log10((spectrum * a ** 2).sum() / n ** 2 + 1e-20)


def as_one(x):
    late = x[int(0.35 * RATE):int(1.4 * RATE)]
    return loudness(x.mean(1)) - loudness(x[:, 0]), 10 * np.log10((late.mean(1) ** 2).mean() / ((late ** 2).mean() + 1e-18) + 1e-18)


def find_wav(folder, key):
    return salamander.ensure_wav(folder, key, 13)


def prepare(folder, key):
    sr, x = wavfile.read(find_wav(folder, key))
    x = x.astype(float) / 32768
    pk = np.max(np.abs(x))
    at = int(np.argmax(np.max(np.abs(x), axis=1) > pk * 0.002))
    # Preserve natural Yamaha C5 concert stretch tuning (0c retune)
    cents = 0.0
    x = resample_poly(x[max(0, at - int(0.002 * sr)):], 1, sr // RATE)
    x[:24] *= np.linspace(0, 1, 24)[:, None]
    # Preserve true raw Salamander Yamaha C5 stereo mic phase & M/S balance
    mid = (x[:, 0] + x[:, 1]) * 0.5
    side = (x[:, 0] - x[:, 1]) * 0.5
    return np.stack([mid, side], 1), cents


def seconds(key):
    return float(np.interp(key, [21, 36, 48, 60, 72, 78, 84, 96, 108],
                                [5.2, 6.2, 7.6, 7.5, 6.9, 4.5, 2.5, 1.35, 0.90]))


def pack_zone(x, length, level, key):
    max_blocks = int(length * RATE / BLOCK)
    x = np.pad(x, ((0, max(0, (max_blocks + 2) * BLOCK - len(x))), (0, 0)))[: (max_blocks + 1) * BLOCK]
    fade = fade_of(x, max_blocks)
    top = fade[0]
    down = np.clip(np.round((top - fade) / FADE_DB), 0, 255)
    edges = 10 ** (-down * FADE_DB / 20)
    gain = np.interp(np.arange(max_blocks * BLOCK) / BLOCK, np.arange(max_blocks + 1), edges)
    flat = x[: max_blocks * BLOCK] / 10 ** (top / 20) / gain[:, None]
    first = int(max_blocks * 0.66)
    score, start, blocks = loop_points(flat, first, max_blocks)
    flat = flat[: blocks * BLOCK].copy()
    gain = gain[: blocks * BLOCK]
    down = down[: blocks + 1]
    late_start = max(first, blocks - 110)
    late = np.arange(late_start, blocks + 1)
    min_slope = float(np.interp(key, [21, 60, 108], [0.05, 0.09, 0.35]))
    slope = max(min_slope, float(np.polyfit(late, down[late], 1)[0]))
    mixlen = min(int(0.40 * RATE), (blocks - start) * BLOCK // 2, start * BLOCK)
    ramp = 0.5 - 0.5 * np.cos(np.pi * (np.arange(mixlen)[:, None] + 0.5) / mixlen)
    into = flat[start * BLOCK - mixlen:start * BLOCK]
    out_s = flat[blocks * BLOCK - mixlen:blocks * BLOCK]
    r = np.clip((into * out_s).sum() / (np.linalg.norm(into) * np.linalg.norm(out_s) + 1e-12), 0, 1)
    flat[blocks * BLOCK - mixlen:blocks * BLOCK] = (out_s * (1 - ramp) + into * ramp) / np.sqrt((1 - ramp) ** 2 + ramp ** 2 + 2 * r * ramp * (1 - ramp))
    peak = np.abs(flat).max()
    pcm = np.clip(np.round(flat / peak * 30000), -32768, 32767)
    turn = turn_of(pcm, gain, start, key)
    body = encode(pcm, down[:blocks].astype(np.uint8), start, turn)
    words = [0, blocks, start, int(round(slope * 256)), int(round(peak * level * 4096)), int(down[blocks]) + 256 * turn]
    return body, words, score


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("samples", nargs="?", default=salamander.DEFAULT_DIR,
                    help="Directory containing Salamander 48 kHz stereo recordings (fetched automatically if missing)")
    ap.add_argument("out", nargs="?", default=os.path.join(here, "pond.bin"))
    args = ap.parse_args()

    salamander.prefetch(args.samples, [(k, 13) for k in KEYS])
    prepared = [(k, *prepare(args.samples, k)) for k in KEYS]
    # Preserve natural Yamaha C5 acoustic register balance (no A-weighted bass boost)
    levels = np.full(len(prepared), 1.05)
    start = (HEAD_WORDS + len(KEYS) * ZONE_WORDS) * 4
    zones, data = [], bytearray()
    matches = []
    tot_w = tot_h = 0
    for i, (key, ms, cents) in enumerate(prepared):
        body, w, score = pack_zone(ms, seconds(key), levels[i] * 10 ** (fade_of(ms, 4)[0] / 20), key)
        w[4] = min(w[4], 4096)
        w[0] = start + len(data)
        data.extend(body)
        zones += [key, int(round(48000 * 65536 / (nominal(key) * 2 ** (cents / 1200))))] + w
        turn = w[5] >> 8
        tot_w += turn
        tot_h += w[1] - turn
        matches.append(score)
        print(f"key {key:3d} {cents:+5.1f}c | {w[1]*0.02:4.2f}s loop {(w[1]-w[2])*0.02:4.2f}s match {score:4.2f} turn {turn*0.02:4.2f}s slope {w[3]/256:.2f}")
    total = start + len(data)
    head = struct.pack("<4s7I", b"PND6", 6, len(KEYS), total, 0, 0, 0, 0)
    with open(args.out, "wb") as f:
        f.write(head + struct.pack(f"<{len(zones)}I", *zones) + data)
    print(f"Wrote {args.out}: {total:,} bytes ({total/1e6:.3f} MB), whole={tot_w}, half={tot_h}, med_match={np.median(matches):.2f}")


if __name__ == "__main__":
    main()
