/* Pixel USB Audio compatibility pack for open-field (OP-1 Field OS 1.7.3).
 *
 * Adds a 4th option ("pixel", value 3) to Shift + COM -> T1 -> system -> usb mode:
 *   0 = "2 ch"   (stock High-Speed 44.1 kHz 32-bit 2ch)
 *   1 = "8 ch"   (stock High-Speed 44.1 kHz 32-bit 8ch)
 *   2 = "10 ch"  (stock High-Speed 44.1 kHz 32-bit 10ch)
 *   3 = "pixel"  (USB 1.1 Full-Speed 48 kHz 16-bit 2ch in USB Audio mode;
 *                 Disk/MTP/Composite stay High-Speed)
 *
 * In "pixel" mode the OP-1 Field presents the exact same UAC 1.0 wire format as
 * Teenage Engineering's EP-133 (Full-Speed bInterval=1, 48000 Hz, 16-bit stereo,
 * wMaxPacketSize=196, async 10.14 feedback EP 0x83) using TE's built-in polyphase
 * sinc resampler in usb_audio.cpp (0x8d4e67e8 RX, 0x8d4e6c64 TX), with 48 kHz FIR
 * ring headroom ([0x8401df20] = 112) and Full-Speed packet jitter tolerance (0.90 ms).
 *
 * All thirteen patch sites are in DDR and verified by CRC-32 by the open-field loader
 * at boot. No bytes of stock firmware live in this source.
 */

.section .rodata
.balign 4
op1f_pixel_str:
    .asciz "pixel"

.text
.align 2

/* Hook 1 (0x8c0d42c0, 8-byte trampoline):
 * SystemPrefsCtl constructor sets P1 = 2 as the max value for "usb_mode" right before
 * storing P1 to [SP + 0x10]. Bump P1 to 3 so "pixel" is selectable and persisted.
 */
.global op1f_pixel_usb_max
.type op1f_pixel_usb_max, STT_FUNC
op1f_pixel_usb_max:
    P1 = 3 (X);
    P0.H = op1f_pixel_usb_max_room;
    P0.L = op1f_pixel_usb_max_room;
    JUMP (P0);
.size op1f_pixel_usb_max, .-op1f_pixel_usb_max

/* Hook 2 (0x8c0d4ca4, 8-byte trampoline):
 * SystemPrefsCtl label update for row 5 ("usb mode"). On entry R0 = usb_mode (2 or 3),
 * R2 = 0x168, R3 = screen, R1 = 5. When R0 == 3, pre-subtract 0x84013544 from
 * &op1f_pixel_str so 0x8c0d4cac computes R2 = R7 + R2 == &op1f_pixel_str.
 */
.global op1f_pixel_label
.type op1f_pixel_label, STT_FUNC
op1f_pixel_label:
    CC = R0 == 3;
    IF !CC JUMP .Lpixel_label_stock;
    R2.H = op1f_pixel_str;
    R2.L = op1f_pixel_str;
    R7.H = 0x8401;
    R7.L = 0x3544;
    R2 = R2 - R7;
.Lpixel_label_stock:
    P0.H = op1f_pixel_label_room;
    P0.L = op1f_pixel_label_room;
    JUMP (P0);
.size op1f_pixel_label, .-op1f_pixel_label

/* Hook 3 (0x8d4e4c20, 14-byte trampoline):
 * smx_usb.cpp USB device init right after R1 = [0x848ce514] (usb_mode).
 * Map mode 3 -> 0 (2-channel stereo) while leaving [0x848ce514] == 3 intact.
 */
.global op1f_pixel_dev_mode
.type op1f_pixel_dev_mode, STT_FUNC
op1f_pixel_dev_mode:
    CC = R1 == 3;
    R0 = 0 (X);
    IF CC R1 = R0;
    P0.H = op1f_pixel_dev_mode_room;
    P0.L = op1f_pixel_dev_mode_room;
    JUMP (P0);
.size op1f_pixel_dev_mode, .-op1f_pixel_dev_mode

/* Hook 4 (0x8d4e4ee0, 8-byte jump replacement):
 * smx_usb.cpp USB host init: replaces R0 = [0x848ce514] and maps mode 3 -> 0 (2-channel).
 */
.global op1f_pixel_host_mode
.type op1f_pixel_host_mode, STT_FUNC
op1f_pixel_host_mode:
    P0.H = 0x848c;
    P0.L = 0xe514;
    R0 = [P0];
    CC = R0 == 3;
    R1 = 0 (X);
    IF CC R0 = R1;
    P0.H = 0x8d4e;
    P0.L = 0x4ee8;
    JUMP (P0);
.size op1f_pixel_host_mode, .-op1f_pixel_host_mode

/* Hook 5 (0x8c090272, 8-byte trampoline):
 * smxUSBD-Blackfin7 USB_POWER init right after BITSET(R3, 5) (HSEN = 1) and before
 * B[0x200d0001] = R3. When usb_mode == 3 AND active smxUSBD device mask [0x8400ae98] == 1
 * (pure USB Audio device; not Disk/MTP/Serial/Composite), clear bit 5 (HSEN = 0) so the
 * BF703 enumerates at USB 1.1 Full-Speed.
 */
.global op1f_pixel_hsen
.type op1f_pixel_hsen, STT_FUNC
op1f_pixel_hsen:
    [--SP] = ASTAT;
    [--SP] = P0;
    [--SP] = R0;
    P0.H = 0x848c;
    P0.L = 0xe514;
    R0 = [P0];
    CC = R0 == 3;
    IF !CC JUMP .Lpixel_hsen_done;
    P0.H = 0x8400;
    P0.L = 0xae98;
    R0 = [P0];
    CC = R0 == 1;
    IF !CC JUMP .Lpixel_hsen_done;
    BITCLR(R3, 5);
.Lpixel_hsen_done:
    R0 = [SP++];
    P0 = [SP++];
    ASTAT = [SP++];
    P1.H = op1f_pixel_hsen_room;
    P1.L = op1f_pixel_hsen_room;
    JUMP (P1);
.size op1f_pixel_hsen, .-op1f_pixel_hsen

/* Hook 6 (0x8d4e7d78, 8-byte jump replacement for CALLA 0x8c0907cc):
 * usb_audio_init calls smxUSBD set_audio_format(in_ch=R0, out_ch=R1, in_bits=R2,
 * out_bits=[SP+12]). In pixel mode (usb_mode == 3), configure 16-bit, 48000 Hz,
 * wMaxPacketSize = 196 (49 * 2ch * 2B, matching EP-133). In stock modes, restore
 * 44100 Hz and forward the stock 32-bit parameters unchanged.
 */
.global op1f_pixel_set_fmt
.type op1f_pixel_set_fmt, STT_FUNC
op1f_pixel_set_fmt:
    [--SP] = RETS;           /* SP = S0 - 4 */
    SP += -16;               /* SP = S0 - 20; reserve 16-byte outgoing call frame */
    R3 = [SP + 32];          /* [S0 + 12] = caller's out_bits (32) */
    P0.H = 0x848c;
    P0.L = 0xe514;
    P1 = [P0];
    P2 = 3 (X);
    CC = P1 == P2;
    IF CC JUMP .Lfmt_pixel;
    /* Stock modes (2ch/8ch/10ch): restore 44100 Hz and call set_audio_format */
    [SP + 12] = R3;
    P0.H = 0x8400;
    P0.L = 0x9cf4;
    R3.H = 0x0000;
    R3.L = 0xac44;           /* 44100 Hz */
    [P0] = R3;               /* Speaker tSamFreq */
    [P0 + 4] = R3;           /* Mic tSamFreq */
    P0.H = 0x8c09;
    P0.L = 0x07cc;
    CALL (P0);
    JUMP .Lfmt_ret;
.Lfmt_pixel:
    /* Pixel mode: 16-bit, 48000 Hz, wMaxPacketSize = 196 */
    R2 = 16 (X);
    [SP + 12] = R2;
    P0.H = 0x8c09;
    P0.L = 0x07cc;
    CALL (P0);
    P0.H = 0x8400;
    P0.L = 0x9cec;
    R3 = 196 (X);            /* 49 frames * 2 ch * 2 B */
    [P0] = R3;               /* [0x84009cec] out_max_pkt */
    [P0 + 4] = R3;           /* [0x84009cf0] in_max_pkt */
    R2.H = 0x0000;
    R2.L = 0xbb80;           /* 48000 Hz */
    [P0 + 8] = R2;           /* [0x84009cf4] Speaker tSamFreq */
    [P0 + 12] = R2;          /* [0x84009cf8] Mic tSamFreq */
    P0.H = 0x8400;
    P0.L = 0x9d06;
    W[P0] = R3;              /* EP 0x85 (Mic IN) wMaxPacketSize */
    P0.L = 0x9d1a;
    W[P0] = R3;              /* EP 0x06 (Speaker OUT) wMaxPacketSize */
.Lfmt_ret:
    SP += 16;
    RETS = [SP++];
    P0.H = 0x8d4e;
    P0.L = 0x7d80;
    JUMP (P0);
.size op1f_pixel_set_fmt, .-op1f_pixel_set_fmt

/* Hook 7 (0x8d4e7a74, 8-byte jump replacement for CALLA 0x0402058c through 0x8d4e7a94):
 * Speaker RX callback computes sample_frames = rx_bytes / bytes_per_frame and checks
 * packet bounds before copying into the L2 RX ring. On entry R0 = rx_bytes,
 * R1 = in_ch * 4, P4 = 0x8401dec4. Returns to 0x8d4e7a94 with R1 = sample_frames and
 * R0 = [P4 - 0x24] (reset counter).
 */
.global op1f_pixel_rx_pkt
.type op1f_pixel_rx_pkt, STT_FUNC
op1f_pixel_rx_pkt:
    [--SP] = RETS;
    SP += -12;               /* keep callee spill frame below saved RETS */
    P0.H = 0x848c;
    P0.L = 0xe514;
    R2 = [P0];
    CC = R2 == 3;
    IF CC JUMP .Lrx_pkt_pixel;
    /* Stock 32-bit 44.1 kHz path */
    P0.H = 0x0402;
    P0.L = 0x058c;
    CALL (P0);
    R1 = R0;
    R0 = 44 (X);
    CC = R1 < R0;
    IF CC JUMP .Lrx_pkt_reset;
    R2 = 45 (X);
    CC = R2 < R1;
    IF CC JUMP .Lrx_pkt_reset;
    R0 = [P4 + -0x24];
    JUMP .Lrx_pkt_done;
.Lrx_pkt_pixel:
    /* Pixel 16-bit 48 kHz path: 4 B/frame (in_ch * 2), allow 46..50 frames/ms */
    R1 >>= 1;
    P0.H = 0x0402;
    P0.L = 0x058c;
    CALL (P0);
    R1 = R0;
    R0 = 46 (X);
    CC = R1 < R0;
    IF CC JUMP .Lrx_pkt_reset;
    R2 = 50 (X);
    CC = R2 < R1;
    IF CC JUMP .Lrx_pkt_reset;
    R0 = [P4 + -0x24];
    JUMP .Lrx_pkt_done;
.Lrx_pkt_reset:
    R0 = -10 (X);
    [P4 + -0x24] = R0;
.Lrx_pkt_done:
    SP += 12;
    RETS = [SP++];
    P0.H = 0x8d4e;
    P0.L = 0x7a94;
    JUMP (P0);
.size op1f_pixel_rx_pkt, .-op1f_pixel_rx_pkt

/* Hook 8 (0x8d4e77a8, 8-byte trampoline):
 * usb_rx_copy(void *usb_buf=R0, int num_samples=R1).
 * In pixel mode, unpacks 16-bit little-endian stereo frames from usb_buf into 32-bit
 * signed Q31 stereo samples in L2 RX ring 0x08006480 and advances [0x8401dec4] (Q23).
 */
.global op1f_pixel_rx_copy
.type op1f_pixel_rx_copy, STT_FUNC
op1f_pixel_rx_copy:
    P0.H = 0x848c;
    P0.L = 0xe514;
    R2 = [P0];
    CC = R2 == 3;
    IF CC JUMP .Lrx_copy_pixel;
    P0.H = op1f_pixel_rx_copy_room;
    P0.L = op1f_pixel_rx_copy_room;
    JUMP (P0);
.Lrx_copy_pixel:
    CC = R1 <= 0;
    IF CC JUMP .Lrx_copy_ret;
    [--SP] = (R7:7, P5:3);
    P0 = R0;                 /* src: USB 16-bit stereo packet */
    P1 = R1;                 /* sample frame count */
    P3.H = 0x8401;
    P3.L = 0xdec4;           /* &rx_write_pos (Q23) */
    R7 = [P3];
    P4.H = 0x0800;
    P4.L = 0x6480;           /* L2 RX ring (512 * 2ch * 4B = 4096 B) */
    R3.H = 0x0080;
    R3.L = 0x0000;           /* 1.0 in Q23 */
    LSETUP(.Lrx_loop_s, .Lrx_loop_e) LC0 = P1;
.Lrx_loop_s:
    R0 = R7 >> 23;           /* unsigned slot 0..511 */
    R7 = R7 + R3;            /* advance Q23 cursor (wraps mod 512) */
    R0 <<= 1;                /* slot * 2 */
    P2 = R0;
    P5 = P4 + (P2 << 2);     /* &ring[slot] (slot * 8 bytes) */
    R0 = W[P0++] (X);        /* int16 L -> int32 */
    R1 = W[P0++] (X);        /* int16 R -> int32 */
    R0 <<= 16;               /* Q15 -> Q31 */
    R1 <<= 16;
    [P5] = R0;
.Lrx_loop_e:
    [P5 + 4] = R1;
    [P3] = R7;               /* commit rx_write_pos */
    (R7:7, P5:3) = [SP++];
.Lrx_copy_ret:
    RTS;
.size op1f_pixel_rx_copy, .-op1f_pixel_rx_copy

/* Hook 9 (0x8d4e84b6, 8-byte jump replacement for R0 = 0x10000000):
 * Mic TX start loads the Q28 TX resampler ratio into R0 (stored to [0x8401df04] at
 * 0x8d4e84be) and holds initial zero-packet bytes/channel in R1 (48 * 4 = 192).
 * CC is live from 0x8d4e848e until 0x8d4e84c6 and must be preserved via ASTAT.
 * In pixel mode: set ratio = 0x0eb33330 (44100/48000 Q28) and R1 >>= 1 (16-bit -> 192 B total).
 */
.global op1f_pixel_mic_start
.type op1f_pixel_mic_start, STT_FUNC
op1f_pixel_mic_start:
    [--SP] = ASTAT;
    P0.H = 0x848c;
    P0.L = 0xe514;
    R0 = [P0];
    CC = R0 == 3;
    IF CC JUMP .Lmic_start_pixel;
    R0.H = 0x1000;
    R0.L = 0x0000;           /* 1.0 in Q28 (44.1 kHz) */
    JUMP .Lmic_start_done;
.Lmic_start_pixel:
    R0.H = 0x0eb3;
    R0.L = 0x3330;           /* 44100/48000 in Q28 (matches USB host 0x8d4e81da) */
    R1 >>= 1;                /* 16-bit initial zero packet: 48 * 2ch * 2B = 192 B */
.Lmic_start_done:
    ASTAT = [SP++];
    P0.H = 0x8d4e;
    P0.L = 0x84be;
    JUMP (P0);
.size op1f_pixel_mic_start, .-op1f_pixel_mic_start

/* Hook 10 (0x8d4e78c0, 8-byte trampoline):
 * usb_tx_copy(void *usb_handle=R0).
 * In pixel mode: computes 48 kHz samples/ms via [0x8401df5c] * [0x0802270c], accepts
 * 46..50 frames/ms, converts 32-bit Q31 stereo samples from L2 TX ring 0x08007480 to
 * 16-bit little-endian stereo (rounded with saturation), and submits R7 * 4 bytes.
 */
.global op1f_pixel_tx_copy
.type op1f_pixel_tx_copy, STT_FUNC
op1f_pixel_tx_copy:
    P0.H = 0x848c;
    P0.L = 0xe514;
    R1 = [P0];
    CC = R1 == 3;
    IF CC JUMP .Ltx_copy_pixel;
    P0.H = op1f_pixel_tx_copy_room;
    P0.L = op1f_pixel_tx_copy_room;
    JUMP (P0);
.Ltx_copy_pixel:
    LINK 0x0;
    [--SP] = (R7:4, P5:4);
    SP += -16;               /* [SP+0..11] callee spill area; [SP+12] local avail */
    R4 = R0;                 /* R4 = usb_handle */
    P0.H = 0x8401;
    P0.L = 0xdf5c;
    R1 = [P0];               /* 0x0ccccccd */
    P0.H = 0x0802;
    P0.L = 0x270c;
    R2 = [P0];               /* 480*(1+drift) << 21 */
    R1 = R1 * R2 (T);        /* signed Q31 fractional mul */
    R1 <<= 2;                /* Q23 samples/ms (~48.0 << 23) */
    P5.H = 0x8401;
    P5.L = 0xdeec;           /* P5 = &tx_read_pos */
    R7 = [P5];               /* old tx_read_pos (Q23) */
    R3 = R1 + R7;            /* new tx_read_pos (Q23) */
    R6 = R7 >> 23;           /* old ring slot (0..511) */
    R1 = R3 >> 23;           /* new ring slot (0..511) */
    R1 = R1 - R6;
    R5 = 511 (X);
    R7 = R1 & R5;            /* R7 = samples_to_send (~48) */
    /* Query available TX ring samples before committing new read pos */
    P0.H = 0x8d4e;
    P0.L = 0x67b8;
    CALL (P0);               /* leaf: preserves R3..R7, P5 */
    [P5] = R3;               /* commit new tx_read_pos */
    [P5 + 0x40] = R7;        /* [0x8401df2c] = samples_to_send */
    R1 = R0 >> 23;           /* whole available samples */
    [SP + 12] = R1;
    /* Bounds check: 46 <= R7 <= 50 (unsigned) */
    R0 = 46 (X);
    CC = R7 < R0 (IU);
    IF CC JUMP .Ltx_copy_done;
    R0 = 50 (X);
    CC = R0 < R7 (IU);
    IF CC JUMP .Ltx_copy_done;
    /* Acquire next USB TX URB buffer */
    R0 = R4;
    P0.H = 0x8c09;
    P0.L = 0x0910;
    CALL (P0);
    CC = R0 == 0;
    IF CC JUMP .Ltx_copy_done;
    /* Update min-fill stat: [P5 + 0x30] = MIN([P5 + 0x30], avail - R7) */
    R2 = [SP + 12];
    R2 = R2 - R7;
    R3 = [P5 + 0x30];
    R2 = MIN(R3, R2);
    [P5 + 0x30] = R2;
    /* Pack R7 stereo frames: L2 TX ring 0x08007480 (int32) -> USB buf (int16) */
    P0 = R0;                 /* dst: USB TX buffer */
    P1 = R7;                 /* frame count */
    P4.H = 0x0800;
    P4.L = 0x7480;           /* L2 TX ring (512 * 2ch * 4B = 4096 B) */
    R3.H = 0x0000;
    R3.L = 0x8000;           /* +0.5 LSB rounding for Q31 -> Q15 */
    LSETUP(.Ltx_loop_s, .Ltx_loop_e) LC0 = P1;
.Ltx_loop_s:
    R0 = R6 << 1;            /* slot * 2 */
    P2 = R0;
    P2 = P4 + (P2 << 2);     /* &ring[slot] (slot * 8 bytes) */
    R0 = [P2];               /* int32 L */
    R1 = [P2 + 4];           /* int32 R */
    R0 = R0 + R3 (S);        /* saturating round */
    R1 = R1 + R3 (S);
    R0 >>>= 16;              /* int32 -> int16 */
    R1 >>>= 16;
    W[P0++] = R0;
    W[P0++] = R1;
    R6 += 1;
.Ltx_loop_e:
    R6 = R6 & R5;            /* wrap mod 512 */
    /* Submit USB TX packet: smxUSBD_audio_tx(handle=R4, 0, len=R7 * 4) */
    R0 = R4;
    R1 = 0 (X);
    R2 = R7 << 2;            /* 2ch * 2B = 4 B/frame (192 B for 48 frames) */
    P0.H = 0x8c09;
    P0.L = 0x1bfc;
    CALL (P0);
    /* Increment TX packet counter [0x8401deb8] */
    R0 = [P5 + -0x34];
    R0 += 1;
    [P5 + -0x34] = R0;
.Ltx_copy_done:
    SP += 16;
    (R7:4, P5:4) = [SP++];
    UNLINK;
    RTS;
.size op1f_pixel_tx_copy, .-op1f_pixel_tx_copy

/* Hook 11 (0x8d4e8386, 8-byte jump replacement for R0 = 64; [P4 + 0x80] = R0;):
 * Speaker RX start sets [0x8401df20] = 64 for 1:1 44.1 kHz playback, which causes
 * the 16-tap 48 kHz polyphase FIR resampler (69.66 samples/tick + 16 taps = 85.66)
 * to underrun the RX ring by ~12 samples every phase trough (sporadic clicks/pops).
 * CC is already (sample_rate == 48000 Hz) from 0x8d4e8380 and must be preserved for
 * 0x8d4e83a2; IF CC R0 = R1 preserves CC and sets [0x8401df20] = 112 at 48 kHz.
 */
.global op1f_pixel_rx_latency
.type op1f_pixel_rx_latency, STT_FUNC
op1f_pixel_rx_latency:
    R0 = 64 (X);
    R1 = 112 (X);
    IF CC R0 = R1;
    [P4 + 0x80] = R0;
    P0.H = 0x8d4e;
    P0.L = 0x838e;
    JUMP (P0);
.size op1f_pixel_rx_latency, .-op1f_pixel_rx_latency

/* Hook 12 (0x8d4e7a5a, 8-byte jump replacement for R1 = 80000):
 * Speaker RX callback resets [0x8401dea0] = -10 (10 ms hard mute + ring snap) if
 * |dt_rx - 400000| > 80000 cycles (0.200 ms). At Full-Speed (12 Mbps), wire transfer
 * time (~140 us) + xHCI/TT/IRQ scheduling jitter can exceed 0.200 ms without any
 * dropped frame. Widen to 360000 cycles (0.900 ms) in pixel mode so genuine dropped
 * frames (dt >= 2 ms) still resync while normal Full-Speed jitter never mutes.
 */
.global op1f_pixel_rx_jitter
.type op1f_pixel_rx_jitter, STT_FUNC
op1f_pixel_rx_jitter:
    P0.H = 0x848c;
    P0.L = 0xe514;
    R1 = [P0];
    CC = R1 == 3;
    R1.H = 0x0001;
    R1.L = 0x3880;           /* stock: 80000 cycles (0.200 ms) */
    IF !CC JUMP .Lrx_jit_ret;
    R1.H = 0x0005;
    R1.L = 0x7e40;           /* pixel: 360000 cycles (0.900 ms) */
.Lrx_jit_ret:
    P0.H = 0x8d4e;
    P0.L = 0x7a62;
    JUMP (P0);
.size op1f_pixel_rx_jitter, .-op1f_pixel_rx_jitter

/* Hook 13 (0x8d4e7b84, 8-byte jump replacement for R1 = 80000):
 * Same Full-Speed packet-arrival jitter threshold widening (0.200 ms -> 0.900 ms)
 * for Mic TX callback in pixel mode; preserves R0, R2, R3, R5, R6, P1, P5.
 */
.global op1f_pixel_tx_jitter
.type op1f_pixel_tx_jitter, STT_FUNC
op1f_pixel_tx_jitter:
    P0.H = 0x848c;
    P0.L = 0xe514;
    R1 = [P0];
    CC = R1 == 3;
    R1.H = 0x0001;
    R1.L = 0x3880;           /* stock: 80000 cycles (0.200 ms) */
    IF !CC JUMP .Ltx_jit_ret;
    R1.H = 0x0005;
    R1.L = 0x7e40;           /* pixel: 360000 cycles (0.900 ms) */
.Ltx_jit_ret:
    P0.H = 0x8d4e;
    P0.L = 0x7b8c;
    JUMP (P0);
.size op1f_pixel_tx_jitter, .-op1f_pixel_tx_jitter

/* Trampoline buffers in zeroed BSS (each = copied bytes + 8 bytes for JUMP.a back). */
.section .bss
.balign 4
.global op1f_pixel_usb_max_room
.type op1f_pixel_usb_max_room, STT_OBJECT
op1f_pixel_usb_max_room:
    .space 16
.size op1f_pixel_usb_max_room, .-op1f_pixel_usb_max_room

.global op1f_pixel_label_room
.type op1f_pixel_label_room, STT_OBJECT
op1f_pixel_label_room:
    .space 16
.size op1f_pixel_label_room, .-op1f_pixel_label_room

.global op1f_pixel_dev_mode_room
.type op1f_pixel_dev_mode_room, STT_OBJECT
op1f_pixel_dev_mode_room:
    .space 24
.size op1f_pixel_dev_mode_room, .-op1f_pixel_dev_mode_room

.global op1f_pixel_hsen_room
.type op1f_pixel_hsen_room, STT_OBJECT
op1f_pixel_hsen_room:
    .space 16
.size op1f_pixel_hsen_room, .-op1f_pixel_hsen_room

.global op1f_pixel_rx_copy_room
.type op1f_pixel_rx_copy_room, STT_OBJECT
op1f_pixel_rx_copy_room:
    .space 16
.size op1f_pixel_rx_copy_room, .-op1f_pixel_rx_copy_room

.global op1f_pixel_tx_copy_room
.type op1f_pixel_tx_copy_room, STT_OBJECT
op1f_pixel_tx_copy_room:
    .space 16
.size op1f_pixel_tx_copy_room, .-op1f_pixel_tx_copy_room
