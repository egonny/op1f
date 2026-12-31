#!/usr/bin/env python3
"""Record again the notes that came out of capture_v8.py without V8's main sample. No window opens: the presets are loaded from
state_73.bin, state_79.bin and state_84.bin, which must lie beside this file.

    python3 -m pip install pedalboard numpy
    python3 recapture_v8.py

It plays in real time and never resets the plugin between notes, so that its samples have time to load. Every note is played twice,
and up to four times if something looks wrong. Makes v8_recapture.zip beside this file.
"""
import argparse, glob, json, os, sys, time, zipfile

SR, CHUNK = 44100, 4096
HERE = os.path.dirname(os.path.abspath(__file__))
HOLD, TAIL = 5.0, 1.2
FIT, CHECK = ("fit", [30, 60, 84, 103, 119]), ("check", [45, 72, 111])
# Whole rows, also where one take was bad: a take is judged by the others of its key.
ERAS = {"73": ("v8_73_mk1", 2.1470067501068115, [(29, FIT), (71, FIT)]),
        "79": ("v8_79_mk2", 1.5391684770584106, [(29, FIT), (35, FIT), (71, FIT), (74, CHECK), (79, CHECK)]),
        "84": ("v8_84_mkv", 1.5818288326263428, [(29, FIT), (33, CHECK), (35, FIT)])}
REF_KEY, REF_VEL = 45, 84                                # was good in every era: shows that this is the same sound at the same level
REF_LEVEL = {"73": -21.0, "79": -22.0, "84": -27.0}      # what it was then, in dB, to the nearest one


def find_plugin():
    found = []
    for place in ("/Library/Audio/Plug-Ins/VST3", "~/Library/Audio/Plug-Ins/VST3", "C:/Program Files/Common Files/VST3"):
        found += [p for p in glob.glob(os.path.join(os.path.expanduser(place), "**", "*.vst3"), recursive=True)
                  if "rhodes" in os.path.basename(p).lower()]
    found.sort(key=lambda p: ("v8 pro" not in os.path.basename(p).lower(), len(p)))
    if not found:
        sys.exit("Rhodes V8 Pro.vst3 is not in the usual folders. Give its path: --plugin /path/to/it.vst3")
    return found[0]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--plugin", help="path of Rhodes V8 Pro.vst3")
    a = a.parse_args()
    try:
        import numpy as np
        from pedalboard import load_plugin
        from pedalboard.io import AudioFile
    except ImportError as e:
        sys.exit(f"{e}. First: python3 -m pip install pedalboard numpy")
    lost = [f"state_{e}.bin" for e in ERAS if not os.path.exists(os.path.join(HERE, f"state_{e}.bin"))]
    if lost:
        sys.exit(f"Not beside this script: {', '.join(lost)}")

    db = lambda x: 20 * np.log10(max(float(x), 1e-9))

    def play(plugin, key=None, vel=0, hold=HOLD, tail=TAIL):
        """One note in real time, or silence. The key goes down at .05 s."""
        n = int((.05 + hold + tail) * SR)
        events = [] if key is None else [(int(.05 * SR), [0x90, key, vel]), (int((.05 + hold) * SR), [0x80, key, 0])]
        out, begun = [], time.monotonic()
        for at in range(0, n, CHUNK):
            now = [(bytes(m), (t - at) / SR) for t, m in events if at <= t < at + CHUNK]
            out.append(np.array(plugin(now, duration=CHUNK / SR, sample_rate=SR, num_channels=2, buffer_size=512, reset=False)))
            time.sleep(max(0., begun + (at + CHUNK) / SR - time.monotonic()))
        return np.concatenate(out, 1)[:, :n]

    def level(y):
        x = y.mean(0)
        w = np.abs(x[int(.02 * SR):int(.13 * SR)])
        s = int(.02 * SR) + int(np.argmax(w > .02 * w.max()))
        return db(np.sqrt(np.mean(x[s + int(.05 * SR):s + int(.45 * SR)] ** 2)))

    def suspects(row):
        """Strengths whose best take is out of line: all of them if the key hardly gets louder, or one well under a softer one."""
        vels = sorted(row)
        best = [max(level(y) for y in row[v]) for v in vels]
        if best[-1] - best[0] < 5:
            return vels
        out = [v for i, v in enumerate(vels) if i and best[i] < max(best[:i]) - 2.5]
        return out + [v for v in vels if v not in out and abs(np.subtract(*sorted(map(level, row[v]))[-2:])) > 2]

    path = a.plugin or find_plugin()
    notes = sum(len(kind[1]) for _, _, rows in ERAS.values() for _, kind in rows) * 2 + len(ERAS)
    print(f"Loading {path}\n{notes} recordings in real time: about {notes * 7 / 60:.0f} minutes, more if notes have to be repeated.", flush=True)
    plugin = load_plugin(path)
    files, about, bad = [], {"plugin": os.path.basename(path), "version": str(getattr(plugin, "version", "")), "eras": {}}, []

    for era, (folder, old_gain, rows) in ERAS.items():
        print(f"\n'{era}: loading the preset", flush=True)
        with open(os.path.join(HERE, f"state_{era}.bin"), "rb") as f:
            plugin.raw_state = f.read()
        play(plugin, hold=4., tail=0.)
        for _ in range(10):
            if np.abs(play(plugin, 62, 100, .5, .5)).max() > 1e-4:
                break
            print("   silent; waiting for its samples", flush=True)
            time.sleep(2)
        else:
            sys.exit("The plugin stays silent. Open it once in a DAW to see that it is signed in, then run this again.")
        play(plugin, hold=1., tail=0.)
        gain = old_gain / 2                              # half the first run's, to leave room for notes that were too quiet then
        ref = play(plugin, REF_KEY, REF_VEL)
        off = level(ref * old_gain) - REF_LEVEL[era]
        print(f"   reference note {off:+.1f} dB from the first run" + ("  WARNING: not the same sound or level?" if abs(off) > 2 else ""), flush=True)
        takes = [("ref", REF_KEY, REF_VEL, 0, ref)]
        for key, (kind, vels) in rows:
            row = {v: [] for v in vels}
            for attempt in range(4):
                todo = vels if attempt < 2 else suspects(row)
                for v in todo:
                    row[v].append(play(plugin, key, v))
                    print(f"\r   key {key} velocity {v:3d} take {len(row[v])}: {level(row[v][-1] * old_gain):6.1f} dB   ", end="", flush=True)
                    play(plugin, hold=.3, tail=0.)
            left = suspects(row)
            print(f"\r   key {key}: " + "  ".join(f"{v}:{max(level(y * old_gain) for y in row[v]):.0f}" for v in vels) +
                  (f" dB   STILL ODD at {left}" if left else " dB   good") + " " * 12, flush=True)
            bad += [(era, key, v) for v in left]
            takes += [(kind, key, v, n, y) for v in vels for n, y in enumerate(row[v])]
        peak = max(np.abs(y).max() for *_, y in takes)
        gain = min(gain, .95 / max(peak, 1e-9))
        about["eras"][era] = {"folder": folder, "gain": gain, "old_gain": old_gain, "reference_off_db": off,
                              "odd": [[k, v] for e, k, v in bad if e == era], "notes": []}
        os.makedirs(os.path.join(HERE, "v8_recapture", folder), exist_ok=True)
        for kind, key, v, n, y in takes:                 # written era by era: an interruption costs one era at most
            name = f"{folder}/{kind}_{key:03d}_{v:03d}_{n}.flac"
            with AudioFile(os.path.join(HERE, "v8_recapture", name), "w", SR, 2, bit_depth=24) as f:
                f.write(np.ascontiguousarray(y * gain, dtype=np.float32))
            files.append(name)
            about["eras"][era]["notes"].append({"file": name, "kind": kind, "key": key, "velocity": v, "take": n, "level_db": level(y)})

    with open(os.path.join(HERE, "v8_recapture", "notes.json"), "w", encoding="utf-8") as f:
        json.dump(about, f, indent=1)
    out = os.path.join(HERE, "v8_recapture.zip")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        for n in ["notes.json"] + files:
            z.write(os.path.join(HERE, "v8_recapture", n), f"v8_recapture/{n}")
    print(f"\n{out}: {len(files)} recordings, {os.path.getsize(out) / 1e6:.0f} MB")
    if bad:
        print("Still odd after four takes:", ", ".join(f"'{e} key {k} velocity {v}" for e, k, v in bad))
        print("Send the zip all the same: that suggests the preset itself has no sample there.")


if __name__ == "__main__":
    main()
