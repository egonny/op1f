// pond-hybrid: 05f Period-Seeded Stereo Dispersive Waveguide + 5 In-Place Bank-Valimaki
// Unison Bloom Resonators + Bass Soundboard Sub-Mode in 100% pure 32-bit fixed-point Blackfin DSP.
//   - Adaptive register Accurate-Salamander V6.3 real attacks (780/480/250ms, 15-bit PCM, ZERO loops!)
//   - 2 phase-aligned velocity layers (v09 mp + v13 f) with clean single-layer switching (zero comb!)
//   - Phase-pure stereo dispersive waveguide (4-section stiffness allpass, 4-point cubic Lagrange delay,
//     fundamental-band two-stage prompt->late decay, per-zone calibrated loop damping, wool-damper release)
//   - 5 Gordon-Smith Magic-Circle bloom resonators + bass 0.5*f1 soundboard sub-mode (zero panning, zero phaser!)
//   - Native 44.1 kHz TPT/ZDF Butterworth felt SVF, clean linear headroom (zero tanh), bit-exact Mac == Blackfin.
#pragma once
#include "pond_tables.h"

namespace pond {

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed char s8;

enum { BODY = 0, TAIL, DRIFT, FELT, VALUES };
enum { HALF = 64, QUARTER = 32, HEAD_WORDS = 8, ZONE_WORDS = 8 };
enum { LOUDEST = 420000, REST = 24, FASTEST = 0x20000 };
enum { AS_RECORDED = 65536, UP_A_HALF = 71467, DOWN_A_HALF = 60100 };
enum { VEL_SPLIT = 19968 };                // MIDI vel ~78: <78 selects v09 (mp), >=78 selects v13 (f)
enum { DL_MAX = 2048, DL_MASK = DL_MAX - 1, N_AP = 4, MAX_BLOOM = 6 };
static const u32 BANK_MARK = 0x37444e50u;  // "PND7"

struct Bank { const u32* data; };

struct SemiParam {
    u32 D_q16;
    int loss_fast_q24, loss_slow_q24, loss_damp_q24;
    u32 seed_s, n_atk_s, xfade_step_q16;
    u32 eps_q16[MAX_BLOOM];
    u32 r64_q15[MAX_BLOOM];
    u32 rd64_q15[MAX_BLOOM];
};

struct LayerPhasor {
    short reL[MAX_BLOOM], imL[MAX_BLOOM], reR[MAX_BLOOM], imR[MAX_BLOOM];
};

struct HybridZoneMeta {
    u32 seed_b, n_atk_b;
    int ap_a_q15, loop_b_q15, damp_b_q15;
    u32 n_bloom;
    SemiParam semi[3];                     // index 0: delta=-1, 1: delta=0, 2: delta=+1
    LayerPhasor phasor[2];                 // index 0: v09 (mp), 1: v13 (f)
};
static_assert(sizeof(HybridZoneMeta) == 420, "HybridZoneMeta must match make_bank.py byte-for-byte");

struct Svf {
    int ic1a, ic2a, ic1b, ic2b;
};

struct ChannelWG {
    int dl[DL_MAX];                        // Q22 delay line (2048 samples = up to A0 27.5 Hz, -126 dBFS floor!)
    int ap_x[N_AP], ap_y[N_AP];
    int lp_z;
};

struct Voice {
    u32 mark, sounding, zone, layer_idx, semi_idx, age, note_age;
    u32 locked_step;
    int pd_q16;
    int strike, level_q12;
    const short* pcm;
    u32 pcm_frames, atk_pos, atk_frac;
    u32 sample_n;                          // total 44.1 kHz samples rendered since begins
    u32 seed_end, n_atk, xfade_pos, xfade_step;
    u32 D_q16;
    int ap_a_q15, loop_b_q15, damp_b_q15;
    int loss_fast_q24, loss_slow_q24, loss_damp_q24;
    int cur_loss_q24, cur_b_q15;
    u32 n_bloom;
    u32 b_eps[MAX_BLOOM], b_r64[MAX_BLOOM], b_rd64[MAX_BLOOM], b_cur_r[MAX_BLOOM];
    int bxL[MAX_BLOOM], byL[MAX_BLOOM], bxR[MAX_BLOOM], byR[MAX_BLOOM];
    int bloom_env;                         // 0..32767 ramp over 0.35s after seed_end
    u8 released;
    int rel_atk_env;                       // Q15 release envelope if released during attack
    int oct1, oct2, atk_env;
    int s_width, s_lo, s_trim, s_bloom;
    int lo_m, lo_s;
    int prev_out_l, prev_out_r;
    int steal_l, steal_r;
    int hold, rest;
    u32 wg_wp;
    Svf svf[2];
    int lbuf[HALF], rbuf[HALF];
    ChannelWG ch[2];                       // 0 = L, 1 = R
};

#ifdef __bfin__
static inline int times15(int a, int b) {
    int y;
    asm("A1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\t%0 = (A1 += %1.H * %2.L);" : "=W"(y) : "d"(a), "d"(b) : "A1");
    return y;
}
#else
static inline int times15(int a, int b) { return (int)(((long long)a * (short)b) >> 15); }
#endif

static inline u32 times_high(u32 a, u32 b) {
    u32 al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    u32 mid = ah * bl + ((al * bl) >> 16), low = al * bh + (mid & 0xffffu);
    return ah * bh + (mid >> 16) + (low >> 16);
}
static inline int held(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

// Exact x * (1 - loss_q24 / 2^24) using TWO 16x32 Blackfin MACs (24-bit decay precision, zero 64-bit mul!).
static inline int mul_one_minus_q24(int x, int loss_q24) {
    int hi = loss_q24 >> 9;
    int lo = loss_q24 & 511;
    return x - times15(x, hi) - (times15(x, lo) >> 9);
}

static inline bool bank_good(const u32* bank, u32 bytes) {
    return bank[0] == BANK_MARK && bank[1] == 7u && bank[2] >= 2u && bank[2] <= 64u && bank[3] == bytes
        && bank[6] >= (HEAD_WORDS + bank[2] * ZONE_WORDS) * 4u
        && bank[7] >= bank[6] + (bank[2] >> 1) * (u32)sizeof(HybridZoneMeta);
}

static inline u32 base_zones_of(const Bank& bank) { return bank.data[2] >> 1; }
static inline const u32* zone_words(const Bank& bank, u32 z) { return bank.data + HEAD_WORDS + z * (u32)ZONE_WORDS; }
static inline const HybridZoneMeta* meta_of(const Bank& bank, u32 base_z) {
    return (const HybridZoneMeta*)((const u8*)bank.data + bank.data[6]) + base_z;
}

static u32 zone_of(const Bank& bank, u32 step) {
    u32 z = 0, last = base_zones_of(bank) - 1u;
    while (z < last) {
        u32 middle = (z + last) >> 1;
        if (times_high(step, zone_words(bank, middle)[1]) > (u32)UP_A_HALF) z = middle + 1u;
        else last = middle;
    }
    return z;
}

// Exact 44.1 kHz period floor(2^47 / step) in Q16, clamped to [2<<16, 2040<<16], zero division calls!
static inline u32 period_q16(u32 step) {
    if (step <= 1052950u) return 2040u << 16;          // <= 21.6 Hz -> max delay 2040 samples
    if (step >= 1073741824u) return 2u << 16;         // >= 22050 Hz -> min delay 2 samples
    int sh = 0;
    u32 d = step;
    while (d < 0x40000000u) { d <<= 1; ++sh; }        // d = step * 2^sh in [2^30, 2^31)
    u32 rem = 0x40000000u, q = 0;
    int bits = 18 + sh;
    for (int i = 0; i < bits; ++i) {
        q <<= 1;
        if (rem >= d) { rem -= d; q |= 1u; }
        rem <<= 1;
    }
    if (q < (2u << 16)) return 2u << 16;
    if (q > (2040u << 16)) return 2040u << 16;
    return q;
}

static int note_of(u32 step) {
    if (step == 0) return 0;
    int octave = 0;
    while (step >= NOTE_ABOVE[11] && octave < 10) { step >>= 1; ++octave; }
    int n = 0;
    while (n < 11 && step >= NOTE_ABOVE[n]) ++n;
    return octave * 12 + n;
}

static inline void svf_coeffs(int oct, int& a1, int& a2, int& g) {
    oct = held(oct, 0, 59 * 512 - 1);
    u32 idx = (u32)oct >> 9;
    int f = oct & 511;
    a1 = SVF_A1[idx] + (((SVF_A1[idx + 1u] - SVF_A1[idx]) * f) >> 9);
    a2 = SVF_A2[idx] + (((SVF_A2[idx + 1u] - SVF_A2[idx]) * f) >> 9);
    g  = SVF_G[idx]  + (((SVF_G[idx + 1u]  - SVF_G[idx])  * f) >> 9);
}

static __attribute__((noinline)) void filter_svf1(Svf* w, int* buf, int o1) {
    if (o1 >= 29500) {
        w->ic2a = buf[HALF - 1];
        w->ic1a = w->ic1b = 0;
        w->ic2b = w->ic2a;
        return;
    }
    int a1, a2, g;
    svf_coeffs(o1, a1, a2, g);
    int ic1a = w->ic1a, ic2a = w->ic2a;
    for (u32 i = 0; i < (u32)HALF; ++i) {
        int v1 = times15(ic1a, a1) + times15(buf[i] - ic2a, a2);
        int v2 = ic2a + (times15(v1, g) << 2);
        ic1a = (v1 << 1) - ic1a;
        ic2a = (v2 << 1) - ic2a;
        buf[i] = v2;
    }
    w->ic1a = ic1a; w->ic2a = ic2a;
    w->ic2b = ic2a; w->ic1b = 0;
}

static __attribute__((noinline)) void filter_svf2(Svf* w, int* buf, int o1, int o2) {
    int a1, a2, ga, b1, b2, gb;
    svf_coeffs(o1, a1, a2, ga);
    svf_coeffs(o2, b1, b2, gb);
    int ic1a = w->ic1a, ic2a = w->ic2a, ic1b = w->ic1b, ic2b = w->ic2b;
    for (u32 i = 0; i < (u32)HALF; ++i) {
        int v1 = times15(ic1a, a1) + times15(buf[i] - ic2a, a2);
        int v2 = ic2a + (times15(v1, ga) << 2);
        ic1a = (v1 << 1) - ic1a;
        ic2a = (v2 << 1) - ic2a;
        int u1 = times15(ic1b, b1) + times15(v2 - ic2b, b2);
        int u2 = ic2b + (times15(u1, gb) << 2);
        ic1b = (u1 << 1) - ic1b;
        ic2b = (u2 << 1) - ic2b;
        buf[i] = u2;
    }
    w->ic1a = ic1a; w->ic2a = ic2a; w->ic1b = ic1b; w->ic2b = ic2b;
}

// Exact 4-point cubic Lagrange coefficients (Q15, clamped to signed int16 max 32767 for Blackfin times15).
static inline void lagrange4_q15(u32 frac_q16, int& c0, int& c1, int& c2, int& c3) {
    int u = (int)(frac_q16 >> 2);          // Q14 in [0, 16383]
    int a = (u * (16384 - u)) >> 14;       // f*(1-f) in Q14
    int b = 32768 - u;                     // 2-f in Q14
    int d = 16384 + u;                     // 1+f in Q14
    c0 = -((((a * b) >> 13) * 10923) >> 16);
    c3 = -((((a * d) >> 13) * 10923) >> 16);
    c2 = (((u * d) >> 14) * b) >> 14;
    c1 = 32768 - c0 - c2 - c3;
    if (c1 > 32767) c1 = 32767;
    if (c2 > 32767) c2 = 32767;
}

// Resample 44.1 kHz stereo M/S attack PCM into Q22 L/R buffers (zero-loop finite attack).
static __attribute__((noinline)) void resample_attack_lr(
    const short* pcm, u32 frames, u32& pos, u32& frac, u32 rate, int* lbuf, int* rbuf
) {
    if (!pcm || pos >= frames) {
        for (u32 k = 0; k < (u32)HALF; ++k) { lbuf[k] = 0; rbuf[k] = 0; }
        return;
    }
    u32 adv = frac + rate * (u32)HALF;
    if (pos + (adv >> 16) < frames) {
        const short* base = pcm + pos * 2u;
        u32 at = frac;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            u32 idx = at >> 16;
            const short* p = base + idx * 2u;
            const short* w = CUBIC + ((at >> 5) & 0x7fcu);
            int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
            int sm = (p[-2] * w0 + p[0] * w1 + p[2] * w2 + p[4] * w3) >> 5; // Q22: CUBIC is Q11 (2048), 30000*2048>>5 = 30000<<6!
            int ss = (p[-1] * w0 + p[1] * w1 + p[3] * w2 + p[5] * w3) >> 5;
            lbuf[k] = sm + ss;
            rbuf[k] = sm - ss;
            at += rate;
        }
        pos += adv >> 16;
        frac = adv & 0xffffu;
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            if (pos < frames) {
                const short* p = pcm + pos * 2u;
                const short* w = CUBIC + ((frac >> 5) & 0x7fcu);
                int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
                int sm = (p[-2] * w0 + p[0] * w1 + p[2] * w2 + p[4] * w3) >> 5;
                int ss = (p[-1] * w0 + p[1] * w1 + p[3] * w2 + p[5] * w3) >> 5;
                lbuf[k] = sm + ss;
                rbuf[k] = sm - ss;
                u32 next = frac + rate;
                pos += next >> 16;
                frac = next & 0xffffu;
            } else {
                lbuf[k] = 0;
                rbuf[k] = 0;
            }
        }
    }
}

// Fast raw delay push during early attack (n < seed_end - 256): dl is overwritten >=18x before seed_end!
static __attribute__((noinline)) void wg_push_only(ChannelWG* ch, u32 wp, const int* in_buf, u32 count) {
    int* dl = ch->dl;
    if (wp + count <= (u32)DL_MAX) {
        int* d = dl + wp;
        for (u32 k = 0; k < count; ++k) d[k] = in_buf[k];
    } else {
        for (u32 k = 0; k < count; ++k) dl[(wp + k) & (u32)DL_MASK] = in_buf[k];
    }
}

// Zero-spill 4-point Lagrange read of `count` samples from ring buffer `dl` (5 live registers!).
static __attribute__((noinline)) void wg_read_lagrange(
    const int* dl, u32 wp, u32 di, int c0, int c1, int c2, int c3, int* out_buf, u32 count
) {
    u32 start = (wp - di - 2u) & (u32)DL_MASK;
    if (start + count + 3u <= (u32)DL_MAX) {
        const int* p = dl + start;
        for (u32 k = 0; k < count; ++k) {
            out_buf[k] = times15(p[3], c0) + times15(p[2], c1) + times15(p[1], c2) + times15(p[0], c3);
            ++p;
        }
    } else {
        for (u32 k = 0; k < count; ++k) {
            u32 base = wp + k - di;
            int s0 = dl[(base + 1u) & (u32)DL_MASK];
            int s1 = dl[(base)      & (u32)DL_MASK];
            int s2 = dl[(base - 1u) & (u32)DL_MASK];
            int s3 = dl[(base - 2u) & (u32)DL_MASK];
            out_buf[k] = times15(s0, c0) + times15(s1, c1) + times15(s2, c2) + times15(s3, c3);
        }
    }
}

// Zero-spill single 1st-order allpass section in-place (ONLY 3 live registers -> LSETUP at ~4 cycles/sample!).
static __attribute__((noinline)) void wg_ap1(int* buf, u32 count, int ap_a, int& x1, int& y1) {
    int lx = x1, ly = y1;
    for (u32 k = 0; k < count; ++k) {
        int r = buf[k];
        int y = times15(r - ly, ap_a) + lx;
        lx = r; ly = y;
        buf[k] = y;
    }
    x1 = lx; y1 = ly;
}

// Zero-spill 1-pole loop damping + 24-bit loss + writeback to ring buffer `dl` (6 live registers!).
static __attribute__((noinline)) void wg_damp_write(
    ChannelWG* ch, u32 wp, int cur_b, int cur_loss_q24, int* buf, u32 count
) {
    int* dl = ch->dl;
    int lp_z = ch->lp_z;
    int loss_hi = cur_loss_q24 >> 9;
    int loss_lo = cur_loss_q24 & 511;
    if (wp + count <= (u32)DL_MAX) {
        int* d = dl + wp;
        for (u32 k = 0; k < count; ++k) {
            int r = buf[k];
            int filt = r + times15(lp_z - r, cur_b);
            lp_z = r;
            int y = filt - times15(filt, loss_hi) - (times15(filt, loss_lo) >> 9);
            d[k] = y;
            buf[k] = y;
        }
    } else {
        for (u32 k = 0; k < count; ++k) {
            int r = buf[k];
            int filt = r + times15(lp_z - r, cur_b);
            lp_z = r;
            int y = filt - times15(filt, loss_hi) - (times15(filt, loss_lo) >> 9);
            dl[(wp + k) & (u32)DL_MASK] = y;
            buf[k] = y;
        }
    }
    ch->lp_z = lp_z;
}

// Prime one stereo channel's allpasses + lp_z during the final 256 samples before seed_end.
static __attribute__((noinline)) void wg_feed_channel(
    ChannelWG* ch, u32 wp, u32 di, int c0, int c1, int c2, int c3, int ap_a, const int* in_buf, u32 count, int* tmp
) {
    if (di >= count + 2u) {
        wg_read_lagrange(ch->dl, wp, di, c0, c1, c2, c3, tmp, count);
        for (u32 a = 0; a < (u32)N_AP; ++a) wg_ap1(tmp, count, ap_a, ch->ap_x[a], ch->ap_y[a]);
        ch->lp_z = tmp[count - 1u];
        wg_push_only(ch, wp, in_buf, count);
    } else {
        int* dl = ch->dl;
        int lp_z = ch->lp_z;
        for (u32 k = 0; k < count; ++k) {
            u32 base = wp + k - di;
            int r = times15(dl[(base + 1u) & (u32)DL_MASK], c0) + times15(dl[base & (u32)DL_MASK], c1)
                  + times15(dl[(base - 1u) & (u32)DL_MASK], c2) + times15(dl[(base - 2u) & (u32)DL_MASK], c3);
            for (u32 a = 0; a < (u32)N_AP; ++a) {
                int y = times15(r - ch->ap_y[a], ap_a) + ch->ap_x[a];
                ch->ap_x[a] = r; ch->ap_y[a] = y; r = y;
            }
            lp_z = r;
            dl[(wp + k) & (u32)DL_MASK] = in_buf[k];
        }
        ch->lp_z = lp_z;
    }
}

// Run one stereo channel's free dispersive waveguide (zero-spill split passes for di >= count+2, exact fused fallback for high treble!).
static __attribute__((noinline)) void wg_step_channel(
    ChannelWG* ch, u32 wp, u32 di, int c0, int c1, int c2, int c3,
    int ap_a, int cur_b, int cur_loss_q24, int* out_buf, u32 count
) {
    if (di >= count + 2u) {
        wg_read_lagrange(ch->dl, wp, di, c0, c1, c2, c3, out_buf, count);
        for (u32 a = 0; a < (u32)N_AP; ++a) wg_ap1(out_buf, count, ap_a, ch->ap_x[a], ch->ap_y[a]);
        wg_damp_write(ch, wp, cur_b, cur_loss_q24, out_buf, count);
    } else {
        // High treble (f > 650 Hz, D < 66): compact fused loop avoids sub-chunk call overhead (zero bloom resonators here!)
        int* dl = ch->dl;
        int lp_z = ch->lp_z;
        int loss_hi = cur_loss_q24 >> 9, loss_lo = cur_loss_q24 & 511;
        int* ax = ch->ap_x; int* ay = ch->ap_y;
        for (u32 k = 0; k < count; ++k) {
            u32 p = wp + k;
            u32 base = p - di;
            int r = times15(dl[(base + 1u) & (u32)DL_MASK], c0) + times15(dl[base & (u32)DL_MASK], c1)
                  + times15(dl[(base - 1u) & (u32)DL_MASK], c2) + times15(dl[(base - 2u) & (u32)DL_MASK], c3);
            for (u32 a = 0; a < (u32)N_AP; ++a) {
                int y = times15(r - ay[a], ap_a) + ax[a];
                ax[a] = r; ay[a] = y; r = y;
            }
            int filt = r + times15(lp_z - r, cur_b);
            lp_z = r;
            int y = filt - times15(filt, loss_hi) - (times15(filt, loss_lo) >> 9);
            dl[p & (u32)DL_MASK] = y;
            out_buf[k] = y;
        }
        ch->lp_z = lp_z;
    }
}

// Zero-spill half-rate (22.05 kHz, 32 steps -> 64 interpolated 44.1 kHz samples) Magic-Circle resonator pass.
// All bloom modes are <= 2.4 kHz (< 1/4 of 11 kHz Nyquist), so 2x linear upsample is exact and 2x faster!
static __attribute__((noinline)) void bloom_osc_chan(int* buf, u32 count, int eps, int g, int r, int& rx, int& ry) {
    int x = rx, y = ry;
    u32 half = count >> 1;
    int* o = buf;
    int s0 = times15(x, g) << 1;
    for (u32 k = 0; k < half; ++k) {
        x += times15(y, eps);
        y -= times15(x, eps);
        int s1 = times15(x, g) << 1;
        o[0] += s0;
        o[1] += (s0 + s1) >> 1;
        s0 = s1;
        o += 2;
    }
    rx = times15(x, r);
    ry = times15(y, r);
}

// Add 5 Bank-Valimaki unison bloom resonators + 1 bass soundboard sub-mode via zero-spill Magic Circle.
static __attribute__((noinline)) void add_bloom(
    Voice* v, int* wgl, int* wgr, u32 count, int bloom_g_q15, int body_sub_g_q15, u32 eps_scale_q12
) {
    u32 M = v->n_bloom;
    if (M == 0u) return;
    for (u32 m = 0; m < M; ++m) {
        int g = (M == 6u && m == 5u) ? body_sub_g_q15 : bloom_g_q15;
        if (g <= 0) continue;
        if (v->released) v->b_cur_r[m] = (u32)((int)v->b_cur_r[m] + (((int)v->b_rd64[m] - (int)v->b_cur_r[m]) >> 2));
        int eps = (eps_scale_q12 == 4096u) ? (int)v->b_eps[m] : held((int)((v->b_eps[m] * eps_scale_q12) >> 12), 1, 28000);
        int r = (int)v->b_cur_r[m];
        bloom_osc_chan(wgl, count, eps, g, r, v->bxL[m], v->byL[m]);
        bloom_osc_chan(wgr, count, eps, g, r, v->bxR[m], v->byR[m]);
    }
}

// Convert L/R Q22 -> M/S (scaled for SVF), apply stereo width, clean low-shelf, decode L/R!
static __attribute__((noinline)) int body_and_lr(Voice* v, int* mid_buf, int* side_buf, int lo_g) {
    int most = 0;
    #define PONDH_MOST(x) { int m = (x) < 0 ? -(x) : (x); if (m > most) most = m; }
    if (lo_g != 0) {
        int lo_m = v->lo_m, lo_s = v->lo_s;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int m = mid_buf[k], s = side_buf[k];
            lo_m += times15(m - lo_m, 1024);
            lo_s += times15(s - lo_s, 1024);
            m += times15(lo_m, lo_g);
            s += times15(lo_s, lo_g);
            int l = m + s, r = m - s;
            mid_buf[k] = l; side_buf[k] = r;
            PONDH_MOST(l) PONDH_MOST(r)
        }
        v->lo_m = lo_m; v->lo_s = lo_s;
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int m = mid_buf[k], s = side_buf[k];
            int l = m + s, r = m - s;
            mid_buf[k] = l; side_buf[k] = r;
            PONDH_MOST(l) PONDH_MOST(r)
        }
    }
    #undef PONDH_MOST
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

static void forget(Voice* v) {
    u32 mark = v->mark;
    u32* words = (u32*)v;
    for (u32 i = 0; i < (u32)sizeof(Voice) / 4u; ++i) words[i] = 0;
    v->mark = mark;
}

static void start_voice(Voice* v, const Bank& bank, u32 step, int velocity, u32 skip_frames) {
    static const u32 INV_SEMI_Q31[3] = { 2275179679u, 2147483648u, 2026955213u };
    u32 bz = base_zones_of(bank);
    u32 z = zone_of(bank, step);
    v->zone = z;
    v->locked_step = step;
    v->strike = velocity >> 16;
    v->layer_idx = (v->strike >= VEL_SPLIT) ? 1u : 0u;
    u32 full_z = z + (v->layer_idx ? bz : 0u);
    const u32* zw = zone_words(bank, full_z);
    const HybridZoneMeta* zm = meta_of(bank, z);

    int z_key = (int)zw[0];
    int note = held(note_of(step), 21, 108);
    int delta = held(note - z_key, -1, 1);
    u32 si = (u32)(delta + 1);
    v->semi_idx = si;

    v->pcm = (const short*)((const u8*)bank.data + zw[2]) + 2;
    v->pcm_frames = zw[3];
    v->level_q12 = (int)zw[6];
    v->atk_pos = skip_frames < zw[3] ? skip_frames : 0u;
    v->atk_frac = 0;
    v->sample_n = 0;

    const SemiParam& sp = zm->semi[si];
    v->D_q16 = sp.D_q16;
    u32 T_nom_q16 = times_high(zw[1], INV_SEMI_Q31[si]);
    v->pd_q16 = (int)T_nom_q16 - (int)sp.D_q16;
    v->ap_a_q15 = zm->ap_a_q15;
    v->loop_b_q15 = zm->loop_b_q15;
    v->damp_b_q15 = zm->damp_b_q15;
    v->loss_fast_q24 = sp.loss_fast_q24;
    v->loss_slow_q24 = sp.loss_slow_q24;
    v->loss_damp_q24 = sp.loss_damp_q24;
    v->cur_loss_q24 = sp.loss_fast_q24;
    v->cur_b_q15 = zm->loop_b_q15;
    v->seed_end = sp.seed_s;
    v->n_atk = sp.n_atk_s;
    v->xfade_pos = 0;
    v->xfade_step = sp.xfade_step_q16;

    // Every note's seed_end >= 7,700 samples (> 3.7x DL_MAX = 2048), so dl is 100% overwritten before seed_end!
    v->wg_wp = 0;
    for (u32 c = 0; c < 2u; ++c) {
        for (u32 a = 0; a < (u32)N_AP; ++a) { v->ch[c].ap_x[a] = 0; v->ch[c].ap_y[a] = 0; }
        v->ch[c].lp_z = 0;
        v->svf[c].ic1a = v->svf[c].ic2a = v->svf[c].ic1b = v->svf[c].ic2b = 0;
    }

    // Load Bank-Valimaki bloom resonators (shifted to exact Q22 waveguide scale: short << 6!)
    u32 M = zm->n_bloom <= (u32)MAX_BLOOM ? zm->n_bloom : (u32)MAX_BLOOM;
    v->n_bloom = M;
    const LayerPhasor& lp = zm->phasor[v->layer_idx];
    for (u32 m = 0; m < M; ++m) {
        v->b_eps[m] = sp.eps_q16[m];
        v->b_r64[m] = sp.r64_q15[m];
        v->b_rd64[m] = sp.rd64_q15[m];
        v->b_cur_r[m] = sp.r64_q15[m];
        v->bxL[m] = (int)lp.reL[m] << 6;
        v->byL[m] = (int)lp.imL[m] << 6;
        v->bxR[m] = (int)lp.reR[m] << 6;
        v->byR[m] = (int)lp.imR[m] << 6;
    }
    v->bloom_env = 0;
    v->released = 0;
    v->rel_atk_env = 32767;
    v->atk_env = 0;
    v->hold = 32767;
    v->rest = 0;
    v->lo_m = v->lo_s = 0;
    v->sounding = 1;
    v->age = 0;
}

static void render(Voice* v, const Bank& bank, const int* values, u32 step, int velocity, bool begins, bool ends, int* out) {
    int body = held(values[BODY], 0, 100), tail = held(values[TAIL], 0, 100), drift = held(values[DRIFT], 0, 100), felt = held(values[FELT], 0, 100);
    if (begins) {
        if (v->sounding) { v->steal_l = v->prev_out_l; v->steal_r = v->prev_out_r; }
        v->note_age = 0;
        v->released = 0;
        if (step != 0u) {
            start_voice(v, bank, step, velocity, 0u);
        } else {
            v->sounding = 1;
            v->locked_step = 0u;
            v->age = 0;
            if (ends) v->released = 1;
            for (u32 k = 0; k < 256u; ++k) out[k] = 0;
            return;
        }
    }
    if (!v->sounding) {
        for (u32 k = 0; k < 256u; ++k) out[k] = 0;
        return;
    }
    if (ends) v->released = 1;
    if (step == 0u) {
        for (u32 k = 0; k < 256u; ++k) out[k] = 0;
        return;
    }
    ++v->note_age;

    // OP-1 Field delivers OP1F_VOICE_BEGINS 1..6 blocks BEFORE RD32(PITCH)/RD32(VELOCITY) settle to the new key,
    // and can also glide pitch across zones via portamento. Re-lock zone/waveguide/bloom whenever pitch settles or glides!
    if (v->locked_step == 0u) {
        u8 was_rel = v->released;
        u32 na = v->note_age;
        start_voice(v, bank, step, velocity, 0u);
        v->released = was_rel;
        v->note_age = na;
    } else {
        u32 diff = step > v->locked_step ? (step - v->locked_step) : (v->locked_step - step);
        if (v->note_age <= 12u) {
            int new_strike = velocity > 0 ? (velocity >> 16) : v->strike;
            u32 new_layer = (new_strike >= VEL_SPLIT) ? 1u : 0u;
            if (diff > (v->locked_step >> 7) || (v->note_age <= 6u && new_layer != v->layer_idx)) {
                v->steal_l = v->prev_out_l;
                v->steal_r = v->prev_out_r;
                u8 was_rel = v->released;
                u32 na = v->note_age;
                start_voice(v, bank, step, velocity > 0 ? velocity : (v->strike << 16), 0u);
                v->released = was_rel;
                v->note_age = na;
            }
        } else if (v->sample_n < v->seed_end && diff > (v->locked_step >> 6)) {
            u32 z_now = zone_of(bank, step);
            int note_now = held(note_of(step), 21, 108);
            int z_key = (int)zone_words(bank, z_now)[0];
            u32 si_now = (u32)(held(note_now - z_key, -1, 1) + 1);
            if (z_now != v->zone) {
                v->steal_l = v->prev_out_l;
                v->steal_r = v->prev_out_r;
                u8 was_rel = v->released;
                u32 na = v->note_age;
                u32 skip = na > 20u ? 192u : 0u;
                start_voice(v, bank, step, velocity > 0 ? velocity : (v->strike << 16), skip);
                v->released = was_rel;
                v->note_age = na;
            } else if (si_now != v->semi_idx) {
                static const u32 INV_SEMI_Q31[3] = { 2275179679u, 2147483648u, 2026955213u };
                const HybridZoneMeta* zm = meta_of(bank, z_now);
                const SemiParam& sp = zm->semi[si_now];
                v->semi_idx = si_now;
                v->locked_step = step;
                v->D_q16 = sp.D_q16;
                u32 T_nom_q16 = times_high(zone_words(bank, z_now)[1], INV_SEMI_Q31[si_now]);
                v->pd_q16 = (int)T_nom_q16 - (int)sp.D_q16;
                v->loss_fast_q24 = sp.loss_fast_q24;
                v->loss_slow_q24 = sp.loss_slow_q24;
                v->loss_damp_q24 = sp.loss_damp_q24;
                v->seed_end = sp.seed_s;
                v->n_atk = sp.n_atk_s;
                v->xfade_step = sp.xfade_step_q16;
                for (u32 m = 0; m < v->n_bloom; ++m) {
                    v->b_eps[m] = sp.eps_q16[m];
                    v->b_r64[m] = sp.r64_q15[m];
                    v->b_rd64[m] = sp.rd64_q15[m];
                    v->b_cur_r[m] = sp.r64_q15[m];
                }
            }
        }
    }
    ++v->age;

    u32 rate_raw = times_high(step, zone_words(bank, v->zone)[1]);
    u32 rate = rate_raw > (u32)FASTEST ? (u32)FASTEST : rate_raw;

    // ---- TAIL: directly scales physical waveguide loss (75 = exact 05f concert T60, 100 = extended, 0 = damped!) ----
    int tail_scale;
    if (tail >= 75)      tail_scale = 256 - (((tail - 75) * 246) >> 6); // 256 -> 160 (0.625x loss)
    else                 tail_scale = 256 + ((75 - tail) * 17);         // 256 -> 1531 (6.0x loss)

    int loss_fast = (v->loss_fast_q24 >> 8) * tail_scale;
    int loss_slow = (v->loss_slow_q24 >> 8) * tail_scale;
    if (loss_fast < 1600) loss_fast = 1600;       // strictly passive <= 0.99990
    if (loss_slow < 1600) loss_slow = 1600;
    if (loss_fast > 12000000) loss_fast = 12000000;
    if (loss_slow > 12000000) loss_slow = 12000000;

    if (v->age == 1u) v->cur_loss_q24 = loss_fast;
    if (v->released) {
        v->cur_loss_q24 += (v->loss_damp_q24 - v->cur_loss_q24) >> 3;
        v->cur_b_q15    += (v->damp_b_q15    - v->cur_b_q15)    >> 3;
    } else if (v->sample_n >= v->seed_end) {
        // Exact 05f 0.75s two-stage prompt -> late transition (512 blocks = 0.743s!)
        v->cur_loss_q24 += (loss_slow - v->cur_loss_q24) >> 9;
        v->cur_b_q15    += (v->loop_b_q15 - v->cur_b_q15) >> 3;
    } else {
        v->cur_loss_q24 += (loss_fast - v->cur_loss_q24) >> 3;
    }

    // ---- Live waveguide delay D_q16 & bloom pitch scaling (bit-exact on normal keys, tracks bend/vibrato/glide!) ----
    static const u32 SEMI_RATE[3] = { 61858u, 65536u, 69433u };
    static const u32 SEMI_EPS_MULT[3] = { 284398056u, 268435456u, 253368690u };
    u32 rate_ref = SEMI_RATE[v->semi_idx];
    u32 rate_diff = rate_raw > rate_ref ? (rate_raw - rate_ref) : (rate_ref - rate_raw);
    u32 D_live = v->D_q16;
    u32 eps_scale_q12 = 4096u;
    if (rate_diff > 16u) {
        int d_calc = (int)period_q16(step) - v->pd_q16;
        if (d_calc < (2 << 16)) d_calc = 2 << 16;
        if (d_calc > (2040 << 16)) d_calc = 2040 << 16;
        D_live = (u32)d_calc;
        u32 sc = times_high(rate_raw, SEMI_EPS_MULT[v->semi_idx]);
        if (sc < 1024u) sc = 1024u;
        if (sc > 12288u) sc = 12288u;
        eps_scale_q12 = sc;
    }

    // ---- 4-point cubic Lagrange weights ONCE per 64-sample block ----
    u32 di = D_live >> 16;
    int c0, c1, c2, c3;
    lagrange4_q15(D_live & 0xffffu, c0, c1, c2, c3);

    int *lbuf = v->lbuf, *rbuf = v->rbuf;
    int* wgl = out;                        // scratch 64 ints for waveguide L (reuses out[0..63])
    int* wgr = out + HALF;                 // scratch 64 ints for waveguide R (reuses out[64..127])

    // ---- DRIFT: Bank-Valimaki unison bloom depth (Q14: 16384 = 1.0x exact 05f at drift=50, 0 = off, 29491 = 1.8x at drift=100) ----
    int t_bloom = drift <= 50 ? ((drift * 328) - (drift >> 1)) : (16384 + (drift - 50) * 262);
    if (v->age == 1u) v->s_bloom = t_bloom;
    else v->s_bloom += (t_bloom - v->s_bloom) >> 2;

    u32 n0 = v->sample_n;
    u32 seed_end = v->seed_end, n_atk = v->n_atk;

    if (n0 + (u32)HALF <= seed_end) {
        // Pure attack phase: resample real Accurate-Salamander V6.3 attack & push into dl (prime allpasses only in last 256 samples!)
        resample_attack_lr(v->pcm, v->pcm_frames, v->atk_pos, v->atk_frac, rate, lbuf, rbuf);
        if (n0 + (u32)HALF + 256u < seed_end) {
            wg_push_only(&v->ch[0], v->wg_wp, lbuf, HALF);
            wg_push_only(&v->ch[1], v->wg_wp, rbuf, HALF);
        } else {
            wg_feed_channel(&v->ch[0], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, lbuf, HALF, wgl);
            wg_feed_channel(&v->ch[1], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, rbuf, HALF, wgr);
        }
        v->wg_wp = (v->wg_wp + (u32)HALF) & (u32)DL_MASK;
    } else if (n0 >= n_atk) {
        // Pure waveguide + Bank-Valimaki bloom sustain phase (no attack resampling!)
        wg_step_channel(&v->ch[0], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, v->cur_b_q15, v->cur_loss_q24, lbuf, HALF);
        wg_step_channel(&v->ch[1], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, v->cur_b_q15, v->cur_loss_q24, rbuf, HALF);
        v->wg_wp = (v->wg_wp + (u32)HALF) & (u32)DL_MASK;
        if (v->bloom_env < 32767) { v->bloom_env += 136; if (v->bloom_env > 32767) v->bloom_env = 32767; }
        int bg = times15(v->bloom_env, held(v->s_bloom, 0, 32767));
        int sg = times15(v->bloom_env, held(8192 + body * 164, 0, 24576));
        add_bloom(v, lbuf, rbuf, HALF, bg, sg, eps_scale_q12);
    } else {
        // Transition block(s): seed_end .. n_atk smooth cosine handoff into waveguide + bloom!
        resample_attack_lr(v->pcm, v->pcm_frames, v->atk_pos, v->atk_frac, rate, lbuf, rbuf);
        u32 pre = n0 < seed_end ? (seed_end - n0) : 0u;
        if (pre > (u32)HALF) pre = HALF;
        u32 post = (u32)HALF - pre;
        if (pre > 0u) {
            wg_feed_channel(&v->ch[0], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, lbuf, pre, wgl);
            wg_feed_channel(&v->ch[1], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, rbuf, pre, wgr);
            v->wg_wp = (v->wg_wp + pre) & (u32)DL_MASK;
        }
        if (post > 0u) {
            wg_step_channel(&v->ch[0], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, v->cur_b_q15, v->cur_loss_q24, wgl, post);
            wg_step_channel(&v->ch[1], v->wg_wp, di, c0, c1, c2, c3, v->ap_a_q15, v->cur_b_q15, v->cur_loss_q24, wgr, post);
            v->wg_wp = (v->wg_wp + post) & (u32)DL_MASK;

            u32 xp = v->xfade_pos, xs = v->xfade_step;
            for (u32 k = 0; k < post; ++k) {
                u32 idx = xp >> 16;
                int w = idx >= 512u ? 32767 : held(16384 - SINE[(idx + 256u) & 1023u], 0, 32767);
                int aw = 32767 - w;
                lbuf[pre + k] = times15(lbuf[pre + k], aw) + times15(wgl[k], w);
                rbuf[pre + k] = times15(rbuf[pre + k], aw) + times15(wgr[k], w);
                xp += xs;
            }
            v->xfade_pos = xp;
        }
    }
    v->sample_n = n0 + (u32)HALF;

    // If key was released during the real attack window, smoothly damp the attack segment too (matches 05f!)
    if (v->released && n0 < n_atk) {
        int re = v->rel_atk_env;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            re -= (re >> 12) + (re > 0 ? 1 : 0);
            lbuf[k] = times15(lbuf[k], re);
            rbuf[k] = times15(rbuf[k], re);
        }
        v->rel_atk_env = re;
    }

    // ---- BODY & FELT: convert Q22 L/R -> M/S at clean engine level, apply Butterworth SVF + stereo width + low-shelf ----
    int note = note_of(step), key = held(note, 21, 108);
    int soft_hand = (32767 - v->strike) >> 3;
    int key_track = (key - 60) * 110;
    int base_oct1, base_oct2;
    if (felt <= 50) {
        base_oct1 = 29900 - felt * 214;
        base_oct2 = 35000;
    } else if (felt <= 80) {
        int u = felt - 50;
        base_oct1 = 19200 - u * 95;
        base_oct2 = 34000 - u * 450;
    } else {
        int u = felt - 80;
        base_oct1 = 16350 - u * 415;
        base_oct2 = 20500 - u * 360;
    }
    int vel_shift = (soft_hand * (16 + (felt >> 1))) >> 6;
    if (v->layer_idx == 1u && v->strike < 26000) vel_shift += ((26000 - v->strike) * 3) >> 4;
    int oct1_t = base_oct1 - vel_shift + key_track;
    int oct2_t = base_oct2 < 33500 ? (base_oct2 - (vel_shift >> 1) + key_track) : 35000;
    if (v->age == 1u) { v->oct1 = oct1_t; v->oct2 = oct2_t; }
    else { v->oct1 += (oct1_t - v->oct1) >> 2; v->oct2 += (oct2_t - v->oct2) >> 2; }

    int t_width = body == 0 ? 0 : (body <= 50 ? body * 328 : held(16400 + (body - 50) * 180, 0, 26000));
    int t_lo    = body <= 50 ? -3600 + body * 72 : (body - 50) * 130;
    int t_trim  = body <= 50 ? 32768 : 32768 - (body - 50) * 56;
    if (v->age == 1u) { v->s_width = t_width; v->s_lo = t_lo; v->s_trim = t_trim; }
    else {
        v->s_width += (t_width - v->s_width) >> 2;
        v->s_lo    += (t_lo    - v->s_lo)    >> 2;
        v->s_trim  += (t_trim  - v->s_trim)  >> 2;
    }

    int atk_rate;
    if (felt <= 30)      atk_rate = 32767;
    else if (felt <= 80) atk_rate = 32767 - (felt - 30) * 535;
    else                 atk_rate = 6017 - (felt - 80) * 140;
    int aenv = v->atk_env, to = held(aenv + atk_rate, 0, 32767), up = (to - aenv) >> 6;
    v->atk_env = to;

    // Scale from Q22 waveguide amplitude (peak ~1.92M) to exact pond output headroom via level_q12 & trim!
    int tilt_q10 = held(1024 - (((60 - key) * felt * 12) >> 11), 800, 1320);
    int felt_gain = (tilt_q10 * (1024 + (felt > 60 ? (felt - 60) * 12 : 0))) >> 10;
    int whole = (felt_gain * (v->s_trim >> 5)) >> 10;
    int g_mid = held((((v->level_q12 * 25) >> 4) * whole) >> 10, 0, 32767);
    int g_side = held(times15(g_mid, v->s_width) << 1, 0, 32767);

    // In-place L/R -> M/S (lbuf = Mid, rbuf = Side)
    if (aenv == 32767 && up == 0) {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int l = lbuf[k], r = rbuf[k];
            int m = (l + r) >> 1;
            int s = (l - r) >> 1;
            lbuf[k] = times15(m, g_mid);
            rbuf[k] = g_side ? times15(s, g_side) : 0;
        }
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            aenv += up;
            int l = lbuf[k], r = rbuf[k];
            int m = times15((l + r) >> 1, g_mid);
            int s = g_side ? times15((l - r) >> 1, g_side) : 0;
            lbuf[k] = times15(m, aenv);
            rbuf[k] = times15(s, aenv);
        }
    }

    if (v->oct2 < 29000) {
        filter_svf2(&v->svf[0], lbuf, v->oct1, v->oct2);
        if (g_side) filter_svf2(&v->svf[1], rbuf, v->oct1, v->oct2);
    } else {
        filter_svf1(&v->svf[0], lbuf, v->oct1);
        if (g_side) filter_svf1(&v->svf[1], rbuf, v->oct1);
    }

    int most = body_and_lr(v, lbuf, rbuf, v->s_lo);

    if (v->steal_l | v->steal_r) {
        int sl = v->steal_l, sr = v->steal_r;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int l = lbuf[k] + sl, r = rbuf[k] + sr;
            lbuf[k] = l; rbuf[k] = r;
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
        output_fast(lbuf, rbuf, out, &v->prev_out_l, &v->prev_out_r);
    else
        output_limited(lbuf, rbuf, out, &v->prev_out_l, &v->prev_out_r, hold, turn, want);
}

}  // namespace pond
