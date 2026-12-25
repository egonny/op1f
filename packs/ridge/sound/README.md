# ridgeback's sound: where it stands

A modelled Rhodes ('73 only so far), measured against the jRhodes3d recordings. **Not in the pack yet**: `../ridge.cpp` still writes silence. Nothing here has run on a real OP-1 Field.

## Set up

Run everything from this folder.

    python3 -m venv v && v/bin/pip install -r requirements.txt
    ./get_recordings.sh            # jRhodes3d into jr/, decoded into w/ (git, ffmpeg)
    v/bin/python dev/bake.py       # v5.json -> dev/ridge_rods.h
    c++ -O2 -std=gnu++11 -shared -fPIC -o dev/host.so dev/host.cpp
    v/bin/python dev/cmp.py        # engine against the model and the recordings, per key
    v/bin/python out6.py           # the WAVs for listen/listen.html

The recordings and all audio made from them are left out of git. For the refits (`v5.py`), set `OMP_NUM_THREADS=1 VECLIB_MAXIMUM_THREADS=1`.

## What is what

- `v5.py`, `v5.json`: the current model and its settings per measured key. `v2` to `v4` are its earlier stages, which it still builds on.
- `demo5.py`: the model played at any key and strength. `out6.py`: the test music and its scores.
- `dev/ridge_sound.h`, `dev/ridge_rods.h`: the whole-number engine and its generated tables.
- `dev/sim.sh`: cycles and a checksum on the simulated Blackfin. `dev/sweep.cpp`: every key, for overflow and clipping.
- The other scripts are one-off measurements.

The simulator is GDB 15.2's with `dev/bfin-sim.patch`, configured with `--target=bfin-elf --disable-gdb --disable-gdbserver --disable-gdbsupport --disable-binutils --disable-ld --disable-gas --disable-gprof --disable-werror`. It is a BF533, so its cycles are a guide only.

## The model

A rod swings in front of a pickup with the curve `.4 exp(-y²/2) + .6/(1+y²)`; the output is that field's rate of change. One hammer push starts the rod, its tone bar, three metal overtones and seven tones of the frame (38 to 100 Hz) that all keys share. Added after the pickup: a knock and a noise tick. Loud notes fade faster, and below key 59 the magnet pulls their pitch. Last comes the tone shaping of the recorded instrument.

## Measured

Average difference from the recordings, dB:

| | v4 | v5 | whole-number engine |
|---|---|---|---|
| A phrase | 3.97 | 3.24 | 3.36 |
| Chords | 3.78 | 2.78 | 2.97 |

- Engine: 28,900 to 37,800 cycles a block while ringing, 40,900 to 45,000 at the strike. A pack may declare at most 40,000.
- Same checksum on the Mac and the simulator (`0a06d996`); no clipping or overflow in the sweep.

## Still open

- Egon has not yet judged v5 or the whole-number engine by ear.
- The strike is over the 40,000 cycles.
- The lowest keys are the least accurate (29 and 35: 4 to 5 dB), and hard low notes are about 2 dB short at 60 to 120 Hz. In the phrase, above 4 kHz is about 4 dB too strong.
- Keys between the measured ones use the nearest one's settings. Not yet checked: jumps where one hands over to the next.
- To do: the knobs (fuzz: preamp drive; bell: metallic ping; wag: left-right tremolo, needs stereo; bark: rod to pickup distance), the other three breeds, then `render` in `ridge.cpp`, `cycles` and `voice_bytes` (1,492 now) in `recipe.json`.
- `render` must leave out the envelope and velocity gain, which the unit applies itself. `bake.py` assumes a velocity gain of `.15 + .85 v`; that is a guess, not a measurement.

## Sources

Recordings: [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d) by Jeff Learman. Its licence file says CC BY 4.0 and its .sfz says CC-SA-BY, so settle that before publishing any of its audio. For reference only, no code copied: [velvet73](https://github.com/nagualcode/velvet73) (MIT) and [ToneWerk](https://github.com/Michi71/ToneWerk) (GPL, so compare by ear only).
