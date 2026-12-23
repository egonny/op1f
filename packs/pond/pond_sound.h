// pond: 8-bit M/S LPC, single dynamic v13 Salamander studio layer with concert stretch tuning,
// direct 12 kHz long unlooped tails, TPT/ZDF 2/4-pole Butterworth felt (hard hit -> muted felt),
// true 2-channel stereo early-reflection + 2x2 Householder FDN body (small mono -> wide studio grand),
// click-free voice stealing & live knob smoothing.
#pragma once
#include "pond_tables.h"

namespace pond {

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed char s8;

enum { BODY = 0, TAIL, DRIFT, FELT, VALUES };
enum { HALF = 64, QUARTER = 32, MOST_AT_ONCE = 104, HEAD_WORDS = 8, ZONE_WORDS = 8 };
enum { BLOCK = 480, HALF_BLOCK = 240, BLOCK_HEAD = 20, MARKED = 4, FADED = 1 << 20, LOUDEST = 362000, REST = 24, FASTEST = 0x18000 };
enum { AS_RECORDED = 35665, UP_A_HALF = 38893, DOWN_A_HALF = 32704, UP_FAR = 41205, DOWN_FAR = 30868 };
enum { HALO_HALF = 256, HALO_MASK = 255 }; // 23.2 ms per stereo channel @ 11.025 kHz (zero-branch 2x2 stereo FDN)
static const u32 BANK_MARK = 0x36444e50u;                                  // "PND6"

struct Bank { const u32* data; };

struct Ear {
    u32 weights, weights_far;
    u32 past, past_far;
    int shift;
};

struct Layer {
    const u8* blocks;
    u32 count, turn, loop, slope, level, last_fade;
    u32 at, pos, fade, looped;
    Ear ears[2];
    int gain, gain_step;
};

struct String {
    Layer layer;
    u32 zone;
    u32 place;
    u8 half, idle;
};

struct Line {
    int ic1a, ic2a, ic1b, ic2b;
    int line[4 + MOST_AT_ONCE + 2];
};

struct Voice {
    u32 mark, sounding, zone, age, swap;
    int strike;
    int oct1, oct2, pres, level, wow;
    int drift_env;
    u32 damp_acc;
    int s_width, s_pan, s_lo, s_wood, s_halo_s, s_fb, s_trim;
    String strings[2];
    Line lines[3];
    int lo_m, lo_s;
    int wood, wood_band;
    int rlp_l, rlp_r, halo_pos;
    short buf_l[HALO_HALF], buf_r[HALO_HALF];
    int before_m, before_s, prev_out_l, prev_out_r;
    int steal_l, steal_r;
    int hold, rest;
    u32 halo_dirty;
};

#ifdef __bfin__
static inline int times15(int a, int b) {
    int y;
    asm("A1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\t%0 = (A1 += %1.H * %2.L);" : "=W"(y) : "d"(a), "d"(b) : "A1");
    return y;
}
static inline int mul16x16_r10(int a, int b) {
    int y;
    asm("A0 = %1.L * %2.L (IS);\n\tA0 = A0 >>> 10;\n\t%0 = A0.w;" : "=d"(y) : "d"(a), "d"(b) : "A0");
    return y;
}
static inline int foretold(u32 weights, u32 weights_far, u32 past, u32 past_far) {
    int y;
    asm("A1 = %1.H * %3.H, A0 = %1.L * %3.L (IS);\n\tA1 += %2.H * %4.H, A0 += %2.L * %4.L (IS);\n\t"
        "A0 += A1;\n\tA0 = A0 >>> 12;\n\t%0 = A0.w;" : "=d"(y) : "d"(weights), "d"(weights_far), "d"(past), "d"(past_far) : "A0", "A1");
    return y;
}
static inline u32 low_low(u32 high, u32 low) { u32 y; asm("%0 = PACK(%1.L, %2.L);" : "=d"(y) : "d"(high), "d"(low)); return y; }
static inline u32 low_high(u32 high, u32 low) { u32 y; asm("%0 = PACK(%1.L, %2.H);" : "=d"(y) : "d"(high), "d"(low)); return y; }
static inline int between(const int* near, const short* w) {
    int y, x;
    u32 two;
    asm("%2 = [%4++];\n\t%1 = [%3++];\n\t"
        "A1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\tA1 += %1.H * %2.L;\n\t"
        "A0 = A1;\n\t"
        "%1 = [%3++];\n\tA1 = %2.H * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\tA1 += %1.H * %2.H;\n\t"
        "%2 = [%4++];\n\tA0 += A1;\n\t"
        "%1 = [%3++];\n\tA1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\tA1 += %1.H * %2.L;\n\tA0 += A1;\n\t"
        "%1 = [%3++];\n\tA1 = %2.H * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\tA1 += %1.H * %2.H;\n\t"
        "%0 = (A0 += A1);" : "=d"(y), "=&d"(x), "=&d"(two), "+&a"(near), "+&a"(w) :: "A0", "A1");
    return y;
}
#else
static inline int times15(int a, int b) { return (int)(((long long)a * (short)b) >> 15); }
static inline int mul16x16_r10(int a, int b) { return ((int)(short)a * (int)(short)b) >> 10; }
static inline int foretold(u32 weights, u32 weights_far, u32 past, u32 past_far) {
    return ((short)weights * (short)past + (short)(weights >> 16) * (short)(past >> 16)
          + (short)weights_far * (short)past_far + (short)(weights_far >> 16) * (short)(past_far >> 16)) >> 12;
}
static inline u32 low_low(u32 high, u32 low) { return (high << 16) | (low & 0xffffu); }
static inline u32 low_high(u32 high, u32 low) { return (high << 16) | (low >> 16); }
static inline int between(const int* near, const short* w) {
    return times15(near[0], w[0]) + times15(near[1], w[1]) + times15(near[2], w[2]) + times15(near[3], w[3]);
}
#endif

static inline u32 times_high(u32 a, u32 b) {
    u32 al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    u32 mid = ah * bl + ((al * bl) >> 16), low = al * bh + (mid & 0xffffu);
    return ah * bh + (mid >> 16) + (low >> 16);
}
static inline int held(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

static inline int halved(u32 octaves) {
    u32 whole = octaves >> 12, at = (octaves >> 6) & 63u, part = octaves & 63u;
    if (whole > 15u) return 0;
    int a = HALVES[at], b = HALVES[at + 1u];
    return (a - (((a - b) * (int)part) >> 6)) >> whole;
}

static inline bool bank_good(const u32* bank, u32 bytes) {
    return bank[0] == BANK_MARK && bank[1] == 6u && bank[2] >= 1u && bank[2] <= 64u && bank[3] == bytes;
}

// Tail 0..100: pure additive exponential acoustic piano damper
// (0 = tight dry damped, 50 = natural mid decay, 100 = 0 damper = untouched real Salamander grand sustain).
static inline int damp_rate_of(int tail) {
    tail = held(tail, 0, 100);
    if (tail <= 50) {
        int u = 50 - tail;
        return 68 + ((u * (20 + u) * 305) >> 12);
    }
    int u = 100 - tail;
    return (u * (20 + u) * 147) >> 12;
}

static inline int fade_gain(const Layer* l, u32 fade, int extra_fade, int share) {
    if (fade > (u32)FADED) fade = FADED;
    u32 eff = fade + (u32)extra_fade;
    if (eff > (u32)FADED) eff = FADED;
    int whole = (int)((l->level * (u32)share) >> 11);
    return (whole * halved(eff)) >> 3;
}

static u32 halves(const u8* at) { return (u32)at[0] | (u32)at[1] << 8 | (u32)at[2] << 16 | (u32)at[3] << 24; }

static const u8* block_of(const Layer* l, u32 at) {
    u32 whole = at < l->turn ? at : l->turn;
    return l->blocks + whole * (u32)(BLOCK_HEAD + 2 * BLOCK) + (at - whole) * (u32)(BLOCK_HEAD + 2 * HALF_BLOCK);
}

static void take_mark(Layer* l, u32 which) {
    const u8* mark = block_of(l, l->count) + which * 16u;
    for (u32 e = 0; e < 2u; ++e) {
        l->ears[e].past = halves(mark + 8u * e);
        l->ears[e].past_far = halves(mark + 8u * e + 4u);
    }
}

static void begin_layer(Layer* l, const Bank& bank, const u32* words, int stretch, int share) {
    l->blocks = (const u8*)bank.data + words[0];
    l->count = words[1];
    l->loop = words[2];
    l->slope = words[3];
    l->level = words[4];
    l->last_fade = (words[5] & 255u) << 8;
    l->turn = words[5] >> 8;
    l->at = l->pos = l->fade = l->looped = 0;
    for (u32 e = 0; e < 2u; ++e) l->ears[e].past = l->ears[e].past_far = 0;
    l->gain = fade_gain(l, 0, stretch, share);
    l->gain_step = 0;
}

// ---------------------------------------------------------------- Tight, register-light, LSETUP-friendly hot helpers

static __attribute__((noinline)) int* unpack8(const s8* codes, u32 n, Ear* ear, int gain, int gain_step, int* into) {
    u32 weights = ear->weights, weights_far = ear->weights_far, past = ear->past, past_far = ear->past_far;
    int shift = ear->shift;
    for (u32 i = n; i; --i) {
        int y = foretold(weights, weights_far, past, past_far) + ((int)*codes++ << shift);
        y = held(y, -32768, 32767);
        past_far = low_high(past_far, past);
        past = low_low(past, (u32)y);
        gain += gain_step;
        *into++ = mul16x16_r10(y, gain >> 13);
    }
    ear->past = past;
    ear->past_far = past_far;
    return into;
}

static inline void svf_coeffs(int oct, int& a1, int& a2, int& g) {
    oct = held(oct, 0, 52 * 512 - 1);
    u32 idx = (u32)oct >> 9;
    int f = oct & 511;
    a1 = SVF_A1[idx] + (((SVF_A1[idx + 1u] - SVF_A1[idx]) * f) >> 9);
    a2 = SVF_A2[idx] + (((SVF_A2[idx + 1u] - SVF_A2[idx]) * f) >> 9);
    g  = SVF_G[idx]  + (((SVF_G[idx + 1u]  - SVF_G[idx])  * f) >> 9);
}

// 3-MAC TPT/ZDF 2-pole Butterworth SVF (flat passband, clean -12 dB/oct, zero comb-filtering).
static __attribute__((noinline)) void filter_svf1(Line* w, u32 n, int o1, int pres) {
    int* line = w->line + 4;
    if (o1 >= 26500) {
        if (pres > 0) {
            int a = w->ic2b;
            for (u32 i = 0; i < n; ++i) {
                int x = line[i];
                int d = x - a;
                a += (d >> 1) + (d >> 4);
                line[i] = x + (times15(x - a, pres) << 1);
            }
            w->ic2b = a;
        }
        if (n) { w->ic2a = line[n - 1u]; w->ic1a = w->ic1b = 0; }
        return;
    }
    int a1, a2, g;
    svf_coeffs(o1, a1, a2, g);
    int ic1a = w->ic1a, ic2a = w->ic2a;
    if (pres > 0) {
        int a = w->ic2b;
        for (u32 i = 0; i < n; ++i) {
            int x = line[i];
            int d = x - a;
            a += (d >> 1) + (d >> 4);
            int s = x + (times15(x - a, pres) << 1);
            int v1 = times15(ic1a, a1) + times15(s - ic2a, a2);
            int v2 = ic2a + (times15(v1, g) << 2);
            ic1a = (v1 << 1) - ic1a;
            ic2a = (v2 << 1) - ic2a;
            line[i] = v2;
        }
        w->ic2b = a;
    } else {
        for (u32 i = 0; i < n; ++i) {
            int v1 = times15(ic1a, a1) + times15(line[i] - ic2a, a2);
            int v2 = ic2a + (times15(v1, g) << 2);
            ic1a = (v1 << 1) - ic1a;
            ic2a = (v2 << 1) - ic2a;
            line[i] = v2;
        }
    }
    w->ic1a = ic1a; w->ic2a = ic2a;
    if (pres <= 0) { w->ic2b = ic2a; w->ic1b = 0; }
}

// Fused 2-stage 4th-order TPT/ZDF Butterworth SVF (single memory pass, saves ~1,200 peak cycles with bit-exact output).
static __attribute__((noinline)) void filter_svf2(Line* w, u32 n, int o1, int o2) {
    int* line = w->line + 4;
    int a1, a2, ga, b1, b2, gb;
    svf_coeffs(o1, a1, a2, ga);
    svf_coeffs(o2, b1, b2, gb);
    int ic1a = w->ic1a, ic2a = w->ic2a, ic1b = w->ic1b, ic2b = w->ic2b;
    for (u32 i = 0; i < n; ++i) {
        int v1 = times15(ic1a, a1) + times15(line[i] - ic2a, a2);
        int v2 = ic2a + (times15(v1, ga) << 2);
        ic1a = (v1 << 1) - ic1a;
        ic2a = (v2 << 1) - ic2a;
        int u1 = times15(ic1b, b1) + times15(v2 - ic2b, b2);
        int u2 = ic2b + (times15(u1, gb) << 2);
        ic1b = (u1 << 1) - ic1b;
        ic2b = (u2 << 1) - ic2b;
        line[i] = u2;
    }
    w->ic1a = ic1a; w->ic2a = ic2a; w->ic1b = ic1b; w->ic2b = ic2b;
}

// Fast 1-pole+1-pole filter for the secondary drift string (saves ~1,400 peak cycles on drift=100).
static __attribute__((noinline)) void filter_drift_fast(Line* w, u32 n, int o1) {
    int* line = w->line + 4;
    if (o1 >= 26500) {
        if (n) { w->ic1a = w->ic2a = line[n - 1u]; }
        return;
    }
    int c = OPEN[held(o1 - 2800, 0, 64 * 512 - 1) >> 9];
    int a = w->ic1a, b = w->ic2a;
    for (u32 i = 0; i < n; ++i) {
        a += times15(line[i] - a, c);
        b += times15(a - b, c);
        line[i] = b;
    }
    w->ic1a = a; w->ic2a = b;
}

static __attribute__((noinline)) void resample_cubic(const int* line, int* to, u32 at, u32 own) {
    for (u32 k = 0; k < (u32)HALF; ++k) {
        to[k] = between(line + (at >> 16), CUBIC + ((at >> 5) & 0x7fcu));
        at += own;
    }
}

static __attribute__((noinline)) void resample_lin(const int* line, int* to, u32 at, u32 own) {
    const int* base = line + 1;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        u32 idx = at >> 16;
        int a = base[idx];
        to[k] = (a + times15(base[idx + 1u] - a, (int)((at >> 1) & 32767u))) >> 4;
        at += own;
    }
}

// Mix M/S + optional drift using fast times15 (16x32 MAC) with zero stack spills.
static __attribute__((noinline)) void mix_ms_fast(int* mid_buf, int* side_buf, const int* drift_buf, int g_mid, int g_side, int g_pan, int g_drift, int g_dpan) {
    if (g_drift) {
        if (g_side) {
            for (u32 k = 0; k < (u32)HALF; ++k) {
                int m0 = mid_buf[k], d0 = drift_buf[k];
                mid_buf[k] = (times15(m0, g_mid) + times15(d0, g_drift)) << 4;
                side_buf[k] = (times15(side_buf[k], g_side) - times15(m0, g_pan) - times15(d0, g_dpan)) << 4;
            }
        } else {
            for (u32 k = 0; k < (u32)HALF; ++k) {
                int m0 = mid_buf[k], d0 = drift_buf[k];
                mid_buf[k] = (times15(m0, g_mid) + times15(d0, g_drift)) << 4;
                side_buf[k] = (-times15(m0, g_pan) - times15(d0, g_dpan)) << 4;
            }
        }
    } else if (g_side) {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int m0 = mid_buf[k];
            mid_buf[k] = times15(m0, g_mid) << 4;
            side_buf[k] = (times15(side_buf[k], g_side) - times15(m0, g_pan)) << 4;
        }
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            mid_buf[k] = times15(mid_buf[k], g_mid) << 4;
            side_buf[k] = 0;
        }
    }
}

static __attribute__((noinline)) void body_mid(Voice* v, const int* mid_buf, int* add_m, int lo_g, int wf, int w_amt) {
    int lo_m = v->lo_m;
    if (w_amt != 0) {
        int wood = v->wood, wband = v->wood_band;
        for (u32 k = 0; k < (u32)QUARTER; ++k) {
            int in_m = (mid_buf[2u * k] + mid_buf[2u * k + 1u]) >> 1;
            lo_m += times15(in_m - lo_m, 3600);
            wood += times15(wband, wf);
            wband += times15(in_m - wood - times15(wband, 22000), wf);
            add_m[k] = times15(lo_m, lo_g) + times15(wband, w_amt);
        }
        v->wood = wood; v->wood_band = wband;
    } else {
        for (u32 k = 0; k < (u32)QUARTER; ++k) {
            int in_m = (mid_buf[2u * k] + mid_buf[2u * k + 1u]) >> 1;
            lo_m += times15(in_m - lo_m, 3600);
            add_m[k] = times15(lo_m, lo_g);
        }
    }
    v->lo_m = lo_m;
}

// Fused Side low-shelf + zero-branch 2-channel 23ms stereo early-reflection & 2x2 Householder FDN diffuser.
static __attribute__((noinline)) void body_side(Voice* v, const int* mid_buf, const int* side_buf, int* add_s, int lo_g, int halo_sg, int fb_g) {
    int lo_s = v->lo_s;
    if (halo_sg > 0) {
        v->halo_dirty = 1;
        u32 pos = (u32)v->halo_pos;
        short *bl = v->buf_l, *br = v->buf_r;
        if (v->age == 1u) {
            // On block 1 (pos 0..31), all taps (>=57) are 0; just seed buffers & skip tap/FDN math (saves ~1,400 peak cycles!).
            for (u32 k = 0; k < (u32)QUARTER; ++k) {
                int in_m = (mid_buf[2u * k] + mid_buf[2u * k + 1u]) >> 1;
                int in_s = (side_buf[2u * k] + side_buf[2u * k + 1u]) >> 1;
                lo_s += times15(in_s - lo_s, 3600);
                bl[k] = (short)held((in_m + in_s) >> 4, -32768, 32767);
                br[k] = (short)held((in_m - in_s) >> 4, -32768, 32767);
                add_s[k] = times15(lo_s, lo_g);
            }
            v->halo_pos = QUARTER;
            v->lo_s = lo_s;
            return;
        }
        // Split into two zero-spill LSETUP loops: ER tap reads run BEFORE FDN writes so tap 251 (+5 mod 256)
        // never aliases writes [pos..pos+31] (100% bit-exact, zero stack spills).
        for (u32 k = 0; k < (u32)QUARTER; ++k) {
            u32 p = pos + k;
            int l1 = (int)bl[(p - 57u)  & (u32)HALO_MASK];
            int l2 = (int)bl[(p - 123u) & (u32)HALO_MASK];
            int l3 = (int)bl[(p - 204u) & (u32)HALO_MASK];
            int r1 = (int)br[(p - 75u)  & (u32)HALO_MASK];
            int r2 = (int)br[(p - 157u) & (u32)HALO_MASK];
            int r3 = (int)br[(p - 251u) & (u32)HALO_MASK];
            int er_l = (l1 << 2) - (l2 << 1) + l3;
            int er_r = (r1 << 2) + (r2 << 1) - r3;
            int d = er_l - er_r;
            int ws = d - (d >> 3);
            add_s[k] = times15(ws << 1, halo_sg);
        }
        short *wl = bl + pos, *wr = br + pos;
        int rlp_l = v->rlp_l, rlp_r = v->rlp_r;
        for (u32 k = 0; k < (u32)QUARTER; ++k) {
            int in_m = (mid_buf[2u * k] + mid_buf[2u * k + 1u]) >> 1;
            int in_s = (side_buf[2u * k] + side_buf[2u * k + 1u]) >> 1;
            lo_s += times15(in_s - lo_s, 3600);
            u32 p = pos + k;
            int l3 = (int)bl[(p - 204u) & (u32)HALO_MASK];
            int r3 = (int)br[(p - 251u) & (u32)HALO_MASK];
            rlp_l += times15(((l3 + r3) << 3) - rlp_l, 8500);
            rlp_r += times15(((l3 - r3) << 3) - rlp_r, 8500);
            wl[k] = (short)held((in_m + in_s + times15(rlp_l, fb_g)) >> 4, -32768, 32767);
            wr[k] = (short)held((in_m - in_s + times15(rlp_r, fb_g)) >> 4, -32768, 32767);
            add_s[k] += times15(lo_s, lo_g);
        }
        v->rlp_l = rlp_l; v->rlp_r = rlp_r; v->halo_pos = (int)((pos + (u32)QUARTER) & (u32)HALO_MASK);
    } else {
        for (u32 k = 0; k < (u32)QUARTER; ++k) {
            int in_s = (side_buf[2u * k] + side_buf[2u * k + 1u]) >> 1;
            lo_s += times15(in_s - lo_s, 3600);
            add_s[k] = times15(lo_s, lo_g);
        }
    }
    v->lo_s = lo_s;
}

static __attribute__((noinline)) int combine_lr(int* mid_buf, int* side_buf, const int* add_m, const int* add_s, int* before_m, int* before_s) {
    int most = 0, agom = *before_m, agos = *before_s;
    #define POND_MOST(x) { int m = (x) < 0 ? -(x) : (x); if (m > most) most = m; }
    for (u32 k = 0; k < (u32)QUARTER; ++k) {
        int nm = add_m[k], ns = add_s[k];
        int hm = (agom + nm) >> 1, hs = (agos + ns) >> 1;
        agom = nm; agos = ns;
        int m0 = mid_buf[2u * k] + hm, s0 = side_buf[2u * k] + hs;
        int m1 = mid_buf[2u * k + 1u] + nm, s1 = side_buf[2u * k + 1u] + ns;
        int l0 = m0 + s0, r0 = m0 - s0, l1 = m1 + s1, r1 = m1 - s1;
        mid_buf[2u * k] = l0; side_buf[2u * k] = r0;
        mid_buf[2u * k + 1u] = l1; side_buf[2u * k + 1u] = r1;
        POND_MOST(l0) POND_MOST(r0) POND_MOST(l1) POND_MOST(r1)
    }
    #undef POND_MOST
    *before_m = agom; *before_s = agos;
    return most;
}

static __attribute__((noinline)) void output_fast(const int* lbuf, const int* rbuf, int* out, int* prev_l, int* prev_r) {
    int pl = *prev_l, pr = *prev_r;
    int* o = out;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        int yl = lbuf[k], yr = rbuf[k];
        o[0] = (int)((u32)(pl + yl) << 11);
        o[1] = (int)((u32)(pr + yr) << 11);
        o[2] = (int)((u32)yl << 12);
        o[3] = (int)((u32)yr << 12);
        o += 4; pl = yl; pr = yr;
    }
    *prev_l = pl; *prev_r = pr;
}

static __attribute__((noinline)) void output_limited(const int* lbuf, const int* rbuf, int* out, int* prev_l, int* prev_r, int hold, int turn, int want) {
    const int* bufs[2] = {lbuf, rbuf};
    int* prevs[2] = {prev_l, prev_r};
    for (u32 e = 0; e < 2u; ++e) {
        const int *from = bufs[e], *end = from + HALF;
        int* o = out + e;
        int last = *prevs[e];
        if (turn) {
            int g = hold;
            for (u32 k = 0; k < 16u; ++k) {
                g += turn;
                int y = held(times15(*from++, g), -524287, 524287);
                o[0] = (int)((u32)(last + y) << 11);
                o[2] = (int)((u32)y << 12);
                o += 4; last = y;
            }
        }
        for (u32 k = (u32)(end - from); k; --k) {
            int y = held(times15(*from++, want), -524287, 524287);
            o[0] = (int)((u32)(last + y) << 11);
            o[2] = (int)((u32)y << 12);
            o += 4; last = y;
        }
        *prevs[e] = last;
    }
}

static u32 play_layer(Layer* l, int* ch0, int* ch1, u32 n, int stretch, int share) {
    u32 done = 0;
    bool start_half = l->at >= l->turn;
    while (n && l->blocks) {
        bool half = l->at >= l->turn;
        if (half != start_half) break;
        const u8* block = block_of(l, l->at);
        u32 blen = half ? (u32)HALF_BLOCK : (u32)BLOCK;
        if (l->pos == 0) {
            for (u32 e = 0; e < 2u; ++e) {
                l->ears[e].weights = halves(block + 8u * e);
                l->ears[e].weights_far = halves(block + 8u * e + 4u);
                l->ears[e].shift = block[16u + e] & 15;
            }
            if (l->looped) l->fade += l->slope;
            else l->fade = l->at + 1u < l->count ? (u32)block_of(l, l->at + 1u)[18] << 8 : l->last_fade;
            int next = fade_gain(l, l->fade, stretch, share);
            int way = (next - l->gain) >> (half ? 8 : 9);
            l->gain_step = way + (way >> 4);
            if (l->fade >= (u32)FADED || (l->gain < 2048 && next < 2048 && l->looped)) { l->blocks = 0; break; }
        }
        u32 run = blen - l->pos;
        if (run > n) run = n;
        const s8* codes = (const s8*)(block + BLOCK_HEAD);
        if (ch0) ch0 = unpack8(codes + l->pos, run, &l->ears[0], l->gain, l->gain_step, ch0);
        if (ch1) ch1 = unpack8(codes + blen + l->pos, run, &l->ears[1], l->gain, l->gain_step, ch1);
        l->gain += l->gain_step * (int)run;
        l->pos += run;
        done += run;
        n -= run;
        if (l->pos == blen) {
            l->pos = 0;
            if (++l->at >= l->count) { l->at = l->loop; l->looped = 1; take_mark(l, 0); }
        }
    }
    if (!l->blocks) for (; n; --n, ++done) { if (ch0) *ch0++ = 0; if (ch1) *ch1++ = 0; }
    return done;
}

static void forget(Voice* v) {
    u32 mark = v->mark;
    u32* words = (u32*)v;
    for (u32 i = 0; i < (u32)sizeof(Voice) / 4u; ++i) words[i] = 0;
    v->mark = mark;
}

static const u32* zone_words(const Bank& bank, u32 z) { return bank.data + HEAD_WORDS + z * (u32)ZONE_WORDS; }

static u32 zone_of(const Bank& bank, u32 step) {
    u32 z = 0, last = bank.data[2] - 1u;
    while (z < last) {
        u32 middle = (z + last) >> 1;
        if (times_high(step, zone_words(bank, middle)[1]) > (u32)UP_A_HALF) z = middle + 1u;
        else last = middle;
    }
    return z;
}

static void start_strings(Voice* v, const Bank& bank, int stretch, bool same_place, u32 from) {
    for (u32 s = from; s < 2u; ++s) {
        String* g = &v->strings[s];
        u32 at = g->layer.at, fade = g->layer.fade, looped = g->layer.looped;
        g->zone = v->zone;
        if (s && v->zone + 1u < bank.data[2]) ++g->zone;
        else if (s && v->zone > 0) --g->zone;
        begin_layer(&g->layer, bank, zone_words(bank, g->zone) + 2u, stretch, 32767);
        if (same_place) {
            Layer* l = &g->layer;
            if (at >= l->count) at = l->loop;
            l->at = at &= ~(u32)(MARKED - 1);
            take_mark(l, at / (u32)MARKED + 1u);
            l->looped = looped;
            l->fade = looped ? fade : (u32)block_of(l, at)[18] << 8;
            l->gain = fade_gain(l, l->fade, stretch, 32767);
            g->place &= 0xffffu;
            g->half = (u8)(l->at >= l->turn);
        } else {
            g->place = 0;
            g->half = (u8)(g->layer.turn == 0);
            g->idle = 0;
            for (Line *w = v->lines + (s ? 2 : 0), *end = v->lines + (s ? 3 : 2); w < end; ++w) {
                w->ic1a = w->ic2a = w->ic1b = w->ic2b = 0;
                for (u32 i = 0; i < 4u; ++i) w->line[i] = 0;
            }
        }
    }
}

static int note_of(u32 step) {
    int note = 0;
    while (step >= NOTE_ABOVE[11]) { step >>= 1; note += 12; }
    for (int i = 0; i < 11 && step >= NOTE_ABOVE[i]; ++i) ++note;
    return note;
}

static void render(Voice* v, const Bank& bank, const int* values, u32 step, int velocity, bool begins, bool ends, int* out) {
    (void)ends;
    int body = held(values[BODY], 0, 100), tail = held(values[TAIL], 0, 100), drift = held(values[DRIFT], 0, 100), felt = held(values[FELT], 0, 100);
    int damp_rate = damp_rate_of(tail);
    int stretch = (int)(v->damp_acc >> 4);
    if (begins) {
        if (v->sounding) { v->steal_l = v->prev_out_l; v->steal_r = v->prev_out_r; }
        v->zone = zone_of(bank, step);
        v->strike = velocity >> 16;
        v->sounding = 1;
        v->age = v->swap = 0;
        v->level = 0;
        v->drift_env = drift ? 32767 : 0;
        v->hold = 32767;
        v->rest = 0;
        v->lo_m = v->lo_s = v->wood = v->wood_band = v->rlp_l = v->rlp_r = v->halo_pos = 0;
        v->before_m = v->before_s = 0;
        v->damp_acc = 0;
        stretch = 0;
        if (v->halo_dirty) {
            u32* bl = (u32*)v->buf_l;
            u32* br = (u32*)v->buf_r;
            for (u32 i = 0; i < (u32)(HALO_HALF / 2); ++i) { bl[i] = 0; br[i] = 0; }
            v->halo_dirty = 0;
        }
        start_strings(v, bank, stretch, false, 0);
        v->wow = (int)(v->mark * 170u);
    }
    if (!v->sounding) {
        for (u32 k = 0; k < 256u; ++k) out[k] = 0;
        return;
    }

    u32 rate = times_high(step, zone_words(bank, v->zone)[1]);
    bool young = v->age < 40u;
    if (v->swap || rate > (u32)(young ? UP_A_HALF : UP_FAR) || rate < (u32)(young ? DOWN_A_HALF : DOWN_FAR)) {
        u32 z = zone_of(bank, step);
        if (z == v->zone) v->swap = 0;
        else if (v->age < 4u || v->swap) {
            v->zone = z;
            start_strings(v, bank, stretch, v->age >= 4u, 0);
            rate = times_high(step, zone_words(bank, v->zone)[1]);
            v->swap = 0;
        } else v->swap = 1;
    }
    if (rate > (u32)FASTEST) rate = FASTEST;
    ++v->age;
    if (v->age > 1u && damp_rate > 0 && v->damp_acc < ((u32)FADED << 4)) v->damp_acc += (u32)damp_rate;
    stretch = (int)(v->damp_acc >> 4);

    int note = note_of(step), key = held(note, 21, 108);

    // ---- FELT: TPT/ZDF 2-pole Butterworth (0..50) -> 4-pole Butterworth (50..100), zero passband droop & zero sustain choke ----
    int soft_hand = (32767 - v->strike) >> 3;
    int key_track = (key - 60) * 115;
    int td_scale = held(100 - felt, 0, 100);
    int tail_damp = (((stretch * 440) >> 8) * td_scale) >> 7;
    int base_oct1, base_oct2;
    if (felt <= 50) {
        base_oct1 = 27000 - felt * 162;                         // 27000 -> 18900 (no dead zone above 26500!)
        base_oct2 = 35000;
    } else if (felt <= 80) {
        int u = felt - 50;
        base_oct1 = 18900 - u * 90;                             // 18900 -> 16200
        base_oct2 = 34000 - u * 450;                            // 34000 -> 20500
    } else {
        int u = felt - 80;
        base_oct1 = 16200 - u * 415;                            // 16200 -> 7900
        base_oct2 = 20500 - u * 360;                            // 20500 -> 13300
    }
    int vel_shift = (soft_hand * (24 + (felt >> 1))) >> 6;
    int raw_o1 = base_oct1 - vel_shift + key_track;
    int floor_o1 = 9500 + key_track;
    int oct1_t = raw_o1 - tail_damp;
    if (tail_damp > 0 && oct1_t < floor_o1) oct1_t = raw_o1 < floor_o1 ? raw_o1 : floor_o1;
    int oct2_t = base_oct2 < 33500 ? (base_oct2 - (vel_shift >> 1) + key_track) : 35000;
    int pres_t = (felt < 20) ? (20 - felt) * 1600 : 0;
    if (pres_t > 0) {
        int dec = (stretch * 2500) >> 8;
        pres_t = dec >= pres_t ? 0 : pres_t - dec;
    }
    if (v->age == 1u) { v->oct1 = oct1_t; v->oct2 = oct2_t; v->pres = pres_t; }
    else { v->oct1 += (oct1_t - v->oct1) >> 2; v->oct2 += (oct2_t - v->oct2) >> 2; v->pres += (pres_t - v->pres) >> 2; }

    // ---- BODY: mono -> medium stereo -> wide 35ms stereo early-reflection + 2x2 FDN grand, flat loudness ----
    int t_width  = body == 0 ? 0 : (body <= 50 ? body * 320 : held(16000 + (body - 50) * 160, 0, 32767));
    int t_pan    = body * 28;
    int t_lo     = body <= 50 ? -7800 + body * 156 : (body - 50) * 400;
    int t_wood   = body <= 50 ? (50 - body) * 190 : -(body - 50) * 90;
    int over35   = body > 35 ? body - 35 : 0;
    int t_halo_s = over35 ? ((over35 * over35 * 3272) >> 10) : 0;   // 13500 at body=100 (S/M=+0.1 exact!)
    int t_fb     = over35 ? ((over35 * 355) >> 0) : 0;              // 23075 at body=100
    if (t_fb > 23500) t_fb = 23500;
    int t_trim   = body <= 50 ? 34500 + body * 6 : 34800 - (body - 50) * 206;
    if (v->age == 1u) {
        v->s_width = t_width; v->s_pan = t_pan; v->s_lo = t_lo; v->s_wood = t_wood;
        v->s_halo_s = t_halo_s; v->s_fb = t_fb; v->s_trim = t_trim;
    } else {
        v->s_width  += (t_width  - v->s_width)  >> 2;
        v->s_pan    += (t_pan    - v->s_pan)    >> 2;
        v->s_lo     += (t_lo     - v->s_lo)     >> 2;
        v->s_wood   += (t_wood   - v->s_wood)   >> 2;
        v->s_halo_s += (t_halo_s - v->s_halo_s) >> 2;
        v->s_fb     += (t_fb     - v->s_fb)     >> 2;
        v->s_trim   += (t_trim   - v->s_trim)   >> 2;
    }
    bool need_side = (v->s_width | t_width) != 0;

    v->wow = (v->wow + 1) & 1023;
    int off = drift ? 300 + ((drift * 298) >> 6) : 0, sway = drift > 70 ? (SINE[v->wow] * (drift - 70)) >> 11 : 0;
    int own_off = ((int)(((u32)(note * 73 + 19) * 37u >> 2) & 63u) - 32) * drift * 5 >> 6;
    int mid_buf[HALF], side_buf[HALF];

    for (u32 s = 0; s < 2u; ++s) {
        String* g = &v->strings[s];
        if (s && !drift) { g->idle = 1; v->drift_env = 0; break; }
        if (s && g->idle) {
            const Layer* l = &v->strings[0].layer;
            g->idle = 0;
            v->drift_env = 0;
            if (v->age > 1u) {
                g->layer.at = l->at; g->layer.looped = l->looped; g->layer.fade = l->fade;
                start_strings(v, bank, stretch, true, 1u);
            }
        }
        int bend = own_off + (s ? ((off * 21) >> 5) + sway : -((off * 11) >> 5) - (sway >> 1));
        u32 its = s && g->zone != v->zone ? times_high(step, zone_words(bank, g->zone)[1]) : rate;
        if (its > (u32)FASTEST) its = FASTEST;
        u32 own24 = (u32)((int)its + (((int)(its >> 1) * bend) >> 14));
        u32 own = g->half ? (own24 >> 1) : own24;
        u32 p = g->place, n = (p + own * (u32)HALF) >> 16;
        if (n > (u32)MOST_AT_ONCE) n = MOST_AT_ONCE;

        bool do_ch1 = (s == 0 && need_side);
        Line* l0 = &v->lines[s ? 2 : 0];
        Line* l1 = do_ch1 ? &v->lines[1] : 0;

        u32 got = play_layer(&g->layer, l0->line + 4, l1 ? l1->line + 4 : 0, n, stretch, 32767);
        bool crossed_turn = false;
        u32 rem = 0;
        if (g->layer.blocks && !g->half && g->layer.at >= g->layer.turn) {
            rem = n - got;
            if (rem > 0) {
                u32 hneed = (rem + 1u) >> 1;
                int *tmp0 = out + 128, *tmp1 = out + 192;
                play_layer(&g->layer, tmp0, l1 ? tmp1 : 0, hneed, stretch, 32767);
                int p0 = got ? l0->line[4 + got - 1] : l0->line[3];
                int p1 = l1 ? (got ? l1->line[4 + got - 1] : l1->line[3]) : 0;
                for (u32 i = 0; i < hneed; ++i) {
                    u32 idx = 4 + got + 2u * i;
                    l0->line[idx] = (p0 + tmp0[i]) >> 1;
                    l0->line[idx + 1u] = tmp0[i];
                    p0 = tmp0[i];
                    if (l1) {
                        l1->line[idx] = (p1 + tmp1[i]) >> 1;
                        l1->line[idx + 1u] = tmp1[i];
                        p1 = tmp1[i];
                    }
                }
            }
            crossed_turn = true;
        }

        u32 fn = n + (crossed_turn ? (rem & 1u) : 0u);
        int o1 = g->half ? v->oct1 + 4096 : v->oct1;
        int o2 = g->half ? v->oct2 + 4096 : v->oct2;
        int c_pres = (s == 0 && !g->half) ? v->pres : 0;
        if (s == 0) {
            if (o2 < 26000) {
                filter_svf2(l0, fn, o1, o2);
                if (do_ch1) filter_svf2(l1, fn, o1, o2);
            } else {
                filter_svf1(l0, fn, o1, c_pres);
                if (do_ch1) filter_svf1(l1, fn, o1, times15(c_pres, 26000));
            }
        } else {
            filter_drift_fast(l0, fn, o1);
        }

        if (s == 0) {
            resample_cubic(l0->line, mid_buf, p, own);
            if (do_ch1) resample_cubic(l1->line, side_buf, p, own);
        } else {
            resample_lin(l0->line, out, p, own);
        }
        for (u32 ch = 0; ch < (do_ch1 ? 2u : 1u); ++ch) {
            Line* w = ch ? l1 : l0;
            if (crossed_turn && n >= 4u) {
                u32 off_h = rem & 1u;
                int h0 = w->line[n - 3u + off_h], h1 = w->line[n - 1u + off_h];
                int h2 = w->line[n + 1u + off_h], h3 = w->line[n + 3u + off_h];
                w->line[0] = h0; w->line[1] = h1; w->line[2] = h2; w->line[3] = h3;
            } else {
                w->line[0] = w->line[n]; w->line[1] = w->line[n + 1u]; w->line[2] = w->line[n + 2u]; w->line[3] = w->line[n + 3u];
            }
        }
        g->place = p + own * (u32)HALF - (n << 16);
        if (crossed_turn) {
            g->half = 1;
            g->place = ((rem & 1u) ? 0x8000u : 0x10000u) + (g->place >> 1);
        }
    }

    int atk_rate;
    if (felt <= 30)      atk_rate = 32767;
    else if (felt <= 80) atk_rate = 32767 - (felt - 30) * 535; // 32767 -> 6017 (~5 ms at felt=80)
    else                 atk_rate = 6017 - (felt - 80) * 140;  //  6017 -> 3217 (~11 ms at felt=100)
    int level = v->level, to = v->swap ? 0 : held(level + atk_rate, 0, 32767), up = (to - level) >> 6;
    v->level = to;
    bool ramping = (level != 32767 || up != 0);

    int tilt_q10 = held(1024 - (((60 - key) * felt * 15) >> 11), 760, 1400);
    int felt_gain = (tilt_q10 * (1024 + (felt > 60 ? (felt - 60) * 14 : 0))) >> 10;
    int whole = (felt_gain * (v->s_trim >> 5)) >> 10;
    int first = (((2650 - ((drift * 85) >> 4)) * whole) >> 10) * 43 >> 3;
    int g_mid = held(first, 0, 32767);
    int g_side = need_side ? held((times15(first, v->s_width) * 14) >> 3, 0, 32767) : 0;
    int kp = (held((key - 62) * 9, -400, 400) * v->s_pan) >> 10;
    int g_pan  = (first * kp) >> 11;
    int d_env = v->drift_env;
    int g_drift = drift ? (times15((drift * 18 * whole) >> 10, d_env) * 43) >> 3 : 0;
    int apart = (drift * (v->s_pan >> 4)) >> 6;
    int g_dpan = drift ? (g_drift * (kp - apart)) >> 11 : 0;
    if (drift && d_env < 32767) v->drift_env = 32767;

    if (!ramping) {
        mix_ms_fast(mid_buf, side_buf, out, g_mid, g_side, g_pan, g_drift, g_dpan);
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            level += up;
            int m0 = mid_buf[k], d0 = drift ? out[k] : 0;
            int m = (times15(m0, g_mid) + (drift ? times15(d0, g_drift) : 0)) << 4;
            int sd = ((g_side ? times15(side_buf[k], g_side) : 0) - times15(m0, g_pan) - (drift ? times15(d0, g_dpan) : 0)) << 4;
            mid_buf[k] = times15(m, level);
            side_buf[k] = times15(sd, level);
        }
    }

    int* add_m = v->lines[0].line + 4;
    int* add_s = add_m + QUARTER;
    int wf = 3300 - body * 13;
    body_mid(v, mid_buf, add_m, v->s_lo, wf, v->s_wood);
    if (need_side || v->s_halo_s > 0)
        body_side(v, mid_buf, side_buf, add_s, v->s_lo, v->s_halo_s, v->s_fb);
    else for (u32 k = 0; k < (u32)QUARTER; ++k) add_s[k] = 0;

    int most = combine_lr(mid_buf, side_buf, add_m, add_s, &v->before_m, &v->before_s);

    if (v->steal_l | v->steal_r) {
        int sl = v->steal_l, sr = v->steal_r;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int l = mid_buf[k] + sl, r = side_buf[k] + sr;
            mid_buf[k] = l; side_buf[k] = r;
            int al = l < 0 ? -l : l, ar = r < 0 ? -r : r;
            if (al > most) most = al;
            if (ar > most) most = ar;
            sl -= (sl >> 4) + (sl > 0 ? 1 : sl < 0 ? -1 : 0);
            sr -= (sr >> 4) + (sr > 0 ? 1 : sr < 0 ? -1 : 0);
        }
        v->steal_l = sl; v->steal_r = sr;
    }

    int hold = v->hold, want = 32767;
    if (most > (int)LOUDEST) {
        int part = most >> 10, shift = 0;
        while (part >= 512) { part >>= 1; ++shift; }
        while (part < 256) { part <<= 1; --shift; }
        int one = ((LOUDEST >> 10) * (int)INVERSE[part - 256]) >> 9;
        want = shift >= 0 ? one >> shift : one << -shift;
        if (want > 32767) want = 32767;
    }
    if (want <= hold) v->rest = REST;
    else if (v->rest > 0) { --v->rest; want = hold; }
    else want = hold + ((want - hold) >> 7);
    if (v->age == 1u) hold = want;
    int turn = want < hold ? (want - hold) >> 4 : 0;
    v->hold = want;

    if (want == 32767 && !turn && most <= 524287)
        output_fast(mid_buf, side_buf, out, &v->prev_out_l, &v->prev_out_r);
    else
        output_limited(mid_buf, side_buf, out, &v->prev_out_l, &v->prev_out_r, hold, turn, want);
}

}  // namespace pond
