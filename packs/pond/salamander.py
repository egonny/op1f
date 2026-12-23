#!/usr/bin/env python3
"""Fetch and decode Salamander Grand Piano 48 kHz stereo recordings on demand.

Downloads only the requested (MIDI key, velocity layer) `.flac` files from the
official SalamanderGrandPiano GitHub repository (CC-BY 3.0, Alexander Holm)
into a local cache directory (default: `.salamander/`), and decodes them to
9-second 48 kHz 16-bit stereo WAVs using `ffmpeg`.
"""

from concurrent.futures import ThreadPoolExecutor
import os
import shutil
import subprocess
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_DIR = os.path.join(HERE, ".salamander")
BASE_URL = "https://raw.githubusercontent.com/sfzinstruments/SalamanderGrandPiano/master/Samples"
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def note_name(key):
    return f"{NOTE_NAMES[key % 12]}{key // 12 - 1}"


def existing_wav(folder, key, velocity):
    note = note_name(key)
    for name in (f"{key}_{velocity}.wav", f"{note}v{velocity}.wav"):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            return path
    return None


def existing_flac(folder, key, velocity):
    note = note_name(key)
    for name in (f"{key}_{velocity}.flac", f"{note}v{velocity}.flac"):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            return path
    return None


def ensure_wav(folder, key, velocity=13):
    wav = existing_wav(folder, key, velocity)
    if wav:
        return wav
    os.makedirs(folder, exist_ok=True)
    flac = existing_flac(folder, key, velocity)
    if not flac:
        remote_name = f"{note_name(key)}v{velocity}.flac"
        url = f"{BASE_URL}/{urllib.parse.quote(remote_name)}"
        flac = os.path.join(folder, f"{key}_{velocity}.flac")
        part = flac + ".part"
        with urllib.request.urlopen(url, timeout=60) as resp, open(part, "wb") as out:
            shutil.copyfileobj(resp, out)
        os.replace(part, flac)
    wav = os.path.join(folder, f"{key}_{velocity}.wav")
    part_wav = wav + ".part.wav"
    if not shutil.which("ffmpeg"):
        raise RuntimeError("ffmpeg is required to decode Salamander .flac recordings to 48 kHz WAV")
    subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-i", flac, "-t", "9", "-ar", "48000", "-ac", "2", "-c:a", "pcm_s16le", part_wav],
        check=True,
    )
    os.replace(part_wav, wav)
    return wav


def prefetch(folder, pairs, workers=6):
    missing = [(k, v) for (k, v) in sorted(set(pairs)) if not existing_wav(folder, k, v)]
    if not missing:
        return
    print(f"Fetching {len(missing)} Salamander Grand Piano recording(s) into {folder}...")
    with ThreadPoolExecutor(max_workers=workers) as pool:
        list(pool.map(lambda kv: ensure_wav(folder, kv[0], kv[1]), missing))
