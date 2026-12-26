# `pixel` — Pixel USB Audio Compatibility Pack (OP-1 Field OS `1.7.3`)

Adds a fourth option, **`pixel`**, to **`Shift + COM → T1 (system) → usb mode`**:

| Option | Value | USB Audio Mode |
| --- | --- | --- |
| `2 ch` | `0` | Stock High-Speed (480 Mbps), 44.1 kHz, 32-bit, 2 ch in / 2 ch out |
| `8 ch` | `1` | Stock High-Speed (480 Mbps), 44.1 kHz, 32-bit, 2 ch in / 8 ch out |
| `10 ch` | `2` | Stock High-Speed (480 Mbps), 44.1 kHz, 32-bit, 2 ch in / 10 ch out |
| **`pixel`** | **`3`** | **Full-Speed (12 Mbps), 48 kHz, 16-bit, 2 ch in / 2 ch out** |

Disk mode, MTP, Serial, and Composite USB modes stay High-Speed even when `pixel` is selected, and switching back to `2 ch` / `8 ch` / `10 ch` restores stock High-Speed 44.1 kHz 32-bit USB audio without rebooting.

## Why this fixes Pixel AoC USB Audio

Live Pixel 10 Pro XL (`mustang`, Android 16) AoC DSP logs showed three compounding incompatibilities with stock OP-1 Field USB Audio:

1. **High-Speed 44.1 kHz capture rejection:** Pixel AoC refuses High-Speed 44.1 kHz USB capture (`Alert: 44100Hz, >=HS`, `rc = -1`), leaving recording dead.
2. **2× High-Speed feedback mismatch:** `smxUSBD` always sends 3-byte Full-Speed `10.14` feedback (`44.1 × 2¹⁴`), which Pixel AoC decodes as High-Speed `16.16` per 125 µs microframe (`88,200 Hz`, rejected as invalid).
3. **44.1 kHz capture dejitter underruns & 32-bit playback mismatch:** Even at Full-Speed (`Speed=1`), Android's Audio HAL opens the AoC capture pipe at 48 kHz with no input ASRC, causing `USB RX Dejitter underrun` every ~9.4 ms (`-8.1%` drift).

In **`pixel`** mode, this pack configures the OP-1 Field to present the exact same UAC 1.0 wire format as Teenage Engineering's EP-133 — **Full-Speed (`bInterval = 1`), 48,000 Hz, 16-bit stereo PCM, `wMaxPacketSize = 196` bytes** — using the OP-1 Field firmware's **built-in polyphase sinc resampler** (`0x8d4e67e8` RX and `0x8d4e6c64` TX, the same resampler used in USB Host mode for 48 kHz interfaces). It also raises the 48 kHz RX ring latency offset (`[0x8401df20]`, `64 → 112` samples) so the 16-tap FIR resampler never overruns the write cursor on phase troughs, and widens the Full-Speed USB packet-arrival jitter reset threshold (`0.20 ms → 0.90 ms`) to prevent spurious 10 ms mute resets.

## Build

```sh
python3 packs/pixel/build.py
```

The built pack is written to `packs/pixel/out/pixel.pack`.

## Install & Use

See [manual.md](manual.md) for the on-device guide.

1. Copy `packs/pixel/out/pixel.pack` to `/packs/pixel.pack` on the OP-1 Field (via Disk/MTP mode with `open-field` installed).
2. Reboot the OP-1 Field.
3. Open **`Shift + COM → T1 (system) → usb mode`** and select **`pixel`**.
4. Connect to the Pixel over USB-C.

To revert, select `2 ch` / `8 ch` / `10 ch` or remove `/packs/pixel.pack` (or hold `Help` on boot for recovery).
