# pond

A warm, intimate grand piano for the OP-1 Field running [open-field](https://github.com/LaP0573/open-field) on OS 1.7.3 / `1.7.3+1`, and a pond that moves as it plays.

Bulrushes stand in the water in the curve of a piano's wing, the low notes' tall ones on the left. A note bends its bulrush and sends a ring over the pond; the others sway and the lily pads rock when it reaches them.

| Knob | Name | From | To | In the pond |
|---|---|---|---|---|
| blue | body | small mono feel: tight, focused, pure mono | big stereo feel: deep, wide, enveloping | how far the rings reach |
| ochre | tail | short | long and clean | how tall the bulrushes stand |
| grey | drift | in tune | an old piano nobody tunes | how far their leaves fall away |
| red | felt | crisp hard hits | deeply muted felt hits | their heads: a thin spike, up to thick down that sheds seeds |

Each name stands beside its part. While a knob turns, only its part keeps its colour and a pop-up shows the number.

See [manual.md](manual.md) for the on-device guide.

## Status

Version 1 is built and verified on Mac and in GDB's Blackfin BF533 simulator, **not yet run on an OP-1 Field**; earlier prototypes were. See "Tested" below.

## Install

Requires an OP-1 Field on OS **1.7.3** or **`1.7.3+1`** with open-field and `base.pack` (level 10).

1. On the [install page](https://lap0573.github.io/open-field/), connect, click **+**, choose `out/pond.pack` and send it. (Or copy it into `packs/` in USB disk mode and restart.)
2. After one more restart, pick the sound **pond piano** in the folder `pond` of the sound browser. Or, on a synth sound, hold **shift**, press **T1** and pick **pond**; that keeps the envelope, effect and volume the sound had, so it may be quieter.

To uninstall, take it off on the install page, or delete `pond.pack` from `packs/` and restart. Holding **Help** while powering on starts the unit without packs.

## Build from source

Requires Python 3, the Blackfin toolchain (`open-field/docs/build.md`), and for the first build (when `pond.bin` is not yet built locally): `numpy`, `scipy`, `ffmpeg`, and a C compiler.

```bash
git submodule update --init
python3 build.py
```

The result is `out/pond.pack`, with the recordings inside. On the first build, `build.py` automatically runs `make_bank.py` (with `predict.c`), which downloads the 30 needed `v13` Salamander Grand Piano `.flac` recordings into `.salamander/` and generates `pond.bin` (subsequent builds reuse the cached `pond.bin`). `OPEN_FIELD=/path/to/open-field` builds against another checkout.

`make_tables.py` makes `pond_tables.h` (checked in; not needed for a normal build). `squeeze.py` packs `pond.bin` with Adaptive Golomb-Rice coding for the pack's file; `build.py` calls it. `python3 test/gold.py all` similarly fetches the needed Salamander velocity layers into `.salamander/`, generates all 12 locked Gold reference WAVs on the fly, and scores `pond.bin` against them.

## Technical notes

- **Recordings (`PND6`):** 30 zones (keys 21–108, every 3 semitones) from the Salamander Grand Piano `v13` studio recordings with concert stretch tuning preserved, encoded as Mid + Side stereo using 4-tap perceptual noise-shaped 8-bit signed LPC (`predict.c`). The attack and upper shimmer stay at 24 kHz; once energy above 5 kHz has decayed, long unlooped tails (`~7 s` in the core register) switch cleanly to direct 12 kHz cubic playback.
- **Size:** `2.87 MB` pack (`2.83 MB` compressed recordings via table-free per-block Adaptive Golomb-Rice coding in three pieces behind the lists). About `38 KB` of code stays in memory when idle.
- **Loading:** single-stage load into one `4.19 MB` memory block, unpacked in place before playback starts—zero flash I/O or background unpacking while playing. Memory is released ten seconds after the last synth sound stops using pond.
- **Felt (0–100):** continuous 3-MAC TPT/ZDF 2-pole Butterworth SVF (`0..50`) cascading into a fused 4th-order Butterworth SVF (`50..100`), with key tracking, velocity brightness, decaying `~2.8 kHz` hammer brilliance shelf below `20`, attack cushion (`0 ms` to `~11 ms`), and smooth loudness make-up gain.
- **Body (0–100):** continuous Mid/Side architecture. At `0`, Side processing is skipped completely (pure mono, L/R correlation `+1.00`, tight small cabinet low-shelf). As `body` rises to `100`, stereo width, keyboard spread, stereo-safe `~190 Hz` low-shelf, wood resonance SVF, and a 2-channel stereo early-reflection + 2×2 Householder FDN diffuser expand smoothly at flat loudness (`0.52 dB` RMS spread from `0` to `100`).
- **Tail (0–100):** pure additive exponential acoustic damper (`0` = tight damped decay, `50` = natural mid decay, `100` = zero added damper, preserving the full untouched Salamander decay cleanly on loud chords).
- **Click prevention:** exponential voice-steal de-click tail, per-block parameter smoothing on all live knob changes, click-free 2-pole/4-pole SVF handoff, and safe output clamping.
- **Cost, in the BF533 simulator:** `19,256` mean cycles/block, `14,773` max in mono (`body = 0`), `22,524–25,418` max on normal stereo chords, and `29,654` worst-case max 1.5 octaves above C8 (`32,000` declared). Voice state is `2,880 B` (`2,768 B` used), zero stack spills in hot DSP loops, and audio-thread stack usage is under 1 KB.

## Tested

Verified on Mac and in GDB's Blackfin BF533 simulator: `test/unpack.cpp` (bit-exact in-place unpack), `test/keys.cpp` (pitch across keys 21–124 with late pitch and glides), `test/hear.cpp` (acoustic sweeps for felt, body, tail, 6-note chords, live knob sweeps, voice stealing, and all-30-zone turn/loop crossings), `test/gold.py` (on-the-fly 12-clip 44.1 kHz Gold reference generator and perceptual scorer from Salamander recordings), and `test/unit.cpp` (bit-exact match between Mac and Blackfin simulator for both audio and visuals). Not yet tested on physical OP-1 Field hardware.

## Credits

The recordings are from the **Salamander Grand Piano** by **Alexander Holm**, a Yamaha C5, licensed under [Creative Commons Attribution 3.0](https://creativecommons.org/licenses/by/3.0/). They were processed for pond: 24 kHz / 12 kHz tails, shortened and looped, levelled, converted to Mid/Side stereo, and encoded with 8-bit 4-tap LPC. Pass this credit on with the pack.
