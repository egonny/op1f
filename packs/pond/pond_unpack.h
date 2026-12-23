// Single-part 4-tap LPC + Adaptive Golomb-Rice unpacker for PND7 ("PNDZ" v7) -> pond.bin,
// bit-exact and in-place into plain 44.1 kHz interleaved int16 stereo (Mid, Side) PCM.
#pragma once

namespace pond {

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

enum {
    SQUEEZED_MAX_ZONES = 64,
    SQUEEZED_HEAD_WORDS = 10 + SQUEEZED_MAX_ZONES,         // 74 u32s = 296 bytes
    SQUEEZED_HEAD = SQUEEZED_HEAD_WORDS * 4,
    UNPACKED_MOST = 16 << 20,                              // 16 MiB (fits all open-field bases)
    SQUEEZED_BLOCK = 512
};
enum {
    SQ_ALL = 2, SQ_FILE, SQ_AS_IS, SQ_BYTES, SQ_SPARE, SQ_SUM, SQ_ZONES, SQ_SHIFT, SQ_META = 10
};
static const u32 SQUEEZED_MARK = 0x5a444e50u;              // "PNDZ"

struct Unpacker {
    const u16 *in, *end;
    const u32 *meta, *meta_end;
    u32 *memory, *out;
    u32 window, have, left, zone_idx, shift, sum, sums, wanted;
    int past[2][4];
    short ch0[SQUEEZED_BLOCK];
};

static inline u32 squeezed_room(const u32* head) { return head[SQ_ALL] + head[SQ_SPARE]; }

static bool squeezed_good(const u32* head, u32 bytes) {
    if (head[0] != SQUEEZED_MARK || head[1] != 7u || head[SQ_FILE] != bytes) return false;
    u32 all = head[SQ_ALL], sq = head[SQ_BYTES], spare = head[SQ_SPARE], as_is = head[SQ_AS_IS], zones = head[SQ_ZONES];
    if (all > (u32)UNPACKED_MOST || spare > 65536u || sq > all + spare || zones < 1u || zones > (u32)SQUEEZED_MAX_ZONES) return false;
    if ((all | sq | spare | as_is) & 3u) return false;
    if ((u32)SQUEEZED_HEAD + sq != bytes || as_is < 32u || as_is > sq || head[SQ_SHIFT] > 12u) return false;
    return true;
}

static void begin_unpacking(Unpacker* u, u32* memory, const u32* head) {
    u->memory = memory;
    u->end = (const u16*)((const u8*)memory + squeezed_room(head));
    u->in = u->end - head[SQ_BYTES] / 2u;
    u->out = memory;
    u->sum = u->sums = 0;
    for (u32 n = head[SQ_AS_IS] / 4u; n; --n) {
        u32 word = (u32)u->in[0] | ((u32)u->in[1] << 16);
        u->in += 2;
        *u->out++ = word;
        u->sum += word;
        u->sums += u->sum;
    }
    u->meta = head + SQ_META;
    u->meta_end = u->meta + head[SQ_ZONES];
    u->window = u->have = u->left = u->zone_idx = 0;
    u->shift = head[SQ_SHIFT];
    u->wanted = head[SQ_SUM];
    for (int c = 0; c < 2; ++c) for (int t = 0; t < 4; ++t) u->past[c][t] = 0;
}

enum Unpacked { MORE = 0, ALL, BROKEN };

static Unpacked unpack_some(Unpacker* u, u32 most) {
    const u16* in = u->in;
    u32* out = u->out;
    u32 window = u->window, have = u->have, sum = u->sum, sums = u->sums;
    u32 shift = u->shift;

    #define POND_REFILL if (have < 16u) { if (in >= u->end) return BROKEN; window |= (u32)*in++ << (16u - have); have += 16u; }
    #define POND_U16(dst) { POND_REFILL dst = window >> 16; window <<= 16; have -= 16u; }
    #define POND_U8(dst)  { POND_REFILL dst = window >> 24; window <<= 8; have -= 8u; }

    while (most) {
        if (u->left == 0) {
            if (u->meta == u->meta_end) {
                u->in = in; u->out = out; u->window = window; u->have = have; u->sum = sum; u->sums = sums;
                return (sums ^ ((sum << 16) | (sum >> 16))) == u->wanted ? ALL : BROKEN;
            }
            u->left = *u->meta++;
            if (u->left == 0) return BROKEN;
            for (int c = 0; c < 2; ++c) for (int t = 0; t < 4; ++t) u->past[c][t] = 0;
            // Leading zero guard frame (1 stereo frame = 1 u32)
            if ((const u16*)(out + 1) > in) return BROKEN;
            *out++ = 0u;
            sums += sum;
        }

        // Check in-place safety for this block (+ 4 trailing guard frames if final block of zone)
        u32 out_words = (u32)SQUEEZED_BLOCK + (u->left == 1u ? 4u : 0u);
        if ((const u16*)(out + out_words) > in) return BROKEN;

        u32 kbyte;
        POND_U8(kbyte);

        for (u32 ch = 0; ch < 2u; ++ch) {
            u32 k = (ch ? (kbyte >> 4) : kbyte) & 15u;
            int p0 = u->past[ch][0], p1 = u->past[ch][1], p2 = u->past[ch][2], p3 = u->past[ch][3];
            if (k == 15u) {
                for (u32 i = 0; i < (u32)SQUEEZED_BLOCK; ++i) {
                    u32 raw;
                    POND_U16(raw);
                    int qv = (int)(short)raw;
                    p3 = p2; p2 = p1; p1 = p0; p0 = qv;
                    int y = qv << shift;
                    if (y > 32767) y = 32767; else if (y < -32768) y = -32768;
                    if (ch == 0) {
                        u->ch0[i] = (short)y;
                    } else {
                        u32 w = ((u32)(u16)u->ch0[i]) | (((u32)(u16)(short)y) << 16);
                        *out++ = w; sum += w; sums += sum;
                    }
                }
            } else {
                u32 rw0, rw1, rw2, rw3;
                POND_U16(rw0); POND_U16(rw1); POND_U16(rw2); POND_U16(rw3);
                int w0 = (int)(short)rw0, w1 = (int)(short)rw1, w2 = (int)(short)rw2, w3 = (int)(short)rw3;
                for (u32 i = 0; i < (u32)SQUEEZED_BLOCK; ++i) {
                    u32 q = 0;
                    while (true) {
                        POND_REFILL
                        if (window & 0x80000000u) { window <<= 1; --have; break; }
                        if (have >= 8u && (window >> 24) == 0u) { q += 8u; window <<= 8; have -= 8u; }
                        else { ++q; window <<= 1; --have; }
                        if (q > 64u) return BROKEN;
                    }
                    u32 r = 0;
                    if (k) {
                        POND_REFILL
                        r = window >> (32u - k);
                        window <<= k;
                        have -= k;
                    }
                    u32 uv = (q << k) | r;
                    int e = (int)((uv >> 1) ^ (0u - (uv & 1u)));
                    int pred = (w0 * p0 + w1 * p1 + w2 * p2 + w3 * p3) >> 12;
                    int qv = pred + e;
                    p3 = p2; p2 = p1; p1 = p0; p0 = qv;
                    int y = qv << shift;
                    if (y > 32767) y = 32767; else if (y < -32768) y = -32768;
                    if (ch == 0) {
                        u->ch0[i] = (short)y;
                    } else {
                        u32 w = ((u32)(u16)u->ch0[i]) | (((u32)(u16)(short)y) << 16);
                        *out++ = w; sum += w; sums += sum;
                    }
                }
            }
            u->past[ch][0] = p0; u->past[ch][1] = p1; u->past[ch][2] = p2; u->past[ch][3] = p3;
        }

        if (--u->left == 0) {
            // Emit 4 loop-wrapped guard frames matching make_bank.py bit-for-bit
            const u32* zw = u->memory + 8u + u->zone_idx * 8u;
            u32 loop_start = zw[4];
            int ratio = (int)zw[5];
            const short* z_pcm = (const short*)(u->memory + (zw[2] >> 2)) + 2;
            for (u32 g = 0; g < 4u; ++g) {
                int m = ((int)z_pcm[(loop_start + g) * 2u] * ratio + 16384) >> 15;
                int s = ((int)z_pcm[(loop_start + g) * 2u + 1u] * ratio + 16384) >> 15;
                if (m > 32767) m = 32767; else if (m < -32768) m = -32768;
                if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
                u32 w = ((u32)(u16)(short)m) | (((u32)(u16)(short)s) << 16);
                *out++ = w; sum += w; sums += sum;
            }
            ++u->zone_idx;
        }
        --most;
    }

    #undef POND_REFILL
    #undef POND_U16
    #undef POND_U8
    u->in = in; u->out = out; u->window = window; u->have = have; u->sum = sum; u->sums = sums;
    return MORE;
}

}  // namespace pond
