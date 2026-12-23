// Single-part Adaptive Golomb-Rice unpacker for PND6 ("PNDZ" v6) -> pond.bin, bit-exact and in-place.
// No lookup table needed: reads into the tail of one memory block and unpacks forward, a few blocks per frame.
#pragma once

namespace pond {

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;

enum {
    SQUEEZED_MAX_ZONES = 64,
    SQUEEZED_HEAD_WORDS = 10 + SQUEEZED_MAX_ZONES,         // 74 u32s = 296 bytes
    SQUEEZED_HEAD = SQUEEZED_HEAD_WORDS * 4,
    UNPACKED_MOST = 8 << 20,
    SQUEEZED_BLOCK = 480,
    SQUEEZED_HALF = 240,
    SQUEEZED_BLOCK_HEAD = 20,
    SQUEEZED_MARKED = 4
};
enum {
    SQ_ALL = 2, SQ_FILE, SQ_AS_IS, SQ_BYTES, SQ_SPARE, SQ_SUM, SQ_ZONES, SQ_META = 10
};
static const u32 SQUEEZED_MARK = 0x5a444e50u;              // "PNDZ"

struct Unpacker {
    const u16 *in, *end;
    const u32 *meta, *meta_end;
    u32* out;
    u32 window, have, left, whole, marks, sum, sums, wanted;
};

static inline u32 squeezed_room(const u32* head) { return head[SQ_ALL] + head[SQ_SPARE]; }

static bool squeezed_good(const u32* head, u32 bytes) {
    if (head[0] != SQUEEZED_MARK || head[1] != 6u || head[SQ_FILE] != bytes) return false;
    u32 all = head[SQ_ALL], sq = head[SQ_BYTES], spare = head[SQ_SPARE], as_is = head[SQ_AS_IS], zones = head[SQ_ZONES];
    if (all > (u32)UNPACKED_MOST || spare > 65536u || sq > all + spare || zones < 1u || zones > (u32)SQUEEZED_MAX_ZONES) return false;
    if ((all | sq | spare | as_is) & 3u) return false;
    if ((u32)SQUEEZED_HEAD + sq != bytes || as_is < 32u || as_is > sq) return false;
    return true;
}

static void begin_unpacking(Unpacker* u, u32* memory, const u32* head) {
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
    u->window = u->have = u->left = u->whole = u->marks = 0;
    u->wanted = head[SQ_SUM];
}

enum Unpacked { MORE = 0, ALL, BROKEN };

static Unpacked unpack_some(Unpacker* u, u32 most) {
    const u16* in = u->in;
    u32* out = u->out;
    u32 window = u->window, have = u->have, sum = u->sum, sums = u->sums;

    #define POND_REFILL if (have < 16u) { if (in >= u->end) return BROKEN; window |= (u32)*in++ << (16u - have); have += 16u; }
    #define POND_U16(dst) { POND_REFILL dst = window >> 16; window <<= 16; have -= 16u; }
    #define POND_WORD { u32 lo, hi; POND_U16(lo) POND_U16(hi) u32 w = lo | (hi << 16); *out++ = w; sum += w; sums += sum; }

    while (most) {
        while (u->left == 0) {
            if ((const u16*)(out + u->marks) > in) return BROKEN;
            for (; u->marks; --u->marks) POND_WORD
            if (u->meta == u->meta_end) {
                u->in = in; u->out = out; u->window = window; u->have = have; u->sum = sum; u->sums = sums;
                return (sums ^ ((sum << 16) | (sum >> 16))) == u->wanted ? ALL : BROKEN;
            }
            u32 m = *u->meta++;
            u->left = m & 0xffffu;
            u->whole = m >> 16;
            if (u->left == 0 || u->whole > u->left) return BROKEN;
            u->marks = (((u->left + 3u) >> 2) + 1u) * 4u;
        }
        u32 blen = u->whole ? (u32)SQUEEZED_BLOCK : (u32)SQUEEZED_HALF;
        u32 out_words = (u32)(SQUEEZED_BLOCK_HEAD / 4) + (blen >> 1);
        if ((const u16*)(out + out_words) > in) return BROKEN;

        u32 kbyte = 0;
        for (u32 i = 0; i < 5u; ++i) {
            u32 lo, hi;
            POND_U16(lo) POND_U16(hi)
            u32 w = lo | (hi << 16);
            if (i == 4u) { kbyte = w >> 24; w &= 0x00ffffffu; }
            *out++ = w; sum += w; sums += sum;
        }

        for (u32 ch = 0; ch < 2u; ++ch) {
            u32 k = (ch ? (kbyte >> 4) : kbyte) & 7u;
            u32 words = blen >> 2;
            if (k == 7u) {
                for (u32 wi = 0; wi < words; ++wi) {
                    u32 b0, b1, b2, b3;
                    POND_REFILL b0 = window >> 24; window <<= 8; have -= 8u;
                    POND_REFILL b1 = window >> 24; window <<= 8; have -= 8u;
                    POND_REFILL b2 = window >> 24; window <<= 8; have -= 8u;
                    POND_REFILL b3 = window >> 24; window <<= 8; have -= 8u;
                    u32 w = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
                    *out++ = w; sum += w; sums += sum;
                }
            } else {
                for (u32 wi = 0; wi < words; ++wi) {
                    u32 packed = 0;
                    for (u32 bi = 0; bi < 4u; ++bi) {
                        u32 q = 0;
                        while (true) {
                            POND_REFILL
                            if (window & 0x80000000u) { window <<= 1; --have; break; }
                            if (have >= 8u && (window >> 24) == 0u) { q += 8u; window <<= 8; have -= 8u; }
                            else { ++q; window <<= 1; --have; }
                            if (q > 24u) return BROKEN;
                        }
                        u32 r = 0;
                        if (k) {
                            POND_REFILL
                            r = window >> (32u - k);
                            window <<= k;
                            have -= k;
                        }
                        u32 uv = (q << k) | r;
                        u32 e = ((uv >> 1) ^ (0u - (uv & 1u))) & 0xffu;
                        packed |= e << (bi * 8u);
                    }
                    *out++ = packed; sum += packed; sums += sum;
                }
            }
        }

        --u->left;
        if (u->whole) { --u->whole; most -= most > 1u ? 2u : 1u; }
        else --most;
    }

    #undef POND_REFILL
    #undef POND_U16
    #undef POND_WORD
    u->in = in; u->out = out; u->window = window; u->have = have; u->sum = sum; u->sums = sums;
    return MORE;
}

}  // namespace pond
