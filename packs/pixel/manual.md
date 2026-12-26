# pixel

Fixes USB audio in and out on Google Pixel phones (and other picky Android hosts) by adding a **pixel** USB audio mode.

## Enable

`shift` + `COM`, `T1`, **system**

Scroll to **usb mode** and select **pixel**. Your choice is saved across reboots.

Switch back to **2 ch**, **8 ch**, or **10 ch** anytime for stock High-Speed 44.1 kHz 32-bit audio (no reboot needed). Disk mode and MTP stay High-Speed either way.

## Why this is needed

Stock OP-1 Field USB audio runs at High-Speed 44.1 kHz 32-bit, which Google Pixel's audio DSP rejects on capture and misreads feedback on, leaving audio crackly or dead.

**pixel** mode switches USB audio to Full-Speed 48 kHz 16-bit stereo (matching the EP-133) using the OP-1 Field's built-in resampler.
