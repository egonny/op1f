# ridgeback's sound: where it stands

v21: a modelled Rhodes in four eras, fitted to recordings of Rhodes V8 Pro ('65 Sparkletop, '73 Mark I, '79 Mark II, '84 Mark V), with a short recorded attack on top. Checked on a computer only: not yet judged by ear, not run on a unit, cycles not measured.

## Set up

Run everything from this folder. The recordings (`v8_<era>/`, made by `capture_v8.py`, and `v8_recapture/`, by `recapture_v8.py`) are not in git.

    python3 -m venv v && v/bin/pip install -r requirements.txt
    export OMP_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1
    ALL_KEYS=1 v/bin/python fit_eras.py fit.json    # without ALL_KEYS nine keys stay unseen, for testing
    v/bin/python pack_eras.py fit.json              # v21.json, v21_attacks.npz
    v/bin/python dev/bake.py                        # dev/ridge_rods.h, dev/host.so
    v/bin/python score_eras.py                      # each era against its recordings
    v/bin/python chords_eras.py [old.so]            # chords nothing is fitted to; writes listen/v21_<era>.wav
    python3 ../build.py                             # the pack (OPEN_FIELD names the checkout)

## The model

A rod swings in front of a pickup whose curve is fitted per era; the output is the field's rate of change. Each key has its own distance, bend, decay and tuning, blended between the 24 recorded keys when baking, at nine strengths. The recorded attack (what is left once the harmonics are taken out) goes in before the last low-pass. The sustain holds no samples in any era.

- The hammer's contact is at most .9 cycle of the note. At 1.75 cycles it has no strength at the note's pitch, and soft notes from about key 64 up vanished.
- `warp_rod` squares with both halves of the position. With the upper half alone, soft bass notes hissed.
- `dev/bake.py` sets loudness by measuring the compiled engine, so bake again after any change to `ridge_sound.h`.

## Scores

`score_eras.py`: dB columns, lower is better; `score` is 0 to 100, higher is better. "check" keys are in the shipped fit, so those rows are not held out. The chords are.

| | '65 | '73 | '79 | '84 |
|---|---|---|---|---|
| score, fit keys, v20 / v21 | 48 / 60 | 49 / 59 | 40 / 57 | 39 / 53 |
| score, check keys | 54 / 62 | 50 / 62 | 43 / 54 | 41 / 51 |
| chords, spectral distance (lower is better) | 1.86 / 1.77 | 2.26 / 1.84 | 2.37 / 2.03 | 2.34 / 2.29 |

V8 is uneven from key to key, and so is this: jumps in tone between neighbours are in the recordings.

## The recordings

The first run missed V8's main sample at key 29 ('73, '79), keys 29, 33 and 35 ('84) and in a few single takes. `recapture_v8.py` recorded those keys again in real time; `v8takes.py` puts them in place of the first ones.

The lowest keys fit worst. The curve and EQ all keys share are therefore fitted from key 36 up (`SHARED_FROM`), and the keys below follow them: with the lowest included, the '84's chords came out worse than v20's.

## Still open

- Blackfin cycles: `dev/sim.sh` needs the patched simulator.
- Above about 4 kHz, long notes on the '73, '79 and '84 still have more level than V8, which is near silence there.
- The lowest keys (29 to 35) are the least accurate.
- `fuzz` at 100 adds 9 to 10 dB (v20: 7 to 8).

The simulator is GDB 15.2's with `dev/bfin-sim.patch`, configured with `--target=bfin-elf --disable-gdb --disable-gdbserver --disable-gdbsupport --disable-binutils --disable-ld --disable-gas --disable-gprof --disable-werror`. It is a BF533, so its cycles are a guide only.

## Sources

Recordings: [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d) by Jeff Learman. Its licence file says CC BY 4.0 and its .sfz says CC-SA-BY, so settle that before publishing any of its audio. For reference only, no code copied: [velvet73](https://github.com/nagualcode/velvet73) (MIT) and [ToneWerk](https://github.com/Michi71/ToneWerk) (GPL, so compare by ear only).
