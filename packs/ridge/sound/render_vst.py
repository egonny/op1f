#!/usr/bin/env python3
"""Zero-DAW offline VST3/AU MIDI renderer for Ridgeback 4-breed calibration.

Loads any macOS VST3 or Audio Unit instrument directly via Spotify's `pedalboard`,
optionally opens its native GUI so you can pick a preset & bypass FX (saving its
exact binary preset state for repeatable headless re-renders), and renders our
entire 60-note + 3-phrase reference kit offline in ~5-10 seconds per breed.

Usage:
  # 1. List installed VST3 / AU plugins:
  ./v/bin/python render_vst.py --list

  # 2. Interactive 4-breed capture wizard (opens VST GUI once per era, saves states & renders all 4):
  ./v/bin/python render_vst.py --plugin "Rhodes V8" --all-4 --out-dir refs_v8pro

  # 3. Single breed with GUI (saves state + renders full 60-note + 3-phrase kit):
  ./v/bin/python render_vst.py --plugin "Rhodes V8" --gui --tag 65 --out-dir refs_v8pro

  # 4. Headless re-render from saved state (or with --set param=val overrides):
  ./v/bin/python render_vst.py --plugin "Rhodes V8" --load-state refs_v8pro/state_65.bin --tag 65 --out-dir refs_v8pro

  # 5. Inspect plugin parameters / dry-bypass candidates:
  ./v/bin/python render_vst.py --plugin "Rhodes V8" --list-params
"""
import argparse, json, pathlib, sys, time
import numpy as np
from scipy.io import wavfile
import pedalboard

SR = 44100
HERE = pathlib.Path(__file__).resolve().parent
PLUGIN_DIRS = [
    pathlib.Path('/Library/Audio/Plug-Ins/VST3'),
    pathlib.Path.home() / 'Library/Audio/Plug-Ins/VST3',
    pathlib.Path('/Library/Audio/Plug-Ins/Components'),
    pathlib.Path.home() / 'Library/Audio/Plug-Ins/Components',
]

def find_plugins():
    found = []
    for d in PLUGIN_DIRS:
        if not d.exists():
            continue
        for ext in ('*.vst3', '*.component'):
            for p in sorted(d.glob(ext)):
                found.append(p)
    return found

def resolve_plugin(spec):
    p = pathlib.Path(spec)
    if p.exists():
        return p
    q = spec.lower()
    matches = [fp for fp in find_plugins() if q in fp.name.lower()]
    if not matches:
        sys.exit(f"No VST3/AU matching '{spec}'. Run with --list to see installed plugins.")
    # Prefer .vst3 over .component if both match
    matches.sort(key=lambda x: (0 if x.suffix == '.vst3' else 1, len(x.name)))
    return matches[0]

def to_mono(audio):
    arr = np.asarray(audio, dtype=np.float64)
    if arr.ndim == 2:
        # pedalboard returns (channels, samples)
        if arr.shape[0] <= 8 and arr.shape[0] < arr.shape[1]:
            arr = arr.mean(axis=0)
        else:
            arr = arr.mean(axis=1)
    return arr

def render_events(plugin, events, duration_sec, reset=True, buffer_size=512):
    """Render list of (t_sec, dur_sec, midi_pitch, velocity) cleanly via pedalboard."""
    if reset:
        # Warm up 100 ms after reset at standard DAW block size (512): many VST3 instruments
        # choke on pedalboard's default 8192-sample block or mute the first block after reset!
        plugin.process([], duration=0.1, sample_rate=SR, num_channels=2, buffer_size=buffer_size, reset=True)
    msgs = []
    for t0, dur, pitch, vel in events:
        msgs.append((bytes([0x90, int(pitch), int(vel)]), float(t0)))
        msgs.append((bytes([0x80, int(pitch), 0]), float(t0 + dur)))
    msgs.sort(key=lambda m: m[1])
    out = plugin.process(msgs, duration=float(duration_sec), sample_rate=SR, num_channels=2, buffer_size=buffer_size, reset=False)
    return to_mono(out)

def write_wav_f32(path, x):
    x = np.asarray(x, dtype=np.float32)
    peak = float(np.max(np.abs(x))) if len(x) else 0.0
    if peak > 0.999:
        x = x * (0.99 / peak)
    wavfile.write(str(path), SR, x)

def acoustic_summary(notes_audio, phrases_audio):
    """Quick physical summary (RMS, attack brightness, bell ratio, T60 sustain) for sanity-checking 4 breeds."""
    def band_rms(sig, flo, fhi):
        if len(sig) < 64:
            return 1e-12
        S = np.abs(np.fft.rfft(sig * np.hanning(len(sig))))
        f = np.fft.rfftfreq(len(sig), 1.0 / SR)
        m = (f >= flo) & (f < fhi)
        return float(np.sqrt(np.mean(S[m] ** 2)) / len(sig) * 2.0 + 1e-12)

    # Use E4_mf / E4_ff (mid register in our 12-key grid) for attack, sustain, and bark stats
    rms_all = [float(np.sqrt(np.mean(x ** 2)) + 1e-12) for x in phrases_audio.values()]
    rms_db = 20.0 * np.log10(np.mean(rms_all))

    e4_mf = notes_audio.get('E4_mf')
    e4_ff = notes_audio.get('E4_ff')
    att_bright_db = sus_drop_db = bark_h23_db = float('nan')
    if e4_mf is not None:
        a = e4_mf[int(0.05 * SR):int(0.11 * SR)]
        att_bright_db = 20.0 * np.log10(band_rms(a, 1500, 7500) / band_rms(a, 240, 680))
        e1 = float(np.sqrt(np.mean(e4_mf[int(0.35 * SR):int(0.65 * SR)] ** 2)) + 1e-12)
        e2 = float(np.sqrt(np.mean(e4_mf[int(2.05 * SR):int(2.45 * SR)] ** 2)) + 1e-12)
        sus_drop_db = 20.0 * np.log10(e1 / e2)
    if e4_ff is not None:
        b = e4_ff[int(0.10 * SR):int(0.35 * SR)]
        bark_h23_db = 20.0 * np.log10(band_rms(b, 550, 2000) / band_rms(b, 260, 420))
    return dict(
        phrase_rms_db=round(rms_db, 2),
        e4_mf_att_bright_db=round(att_bright_db, 2),
        e4_mf_decay_0p5_to_2p2s_db=round(sus_drop_db, 2),
        e4_ff_bark_mid_db=round(bark_h23_db, 2),
    )

def render_kit_for_breed(plugin, manifest, out_dir, tag, quick=False):
    """Render all 60 calibration notes + 3 phrases in ONE fast offline pass (~5-10s/breed, zero repeated resets!)."""
    t_start = time.time()
    out_dir = pathlib.Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    notes = manifest['notes']
    if quick:
        notes = [n for n in notes if n['midi'] in (33, 48, 64, 81) and n['vel_label'] in ('mf', 'ff')]

    # Build one continuous MIDI timeline with 1.0 s silent gap after each note release so dampers settle to silence
    gap_pad = 1.0
    events = []
    note_slices = []
    t = 0.5
    for n in notes:
        events.append((t, n['dur_sec'], n['midi'], n['vel']))
        dur_slice = n['dur_sec'] + n['release_sec']
        note_slices.append((n['name'], t, dur_slice))
        t += n['dur_sec'] + gap_pad

    t += 0.5
    phrase_slices = []
    for ph in manifest['phrases']:
        p_t0 = t
        p_len = (ph['end_sec'] - ph['start_sec']) + 0.5
        for e in ph['events']:
            events.append((p_t0 + e[0], e[1], e[2], e[3]))
        phrase_slices.append((ph['name'], p_t0, p_len))
        t += p_len + 0.8

    total_dur = t + 0.5
    full_audio = render_events(plugin, events, total_dur, reset=True).astype(np.float32)

    lead_s = int(0.05 * SR)
    notes_audio = {}
    for name, t0, dur_s in note_slices:
        i0 = max(0, int(round(t0 * SR)) - lead_s)
        i1 = min(len(full_audio), int(round((t0 + dur_s) * SR)))
        notes_audio[name] = full_audio[i0:i1]

    phrases_audio = {}
    for name, t0, dur_s in phrase_slices:
        i0 = max(0, int(round(t0 * SR)) - lead_s)
        i1 = min(len(full_audio), int(round((t0 + dur_s) * SR)))
        sig = full_audio[i0:i1]
        phrases_audio[name] = sig
        write_wav_f32(out_dir / f"ref_{tag}_{name}.wav", sig)

    write_wav_f32(out_dir / f"ref_{tag}_full.wav", full_audio)

    bundle = {f"note_{k}": v for k, v in notes_audio.items()}
    for k, v in phrases_audio.items():
        bundle[f"phrase_{k}"] = v
    np.savez_compressed(str(out_dir / f"ref_{tag}.npz"), **bundle)

    summary = acoustic_summary(notes_audio, phrases_audio)
    elapsed = time.time() - t_start
    print(f"  Rendered '{tag}': {len(notes_audio)} notes + {len(phrases_audio)} phrases in {elapsed:.1f}s -> {out_dir / f'ref_{tag}.npz'}", flush=True)
    print(f"    Stats: RMS={summary['phrase_rms_db']:+.1f} dB | E4 att-bright={summary['e4_mf_att_bright_db']:+.1f} dB | "
          f"E4 decay(0.5->2.2s)={summary['e4_mf_decay_0p5_to_2p2s_db']:.1f} dB | E4_ff bark={summary['e4_ff_bark_mid_db']:+.1f} dB", flush=True)
    if summary['phrase_rms_db'] < -80.0:
        print("    WARNING: rendered audio is silent! Check plugin output volume or try the .component (AU) version.", flush=True)
    return summary

def force_dry_fx(plugin):
    """Turn off modulation/time FX (chorus, delay, phaser, tremolo/pan) while preserving era preamp/EQ/cab."""
    bypassed = []
    for k in ('chorus_on', 'delay_on', 'phaser_on', 'pan_on'):
        if k in plugin.parameters and getattr(plugin, k):
            setattr(plugin, k, False)
            bypassed.append(k)
    if bypassed:
        print(f"    Auto-bypassed time/mod FX for dry calibration: {', '.join(bypassed)}")

def main():
    ap = argparse.ArgumentParser(description="Zero-DAW offline VST3/AU renderer for Ridgeback 4-breed calibration.")
    ap.add_argument('--list', action='store_true', help='List installed macOS VST3 and AU plugins')
    ap.add_argument('--plugin', type=str, help='Plugin path or name substring (e.g. "Rhodes V8", "Stage-73")')
    ap.add_argument('--list-params', action='store_true', help='Print plugin parameters and exit')
    ap.add_argument('--gui', action='store_true', help='Open VST native GUI before rendering (pick preset, close window)')
    ap.add_argument('--all-4', action='store_true', help='Interactive wizard: open GUI for 65, 73, 79, 84 in turn, save states & render all 4')
    ap.add_argument('--keep-fx', action='store_true', help='Do NOT auto-disable chorus/delay/phaser/pan before rendering')
    ap.add_argument('--tag', type=str, default='73', help='Era tag for output files (default: 73)')
    ap.add_argument('--load-state', type=str, help='Load saved binary plugin state before rendering')
    ap.add_argument('--set', action='append', default=[], help='Override parameter as name=value (repeatable)')
    ap.add_argument('--out-dir', type=str, default=str(HERE / 'refs_vst'), help='Output directory for WAV/NPZ/state files')
    ap.add_argument('--quick', action='store_true', help='Fast smoke-test subset (8 notes + 3 phrases)')
    args = ap.parse_args()

    if args.list:
        print("Installed macOS VST3 / AU plugins:")
        for fp in find_plugins():
            print(f"  {fp}")
        return

    if not args.plugin:
        ap.error("--plugin is required (or pass --list)")

    kit_json = HERE / 'ref_kit.json'
    if not kit_json.exists():
        sys.exit(f"Missing {kit_json}. Run make_ref_kit.py first.")
    manifest = json.loads(kit_json.read_text())

    plug_path = resolve_plugin(args.plugin)
    print(f"Loading plugin: {plug_path}")
    plugin = pedalboard.load_plugin(str(plug_path))
    if not plugin.is_instrument:
        sys.exit(f"{plug_path.name} is not an instrument plugin.")

    if args.list_params:
        for name, param in sorted(plugin.parameters.items()):
            print(f"  {name:42s} = {getattr(plugin, name)!r}  (range: {param.range})")
        return

    out_dir = pathlib.Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.all_4:
        eras = [
            ('65', "Classic Rhodes -> SparkleTop '69  (Felt Hammers + Suitcase; pan/FX auto-bypassed)"),
            ('73', "Classic Rhodes -> MK1 Stage + Bass Boost  (Restored MK1)"),
            ('79', "Classic Rhodes -> MK2 Stage 1980  (MK2 Stage)"),
            ('84', "Classic Rhodes -> MKV 1984  (MKV; or Dyna-Mite if you want extra Dyno sparkle)"),
        ]
        # Phase 1: capture any missing preset states back-to-back with zero render wait between windows!
        for tag, desc in eras:
            state_path = out_dir / f"state_{tag}.bin"
            if state_path.exists():
                print(f"  [Reusing existing {state_path.name}]", flush=True)
                continue
            print(f"\n>>> Opening GUI for breed '{tag}': {desc}", flush=True)
            print("    Pick the preset in the Rhodes V8 Pro window, then CLOSE the window...", flush=True)
            plugin.show_editor()
            if not args.keep_fx:
                force_dry_fx(plugin)
            state_path.write_bytes(plugin.raw_state)
            print(f"    Saved preset state -> {state_path}", flush=True)

        # Phase 2: render all 4 breeds offline in one fast batch!
        print("\n>>> All 4 presets captured! Rendering 60 notes + 3 phrases per breed offline...", flush=True)
        summaries = {}
        for tag, _ in eras:
            state_path = out_dir / f"state_{tag}.bin"
            plugin.raw_state = state_path.read_bytes()
            if not args.keep_fx:
                force_dry_fx(plugin)
            summaries[tag] = render_kit_for_breed(plugin, manifest, out_dir, tag, quick=args.quick)
        (out_dir / 'summary.json').write_text(json.dumps(summaries, indent=2) + '\n')
        print("\n=== 4-BREED REFERENCE SUMMARY ===", flush=True)
        for tag in ('65', '73', '79', '84'):
            s = summaries[tag]
            print(f"  '{tag} | RMS={s['phrase_rms_db']:+5.1f} dB | att-bright={s['e4_mf_att_bright_db']:+5.1f} dB | "
                  f"decay={s['e4_mf_decay_0p5_to_2p2s_db']:4.1f} dB | bark={s['e4_ff_bark_mid_db']:+5.1f} dB", flush=True)
        return

    if args.load_state:
        plugin.raw_state = pathlib.Path(args.load_state).read_bytes()
        print(f"Loaded state from {args.load_state}")

    for item in args.set:
        k, v = item.split('=', 1)
        try:
            val = float(v) if '.' in v else int(v)
        except ValueError:
            val = v
        setattr(plugin, k, val)
        print(f"Set {k} = {getattr(plugin, k)!r}")

    if args.gui:
        print(f"Opening GUI for '{args.tag}'... Close the window when ready to render.", flush=True)
        plugin.show_editor()
        if not args.keep_fx:
            force_dry_fx(plugin)
        state_path = out_dir / f"state_{args.tag}.bin"
        state_path.write_bytes(plugin.raw_state)
        print(f"Saved preset state -> {state_path}", flush=True)

    render_kit_for_breed(plugin, manifest, out_dir, args.tag, quick=args.quick)

if __name__ == '__main__':
    main()
