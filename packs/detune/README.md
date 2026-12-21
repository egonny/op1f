# detune

Per-synth fine tuning (-100 to +100 cents) for the OP-1 Field running [open-field](https://github.com/LaP0573/open-field) on OS 1.7.3 / `1.7.3+1`.

Instead of changing the global keyboard detune for every synth, `detune` adds a per-synth cent offset right inside the stock **Shift + T2** play mode screen—rendered in the native font and color, and saved with each synth slot and preset.

## Usage

See [manual.md](manual.md) for the on-device guide.

1. In Synth mode, open **T2** and hold **Shift** to view the play mode screen.
2. Click the **grey** encoder to switch the grey column from **BEND RANGE** to **DETUNE**.
3. Turn the **grey** encoder to adjust from `-100` to `+100` cents (1 cent per step).
4. Hold the **grey** encoder for 0.5 s to reset to `0 cents`.
5. Click **grey** again—or release **Shift**—to return **grey** to **BEND RANGE**.

Per-synth detune stacks on top of the unit's global **Shift + COM → T1 → KEYBOARD** detune setting and persists per synth slot (1–8) and inside saved synth presets.

## Install

Requires an OP-1 Field on OS **1.7.3** or **`1.7.3+1`** with [open-field](https://github.com/LaP0573/open-field) and `base.pack` (Level 7+).

1. Download `detune.pack` from the latest `detune-v*` release.
2. Copy `detune.pack` into `packs/` in USB disk mode (or send it via the open-field install page).
3. Reboot your OP-1 Field.

To uninstall, delete `detune.pack` from `packs/` and reboot. Holding **Help** while powering on boots stock firmware with no packs loaded.

## Build from source

Requires Python 3 and a local [open-field](https://github.com/LaP0573/open-field) checkout with the Blackfin toolchain fetched (`open-field/docs/build.md`):

```bash
OPEN_FIELD=/path/to/open-field python -I build.py
```

The built binary is written to `out/detune.pack`.

## Technical notes

- **Size:** 2,392 bytes (`out/detune.pack`), 48 bytes BSS.
- **Persistence:** Level 7 `keeps` ask (`detune_cents` bare integer in synth presets and slots).
- **Audio pitch:** Updates the OS 1.7.3 synth-only detune index word (`0x848c51e4`, 1200 = 0 cents) rather than modifying the note pitch table—works across stock synth engines and Level 9 pack engines.
- **UI hook:** One 4-byte vtable word entry (`0x848d3b6c`, Screen `49` draw method, verified by CRC-32 at boot) swaps the stock SVG labels cleanly between `bend range` / `<n> semitones` and `detune` / `<n> cents`.
- **Hardware testing:** Built and tested on an OP-1 Field running OS `1.7.3+1`.
