/* Exact 4-tap LPC + Golomb-Rice block encoder for pond PND7 ("PNDZ" v7).
 * Uses pure 32-bit signed arithmetic matching pond_unpack.h bit-for-bit on BF533. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TAPS 4
#define MAX_BLOCK 1024

static int32_t clip_w(long v) { return v > 16383 ? 16383 : v < -16383 ? -16383 : (int32_t)v; }

typedef struct {
    uint16_t* words;
    uint32_t cap;
    uint32_t len;
    uint32_t buf;
    int bits;
} BitOut;

static void put_bits(BitOut* o, uint32_t val, int n) {
    while (n > 16) {
        int hi = n - 16;
        put_bits(o, val >> 16, hi);
        val &= 0xffffu;
        n = 16;
    }
    o->buf = (o->buf << n) | (val & ((1u << n) - 1u));
    o->bits += n;
    while (o->bits >= 16) {
        o->bits -= 16;
        if (o->len < o->cap) o->words[o->len] = (uint16_t)((o->buf >> o->bits) & 0xffffu);
        o->len++;
        o->buf &= (1u << o->bits) - 1u;
    }
}

static void put_unary(BitOut* o, uint32_t q) {
    while (q >= 16u) { put_bits(o, 0u, 16); q -= 16u; }
    put_bits(o, 1u, (int)q + 1);
}

static void fit_lpc4(const int32_t* in_q, int total, int b, int block, int32_t wq[TAPS]) {
    int from = b * block - block / 4;
    int to = (b + 1) * block + block / 4;
    if (from < 0) from = 0;
    if (to > total) to = total;
    int size = to - from;
    double x[2 * MAX_BLOCK];
    double r[TAPS + 1] = {0};
    double a[TAPS + 1] = {0};
    for (int i = 0; i < size; ++i) {
        double w = 0.5 - 0.5 * cos(2.0 * M_PI * (i + 0.5) / size);
        x[i] = (double)in_q[from + i] * w;
    }
    for (int k = 0; k <= TAPS; ++k) {
        double sum = 0.0;
        for (int i = k; i < size; ++i) sum += x[i] * x[i - k];
        r[k] = sum;
    }
    double left = r[0] * (1.0 + 1e-6) + 1.0;
    for (int i = 1; i <= TAPS; ++i) {
        double g = r[i], old[TAPS + 1];
        for (int k = 1; k < i; ++k) g -= a[k] * r[i - k];
        g /= left;
        memcpy(old, a, sizeof a);
        a[i] = g;
        for (int k = 1; k < i; ++k) a[k] = old[k] - g * old[i - k];
        left *= 1.0 - g * g;
        if (left < 1e-9) left = 1e-9;
    }
    for (int k = 0; k < TAPS; ++k) wq[k] = clip_w(lrint(a[k + 1] * 4096.0));
}

/* Encode all zones of a PND7 stream directly into 16-bit Golomb-Rice words.
 * pcm: interleaved int16 (m, s) for all zones concatenated (only active `frames` per zone, no guards).
 * zone_blocks: array of block counts per zone (each block = `block` stereo frames).
 * out_words: destination u16 buffer (capacity `out_cap`).
 * block_word_pos: optional output array (length sum(zone_blocks)) recording u16 index BEFORE each block.
 * Returns total u16 words written (including trailing alignment + 2 guard words), or 0 on overflow. */
uint32_t squeeze_pnd7(
    const int16_t* pcm, int nzones, const int32_t* zone_blocks, int block, int shift,
    uint16_t* out_words, uint32_t out_cap, uint32_t* block_word_pos
) {
    BitOut bo = { out_words, out_cap, 0, 0, 0 };
    int32_t q_buf[2][MAX_BLOCK];
    int32_t res_buf[2][MAX_BLOCK];
    int32_t wq[2][TAPS];
    int best_k[2];
    uint32_t frame_off = 0;
    uint32_t bidx = 0;

    for (int z = 0; z < nzones; ++z) {
        int nb = zone_blocks[z];
        int total = nb * block;
        /* Extract shifted channels for zone so LPC window can look ±block/4 cleanly. */
        int32_t* ch_q[2];
        /* Use static-sized or heap allocation; max zone is ~200k frames (~800KB). */
        int32_t* mem = (int32_t*)malloc((size_t)total * 2u * sizeof(int32_t));
        if (!mem) return 0;
        ch_q[0] = mem;
        ch_q[1] = mem + total;
        const int16_t* zp = pcm + (size_t)frame_off * 2u;
        for (int i = 0; i < total; ++i) {
            ch_q[0][i] = (int32_t)zp[2 * i] >> shift;
            ch_q[1][i] = (int32_t)zp[2 * i + 1] >> shift;
        }
        int32_t past[2][TAPS] = {{0}};

        for (int b = 0; b < nb; ++b) {
            if (block_word_pos) block_word_pos[bidx] = bo.len;
            bidx++;
            for (int c = 0; c < 2; ++c) {
                fit_lpc4(ch_q[c], total, b, block, wq[c]);
                uint32_t max_u = 0;
                const int32_t* src = ch_q[c] + b * block;
                for (int i = 0; i < block; ++i) {
                    int32_t pred = (wq[c][0] * past[c][0] + wq[c][1] * past[c][1]
                                  + wq[c][2] * past[c][2] + wq[c][3] * past[c][3]) >> 12;
                    int32_t qv = src[i];
                    int32_t e = qv - pred;
                    res_buf[c][i] = e;
                    q_buf[c][i] = qv;
                    uint32_t u = e >= 0 ? (uint32_t)e * 2u : (uint32_t)(-e) * 2u - 1u;
                    if (u > max_u) max_u = u;
                    past[c][3] = past[c][2]; past[c][2] = past[c][1]; past[c][1] = past[c][0]; past[c][0] = qv;
                }
                int bk = 15;
                uint64_t best_bits = (uint64_t)block * 16u;
                for (int k = 0; k < 15; ++k) {
                    if ((max_u >> k) > 60u) continue;
                    uint64_t bits = 0;
                    for (int i = 0; i < block; ++i) {
                        int32_t e = res_buf[c][i];
                        uint32_t u = e >= 0 ? (uint32_t)e * 2u : (uint32_t)(-e) * 2u - 1u;
                        bits += (u >> k) + 1u + (uint32_t)k;
                    }
                    if (bits < best_bits) { best_bits = bits; bk = k; }
                }
                best_k[c] = bk;
            }
            /* Emit block: 1 byte kbyte = (k0 & 15) | ((k1 & 15) << 4), then for each channel: 4x s16 weights + samples. */
            put_bits(&bo, (uint32_t)((best_k[0] & 15) | ((best_k[1] & 15) << 4)), 8);
            for (int c = 0; c < 2; ++c) {
                int k = best_k[c];
                if (k == 15) {
                    for (int i = 0; i < block; ++i) put_bits(&bo, (uint32_t)(q_buf[c][i] & 0xffff), 16);
                } else {
                    for (int t = 0; t < TAPS; ++t) put_bits(&bo, (uint32_t)(wq[c][t] & 0xffff), 16);
                    uint32_t mask = (1u << k) - 1u;
                    for (int i = 0; i < block; ++i) {
                        int32_t e = res_buf[c][i];
                        uint32_t u = e >= 0 ? (uint32_t)e * 2u : (uint32_t)(-e) * 2u - 1u;
                        put_unary(&bo, u >> k);
                        if (k) put_bits(&bo, u & mask, k);
                    }
                }
            }
        }
        free(mem);
        frame_off += (uint32_t)total;
    }

    if (bo.bits) put_bits(&bo, 0u, 16 - bo.bits);
    if (bo.len & 1u) put_bits(&bo, 0u, 16);
    put_bits(&bo, 0u, 16);
    put_bits(&bo, 0u, 16);
    return bo.len <= bo.cap ? bo.len : 0u;
}
