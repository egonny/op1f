#!/usr/bin/env python3
"""Record the Rhodes V8 plugin note by note, for ridgeback to be measured against. Needs nothing else of this repository.

    python3 -m pip install pedalboard numpy
    python3 capture_v8.py --name mk1          # opens the plugin: choose the sound, wait until it has loaded, close the window
    python3 capture_v8.py --name mk1 --quick  # 6 notes only, to hear that it works

The script waits for as long as the plugin's window is open. Close it, or press Enter in the terminal, and it records.

If the plugin freezes here, let a DAW play it instead (add --quick to both for the short run):
    python3 capture_v8.py --name mk1 --midi            # writes v8_mk1.mid: put it at the very start of a track with the plugin
    python3 capture_v8.py --name mk1 --from mk1.wav    # cuts up what the DAW exported (WAV, not normalised, from the start)

In the plugin: every effect, amp, cabinet, tremolo and reverb off, tone controls flat. One run a sound, each with its own name.
Makes v8_<name>.zip here: FLAC files, all at one gain, and notes.json with the plugin's settings.
"""
import argparse, glob, json, os, struct, sys, threading, time, zipfile

SR = 44100
KEYS = [29, 35, 40, 45, 50, 55, 59, 62, 65, 71, 76, 81, 86, 91, 96]      # the keys the model is fitted on
VELS = [30, 60, 84, 103, 119]
CHECK_KEYS, CHECK_VELS = [33, 43, 48, 53, 57, 68, 74, 79, 88], [45, 72, 111]  # never fitted on, only tested against
HOLD, TAIL = 5.0, 1.2                                                    # seconds held, and after the key is let go
PLACES = ["/Library/Audio/Plug-Ins/VST3", "~/Library/Audio/Plug-Ins/VST3", "/Library/Audio/Plug-Ins/Components",
          "~/Library/Audio/Plug-Ins/Components", "C:/Program Files/Common Files/VST3"]
CHORDS = [(0.0, 2.6, (40, 55, 59, 62, 66), 70), (3.0, 2.6, (45, 55, 60, 64, 71), 95), (6.0, 0.5, (38, 54, 60, 64, 69), 118),
          (7.0, 2.5, (43, 53, 59, 64, 69), 50)]


SLOT = 6.5                                                               # in the MIDI file, a note starts every so many seconds


def note(k, v, t, hold):
    return [(t, (0x90, k, v)), (t + hold, (0x80, k, 0))]


def chord_events(at):
    return [e for t, hold, keys, v in CHORDS for k in keys for e in note(k, v, at + t + .05, hold)]


def write_midi(path, todo):
    """All the notes one after another, then the chords: 120 beats a minute, 480 ticks a beat, so 960 ticks a second."""
    events = [e for i, (_, k, v, _) in enumerate(todo) for e in note(k, v, i * SLOT + .05, HOLD)] + chord_events(len(todo) * SLOT)
    body, last = b"\x00\xff\x51\x03" + (500000).to_bytes(3, "big"), 0
    for tick, m in sorted((round(t * 960), m) for t, m in events):
        wait, last = tick - last, tick
        size = [wait & 127]
        while wait > 127:
            wait >>= 7
            size.insert(0, wait & 127 | 128)
        body += bytes(size) + bytes(m)
    body += b"\x00\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 480) + b"MTrk" + struct.pack(">I", len(body)) + body)


def cut_up(path, todo, np, AudioFile):
    """The takes out of a DAW's export of that MIDI file."""
    with AudioFile(path).resampled_to(SR) as f:
        y = f.read(int(f.frames))
    y = np.repeat(y, 2, 0) if len(y) == 1 else y[:2]
    loud = np.abs(y).max(0)

    def onset(a, b):
        part = loud[max(0, int(a * SR)):int(b * SR)]
        if not len(part) or part.max() < 1e-4:
            sys.exit(f"Nothing sounds between {a:.1f} and {b:.1f} s of {path}: was all of it exported, from the start, at tempo 120, with the same --quick or not?")
        return max(0., a) + float(np.argmax(part > part.max() * .1)) / SR

    shift = onset(0, SLOT - 1) - .05
    end = len(todo) * SLOT
    late = onset(end + shift - .5, end + shift + 1) - (end + shift + .05)
    if abs(late) > .06:
        sys.exit(f"The chords come {late:+.2f} s off. Set the DAW's tempo to 120 and export again.")
    piece = lambda t, n: np.pad(y, ((0, 0), (0, SR * 12)))[:, max(0, int((t + shift) * SR)):][:, :int(n * SR)]
    print(f"{path}: {len(todo)} notes and the chords found, starting {shift * 1000:+.0f} ms from where they were written")
    return [piece(i * SLOT, .05 + HOLD + TAIL) for i in range(len(todo))], piece(end, 11.)


def find_plugin():
    found = [p for place in PLACES for p in glob.glob(os.path.join(os.path.expanduser(place), "**", "*"), recursive=True)
             if p.lower().endswith((".vst3", ".component")) and "rhodes" in os.path.basename(p).lower()]
    found = [p for p in found if not any(q != p and p.startswith(q + os.sep) for q in found)]
    if not found:
        sys.exit("No Rhodes plugin in the usual folders. Give its path: --plugin /path/to/it.vst3")
    if len(found) > 1:
        print("Found:", *found, sep="\n  ")
        print("Taking the first; --plugin chooses another.")
    return found[0]


def plan(quick):
    if quick:
        return [("fit", k, v, 0) for k in (40, 62, 86) for v in (60, 119)]
    notes = [("fit", k, v, 0) for k in KEYS for v in VELS]
    notes += [("check", k, v, 0) for k in CHECK_KEYS for v in CHECK_VELS]
    return notes + [("again", k, 84, n) for k in (40, 62, 86) for n in (1, 2, 3)]   # does it vary from strike to strike?


def settings(plugin):
    out = {}
    for name, p in getattr(plugin, "parameters", {}).items():
        try:
            out[name] = {"raw": float(p.raw_value), "text": str(getattr(plugin, name))}
        except Exception as e:
            out[name] = {"error": str(e)}
    return out


def record(plugin, events, seconds):
    messages = [(bytes(m), t) for t, m in sorted(events, key=lambda e: e[0])]
    return plugin(messages, duration=seconds, sample_rate=SR, num_channels=2, buffer_size=512, reset=True)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--name", required=True, help="a short name for this sound, such as mk1")
    a.add_argument("--plugin", help="path of the .vst3 or .component")
    a.add_argument("--quick", action="store_true", help="6 notes only")
    a.add_argument("--no-window", action="store_true", help="do not open the plugin's window")
    a.add_argument("--midi", action="store_true", help="only write the notes as a MIDI file, for a DAW to play")
    a.add_argument("--from", dest="audio", metavar="WAV", help="use the DAW's export of that MIDI file")
    a = a.parse_args()
    if not a.name.replace("-", "").replace("_", "").isalnum():
        sys.exit("--name: letters, digits, - and _ only")
    todo = plan(a.quick)
    if a.midi:
        write_midi(f"v8_{a.name}.mid", todo)
        print(f"v8_{a.name}.mid: {len(todo)} notes and some chords, {(len(todo) * SLOT + 11) / 60:.1f} minutes. Keep the DAW's tempo at 120.")
        return
    try:
        import numpy as np
        from pedalboard import load_plugin
        from pedalboard.io import AudioFile
    except ImportError as e:
        sys.exit(f"{e}. First: python3 -m pip install pedalboard numpy")

    db = lambda x: 20 * np.log10(max(float(x), 1e-9))
    takes, plugin, drift = [], None, 0.
    label = lambda kind, k, v, n: {"file": f"{kind}_{k:03d}_{v:03d}_{n}.flac", "kind": kind, "key": k, "velocity": v, "take": n}
    if a.audio:
        path = a.audio
        cut, chords = cut_up(path, todo, np, AudioFile)
        takes = [(label(*t), y) for t, y in zip(todo, cut)]
    else:
        path = a.plugin or find_plugin()
        print("1. Loading", path, "(look for a sign-in window of the plugin's, perhaps behind this one)", flush=True)
        plugin = load_plugin(path)
        if not getattr(plugin, "is_instrument", True):
            sys.exit("That is an effect, not an instrument.")
        if not a.no_window:
            print("2. The plugin's window opens now. Choose the sound, turn its effects off, wait until it has loaded.")
            print("   THEN CLOSE THAT WINDOW, or press Enter here: nothing is recorded while it is open.", flush=True)
            done = threading.Event()
            threading.Thread(target=lambda: (sys.stdin.readline(), done.set()), daemon=True).start()
            plugin.show_editor(done)
        print("3. Window closed. Trying one note...", flush=True)
        for attempt in range(10):                          # the samples may still be coming off the disk
            first = record(plugin, note(62, 100, .05, 1.), 1.5)
            if np.abs(first).max() > 1e-4:
                break
            print("   silent; waiting for its samples", flush=True)
            time.sleep(2)
        else:
            sys.exit("The plugin stays silent. Is it signed in and is a sound loaded? Nothing was written.")
        print("4. It sounds. Recording:", flush=True)
        for i, (kind, k, v, n) in enumerate(todo, 1):
            y = record(plugin, note(k, v, .05, HOLD), .05 + HOLD + TAIL)
            takes.append((label(kind, k, v, n), y))
            print(f"\r{i}/{len(todo)}  key {k} velocity {v}: {db(np.abs(y).max()):6.1f} dB   ", end="", flush=True)
        chords = record(plugin, chord_events(0), 11.)
        # A plugin that streams its samples can fall behind when run faster than it is heard: the same note must come out alike.
        _, k, v, _ = todo[0]
        once, twice = takes[0][1], record(plugin, note(k, v, .05, HOLD), .05 + HOLD + TAIL)
        drift = abs(db(np.sqrt(np.mean(once ** 2))) - db(np.sqrt(np.mean(twice ** 2))))
    takes.append(({"file": "chords.flac", "kind": "chords", "score": CHORDS}, chords))
    silent = [t["file"] for t, y in takes if np.abs(y).max() < 1e-5]

    gain = .9 / max(np.abs(y).max() for _, y in takes)     # one gain for all, so that they keep their levels
    folder = f"v8_{a.name}"
    os.makedirs(folder, exist_ok=True)
    about = {"name": a.name, "plugin": os.path.basename(path), "version": str(getattr(plugin, "version", "")), "sample_rate": SR,
             "onset": .05, "hold": HOLD, "gain": float(gain), "silent": silent, "repeat_difference_db": drift,
             "settings": settings(plugin) if plugin else {}, "notes": [t for t, _ in takes]}
    with open(os.path.join(folder, "notes.json"), "w", encoding="utf-8") as f:
        json.dump(about, f, indent=1)
    for t, y in takes:
        same = np.abs(y[0] - y[1]).max() < 1e-6
        with AudioFile(os.path.join(folder, t["file"]), "w", SR, 1 if same else 2, bit_depth=24) as f:
            f.write(np.ascontiguousarray((y[:1] if same else y) * gain, dtype=np.float32))
    names = ["notes.json"] + [t["file"] for t, _ in takes]
    with zipfile.ZipFile(folder + ".zip", "w", zipfile.ZIP_STORED) as z:
        for n in names:
            z.write(os.path.join(folder, n), f"{folder}/{n}")
    print(f"\n{folder}.zip: {len(takes)} recordings, {os.path.getsize(folder + '.zip') / 1e6:.0f} MB")
    if silent:
        print(f"WARNING: {len(silent)} came out silent: {', '.join(silent[:5])}")
    if drift > 1.5:
        print(f"WARNING: the same note differed by {drift:.1f} dB when played twice; the plugin may not have kept up.")


if __name__ == "__main__":
    main()
