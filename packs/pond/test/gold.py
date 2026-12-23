#!/usr/bin/env python3
"""Generate the 12 locked 44.1 kHz Gold Reference WAVs on the fly from Salamander Grand Piano
recordings, and optionally score pond's current engine (pond_sound.h + pond.bin) against them.

Usage:
    python3 test/gold.py build [salamander_dir] [--out <gold_dir>]
    python3 test/gold.py score [--gold <gold_dir>] [--bank pond.bin] [--save <pond_wav_dir>]
    python3 test/gold.py all [salamander_dir] [--out <gold_dir>] [--bank pond.bin] [--save <pond_wav_dir>]

Requires numpy, scipy, and ffmpeg (plus a C++ compiler for `score`). If `salamander_dir` is
omitted or missing files, the required Salamander `.flac` recordings are fetched automatically
into `.salamander/` and decoded on the fly.
"""

import argparse
import math
import os
import subprocess
import sys
import tempfile

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, fftconvolve, resample_poly, sosfilt, stft

HERE = os.path.dirname(os.path.abspath(__file__))
POND_DIR = os.path.dirname(HERE)
if POND_DIR not in sys.path:
    sys.path.insert(0, POND_DIR)
import salamander

SR = 48000
SR_OUT = 44100
ZONES = list(range(21, 109, 3))
VEL_LAYERS = [2, 4, 6, 8, 10, 13, 16]
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

# ---------------------------------------------------------------- Musical test phrases

# Main audition phrase (11.2 s):
#   1. Sustained C3 + C4/E4/G4 chord (0.0 - 3.0 s)
#   2. Melodic figure across registers (3.3 - 5.55 s)
#   3. Soft (vel=48) vs hard (vel=118) chord pair (5.85 - 7.25 s)
#   4. Final open chord C3/G3/C4/E4/G4 sustained (7.6 - 10.6 s)
PHRASE_MAIN = [
    (0.00, 3.00, 48, 95), (0.02, 3.00, 60, 100), (0.04, 3.00, 64, 100), (0.06, 3.00, 67, 100),
    (3.30, 4.10, 55, 88), (3.55, 4.35, 62, 92), (3.80, 4.65, 66, 95),
    (4.05, 4.95, 69, 98), (4.30, 5.20, 71, 95), (4.60, 5.55, 74, 102),
    (5.85, 6.45, 60, 48), (5.85, 6.45, 64, 48), (5.85, 6.45, 67, 48),
    (6.60, 7.25, 60, 118), (6.60, 7.25, 64, 118), (6.60, 7.25, 67, 118),
    (7.60, 10.60, 48, 92), (7.62, 10.60, 55, 90), (7.64, 10.60, 60, 98), (7.66, 10.60, 64, 98), (7.68, 10.60, 67, 98),
]

# Dedicated Tail phrase (8.8 s): single sustained chord + melody note to evaluate decay and loop transparency
PHRASE_TAIL = [
    (0.00, 8.20, 48, 98), (0.01, 8.20, 60, 102), (0.02, 8.20, 64, 100), (0.03, 8.20, 67, 100),
    (0.60, 8.20, 72, 92),
]

# Unseen holdout phrase (9.2 s, different keys/registers)
PHRASE_HOLDOUT = [
    (0.00, 2.80, 41, 92), (0.02, 2.80, 53, 96), (0.04, 2.80, 57, 96), (0.06, 2.80, 60, 96),
    (3.10, 4.40, 69, 90), (3.35, 4.65, 73, 94), (3.60, 4.95, 76, 96), (3.85, 5.20, 79, 98),
    (5.50, 8.60, 46, 90), (5.52, 8.60, 58, 95), (5.54, 8.60, 62, 95), (5.56, 8.60, 65, 95), (5.58, 8.60, 70, 94),
]

# ---------------------------------------------------------------- Locked Gold target definitions

GOLD_FELT_0   = {"v_layer": 16.0, "fc": 22000, "order": 2, "atk_ms": 0.0,  "vel_span": 4.0, "presence_db": 2.0}
GOLD_FELT_50  = {"v_layer": 12.0, "fc": 5800,  "order": 2, "atk_ms": 1.2,  "vel_span": 4.5}
GOLD_FELT_80  = {"v_layer": 8.0,  "fc": 2400,  "order": 2, "atk_ms": 3.5,  "vel_span": 5.0}
GOLD_FELT_100 = {"v_layer": 2.0,  "fc": 520,   "order": 2, "atk_ms": 12.0, "vel_span": 2.0}
GOLD_FELT_REF = {"v_layer": 13.0, "fc": 7500,  "order": 2, "atk_ms": 0.8,  "vel_span": 4.0}

GOLD_BODY_0   = {"side_gain": 0.0,  "key_pan": 0.0,  "bass_db": -4.5, "bass_fc": 200.0, "box_db": 2.0,  "ir": None}
GOLD_BODY_50  = {"side_gain": 0.85, "key_pan": 0.18, "bass_db": 0.0,  "bass_fc": 180.0, "box_db": 0.0,  "ir": None}
GOLD_BODY_100 = {"side_gain": 1.25, "key_pan": 0.34, "bass_db": 3.5,  "bass_fc": 160.0, "box_db": -1.0,
                 "ir": "ab_sweet_spot", "dry_gain": 0.89, "wet_gain": 0.95}

GOLD_TAIL_0   = {"mode": "shorten", "tau_lo": 0.45, "tau_hi": 0.24}
GOLD_TAIL_50  = {"mode": "shorten", "tau_lo": 2.40, "tau_hi": 1.20}
GOLD_TAIL_100 = {"mode": "natural"}

# (name, knobs=(body, tail, drift, felt), phrase, dur, felt_cfg, body_cfg, tail_cfg, is_tail)
CASES = [
    ("felt_00",   (50, 50, 0,   0), PHRASE_MAIN, 11.2, GOLD_FELT_0,   GOLD_BODY_50,  GOLD_TAIL_50,  False),
    ("felt_50",   (50, 50, 0,  50), PHRASE_MAIN, 11.2, GOLD_FELT_50,  GOLD_BODY_50,  GOLD_TAIL_50,  False),
    ("felt_80",   (50, 50, 0,  80), PHRASE_MAIN, 11.2, GOLD_FELT_80,  GOLD_BODY_50,  GOLD_TAIL_50,  False),
    ("felt_100",  (50, 50, 0, 100), PHRASE_MAIN, 11.2, GOLD_FELT_100, GOLD_BODY_50,  GOLD_TAIL_50,  False),
    ("body_00",   ( 0, 50, 0,  35), PHRASE_MAIN, 11.2, GOLD_FELT_REF, GOLD_BODY_0,   GOLD_TAIL_50,  False),
    ("body_50",   (50, 50, 0,  35), PHRASE_MAIN, 11.2, GOLD_FELT_REF, GOLD_BODY_50,  GOLD_TAIL_50,  False),
    ("body_100",  (100,50, 0,  35), PHRASE_MAIN, 11.2, GOLD_FELT_REF, GOLD_BODY_100, GOLD_TAIL_50,  False),
    ("tail_00",   (50,  0, 0,  35), PHRASE_TAIL,  8.8, GOLD_FELT_REF, GOLD_BODY_50,  GOLD_TAIL_0,   True),
    ("tail_50",   (50, 50, 0,  35), PHRASE_TAIL,  8.8, GOLD_FELT_REF, GOLD_BODY_50,  GOLD_TAIL_50,  True),
    ("tail_100",  (50,100, 0,  35), PHRASE_TAIL,  8.8, GOLD_FELT_REF, GOLD_BODY_50,  GOLD_TAIL_100, True),
    ("hold_open", (75, 75, 0,  25), PHRASE_HOLDOUT, 9.2,
     {"v_layer": 14.0, "fc": 10000, "order": 2, "atk_ms": 0.4, "vel_span": 4.0},
     {"side_gain": 1.05, "key_pan": 0.26, "bass_db": 1.8, "bass_fc": 165.0, "box_db": -0.5,
      "ir": "ab_sweet_spot", "dry_gain": 0.94, "wet_gain": 0.48},
     {"mode": "shorten", "tau_lo": 5.5, "tau_hi": 2.8}, False),
    ("hold_felt", (85, 90, 0,  80), PHRASE_HOLDOUT, 9.2,
     {"v_layer": 8.0,  "fc": 2400, "order": 2, "atk_ms": 3.5, "vel_span": 4.5},
     {"side_gain": 1.15, "key_pan": 0.30, "bass_db": 2.6, "bass_fc": 160.0, "box_db": -0.8,
      "ir": "ab_sweet_spot", "dry_gain": 0.91, "wet_gain": 0.72},
     {"mode": "natural"}, False),
]

# ---------------------------------------------------------------- Studio-float Gold renderer

_sample_cache = {}


def load_sample(sal_dir, zone, v):
    key = (sal_dir, zone, v)
    if key not in _sample_cache:
        path = salamander.ensure_wav(sal_dir, zone, v)
        sr, x = wavfile.read(path)
        assert sr == SR, f"Expected {SR} Hz sample rate in {path}, got {sr}"
        x = x.astype(np.float64) / 32768.0
        peak = np.max(np.abs(x))
        idx = int(np.argmax(np.max(np.abs(x), axis=1) > peak * 0.002))
        start = max(0, idx - int(0.002 * SR))
        _sample_cache[key] = x[start:]
    return _sample_cache[key]


def needed_sample_pairs():
    pairs = set()
    for _name, _knobs, phrase, _dur, fcfg, _bcfg, _tcfg, _is_tail in CASES:
        for _a, _z, note, vel in phrase:
            z = min(ZONES, key=lambda k: abs(k - note))
            v_eff = float(np.clip(fcfg["v_layer"] - (1.0 - vel / 127.0) * fcfg.get("vel_span", 6.0),
                                  VEL_LAYERS[0], VEL_LAYERS[-1]))
            for i in range(len(VEL_LAYERS) - 1):
                v0, v1 = VEL_LAYERS[i], VEL_LAYERS[i + 1]
                if v0 <= v_eff <= v1:
                    pairs.add((z, v0))
                    pairs.add((z, v1))
                    break
            else:
                pairs.add((z, VEL_LAYERS[-1]))
    return pairs


def pitch_shift(x, semitones):
    if abs(semitones) < 1e-6:
        return x.copy()
    ratio = 2.0 ** (semitones / 12.0)
    n_out = int(len(x) / ratio)
    t = np.arange(n_out) * ratio
    i0 = np.floor(t).astype(np.int64)
    f = t - i0
    i_m1 = np.clip(i0 - 1, 0, len(x) - 1)
    i_0  = np.clip(i0,     0, len(x) - 1)
    i_1  = np.clip(i0 + 1, 0, len(x) - 1)
    i_2  = np.clip(i0 + 2, 0, len(x) - 1)
    f2, f3 = f * f, f * f * f
    c0 = 0.5 * (-f3 + 2 * f2 - f)
    c1 = 0.5 * (3 * f3 - 5 * f2 + 2)
    c2 = 0.5 * (-3 * f3 + 4 * f2 + f)
    c3 = 0.5 * (f3 - f2)
    return c0[:, None] * x[i_m1] + c1[:, None] * x[i_0] + c2[:, None] * x[i_1] + c3[:, None] * x[i_2]


def get_note_sample(sal_dir, note, target_v_float):
    z = min(ZONES, key=lambda k: abs(k - note))
    semi = note - z
    v = float(np.clip(target_v_float, VEL_LAYERS[0], VEL_LAYERS[-1]))
    for i in range(len(VEL_LAYERS) - 1):
        v0, v1 = VEL_LAYERS[i], VEL_LAYERS[i + 1]
        if v0 <= v <= v1:
            a = (v - v0) / (v1 - v0)
            x0 = pitch_shift(load_sample(sal_dir, z, v0), semi)
            x1 = pitch_shift(load_sample(sal_dir, z, v1), semi)
            n = min(len(x0), len(x1))
            r0 = np.sqrt(np.mean(x0[:int(0.5 * SR)] ** 2) + 1e-12)
            r1 = np.sqrt(np.mean(x1[:int(0.5 * SR)] ** 2) + 1e-12)
            x0_n = x0[:n] * ((1 - a) + a * (r1 / r0) * 0.65)
            x1_n = x1[:n] * (a + (1 - a) * (r0 / r1) * 0.65)
            return (1 - a) * x0_n + a * x1_n
    return pitch_shift(load_sample(sal_dir, z, VEL_LAYERS[-1]), semi)


def lp_filter(x, fc, order=2):
    if fc >= SR * 0.46:
        return x
    sos = butter(order, np.clip(fc, 40.0, SR * 0.45) / (SR * 0.5), btype="low", output="sos")
    return sosfilt(sos, x, axis=0)


def hp_filter(x, fc, order=1):
    sos = butter(order, np.clip(fc, 20.0, SR * 0.45) / (SR * 0.5), btype="high", output="sos")
    return sosfilt(sos, x, axis=0)


def peak_eq(x, fc, gain_db, Q=1.2):
    if abs(gain_db) < 0.05:
        return x
    A = 10.0 ** (gain_db / 40.0)
    w0 = 2 * math.pi * fc / SR
    alpha = math.sin(w0) / (2 * Q)
    b0, b1, b2 = 1 + alpha * A, -2 * math.cos(w0), 1 - alpha * A
    a0, a1, a2 = 1 + alpha / A, -2 * math.cos(w0), 1 - alpha / A
    return sosfilt(np.array([[b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0]]), x, axis=0)


def low_shelf(x, fc, gain_db):
    if abs(gain_db) < 0.05:
        return x
    A = 10.0 ** (gain_db / 40.0)
    w0 = 2 * math.pi * fc / SR
    alpha = math.sin(w0) / math.sqrt(2.0)
    cw = math.cos(w0)
    sq = 2 * math.sqrt(A) * alpha
    b0 = A * ((A + 1) - (A - 1) * cw + sq)
    b1 = 2 * A * ((A - 1) - (A + 1) * cw)
    b2 = A * ((A + 1) - (A - 1) * cw - sq)
    a0 = (A + 1) + (A - 1) * cw + sq
    a1 = -2 * ((A - 1) + (A + 1) * cw)
    a2 = (A + 1) + (A - 1) * cw - sq
    return sosfilt(np.array([[b0 / a0, b1 / a0, b2 / a0, 1.0, a1 / a0, a2 / a0]]), x, axis=0)


def make_ir_ab():
    """Crisp 5-45 ms stereo soundboard/studio early reflections + tasteful 0.24 s warm wood bloom."""
    rng = np.random.default_rng(2026)
    n = int(0.42 * SR)
    t = np.arange(n) / SR
    ir = np.zeros((n, 2))
    taps_l = [(0.0052, 0.24), (0.0112, -0.19), (0.0185, 0.15), (0.0280, -0.12), (0.0390, 0.08)]
    taps_r = [(0.0068, 0.23), (0.0142, 0.18),  (0.0228, -0.15), (0.0335, 0.11),  (0.0450, -0.08)]
    for tm, g in taps_l:
        ir[int(tm * SR), 0] += g
    for tm, g in taps_r:
        ir[int(tm * SR), 1] += g
    noise = rng.standard_normal((n, 2))
    env_lo = np.exp(-t / 0.095) * np.clip((t - 0.010) / 0.018, 0.0, 1.0)
    env_hi = np.exp(-t / 0.050) * np.clip((t - 0.008) / 0.014, 0.0, 1.0)
    ir += lp_filter(noise, 1800, 2) * env_lo[:, None] * 0.022
    ir += lp_filter(noise, 5000, 2) * env_hi[:, None] * 0.012
    return hp_filter(ir, 95, 1)


def render_phrase(sal_dir, notes, total_dur, felt_cfg, body_cfg, tail_cfg):
    out = np.zeros((int(total_dur * SR), 2), dtype=np.float64)
    for start_s, end_s, note, vel in notes:
        vel_norm = vel / 127.0
        v_eff = felt_cfg["v_layer"] - (1.0 - vel_norm) * felt_cfg.get("vel_span", 6.0)
        x = get_note_sample(sal_dir, note, v_eff) * (0.28 + 0.72 * (vel_norm ** 1.35))

        fc_base = felt_cfg["fc"]
        if fc_base < 20000:
            fc = fc_base * (2.0 ** ((note - 60) / 28.0)) * (0.65 + 0.35 * vel_norm)
            x = lp_filter(x, fc, order=felt_cfg.get("order", 2))
        if felt_cfg.get("presence_db", 0.0) != 0.0:
            x = peak_eq(x, 3200.0, felt_cfg["presence_db"], Q=0.9)
        atk_ms = felt_cfg.get("atk_ms", 0.0)
        if atk_ms > 0.1:
            na = min(len(x), int(atk_ms * 0.001 * SR))
            ramp = 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, na))
            x[:na] *= ramp[:, None]

        if tail_cfg["mode"] == "shorten":
            t = np.arange(len(x)) / SR
            lo = lp_filter(x, 550.0, 2)
            hi = x - lo
            x = lo * np.exp(-t / tail_cfg["tau_lo"])[:, None] + hi * np.exp(-t / tail_cfg["tau_hi"])[:, None]

        hold_n = int((end_s - start_s) * SR)
        rel_n = int(0.085 * SR)
        total_n = min(len(x), hold_n + rel_n)
        x = x[:total_n]
        if total_n > hold_n:
            rel_env = np.exp(-np.linspace(0, 5.5, total_n - hold_n))
            x[hold_n:] *= rel_env[:, None]

        pan_amt = body_cfg.get("key_pan", 0.0)
        if pan_amt > 0:
            p = np.clip((note - 62) / 36.0, -1.0, 1.0) * pan_amt
            gL = math.cos((p + 1) * math.pi / 4) * math.sqrt(2)
            gR = math.sin((p + 1) * math.pi / 4) * math.sqrt(2)
            x = np.column_stack([x[:, 0] * gL, x[:, 1] * gR])

        i0 = int(start_s * SR)
        i1 = min(len(out), i0 + len(x))
        out[i0:i1] += x[:i1 - i0]

    M = 0.5 * (out[:, 0] + out[:, 1])
    S = 0.5 * (out[:, 0] - out[:, 1]) * body_cfg["side_gain"]
    y = np.column_stack([M + S, M - S])

    if body_cfg.get("bass_db", 0.0) != 0.0:
        y = low_shelf(y, body_cfg.get("bass_fc", 180.0), body_cfg["bass_db"])
    if body_cfg.get("box_db", 0.0) != 0.0:
        y = peak_eq(y, 430.0, body_cfg["box_db"], Q=1.4)

    if body_cfg.get("ir") == "ab_sweet_spot":
        ir = make_ir_ab()
        wet_l = fftconvolve(y[:, 0], ir[:, 0], mode="full")[:len(y)]
        wet_r = fftconvolve(y[:, 1], ir[:, 1], mode="full")[:len(y)]
        wet_lr = fftconvolve(y[:, 1], ir[:, 0], mode="full")[:len(y)] * 0.35
        wet_rl = fftconvolve(y[:, 0], ir[:, 1], mode="full")[:len(y)] * 0.35
        wet = np.column_stack([wet_l + wet_lr, wet_r + wet_rl])
        y = y * body_cfg.get("dry_gain", 1.0) + wet * body_cfg["wet_gain"]
    return y


def to_44k(y48):
    return np.column_stack([resample_poly(y48[:, 0], 147, 160), resample_poly(y48[:, 1], 147, 160)])


def build_gold(sal_dir, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    salamander.prefetch(sal_dir, needed_sample_pairs())
    print(f"Building 12 locked 44.1 kHz Gold Reference WAVs into {out_dir}...")
    for name, _knobs, phrase, dur, fcfg, bcfg, tcfg, is_tail in CASES:
        y = to_44k(render_phrase(sal_dir, phrase, dur, fcfg, bcfg, tcfg))
        if is_tail:
            seg = y[int(0.05 * SR_OUT):int(0.55 * SR_OUT)]
            rms = np.sqrt(np.mean(seg ** 2) + 1e-18)
            y *= (10.0 ** (-18.0 / 20.0)) / rms
        else:
            en = np.mean(y ** 2, axis=1)
            act = en > (np.max(en) * 1e-4)
            rms = np.sqrt(np.mean(en[act]) + 1e-18)
            y *= (10.0 ** (-22.0 / 20.0)) / rms
        pk = np.max(np.abs(y))
        if pk > 0.92:
            y *= 0.92 / pk
        pcm = np.clip(np.round(y * 32767.0), -32768, 32767).astype(np.int16)
        wavfile.write(os.path.join(out_dir, f"{name}.wav"), SR_OUT, pcm)
        L, R = y[:, 0], y[:, 1]
        M, S = 0.5 * (L + R), 0.5 * (L - R)
        corr = np.corrcoef(L, R)[0, 1]
        sm = 10 * np.log10((np.mean(S ** 2) + 1e-18) / (np.mean(M ** 2) + 1e-18))
        print(f"  {name:10s}.wav | corr={corr:+.3f} S/M={sm:+6.1f}dB")


# ---------------------------------------------------------------- Perceptual scorer against pond_sound.h

HEAR_HARNESS_CPP = r"""
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "pond_sound.h"

struct Note { double on, off; int key, velocity, values[4]; };

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz <= 0 || (fsz & 3)) { fclose(f); return 1; }
    std::vector<unsigned> bank((size_t)fsz / 4);
    size_t bytes = fread(bank.data(), 1, (size_t)fsz, f);
    fclose(f);
    if (!pond::bank_good(bank.data(), (unsigned)bytes)) { fprintf(stderr, "not a bank\n"); return 1; }
    const pond::Bank held = {bank.data()};
    std::vector<Note> notes;
    int values[4] = {40, 70, 20, 55};
    double end = 0;
    char line[200];
    f = fopen(argv[2], "r");
    while (fgets(line, sizeof line, f)) {
        Note n; double length;
        if (sscanf(line, "knobs %d %d %d %d", values, values + 1, values + 2, values + 3) == 4) continue;
        if (sscanf(line, "note %lf %lf %d %d", &n.on, &length, &n.key, &n.velocity) != 4) continue;
        n.off = n.on + length;
        memcpy(n.values, values, sizeof values);
        notes.push_back(n);
        if (n.off > end) end = n.off;
    }
    fclose(f);
    static pond::Voice voices[6];
    struct Play { int note; double level; bool let; } plays[6];
    for (int i = 0; i < 6; ++i) { memset(&voices[i], 0, sizeof voices[i]); voices[i].mark = i; plays[i] = {-1, 0, false}; }
    std::vector<short> wav;
    size_t next = 0;
    int turn = 0;
    for (int b = 0; b * 128 < (end + 2.5) * 88200; ++b) {
        double now = b * 128 / 88200.0;
        bool begins[6] = {};
        while (next < notes.size() && notes[next].on <= now) {
            int v = -1;
            for (int i = 0; i < 6 && v < 0; ++i) if (plays[(turn + i) % 6].note < 0) v = (turn + i) % 6;
            if (v < 0) { v = 0; for (int i = 1; i < 6; ++i) if (plays[i].note < plays[v].note) v = i; }
            double vn = notes[next].velocity / 127.0;
            plays[v] = {(int)next++, 0.28 + 0.72 * pow(vn, 1.35), false};
            begins[v] = true;
            turn = v + 1;
        }
        double sum[256] = {};
        for (int i = 0; i < 6; ++i) {
            if (plays[i].note < 0) continue;
            const Note& n = notes[plays[i].note];
            int out[256];
            unsigned step = (unsigned)(440.0 * pow(2, (n.key - 69) / 12.0) * 4294967296.0 / 88200);
            pond::render(&voices[i], held, n.values, step, n.velocity << 24, begins[i], now > n.off && !plays[i].let, out);
            if (now > n.off) plays[i].let = true;
            for (int k = 0; k < 256; ++k) {
                if (now > n.off) plays[i].level *= 0.99926;
                sum[k] += out[k] / 2147483648.0 * plays[i].level * (0.15 + 0.85 * n.velocity / 127.0) * 0.8;
            }
            if (plays[i].level < 0.0005) plays[i].note = -1;
        }
        for (int k = 0; k < 256; k += 4) for (int e = 0; e < 2; ++e)
            wav.push_back((short)(32767 * tanh((sum[k + e] + sum[k + 2 + e]) / 2)));
    }
    unsigned data = (unsigned)wav.size() * 2;
    unsigned head[11] = {0x46464952, data + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, data};
    f = fopen(argv[3], "wb");
    fwrite(head, 4, 11, f);
    fwrite(wav.data(), 2, wav.size(), f);
    fclose(f);
    return 0;
}
"""


def compile_harness(tmpdir):
    cpp = os.path.join(tmpdir, "hear_gold.cpp")
    exe = os.path.join(tmpdir, "hear_gold")
    with open(cpp, "w", encoding="utf-8") as f:
        f.write(HEAR_HARNESS_CPP)
    subprocess.run(["c++", "-O2", "-std=c++17", f"-I{POND_DIR}", cpp, "-o", exe], check=True)
    return exe


def render_pond(hear_bin, bank_bin, knobs, phrase, out_wav):
    txt = out_wav + ".txt"
    b, t, d, f = knobs
    lines = [f"knobs {b} {t} {d} {f}"] + [f"note {a:.4f} {z - a:.4f} {k} {v}" for a, z, k, v in phrase]
    with open(txt, "w", encoding="utf-8") as fp:
        fp.write("\n".join(lines) + "\n")
    subprocess.run([hear_bin, bank_bin, txt, out_wav], check=True, capture_output=True)
    os.remove(txt)
    sr, x = wavfile.read(out_wav)
    assert sr == SR_OUT
    return x.astype(np.float64) / 32768.0


def align_gain(ref, est, is_tail):
    n = min(len(ref), len(est))
    ref, est = ref[:n], est[:n]
    if is_tail:
        s0, s1 = int(0.05 * SR_OUT), int(0.55 * SR_OUT)
        g = np.sqrt((np.mean(ref[s0:s1] ** 2) + 1e-18) / (np.mean(est[s0:s1] ** 2) + 1e-18))
    else:
        en = np.mean(ref ** 2, axis=1)
        act = en > (np.max(en) * 1e-4)
        g = np.sqrt((np.mean(ref[act] ** 2) + 1e-18) / (np.mean(est[act] ** 2) + 1e-18))
    return ref, est * g


def mr_stft_db_loss(a, b, fmin=50.0, fmax=10000.0):
    errs = []
    for nfft in (512, 2048):
        fr, _, Za = stft(a, fs=SR_OUT, nperseg=nfft, noverlap=nfft * 3 // 4)
        _,  _, Zb = stft(b, fs=SR_OUT, nperseg=nfft, noverlap=nfft * 3 // 4)
        band = (fr >= fmin) & (fr <= fmax)
        Pa, Pb = np.abs(Za[band]) ** 2, np.abs(Zb[band]) ** 2
        flr = np.max(Pa) * 1e-6 + 1e-14
        La, Lb = 10.0 * np.log10(Pa + flr), 10.0 * np.log10(Pb + flr)
        w = np.sqrt(Pa + flr)
        w = np.minimum(w / (np.mean(w) + 1e-18), 4.0)
        errs.append(float(np.mean(np.abs(La - Lb) * w) / np.mean(w)))
    return float(np.mean(errs))


def band_decay_loss(ref, est):
    m_ref = 0.5 * (ref[:, 0] + ref[:, 1])
    m_est = 0.5 * (est[:, 0] + est[:, 1])
    fr, _, Zr = stft(m_ref, fs=SR_OUT, nperseg=2048, noverlap=1536)
    _,  _, Ze = stft(m_est, fs=SR_OUT, nperseg=2048, noverlap=1536)
    Pr, Pe = np.abs(Zr) ** 2, np.abs(Ze) ** 2
    flr = (np.max(Pr) + 1e-18) * 1e-6
    errs = []
    for f0, f1 in ((60, 450), (450, 1800), (1800, 7500)):
        sel = (fr >= f0) & (fr < f1)
        er = 10.0 * np.log10(np.sum(Pr[sel], axis=0) + flr)
        ee = 10.0 * np.log10(np.sum(Pe[sel], axis=0) + flr)
        active = (er > 10 * np.log10(flr) + 5.0) | (ee > 10 * np.log10(flr) + 5.0)
        if np.any(active):
            errs.append(float(np.mean(np.abs(er[active] - ee[active]))))
    return float(np.mean(errs)) if errs else 0.0


def loop_periodicity_penalty(ref, est):
    def mod_peak(x):
        s0, s1 = int(1.8 * SR_OUT), min(len(x), int(7.5 * SR_OUT))
        if s1 - s0 < int(2.0 * SR_OUT):
            return 0.0
        m = 0.5 * (x[s0:s1, 0] + x[s0:s1, 1])
        hop = SR_OUT // 100
        nf = len(m) // hop
        env = np.array([10 * np.log10(np.mean(m[i * hop:(i + 1) * hop] ** 2) + 1e-12) for i in range(nf)])
        t = np.arange(nf)
        res = env - np.polyval(np.polyfit(t, env, 2), t)
        res -= np.mean(res)
        ac = np.correlate(res, res, mode="full")[nf - 1:] / (np.sum(res ** 2) + 1e-12)
        seg = ac[35:min(175, len(ac))]
        return float(np.max(seg)) if len(seg) else 0.0
    return max(0.0, mod_peak(est) - mod_peak(ref) - 0.08) * 20.0


def attack_loss(ref, est, phrase):
    onsets = []
    for a, _, _, _ in phrase:
        if not onsets or a - onsets[-1] > 0.15:
            onsets.append(a)
    errs = []
    for t0 in onsets[:6]:
        i0 = int(t0 * SR_OUT)
        i1 = min(len(ref), len(est), i0 + int(0.06 * SR_OUT))
        if i1 - i0 < 512:
            continue
        mr = 0.5 * (ref[i0:i1, 0] + ref[i0:i1, 1])
        me = 0.5 * (est[i0:i1, 0] + est[i0:i1, 1])
        w = np.hanning(len(mr))
        Pr = np.abs(np.fft.rfft(mr * w)) ** 2
        Pe = np.abs(np.fft.rfft(me * w)) ** 2
        fr = np.fft.rfftfreq(len(mr), 1 / SR_OUT)
        band = (fr >= 100) & (fr <= 9000)
        flr = np.max(Pr[band]) * 1e-5 + 1e-14
        errs.append(float(np.mean(np.abs(10 * np.log10(Pr[band] + flr) - 10 * np.log10(Pe[band] + flr)))))
    return float(np.mean(errs)) if errs else 0.0


def score_engine(gold_dir, bank_bin, save_dir=None, hear_bin=None):
    with tempfile.TemporaryDirectory() as tmpdir:
        exe = hear_bin or compile_harness(tmpdir)
        out_dir = save_dir or tmpdir
        os.makedirs(out_dir, exist_ok=True)
        totals, body_raw_rms = [], {}
        for name, knobs, phrase, _dur, _, _, _, is_tail in CASES:
            sr, ref_pcm = wavfile.read(os.path.join(gold_dir, f"{name}.wav"))
            assert sr == SR_OUT
            ref = ref_pcm.astype(np.float64) / 32768.0
            est_raw = render_pond(exe, bank_bin, knobs, phrase, os.path.join(out_dir, f"{name}.wav"))
            if name.startswith("body_"):
                en = np.mean(est_raw ** 2, axis=1)
                act = en > (np.max(en) * 1e-4)
                body_raw_rms[name] = float(10 * np.log10(np.mean(en[act]) + 1e-18))
            ref, est = align_gain(ref, est_raw, is_tail)
            Mr, Sr = 0.5 * (ref[:, 0] + ref[:, 1]), 0.5 * (ref[:, 0] - ref[:, 1])
            Me, Se = 0.5 * (est[:, 0] + est[:, 1]), 0.5 * (est[:, 0] - est[:, 1])
            l_mid = mr_stft_db_loss(Mr, Me)
            sm_r = 10 * np.log10((np.mean(Sr ** 2) + 1e-12) / (np.mean(Mr ** 2) + 1e-12))
            sm_e = 10 * np.log10((np.mean(Se ** 2) + 1e-12) / (np.mean(Me ** 2) + 1e-12))
            if name == "body_00":
                l_side = max(0.0, sm_e - (-40.0)) * 0.5
                l_sm = l_side
            else:
                l_side = mr_stft_db_loss(Sr, Se)
                l_sm = abs(sm_r - sm_e)
            l_dec = band_decay_loss(ref, est)
            l_atk = attack_loss(ref, est, phrase)
            l_loop = loop_periodicity_penalty(ref, est) if name == "tail_100" else 0.0
            if is_tail:
                tot = 0.30 * l_mid + 0.10 * l_side + 0.45 * l_dec + 0.15 * l_atk + 1.5 * l_loop
            elif name.startswith("body_"):
                tot = 0.25 * l_mid + 0.35 * l_side + 0.25 * l_sm + 0.15 * l_dec
            else:
                tot = 0.40 * l_mid + 0.20 * l_side + 0.10 * l_sm + 0.15 * l_dec + 0.15 * l_atk
            corr_r = float(np.corrcoef(ref[:, 0], ref[:, 1])[0, 1])
            corr_e = float(np.corrcoef(est[:, 0], est[:, 1])[0, 1])
            totals.append(tot)
            print(
                f"  {name:10s} | TOT={tot:5.2f} | Mid={l_mid:4.2f} Side={l_side:4.2f} Dec={l_dec:4.2f} "
                f"Atk={l_atk:4.2f} Loop={l_loop:4.2f} | S/M={sm_e:+5.1f}(ref {sm_r:+5.1f}) corr={corr_e:+.2f}(ref {corr_r:+.2f})"
            )
        body_spread = max(body_raw_rms.values()) - min(body_raw_rms.values()) if body_raw_rms else 0.0
        mean_tot = float(np.mean(totals)) + max(0.0, body_spread - 0.8) * 1.5
        print(f"  --- BODY RMS spread: {body_spread:.2f} dB ---")
        print(f"  >>> OVERALL PERCEPTUAL LOSS: {mean_tot:.3f} (lower is better) <<<")
        return mean_tot


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_build = sub.add_parser("build", help="Generate the 12 Gold Reference WAVs from Salamander samples")
    p_build.add_argument("salamander_dir", nargs="?", default=salamander.DEFAULT_DIR,
                         help="Directory containing Salamander 48 kHz stereo recordings (fetched automatically if missing)")
    p_build.add_argument("--out", default=os.path.join(HERE, "gold"), help="Output directory (default: test/gold)")

    p_score = sub.add_parser("score", help="Score pond.bin + pond_sound.h against Gold Reference WAVs")
    p_score.add_argument("--gold", default=os.path.join(HERE, "gold"), help="Gold WAV directory (default: test/gold)")
    p_score.add_argument("--bank", default=os.path.join(POND_DIR, "pond.bin"), help="Path to pond.bin")
    p_score.add_argument("--save", default=None, help="Optional directory to save matching rendered pond WAVs")
    p_score.add_argument("--hear", default=None, help="Optional precompiled audition harness binary")

    p_all = sub.add_parser("all", help="Build Gold Reference WAVs and score pond against them")
    p_all.add_argument("salamander_dir", nargs="?", default=salamander.DEFAULT_DIR,
                       help="Directory containing Salamander 48 kHz stereo recordings (fetched automatically if missing)")
    p_all.add_argument("--out", default=os.path.join(HERE, "gold"), help="Gold WAV directory (default: test/gold)")
    p_all.add_argument("--bank", default=os.path.join(POND_DIR, "pond.bin"), help="Path to pond.bin")
    p_all.add_argument("--save", default=None, help="Optional directory to save matching rendered pond WAVs")

    args = ap.parse_args()
    if args.cmd == "build":
        build_gold(args.salamander_dir, args.out)
    elif args.cmd == "score":
        score_engine(args.gold, args.bank, save_dir=args.save, hear_bin=args.hear)
    elif args.cmd == "all":
        build_gold(args.salamander_dir, args.out)
        score_engine(args.out, args.bank, save_dir=args.save)


if __name__ == "__main__":
    main()
