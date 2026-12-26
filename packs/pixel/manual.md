# pixel

Stock OP-1 Field USB audio runs at High-Speed 44.1 kHz 32-bit, which Google Pixel's audio DSP rejects on capture and misreads feedback on, leaving USB audio crackly or completely broken.

This pack adds a **pixel** USB audio mode that switches to Full-Speed 48 kHz 16-bit stereo (matching the EP-133) using the OP-1 Field's built-in resampler.

## How to use

`shift` + `COM`, then `T1`

Open **system**, scroll to **usb mode**, and select **pixel** to turn it on. To turn it off, set **usb mode** back to **2 ch**, **8 ch**, or **10 ch** (no reboot needed; Disk mode and MTP always stay High-Speed).
