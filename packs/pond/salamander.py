#!/usr/bin/env python3
"""Fetch and decode Accurate-Salamander V6.3 48 kHz stereo recordings on demand.

Downloads only the requested (MIDI key, velocity layer) `.flac` files from
Accurate-Salamander V6.3 (jlearman/zynthian-salamander-grand, CC-BY 3.0 —
denoised +15.5 dB and concert-retuned by Hiroharu Narikawa) into a local cache
directory (default: `.accurate-salamander/`), and decodes them to 9-second
48 kHz 16-bit stereo WAVs using `ffmpeg`.
"""

from concurrent.futures import ThreadPoolExecutor
import os
import shutil
import subprocess
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_DIR = os.path.join(HERE, ".accurate-salamander")
BASE_URL = "https://raw.githubusercontent.com/jlearman/zynthian-salamander-grand/main/48khz16bit"
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
ALT_CACHE_DIRS = ["/tmp/pond_ab/asg"]


def note_name(key):
    return f"{NOTE_NAMES[key % 12]}{key // 12 - 1}"


def remote_filename(key, velocity):
    return f"{key:03d}_{note_name(key)}v{velocity:02d}.flac"


def existing_wav(folder, key, velocity):
    for name in (f"{key:03d}_v{velocity:02d}.wav", f"{key}_{velocity}.wav", f"{note_name(key)}v{velocity:02d}.wav"):
        path = os.path.join(folder, name)
        if os.path.isfile(path):
            return path
    return None


def existing_flac(folder, key, velocity):
    rname = remote_filename(key, velocity)
    for d in [folder] + ALT_CACHE_DIRS:
        for name in (rname, f"{key:03d}_v{velocity:02d}.flac", f"{key}_{velocity}.flac"):
            path = os.path.join(d, name)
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
        rname = remote_filename(key, velocity)
        url = f"{BASE_URL}/{urllib.parse.quote(rname)}"
        flac = os.path.join(folder, rname)
        part = flac + ".part"
        with urllib.request.urlopen(url, timeout=60) as resp, open(part, "wb") as out:
            shutil.copyfileobj(resp, out)
        os.replace(part, flac)
    wav = os.path.join(folder, f"{key:03d}_v{velocity:02d}.wav")
    part_wav = wav + ".part.wav"
    if not shutil.which("ffmpeg"):
        raise RuntimeError("ffmpeg is required to decode .flac recordings to 48 kHz WAV")
    subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-i", flac, "-t", "9", "-ar", "48000", "-ac", "2", "-c:a", "pcm_s16le", part_wav],
        check=True,
    )
    os.replace(part_wav, wav)
    return wav


def prefetch(folder, pairs, workers=8):
    missing = [(k, v) for (k, v) in sorted(set(pairs)) if not existing_wav(folder, k, v)]
    if not missing:
        return
    print(f"Fetching/decoding {len(missing)} Accurate-Salamander V6.3 recording(s) into {folder}...")
    with ThreadPoolExecutor(max_workers=workers) as pool:
        list(pool.map(lambda kv: ensure_wav(folder, kv[0], kv[1]), missing))
