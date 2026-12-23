// pond: Accurate-Salamander V6.3 2-velocity-layer (v09 mp + v13 f) native 44.1 kHz stereo M/S studio piano.
// Zero 22 kHz comb FDN, zero cross-zone pitch-shift drift, zero velocity-layer phase cancellation,
// zero tanh clipping, native 44.1 kHz 4-point Catmull-Rom resampling & TPT/ZDF Butterworth felt SVF,
// physical wool-damper release, click-free voice stealing & live knob smoothing.
#pragma once
#include "pond_tables.h"

namespace pond {

typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef signed char s8;

enum { BODY = 0, TAIL, DRIFT, FELT, VALUES };
enum { HALF = 64, QUARTER = 32, HEAD_WORDS = 8, ZONE_WORDS = 8 };
enum { FADED = 1 << 20, LOUDEST = 420000, REST = 24, FASTEST = 0x20000 };
enum { AS_RECORDED = 65536, UP_A_HALF = 71467, DOWN_A_HALF = 60100, UP_FAR = 82570, DOWN_FAR = 52016 };
enum { VEL_SPLIT = 19968 };                // MIDI vel ~78: <78 selects v09 (mp), >=78 selects v13 (f)
static const u32 BANK_MARK = 0x37444e50u;  // "PND7"

struct Bank { const u32* data; };

struct Layer {
    const short* pcm;                      // points to frame 0 (frame -1 = leading zero guard; frames..frames+3 = wrapped guards)
    u32 frames, loop_start, loop_len;
    int loop_ratio, level;
    int loop_gain;                         // Q15 (32768 = 1.0, decays by loop_ratio each loop pass)
    int cur_env;                           // Q14 smoothed block gain
};

struct String {
    Layer layer;
    u32 zone;
    u32 pos;                               // whole frame index
    u32 frac;                              // 0..65535 fractional frame position
    u8 idle;
};

struct Svf {
    int ic1a, ic2a, ic1b, ic2b;
};

struct Voice {
    u32 mark, sounding, zone, layer_idx, age, swap;
    int strike;
    int oct1, oct2, pres, level, wow;
    int drift_env;
    u32 damp_acc;
    u8 released;
    int rel_damp;                          // wool-damper release filter drop (octaves * 512)
    int s_width, s_pan, s_lo, s_trim;
    String strings[2];
    Svf svf[2];
    int lo_m, lo_s;
    int prev_out_l, prev_out_r;
    int steal_l, steal_r;
    int hold, rest;
    int mid_buf[HALF], side_buf[HALF];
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

static inline int halved(u32 octaves) {
    u32 whole = octaves >> 12, at = (octaves >> 6) & 63u, part = octaves & 63u;
    if (whole > 15u) return 0;
    int a = HALVES[at], b = HALVES[at + 1u];
    return (a - (((a - b) * (int)part) >> 6)) >> whole;
}

static inline bool bank_good(const u32* bank, u32 bytes) {
    return bank[0] == BANK_MARK && bank[1] == 7u && bank[2] >= 1u && bank[2] <= 64u && bank[3] == bytes;
}

static inline u32 base_zones_of(const Bank& bank) {
    u32 layers = bank.data[5];
    u32 total = bank.data[2];
    return (layers >= 2u && (total & 1u) == 0u) ? (total >> 1) : total;
}

// Tail 0..100: pure additive exponential acoustic piano damper
// (0 = tight dry damped, 50 = natural studio decay, 100 = 0 damper = untouched real Accurate-Salamander sustain).
static inline int damp_rate_of(int tail) {
    tail = held(tail, 0, 100);
    if (tail <= 50) {
        int u = 50 - tail;
        return 68 + ((u * (20 + u) * 305) >> 12);
    }
    int u = 100 - tail;
    return (u * (20 + u) * 147) >> 12;
}

static inline void svf_coeffs(int oct, int& a1, int& a2, int& g) {
    oct = held(oct, 0, 59 * 512 - 1);
    u32 idx = (u32)oct >> 9;
    int f = oct & 511;
    a1 = SVF_A1[idx] + (((SVF_A1[idx + 1u] - SVF_A1[idx]) * f) >> 9);
    a2 = SVF_A2[idx] + (((SVF_A2[idx + 1u] - SVF_A2[idx]) * f) >> 9);
    g  = SVF_G[idx]  + (((SVF_G[idx + 1u]  - SVF_G[idx])  * f) >> 9);
}

// 3-MAC TPT/ZDF 2-pole Butterworth SVF at native 44.1 kHz (flat passband, clean -12 dB/oct, zero post-filter aliasing).
static __attribute__((noinline)) void filter_svf1(Svf* w, int* buf, int o1, int pres) {
    if (o1 >= 29500) {
        if (pres > 0) {
            int a = w->ic2b;
            for (u32 i = 0; i < (u32)HALF; ++i) {
                int x = buf[i];
                int d = x - a;
                a += (d >> 2) + (d >> 4);
                buf[i] = x + (times15(x - a, pres) << 1);
            }
            w->ic2b = a;
        }
        w->ic2a = buf[HALF - 1];
        w->ic1a = w->ic1b = 0;
        if (pres <= 0) w->ic2b = w->ic2a;
        return;
    }
    int a1, a2, g;
    svf_coeffs(o1, a1, a2, g);
    int ic1a = w->ic1a, ic2a = w->ic2a;
    if (pres > 0) {
        int a = w->ic2b;
        for (u32 i = 0; i < (u32)HALF; ++i) {
            int x = buf[i];
            int d = x - a;
            a += (d >> 2) + (d >> 4);
            int s = x + (times15(x - a, pres) << 1);
            int v1 = times15(ic1a, a1) + times15(s - ic2a, a2);
            int v2 = ic2a + (times15(v1, g) << 2);
            ic1a = (v1 << 1) - ic1a;
            ic2a = (v2 << 1) - ic2a;
            buf[i] = v2;
        }
        w->ic2b = a;
    } else {
        for (u32 i = 0; i < (u32)HALF; ++i) {
            int v1 = times15(ic1a, a1) + times15(buf[i] - ic2a, a2);
            int v2 = ic2a + (times15(v1, g) << 2);
            ic1a = (v1 << 1) - ic1a;
            ic2a = (v2 << 1) - ic2a;
            buf[i] = v2;
        }
    }
    w->ic1a = ic1a; w->ic2a = ic2a;
    if (pres <= 0) { w->ic2b = ic2a; w->ic1b = 0; }
}

// Fused 2-stage 4th-order TPT/ZDF Butterworth SVF at native 44.1 kHz.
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

// Direct 4-point Catmull-Rom cubic resampling of interleaved 44.1 kHz int16 M/S PCM (stereo fast path).
static __attribute__((noinline)) void resample_ms_fast(const short* pcm, u32 pos, u32 frac, u32 own, int env, int env_step, int* mid_buf, int* side_buf) {
    const short* base = pcm + pos * 2u;
    u32 at = frac;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        u32 idx = at >> 16;
        const short* p = base + idx * 2u;
        const short* w = CUBIC + ((at >> 5) & 0x7fcu);
        int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
        int sm = (p[-2] * w0 + p[0] * w1 + p[2] * w2 + p[4] * w3) >> 8;
        int ss = (p[-1] * w0 + p[1] * w1 + p[3] * w2 + p[5] * w3) >> 8;
        env += env_step;
        int g = env >> 6;
        mid_buf[k] = times15(sm, g);
        side_buf[k] = times15(ss, g);
        at += own;
    }
}

// Direct 4-point Catmull-Rom cubic resampling of Mid channel only (mono or drift string fast path).
static __attribute__((noinline)) void resample_m_fast(const short* pcm, u32 pos, u32 frac, u32 own, int env, int env_step, int* out_buf) {
    const short* base = pcm + pos * 2u;
    u32 at = frac;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        u32 idx = at >> 16;
        const short* p = base + idx * 2u;
        const short* w = CUBIC + ((at >> 5) & 0x7fcu);
        int sm = (p[-2] * w[0] + p[0] * w[1] + p[2] * w[2] + p[4] * w[3]) >> 8;
        env += env_step;
        out_buf[k] = times15(sm, env >> 6);
        at += own;
    }
}

// Rare loop-wrap block resampler (~1 block every 0.8-1.4 s): seamless wrap with loop_ratio decay.
static __attribute__((noinline)) void resample_wrap(String* g, u32 own, int damp_q15, bool do_side, int* mid_buf, int* side_buf) {
    Layer* l = &g->layer;
    const short* pcm = l->pcm;
    u32 pos = g->pos, frac = g->frac, frames = l->frames, loop_len = l->loop_len;
    int target = (((l->level * l->loop_gain) >> 15) * damp_q15) >> 14;
    int env = l->cur_env << 6;
    int env_step = target - l->cur_env;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        if (!pcm) {
            mid_buf[k] = 0;
            if (do_side) side_buf[k] = 0;
            continue;
        }
        const short* p = pcm + pos * 2u;
        const short* w = CUBIC + ((frac >> 5) & 0x7fcu);
        int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
        int sm = (p[-2] * w0 + p[0] * w1 + p[2] * w2 + p[4] * w3) >> 8;
        env += env_step;
        int eg = env >> 6;
        mid_buf[k] = times15(sm, eg);
        if (do_side) {
            int ss = (p[-1] * w0 + p[1] * w1 + p[3] * w2 + p[5] * w3) >> 8;
            side_buf[k] = times15(ss, eg);
        }
        u32 next = frac + own;
        pos += next >> 16;
        frac = next & 0xffffu;
        if (pos >= frames) {
            pos -= loop_len;
            l->loop_gain = (l->loop_gain * l->loop_ratio + 16384) >> 15;
            if (l->loop_gain < 4) {
                pcm = 0;
                l->pcm = 0;
                env = 0;
                env_step = 0;
                target = 0;
            } else {
                target = (((l->level * l->loop_gain) >> 15) * damp_q15) >> 14;
                env = target << 6;
                env_step = 0;
            }
        }
    }
    g->pos = pos;
    g->frac = frac;
    l->cur_env = target;
}

static void render_string(String* g, u32 own, int damp_q15, bool do_side, int* mid_buf, int* side_buf) {
    Layer* l = &g->layer;
    if (!l->pcm) {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            mid_buf[k] = 0;
            if (do_side) side_buf[k] = 0;
        }
        return;
    }
    u32 adv = g->frac + own * (u32)HALF;
    u32 end_pos = g->pos + (adv >> 16);
    if (end_pos < l->frames) {
        int target = (((l->level * l->loop_gain) >> 15) * damp_q15) >> 14;
        int env = l->cur_env << 6;
        int env_step = target - l->cur_env;
        if (do_side)
            resample_ms_fast(l->pcm, g->pos, g->frac, own, env, env_step, mid_buf, side_buf);
        else
            resample_m_fast(l->pcm, g->pos, g->frac, own, env, env_step, mid_buf);
        g->pos = end_pos;
        g->frac = adv & 0xffffu;
        l->cur_env = target;
    } else {
        resample_wrap(g, own, damp_q15, do_side, mid_buf, side_buf);
    }
}

// Mix M/S + optional same-zone subtle unison drift using fast times15 (16x32 MAC).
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

// Pure 44.1 kHz clean warm low-shelf + M/S -> L/R decode (ZERO 22 kHz aliasing, ZERO metallic comb FDN!).
static __attribute__((noinline)) int body_and_lr(Voice* v, int* mid_buf, int* side_buf, int lo_g) {
    int most = 0;
    #define POND_MOST(x) { int m = (x) < 0 ? -(x) : (x); if (m > most) most = m; }
    if (lo_g != 0) {
        int lo_m = v->lo_m, lo_s = v->lo_s;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int m = mid_buf[k], s = side_buf[k];
            lo_m += times15(m - lo_m, 1024);   // ~220 Hz smooth 1-pole at native 44.1 kHz
            lo_s += times15(s - lo_s, 1024);
            m += times15(lo_m, lo_g);
            s += times15(lo_s, lo_g);
            int l = m + s, r = m - s;
            mid_buf[k] = l; side_buf[k] = r;
            POND_MOST(l) POND_MOST(r)
        }
        v->lo_m = lo_m; v->lo_s = lo_s;
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            int m = mid_buf[k], s = side_buf[k];
            int l = m + s, r = m - s;
            mid_buf[k] = l; side_buf[k] = r;
            POND_MOST(l) POND_MOST(r)
        }
    }
    #undef POND_MOST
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

static const u32* zone_words(const Bank& bank, u32 z) { return bank.data + HEAD_WORDS + z * (u32)ZONE_WORDS; }

static u32 zone_of(const Bank& bank, u32 step) {
    u32 z = 0, last = base_zones_of(bank) - 1u;
    while (z < last) {
        u32 middle = (z + last) >> 1;
        if (times_high(step, zone_words(bank, middle)[1]) > (u32)UP_A_HALF) z = middle + 1u;
        else last = middle;
    }
    return z;
}

static int note_of(u32 step) {
    if (step == 0) return 0;
    int octave = 0;
    while (step >= NOTE_ABOVE[11] && octave < 10) { step >>= 1; ++octave; }
    int n = 0;
    while (n < 11 && step >= NOTE_ABOVE[n]) ++n;
    return octave * 12 + n;
}

static void begin_layer(Layer* l, const Bank& bank, const u32* words, int damp_q15) {
    l->pcm = (const short*)((const u8*)bank.data + words[2]) + 2; // skip 1 leading zero guard frame
    l->frames = words[3];
    l->loop_start = words[4];
    l->loop_len = words[3] - words[4];
    l->loop_ratio = (int)words[5];
    l->level = (int)words[6];
    l->loop_gain = 32768;
    l->cur_env = (((l->level * l->loop_gain) >> 15) * damp_q15) >> 14;
}

// Both strings share the SAME accurate zone & selected velocity layer (zero cross-zone timbral mismatch!).
static void start_strings(Voice* v, const Bank& bank, int damp_q15, bool keep, u32 from) {
    u32 bz = base_zones_of(bank);
    u32 z = v->zone + (v->layer_idx ? bz : 0u);
    if (z >= bank.data[2]) z = v->zone;
    for (u32 s = from; s < 2u; ++s) {
        String* g = &v->strings[s];
        g->zone = z;
        u32 was_pos = g->pos;
        int was_lg = g->layer.loop_gain;
        begin_layer(&g->layer, bank, zone_words(bank, z), damp_q15);
        g->pos = g->frac = 0;
        g->idle = 0;
        if (keep && was_pos > 0u) {
            u32 target = was_pos;
            while (target >= g->layer.frames) target -= g->layer.loop_len;
            g->layer.loop_gain = was_lg;
            g->pos = target;
            g->layer.cur_env = (((g->layer.level * g->layer.loop_gain) >> 15) * damp_q15) >> 14;
        }
    }
    if (!keep && from == 0u) {
        for (u32 i = 0; i < 2u; ++i) v->svf[i].ic1a = v->svf[i].ic2a = v->svf[i].ic1b = v->svf[i].ic2b = 0;
    }
}

static void render(Voice* v, const Bank& bank, const int* values, u32 step, int velocity, bool begins, bool ends, int* out) {
    int body = held(values[BODY], 0, 100), tail = held(values[TAIL], 0, 100), drift = held(values[DRIFT], 0, 100), felt = held(values[FELT], 0, 100);
    int damp_rate = damp_rate_of(tail);
    int stretch = (int)(v->damp_acc >> 4);
    int damp_q15 = halved((u32)stretch);
    if (begins) {
        if (v->sounding) { v->steal_l = v->prev_out_l; v->steal_r = v->prev_out_r; }
        v->zone = zone_of(bank, step);
        v->strike = velocity >> 16;
        // Clean single-layer velocity selection: v09 (mp) for soft/medium, v13 (f) for strong strikes (zero phase cancellation!)
        v->layer_idx = (bank.data[5] >= 2u && v->strike >= VEL_SPLIT) ? 1u : 0u;
        v->sounding = 1;
        v->age = v->swap = 0;
        v->level = 0;
        v->drift_env = drift ? 32767 : 0;
        v->hold = 32767;
        v->rest = 0;
        v->released = 0;
        v->rel_damp = 0;
        v->lo_m = v->lo_s = 0;
        v->damp_acc = 0;
        stretch = 0;
        damp_q15 = 32768;
        start_strings(v, bank, damp_q15, false, 0);
        v->wow = (int)(v->mark * 170u);
    }
    if (!v->sounding) {
        for (u32 k = 0; k < 256u; ++k) out[k] = 0;
        return;
    }
    if (ends) v->released = 1;

    u32 rate = times_high(step, zone_words(bank, v->zone)[1]);
    bool young = v->age < 40u;
    if (v->swap || rate > (u32)(young ? UP_A_HALF : UP_FAR) || rate < (u32)(young ? DOWN_A_HALF : DOWN_FAR)) {
        u32 z = zone_of(bank, step);
        if (z == v->zone) v->swap = 0;
        else if (v->age < 4u || v->swap) {
            v->zone = z;
            start_strings(v, bank, damp_q15, v->age >= 4u, 0);
            rate = times_high(step, zone_words(bank, v->zone)[1]);
            v->swap = 0;
        } else v->swap = 1;
    }
    if (rate > (u32)FASTEST) rate = FASTEST;
    ++v->age;
    // Physical wool-damper release: gently accelerates damping & rolls off highs when key is lifted
    if (v->released) {
        if (v->rel_damp < 4600) v->rel_damp += 110;
        if (v->damp_acc < ((u32)FADED << 4)) v->damp_acc += (u32)(damp_rate + 140);
    } else if (v->age > 1u && damp_rate > 0 && v->damp_acc < ((u32)FADED << 4)) {
        v->damp_acc += (u32)damp_rate;
    }
    stretch = (int)(v->damp_acc >> 4);
    damp_q15 = halved((u32)stretch);

    int note = note_of(step), key = held(note, 21, 108);

    // ---- FELT: native 44.1 kHz TPT/ZDF 2-pole (0..50) -> 4-pole (50..100) Butterworth, post-resample ----
    // Seamless velocity-layer timbre bridging: v09 covers soft..medium, v13 starts gently cushioned at VEL_SPLIT -> wide open at 127.
    int soft_hand = (32767 - v->strike) >> 3;
    int key_track = (key - 60) * 110;
    int td_scale = held(100 - felt, 0, 100);
    int tail_damp = (((stretch * 360) >> 8) * td_scale) >> 7;
    int base_oct1, base_oct2;
    if (felt <= 50) {
        base_oct1 = 29900 - felt * 214;                         // 29900 (wide-open 02b concert) -> 19200 (~3.1 kHz)
        base_oct2 = 35000;
    } else if (felt <= 80) {
        int u = felt - 50;
        base_oct1 = 19200 - u * 95;                             // 19200 -> 16350
        base_oct2 = 34000 - u * 450;                            // 34000 -> 20500
    } else {
        int u = felt - 80;
        base_oct1 = 16350 - u * 415;                            // 16350 -> 8050
        base_oct2 = 20500 - u * 360;                            // 20500 -> 13300
    }
    int vel_shift = (soft_hand * (18 + (felt >> 1))) >> 6;
    if (v->layer_idx == 1u && v->strike < 26000) vel_shift += ((26000 - v->strike) * 3) >> 4;
    int raw_o1 = base_oct1 - vel_shift + key_track - v->rel_damp;
    int floor_o1 = 8500 + key_track;
    int oct1_t = raw_o1 - tail_damp;
    if (tail_damp > 0 && oct1_t < floor_o1) oct1_t = raw_o1 < floor_o1 ? raw_o1 : floor_o1;
    int oct2_t = base_oct2 < 33500 ? (base_oct2 - (vel_shift >> 1) + key_track - (v->rel_damp >> 1)) : 35000;
    int pres_t = 0;                                             // Accurate-Salamander V6.3 needs zero artificial presence hype!
    if (v->age == 1u) { v->oct1 = oct1_t; v->oct2 = oct2_t; v->pres = pres_t; }
    else { v->oct1 += (oct1_t - v->oct1) >> 2; v->oct2 += (oct2_t - v->oct2) >> 2; v->pres += (pres_t - v->pres) >> 2; }

    // ---- BODY: pure clean stereo width (0=mono, 50=natural AKG C414 stereo, 100=wide) + warm 44.1 kHz low-shelf ----
    int t_width  = body == 0 ? 0 : (body <= 50 ? body * 328 : held(16400 + (body - 50) * 180, 0, 26000));
    int t_pan    = body <= 50 ? 0 : (body - 50) * 24;
    int t_lo     = body <= 50 ? -3600 + body * 72 : (body - 50) * 130;   // flat 0 at body=50, warm +3 dB at body=100
    int t_trim   = body <= 50 ? 32768 : 32768 - (body - 50) * 56;
    if (v->age == 1u) {
        v->s_width = t_width; v->s_pan = t_pan; v->s_lo = t_lo; v->s_trim = t_trim;
    } else {
        v->s_width  += (t_width  - v->s_width)  >> 2;
        v->s_pan    += (t_pan    - v->s_pan)    >> 2;
        v->s_lo     += (t_lo     - v->s_lo)     >> 2;
        v->s_trim   += (t_trim   - v->s_trim)   >> 2;
    }
    bool need_side = (v->s_width | t_width | v->s_pan) != 0;

    v->wow = (v->wow + 1) & 1023;
    int off = drift ? 180 + ((drift * 220) >> 6) : 0, sway = drift > 70 ? (SINE[v->wow] * (drift - 70)) >> 11 : 0;
    int own_off = ((int)(((u32)(note * 73 + 19) * 37u >> 2) & 63u) - 32) * drift * 4 >> 6;
    int *mid_buf = v->mid_buf, *side_buf = v->side_buf;

    // String 0 (main stereo M/S, cubic interpolated directly from 44.1 kHz int16 PCM)
    {
        String* g = &v->strings[0];
        int bend = own_off - ((off * 11) >> 5) - (sway >> 1);
        u32 own = (u32)((int)rate + (((int)(rate >> 1) * bend) >> 14));
        render_string(g, own, damp_q15, need_side, mid_buf, side_buf);
    }
    // String 1 (optional same-zone unison drift string, cubic interpolated into scratch `out[0..63]`)
    if (drift) {
        String* g = &v->strings[1];
        if (g->idle) {
            g->idle = 0;
            v->drift_env = 0;
            if (v->age > 1u) {
                g->pos = v->strings[0].pos;
                g->layer.loop_gain = v->strings[0].layer.loop_gain;
                start_strings(v, bank, damp_q15, true, 1u);
            }
        }
        int bend = own_off + ((off * 21) >> 5) + sway;
        u32 own = (u32)((int)rate + (((int)(rate >> 1) * bend) >> 14));
        render_string(g, own, damp_q15, false, out, 0);
    } else {
        v->strings[1].idle = 1;
        v->drift_env = 0;
    }

    int atk_rate;
    if (felt <= 30)      atk_rate = 32767;
    else if (felt <= 80) atk_rate = 32767 - (felt - 30) * 535;
    else                 atk_rate = 6017 - (felt - 80) * 140;
    int level = v->level, to = v->swap ? 0 : held(level + atk_rate, 0, 32767), up = (to - level) >> 6;
    v->level = to;
    bool ramping = (level != 32767 || up != 0);

    int tilt_q10 = held(1024 - (((60 - key) * felt * 12) >> 11), 800, 1320);
    int felt_gain = (tilt_q10 * (1024 + (felt > 60 ? (felt - 60) * 12 : 0))) >> 10;
    int whole = (felt_gain * (v->s_trim >> 5)) >> 10;
    int first = (((2400 - ((drift * 70) >> 4)) * whole) >> 10) * 43 >> 3;
    int g_mid = held(first, 0, 32767);
    int g_side = need_side ? held((times15(first, v->s_width) * 2), 0, 32767) : 0;   // exact 1.0x natural stereo at body=50!
    int kp = (held((key - 62) * 9, -400, 400) * v->s_pan) >> 10;
    int g_pan  = (first * kp) >> 11;
    int d_env = v->drift_env;
    int g_drift = drift ? (times15((drift * 14 * whole) >> 10, d_env) * 43) >> 3 : 0;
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

    // Post-resample 44.1 kHz felt Butterworth SVF (transparent bypass when felt <= 15 on loud notes!)
    if (v->oct2 < 29000) {
        filter_svf2(&v->svf[0], mid_buf, v->oct1, v->oct2);
        if (need_side) filter_svf2(&v->svf[1], side_buf, v->oct1, v->oct2);
    } else {
        filter_svf1(&v->svf[0], mid_buf, v->oct1, v->pres);
        if (need_side) filter_svf1(&v->svf[1], side_buf, v->oct1, 0);
    }

    int most = body_and_lr(v, mid_buf, side_buf, v->s_lo);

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
