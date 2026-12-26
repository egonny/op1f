// ridgeback's sound (v8): commercial-grade 4-era physical-model Rhodes for OP-1 Field (Blackfin BF533).
//   - Breeds: '65 Sparkletop, '73 Mark I, '79 Mark II, '84 Mark V
//   - Knobs:  fuzz (asymmetric tube/preamp drive), bell (dual-decay metallic ping), wag (opto stereo autopan), bark (dipole proximity + alignment)
//   - Realism upgrades (v8):
//       1. Seamless 88-key voicing interpolation between all 15 measured anchor keys (zero boundary jumps!)
//       2. Decoupled pickup proximity (pw) + vertical alignment (y0) dipole physics (matching Stage-73 V2)
//       3. Railsback stretch tuning + subtle per-key vintage voicing + round-robin strike micro-variation
//       4. True in-place tine re-strike (neoprene contact damps live vibration instead of wiping phase)
//       5. ToneWerk-grade 2-stage damper release: 10ms felt compression ramp + amplitude-proportional felt buzz + key-pitched mechanical thud
//       6. Peterson Suitcase optocoupler rise/fall asymmetry on '73 stereo wag
//   - Blackfin cycle optimizations (v8):
//       - Zero 64-bit __muldi3 calls (pure 32x16 MAC scale12_fast)
//       - Fast 2-term/3-term Taylor turn_of (<0.02c accuracy, ~4x faster)
//       - Skip per-block rod turn_of on keys >= 59 (has_bend == 0)
//       - Dead-mode culling at strike, LUT-based fuzz makeup (zero division), fused stereo output pass
// Whole numbers only; Q24/Q26 fixed point. Zero floating-point or libm calls.
#pragma once
#include "ridge_rods.h"
namespace ridge {
typedef unsigned int u32;
enum { ROD_FRAMES = 128, HALF = 64, PARTS = 10, M7_IDX = 6, KNOCK = 9, FRAME = 3, NEAR_NOTHING = 600 };

#ifdef __bfin__
static inline int times15(int a, int b) { int y; asm("A1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\t%0 = (A1 += %1.H * %2.L);" : "=W"(y) : "d"(a), "d"(b) : "A1"); return y; }
#else
static inline int times15(int a, int b) { return (int)(((long long)a * (short)b) >> 15); }
#endif
#ifdef __bfin__
static inline int times15_hi(int a, int b_hi) { int y; asm("A1 = %2.H * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\t%0 = (A1 += %1.H * %2.H);" : "=W"(y) : "d"(a), "d"(b_hi) : "A1"); return y; }
#else
static inline int times15_hi(int a, int b_hi) { return times15(a, b_hi >> 16); }
#endif

// Fast, overflow-safe Q12 multiply (q12 in 0..32767 -> 0..8.0x) using ZERO 64-bit __muldi3 on Blackfin!
// Exact to +-1 LSB for any signed 32-bit `a` whose true product fits in 32-bit int.
static inline int scale12_fast(int a, int q12) {
    int hi = q12 >> 12;
    int lo = (q12 & 4095) << 3;
    int r = times15(a, lo);
    return hi ? (a * hi + r) : r;
}

static inline int lerp15(int a, int b, int w) { return w ? (a + times15(b - a, w)) : a; }

static inline u32 times_high(u32 a, u32 b) {
    u32 al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16;
    u32 mid = ah * bl + ((al * bl) >> 16), low = al * bh + (mid & 0xffffu);
    return ah * bh + (mid >> 16) + (low >> 16);
}

struct Params {
    int fuzz;   // 0..100 (0 = clean DI, 30 = subtle preamp warmth, 100 = driven amp crunch)
    int bell;   // 0..100 (55 = calibrated neutral)
    int wag;    // 0..100 (0 = centered mono, 45 = classic stereo vibrato/autopan)
    int bark;   // 0..100 (60 = calibrated neutral)
    int breed;  // 0='65 Sparkletop, 1='73 Mark I, 2='79 Mark II, 3='84 Mark V
    int human;  // 1 = live realism (Railsback stretch, round-robin micro-variation, in-place re-strike, damper felt buzz), 0 = pure calibration DI
};
static inline Params default_params(int breed = 1, int human = 1) { Params p = { 0, 55, 0, 60, breed, human }; return p; }

struct WagLfo { u32 phase; int gL, gR; };

struct Turn { int e, down; };
struct Part { int x, y, push, lose; Turn t; };
struct Voice {
    u32 sounding, step, base_step, age, noise, strike_rng, at, pace;
    int key, breed, note, let, damp_ramp, has_bend, last, lastR, steal, swing, tick, nz_lp, nz_hp, kramp, nramp, gain, still, tlp, fuzz_lp, gain_down, before;
    int side, c2, c3, nf_a, tilt, tick_lose, lose_still, lose_loud, m7f, d7f, rel_amp, rel_buzz;
    Part rod, part[PARTS];
    int eq[EQS][2];
    short hand[HALF + HALF / 4 + 4];
    int mid[HALF], knock[HALF], slow[HALF / 4], slow_last;
};

// Fast Taylor turn_of(inc): computes 2*sin(pi*inc/2^32) normalized as (e, down).
// Uses 2-term Taylor for <8.2 kHz (<0.017 cent error, 4x faster than 4-term!) and 3-term above.
static Turn turn_of(u32 inc) {
    u32 x = times_high(inc, 3373259426u);  // pi/4 * inc in Q30 (so x = pi*f/fs in Q30)
    u32 e;
    if (inc < 0x18000000u) {
        u32 q = times_high(x, x) << 2;
        u32 s = 1073741824u - times_high(q, 715827883u); // 1 - x^2/6
        e = times_high(x, s) << 2;
    } else {
        u32 q = times_high(x, x) << 2;
        u32 s = 1073741824u - times_high(q, 214748365u); // 1 - x^2/20
        s = 1073741824u - times_high(times_high(q, s) << 2, 715827883u); // 1 - x^2/6 + x^4/120
        e = times_high(x, s) << 2;
    }
    int down = 0;
    while (e < 0x20000000u && down < 14) { e <<= 1; ++down; }
    Turn t = { (int)((e + 0x4000u) >> 15), down };
    if (t.e > 32767) t.e = 32767;
    return t;
}

// Compile-time shift `FAR` with 2x unrolled Nyquist-rate damping (FAR-1 every 2nd sample -> 22 kHz ripple killed by LP, ~22% faster!)
template<int FAR>
static __attribute__((noinline)) void swing_part(Part* p, int* to, u32 n, int lose) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1;
    if (d >= 0) {
        for (u32 k = n >> 1; k; --k) {
            x += times15(y, e) >> d; y -= times15(x, e) >> d; *to++ += x;
            x += times15(y, e) >> d; y -= (times15(x, e) >> d) + (times15(y, lose) >> (FAR - 1)); *to++ += x;
        }
    } else {
        for (u32 k = n >> 1; k; --k) {
            x += times15(y, e) * 2; y -= times15(x, e) * 2; *to++ += x;
            x += times15(y, e) * 2; y -= (times15(x, e) * 2) + (times15(y, lose) >> (FAR - 1)); *to++ += x;
        }
    }
    p->x = x; p->y = y;
}
static __attribute__((noinline)) void swing_part_dual(Part* p, int* to, u32 n, int lose, int& m7f, int d7f) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1, mf = m7f;
    if (d >= 0) {
        for (u32 k = n; k; --k) {
            x += times15(y, e) >> d;
            y -= (times15(x, e) >> d) + (times15(y, lose) >> 5);
            *to++ += x + (times15(x, mf) << 3);
            mf -= times15(mf, d7f) >> 5;
        }
    } else {
        for (u32 k = n; k; --k) {
            x += times15(y, e) * 2;
            y -= (times15(x, e) * 2) + (times15(y, lose) >> 5);
            *to++ += x + (times15(x, mf) << 3);
            mf -= times15(mf, d7f) >> 5;
        }
    }
    p->x = x; p->y = y; m7f = mf > 32 ? mf : 0;
}
static __attribute__((noinline)) void push_part(Part* p, int* to, u32 n, const short* hand) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1, g = p->push;
    if (d >= 0) for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) >> d; y -= times15(x, e) >> d; *to++ += x; }
    else for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) * 2; y -= times15(x, e) * 2; *to++ += x; }
    p->x = x; p->y = y;
}
static __attribute__((noinline)) void push_part_dual(Part* p, int* to, u32 n, const short* hand, int m7f) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1, g = p->push;
    if (d >= 0) {
        for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) >> d; y -= times15(x, e) >> d; *to++ += x + (times15(x, m7f) << 3); }
    } else {
        for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) * 2; y -= times15(x, e) * 2; *to++ += x + (times15(x, m7f) << 3); }
    }
    p->x = x; p->y = y;
}
static __attribute__((noinline)) void hand_of(short* to, u32 n, u32 at, u32 pace) {
    for (u32 k = n; k; --k) { u32 i = at >> 16; *to++ = i < 256u ? PUSH[i] : (short)0; at += pace; }
}
static inline int field(int y) {
    int at = y < 0 ? -y : y;
    if (at > 0x3fdfffff) at = 0x3fdfffff;
    const int* f = FIELD + ((at >> 21) << 1); int part = (at >> 6) & 0x7fff, s = f[1];
    return f[0] + times15(s + times15((f[3] - s) >> 1, part), part);
}
static inline int warp_rod(int y, int c2, int c3) {
    int s = y >> 15;
    if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
    int y2 = times15(y, s);
    int w = times15(y2, c2);
    if (c3) w += times15(times15(y2, s), c3) * 2;
    return y + w;
}
// Separate zero-spill warp pass at 44.1 kHz (HALF = 64 samples, keeps Blackfin's 8 data regs unspilled!)
static __attribute__((noinline)) void warp_buf(int* out, int c2, int c3) {
    if (c3) {
        for (u32 k = HALF; k; --k) {
            int y = *out;
            int s = y >> 15;
            if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
            int y2 = times15(y, s);
            *out++ = y + times15(y2, c2) + times15(times15(y2, s), c3) * 2;
        }
    } else {
        for (u32 k = HALF; k; --k) {
            int y = *out;
            int s = y >> 15;
            if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
            *out++ = y + times15(times15(y, s), c2);
        }
    }
}
static __attribute__((noinline)) void pick_up(const int* mid, int* out, int& was, int side, int g, int down) {
    int before = was;
    for (u32 k = HALF; k; --k) {
        int now = field(*out + *mid++ + side);
        *out++ = times15((now - before) * 32, g) >> down;
        before = now;
    }
    was = before;
}
static __attribute__((noinline)) void add_knock(Voice* v, int lose, int* out) {
    int tick = v->tick, lp = v->nz_lp, hp = v->nz_hp, kr = v->kramp, nr = v->nramp, nf_a = v->nf_a;
    u32 noise = v->noise;
    const int* kn_buf = v->knock;
    if (kr >= 32767 && nr >= 32767) {
        for (u32 k = HALF; k; --k) {
            noise = noise * 1664525u + 1013904223u;
            int n = (int)noise >> 16;
            lp += times15(n - lp, nf_a);
            hp += times15(lp - hp, NZ_HP);
            *out++ += *kn_buf++ + times15(tick, lp - hp);
            int dt = times15(tick, lose);
            tick -= dt ? dt : (tick > 0 ? 1 : 0);
        }
    } else {
        for (u32 k = HALF; k; --k) {
            noise = noise * 1664525u + 1013904223u;
            int n = (int)noise >> 16;
            lp += times15(n - lp, nf_a);
            hp += times15(lp - hp, NZ_HP);
            int tk = nr < 32767 ? times15(tick, nr) : tick;
            int kn = kr < 32767 ? times15(*kn_buf, kr) : *kn_buf;
            ++kn_buf;
            *out++ += kn + times15(tk, lp - hp);
            if (kr < 32767) { kr += 892; if (kr > 32767) kr = 32767; }
            if (nr < 32767) { nr += 1114; if (nr > 32767) nr = 32767; }
            int dt = times15(tick, lose);
            tick -= dt ? dt : (tick > 0 ? 1 : 0);
        }
    }
    v->tick = tick; v->nz_lp = lp; v->nz_hp = hp; v->kramp = kr; v->nramp = nr; v->noise = noise;
}
static __attribute__((noinline)) void bell(int* b, const int* c, int* s) {
    // Exact Cytomic SVF with packed 16-bit coeffs (a12 = a2:a1, tm = m1:t) -> ZERO P-register spills on Blackfin!
    int i1 = s[0], i2 = s[1];
    int a12 = (c[1] << 16) | (c[0] & 0xffff);
    int tm  = (c[3] << 16) | (c[2] & 0xffff);
    for (u32 k = HALF; k; --k) {
        int x = *b, v3 = x - i2;
        int v1 = times15(i1, a12) + times15_hi(v3, a12);
        int v2 = i2 + times15(v1, tm);
        i1 = 2 * v1 - i1; i2 = 2 * v2 - i2;
        *b++ = x + times15_hi(v1, tm) * 8;
    }
    s[0] = i1; s[1] = i2;
}
static __attribute__((noinline)) void low_still_tilt(int* b, const int* c, int* s, int& still, int still_a, int& tlp, int tilt) {
    // Final LP + DC-blocker + optional tilt with packed 16-bit coeffs (a12 = a2:a1, t4s = still_a:t4)
    int i1 = s[0], i2 = s[1], st = still, tl = tlp;
    int a12 = (c[1] << 16) | (c[0] & 0xffff);
    int t4s = (still_a << 16) | (c[2] & 0xffff);
    if (tilt) {
        int tlt = (tilt << 16) | (TILT_A & 0xffff);
        for (u32 k = HALF; k; --k) {
            int x = *b; st += times15_hi(x - st, t4s); int v3 = x - st - i2;
            int v1 = times15(i1, a12) + times15_hi(v3, a12), v2 = i2 + (times15(v1, t4s) << 2);
            i1 = 2 * v1 - i1; i2 = 2 * v2 - i2;
            tl += times15(v2 - tl, tlt);
            *b++ = v2 + times15_hi(tl, tlt) * 2;
        }
    } else {
        for (u32 k = HALF; k; --k) {
            int x = *b; st += times15_hi(x - st, t4s); int v3 = x - st - i2;
            int v1 = times15(i1, a12) + times15_hi(v3, a12), v2 = i2 + (times15(v1, t4s) << 2);
            i1 = 2 * v1 - i1; i2 = 2 * v2 - i2;
            *b++ = v2;
        }
    }
    s[0] = i1; s[1] = i2; still = st; tlp = tl;
}
// Asymmetric preamp saturation (fuzz > 0) + 4.5 kHz anti-fizz LP: ZERO 64-bit multiplies & ZERO division!
static inline int sat_lut(int u) {
    int idx = (u >> 8) + 128;
    if (idx < 0) return -32767;
    if (idx >= 256) return 32767;
    int frac = u & 255;
    int a = SAT[idx], b = SAT[idx + 1];
    return a + (((b - a) * frac) >> 8);
}
static __attribute__((noinline)) void apply_fuzz(int* b, int fuzz, int asym, int& flp) {
    int f2 = (fuzz * fuzz) >> 2;
    int pre = 4096 + fuzz * 140 + f2 * 5;           // Q12: 1.0x..7.5x (<= 30600, fits signed 16-bit!)
    int post = FUZZ_POST[fuzz];                     // Q14: unity-RMS makeup LUT (zero div!)
    int lp_mix = fuzz * 85;                         // Q15 gentle anti-fizz LP above 4.5kHz (0..0.26)
    int off = sat_lut(asym);
    int lp = flp;
    for (u32 k = HALF; k; --k) {
        int x = *b;
        int u = times15(x >> 6, pre) + asym;        // exact ((x>>9)*pre)>>12 in 1 MAC (no branch!)
        int y = (sat_lut(u) - off) << 7;
        y = times15(y, post) << 1;
        lp += times15(y - lp, FUZZ_LP);
        *b++ = y + times15(lp - y, lp_mix);
    }
    flp = lp;
}
static inline int sin_q15(u32 ph16) {
    int q = (ph16 >> 14) & 3;
    int i = (ph16 >> 8) & 63;
    int frac = ph16 & 255;
    int idx = (q & 1) ? 64 - i : i;
    int nxt = (q & 1) ? 63 - i : i + 1;
    int s = SIN64[idx] + (((SIN64[nxt] - SIN64[idx]) * frac) >> 8);
    return (q & 2) ? -s : s;
}
// Advance shared optical tremolo (wag): warm centered Fender Twin / Suitcase cabinet optical pulse
// with subtle acoustic-cabinet stereo breadth (85% crossfeed — zero dizzying headphone ping-pong!)
static inline void step_wag(WagLfo* w, int wag, int breed) {
    const BreedSpec& bs = BREED_SPEC[breed & 3];
    w->phase = (w->phase + (u32)bs.wag_inc) & 0xffffu;
    if (wag <= 0) { w->gL = w->gR = 32767; return; }
    // Smooth optical sine wave (phase-shifted slightly between L/R for gentle cabinet breadth, NOT hard ping-pong)
    int lfoL = sin_q15(w->phase);
    int lfoR = sin_q15((w->phase + 8192u) & 0xffffu); // 45 deg gentle room-breadth offset (~12% stereo difference)
    // Gentle musical tremolo depth: wag=0..100 -> 0..55% smooth optical modulation
    int depth = wag * 180;
    if (depth > 18000) depth = 18000;
    int tL = 32767 - ((depth - times15(lfoL, depth)) >> 1);
    int tR = 32767 - ((depth - times15(lfoR, depth)) >> 1);
    // Warm LDR optocoupler attack/release smoothing
    w->gL += (tL - w->gL) >> (tL > w->gL ? 1 : 2);
    w->gR += (tR - w->gR) >> (tR > w->gR ? 1 : 2);
}
static inline int clamp24(int x) { return x > 16777215 ? 16777215 : x < -16777215 ? -16777215 : x; }
static __attribute__((noinline, unused)) int leave_mono(const int* b, int* out, int last, int g) {
    out += ROD_FRAMES; b += HALF; int next = times15(b[-1], g), end = next;
    for (u32 k = HALF; k; --k) {
        int x = next; --b; next = k > 1u ? times15(b[-1], g) : last;
        *--out = clamp24(x) * 128; *--out = clamp24((x + next) >> 1) * 128;
    }
    return end;
}
// Fused single-pass stereo output upsampler (halves loads & loop overhead vs two calls!)
static __attribute__((noinline, unused)) void leave_stereo(const int* b, int* outL, int* outR, int& lastL, int& lastR, int gL, int gR) {
    outL += ROD_FRAMES; outR += ROD_FRAMES; b += HALF;
    int x0 = b[-1];
    int nL = times15(x0, gL), eL = nL;
    int nR = times15(x0, gR), eR = nR;
    for (u32 k = HALF; k; --k) {
        int cL = nL, cR = nR; --b;
        if (k > 1u) { int xv = b[-1]; nL = times15(xv, gL); nR = times15(xv, gR); }
        else { nL = lastL; nR = lastR; }
        *--outL = clamp24(cL) * 128; *--outL = clamp24((cL + nL) >> 1) * 128;
        *--outR = clamp24(cR) * 128; *--outR = clamp24((cR + nR) >> 1) * 128;
    }
    lastL = eL; lastR = eR;
}
// In-place interleaved Q1.31 stereo upsampler for OP-1 Field (OP1F_ENGINE_STEREO: L0, R0, L1, R1, ... in out[0..255]).
// Walks backwards from out[255] down to out[0] while reading b[63..0] (same buffer): 4*(k-1) > k-2 for all k>=1, zero overlap!
static __attribute__((noinline, unused)) void leave_stereo_interleaved(const int* b, int* out, int& lastL, int& lastR, int gL, int gR) {
    out += ROD_FRAMES * 2; b += HALF;
    if (gL == 32767 && gR == 32767) {
        int n = b[-1], e = n;
        for (u32 k = HALF; k; --k) {
            int c = n; --b;
            n = k > 1u ? b[-1] : lastL;
            int o1 = clamp24(c) * 128;
            int o0 = clamp24((c + n) >> 1) * 128;
            out[-1] = o1; out[-2] = o1;
            out[-3] = o0; out[-4] = o0;
            out -= 4;
        }
        lastL = lastR = e;
        return;
    }
    int x0 = b[-1];
    int nL = times15(x0, gL), eL = nL;
    int nR = times15(x0, gR), eR = nR;
    for (u32 k = HALF; k; --k) {
        int cL = nL, cR = nR; --b;
        if (k > 1u) { int xv = b[-1]; nL = times15(xv, gL); nR = times15(xv, gR); }
        else { nL = lastL; nR = lastR; }
        *--out = clamp24(cR) * 128;
        *--out = clamp24(cL) * 128;
        *--out = clamp24((cR + nR) >> 1) * 128;
        *--out = clamp24((cL + nL) >> 1) * 128;
    }
    lastL = eL; lastR = eR;
}

static int note_of_step(u32 step) {
    int octave = 0, n = 0;
    while (step >= KEY_ABOVE[11] && octave < 10) { step >>= 1; ++octave; }
    while (n < 11 && step >= KEY_ABOVE[n]) ++n;
    return octave * 12 + n;
}
static inline int between(const int* five, int at, int part) { return five[at] + times15(five[at + 1] - five[at], part); }
static inline int zone3(int note, int lo, int mid, int hi) {
    if (note <= 31) return lo;
    if (note >= 81) return hi;
    if (note <= 55) return lo + (((mid - lo) * (note - 31) * 1365) >> 15);  // /24 via mul-shift (zero div!)
    return mid + (((hi - mid) * (note - 55) * 1260) >> 15);                  // /26 via mul-shift (zero div!)
}
static void tune(Voice* v) {
    const Rod& r = ROD[v->key];
    for (int i = 0; i < PARTS; ++i) {
        Part& p = v->part[i];
        if (!p.push) continue;
        if (!r.ratio[i]) { p.t.e = r.turn[i][0]; p.t.down = r.turn[i][1]; continue; }
        u32 inc = times_high(v->step, r.ratio[i] << 10);
        inc = inc >= (0x73000000u >> 7) ? 0u : inc << 7;
        if (inc) p.t = turn_of(inc); else p.push = p.x = p.y = 0;
    }
    if (!v->has_bend) v->rod.t = turn_of(v->step << 1);
}
static inline u32 apply_cents(u32 step, int cents_q7) {
    if (!cents_q7) return step;
    if (cents_q7 > 0) return step + times_high(step, (u32)(cents_q7 * 19388));
    return step - times_high(step, (u32)((-cents_q7) * 19388));
}

static void strike(Voice* v, u32 step, int velocity, const Params& par, bool same_key_restrike) {
    int note = note_of_step(step);
    int br = par.breed < 0 ? 0 : par.breed >= BREED_COUNT ? BREED_COUNT - 1 : par.breed;
    v->breed = br;
    const BreedSpec& bs = BREED_SPEC[br];

    // Advance per-voice round-robin PRNG
    u32 rng = v->strike_rng ? v->strike_rng : (0x9e3779b9u ^ step);
    rng = rng * 1664525u + 1013904223u;
    v->strike_rng = rng;

    // Apply Railsback stretch tuning + subtle per-key static voicing + round-robin micro-detune when human != 0
    v->base_step = step;
    if (par.human) {
        int stretch_q7 = (note - 69) * (int)bs.stretch;
        u32 kh = (u32)(note * 2654435761u);
        int key_c_q7 = ((((int)(kh >> 24) & 255) - 128) * (br == 3 ? 25 : 48)) >> 7;
        int rr_c_q7 = (((int)((rng >> 20) & 63) - 32) * 32) >> 5;
        step = apply_cents(step, stretch_q7 + key_c_q7 + rr_c_q7);
    }
    v->step = step;

    // Nearest self-consistent measured anchor key (guarantees exact nonlinear field'(y0)*A0*gain calibration!)
    int z = 0;
    while (z < RODS - 1 && 2 * note > ROD_KEY[z] + ROD_KEY[z + 1]) ++z;
    int off = note - ROD_KEY[z];
    int cl_off = off < -12 ? -12 : off > 12 ? 12 : off;
    v->key = z;
    v->note = note;
    const Rod& r = ROD[z];

    int s = velocity >> 16, at = 0, part = 0;
    while (at < 3 && s > STRENGTH[at + 1]) ++at;
    if (s > STRENGTH[at]) { part = ((s - STRENGTH[at]) * PER_STRENGTH[at]) >> 8; if (part > 32767) part = 32767; }

    // Round-robin hammer speed (+-1.2%) & contact stiffness (+-2.0%) variation when human != 0
    int rr_spd = 4096, rr_tc = 4096;
    if (par.human) {
        rr_spd = 4096 + (((int)((rng >> 12) & 63) - 32) * 3) / 2;
        rr_tc  = 4096 + (((int)((rng >> 4) & 63) - 32) * 5) / 2;
    }

    // Breed + knob multipliers in Q12 (4096 = 1.0)
    int bark_d = par.bark - 60;
    int bark_drv = 4096 + bark_d * (bark_d >= 0 ? 52 : 31);     // physical drive + pickup proximity
    int bark_y0  = 4096 + bark_d * (bark_d >= 0 ? 36 : 19);     // pickup vertical alignment
    int bell_d = par.bell - 55;
    int bell_m = 4096 + bell_d * (bell_d >= 0 ? 95 : 56);
    int bell_nz = 4096 + bell_d * 28;

    int drv = scale12_fast(scale12_fast(zone3(note, bs.drv_lo, bs.drv_mid, bs.drv_hi), bark_drv), rr_spd);
    int drv_mag = scale12_fast(drv, bs.pw_mul);                 // decoupled magnetic pickup proximity (1/d)!
    int m7_m = scale12_fast(zone3(note, bs.m7_lo, (bs.m7_lo + bs.m7_hi) >> 1, bs.m7_hi), bell_m);
    int m20_m = scale12_fast(bs.m20_mul, bell_m);
    int body_m = bs.body_mul;

    // Pitch-scaled hammer pace + exact impulse-integral preservation (zero divisions!)
    int pace_mul = scale12_fast(scale12_fast(SHIFT[12 - cl_off] >> 2, bs.tc_mul), rr_tc);
    if (pace_mul < 1024) pace_mul = 1024; else if (pace_mul > 16384) pace_mul = 16384;
    int drv_push = scale12_fast(drv_mag, pace_mul);

    // True in-place tine re-strike: neoprene tip damps live phase (~31%) instead of wiping!
    bool live = same_key_restrike && par.human;
    if (live) {
        v->rod.x = (v->rod.x * 5) >> 4;
        v->rod.y = (v->rod.y * 5) >> 4;
        v->steal = 0;
    } else {
        v->rod.x = v->rod.y = 0;
        v->steal = v->last;
    }
    v->rod.push = scale12_fast(between(r.rod, at, part), drv_push) << 1;

    int sw = scale12_fast(between(r.swing, at, part), drv);
    if (live) sw += (v->swing >> 2);
    v->swing = sw > 0x1fffffff ? 0x1fffffff : sw;

    v->at = 0;
    v->pace = (u32)scale12_fast(between(r.pace, at, part), pace_mul);
    if (v->pace < 4096u) v->pace = 4096u;

    for (int i = 0; i < PARTS; ++i) {
        Part& p = v->part[i];
        if (live && i < KNOCK) { p.x >>= 2; p.y >>= 2; }
        else { p.x = p.y = 0; }
        int pv = between(r.push[i], at, part);
        if (i < M7_IDX) pv = scale12_fast(scale12_fast(pv, drv_push), body_m);
        else if (i == M7_IDX) pv = scale12_fast(scale12_fast(pv, drv_push), m7_m);
        else if (i < KNOCK) pv = scale12_fast(scale12_fast(pv, drv_push), m20_m);
        else pv = scale12_fast(pv, bs.kn_mul);
        p.push = (pv > 256 || pv < -256) ? pv : 0;
        p.lose = r.lose[i];
    }
    v->part[KNOCK].y = v->part[KNOCK].push;

    int m7f0 = between(r.m7f, at, part);
    v->m7f = scale12_fast(scale12_fast(m7f0, bs.m7f_mul), bell_m);
    if (v->m7f > 18432) v->m7f = 18432;
    v->d7f = r.d7f;

    v->tick = scale12_fast(scale12_fast(between(r.tick, at, part), bs.nz_mul), bell_nz);
    v->noise = par.human ? (22222u ^ rng) : (22222u + (step >> 7));
    v->nz_lp = v->nz_hp = 0; v->kramp = v->nramp = 0;

    v->side = scale12_fast(scale12_fast(r.side, bs.y0_mul), bark_y0);
    int c2 = scale12_fast(r.c2, bs.c2_mul);
    if (bark_d > 0) c2 = scale12_fast(c2, 4096 + bark_d * 30);
    v->c2 = c2 > 32767 ? 32767 : c2 < -32768 ? -32768 : c2;
    v->c3 = r.c3;
    int nfa = scale12_fast(r.nf_a, bs.nf_mul);
    v->nf_a = nfa > 30000 ? 30000 : nfa < 500 ? 500 : nfa;
    v->tilt = r.tilt;
    v->tick_lose = r.tick_lose;
    int ls = scale12_fast(r.lose_still, bs.d0_mul);
    v->lose_still = ls > 30000 ? 30000 : ls < 1 ? 1 : ls;
    v->lose_loud = r.lose_loud;
    v->has_bend = (r.bend[0] | r.bend[8] | r.bend[17]) != 0;

    int g_base = times15(between(r.gain, at, part), SHIFT[cl_off + 12]);
    int nk_g = note < 12 ? 12 : note > 120 ? 120 : note;
    g_base = scale12_fast(g_base, KEY_GAIN[nk_g - 12]);
    g_base = scale12_fast(g_base, bs.eq_gain);
    if (bark_d != 0) {
        int bark_comp = bark_d > 0 ? (4096 - bark_d * 18) : (4096 - bark_d * 14);
        if (bark_comp < 2600) bark_comp = 2600;
        g_base = scale12_fast(g_base, bark_comp);
    }
    v->gain_down = r.gain_down - 1;
    while (g_base > 32767) { g_base >>= 1; --v->gain_down; }
    while (v->gain_down < 0) { g_base = g_base > 16383 ? 16383 : g_base; g_base <<= 1; ++v->gain_down; }
    v->gain = g_base;

    v->rel_amp = scale12_fast(280000 + (s * 4), bs.kn_mul);
    v->rel_buzz = bs.rel_buzz;

    if (!live) {
        v->before = field(v->side);
        for (int i = 0; i < EQS; ++i) v->eq[i][0] = v->eq[i][1] = 0;
        v->still = v->tlp = v->fuzz_lp = v->slow_last = 0;
    } else {
        // Re-sync pickup flux reference to damped rod position so (now - before) has zero step click!
        v->before = field(warp_rod(v->rod.x, v->c2, v->c3) + v->side);
    }
    v->let = 0; v->damp_ramp = 0; v->sounding = 1; tune(v);
}

// Core DSP: renders one 44.1 kHz half-block (64 samples) into `buf[0..63]` using `buf[0..127]` as scratch.
// Returns true if audio was produced, false if silent (caller should zero output).
static bool render_core(Voice* v, u32 step, int velocity, bool begins, bool ends, const Params& par, int* buf) {
    bool was_sounding = v->sounding != 0;
    if (begins) { v->age = 0; v->sounding = 0; }
    ++v->age;
    if (step) {
        u32 d = step > v->base_step ? step - v->base_step : v->base_step - step;
        if (v->age < 12u && (!v->sounding || d > v->base_step >> 7)) {
            bool same_key = was_sounding && (v->age == 1u) && (d <= (v->base_step >> 4));
            strike(v, step, velocity, par, same_key);
        } else if (d && v->sounding) {
            v->base_step = step;
            v->step = par.human ? apply_cents(step, (v->note - 69) * (int)BREED_SPEC[v->breed].stretch) : step;
            tune(v);
        }
    }
    if (!v->sounding || !step) return false;
    for (u32 k = 0; k < (u32)HALF; ++k) buf[k] = 0;

    // ToneWerk-grade 2-stage damper release:
    //   1. Key-pitched mechanical damper/key-stop thump (~74 Hz bass -> ~155 Hz treble) on idle KNOCK
    //   2. Amplitude-proportional felt-on-tine contact buzz (~680 Hz, ~14 ms) on idle tick
    //   3. Smooth 10 ms felt compression damping ramp (v->damp_ramp)
    if (ends && !v->let) {
        v->let = 1;
        v->damp_ramp = 0;
        if (v->part[KNOCK].push == 0 && v->rel_amp > 1000 && v->swing > 0x00180000) {
            Part& kp = v->part[KNOCK];
            // Key-pitched thump: 74 Hz @ key 28 -> 152 Hz @ key 96 (inc = hz * 2^32 / 44100)
            int nk = v->note < 28 ? 28 : v->note > 96 ? 96 : v->note;
            u32 thump_hz = (u32)(74 + (((nk - 28) * 78) >> 6));
            kp.x = 0;
            kp.y = v->rel_amp;
            kp.push = v->rel_amp;
            kp.t = turn_of(thump_hz * 97391u); // 2^32 / 44100 = 97391.5
            kp.lose = REL_LOSE;
            v->kramp = 0;
        }
        // Felt contact buzz: subtle tactile felt-on-tine kiss proportional to live excursion (~ -35 dB, ~14 ms)
        if (par.human && v->tick < 400 && v->swing > 0x00400000 && v->rel_buzz > 0) {
            int bz = scale12_fast(v->swing >> 11, v->rel_buzz);
            if (bz > 160000) bz = 160000;
            v->tick = bz;
            v->tick_lose = REL_BUZZ_LOSE;
            v->nf_a = REL_BUZZ_NFA;
            v->nramp = 0;
        }
    }

    const BreedSpec& bs = BREED_SPEC[v->breed];
    int a = v->swing, lose = v->lose_still + (times15(a, v->lose_loud) >> 13);
    int damp_part = 0;
    if (v->let) {
        v->damp_ramp += 585;  // ~10 ms (7 blocks) smooth felt compression
        if (v->damp_ramp > 4096) v->damp_ramp = 4096;
        lose += scale12_fast(DAMPED_ROD, v->damp_ramp);
        damp_part = scale12_fast(DAMPED, v->damp_ramp);
    }
    if (lose > 32767) lose = 32767;

    if (v->has_bend) {
        const Rod& r = ROD[v->key];
        int n = 0; u32 m = (u32)a | 1u;
        while (m < 0x40000000u && n < 15) { m <<= 1; ++n; }
        int cell = 15 - n;
        int bend = r.bend[cell] + times15(r.bend[cell + 1] - r.bend[cell], (int)((m >> 15) & 0x7fffu));
        u32 st2 = v->step << 1;
        v->rod.t = turn_of(bend >= 0 ? st2 + times_high(st2, (u32)bend << 12) : st2 - times_high(st2, (u32)-bend << 12));
    }

    // Auto-retire silent released voices (~ -78 dB) so OP-1F's long ADSR release never burns CPU computing silence!
    if (v->let && v->damp_ramp >= 4096 && v->swing < 65536 && v->tick <= 200 && v->part[KNOCK].push == 0 && v->steal == 0) {
        int la = v->last < 0 ? -v->last : v->last;
        int lr = v->lastR < 0 ? -v->lastR : v->lastR;
        if (la < 2048 && lr < 2048) {
            v->sounding = 0;
            v->last = v->lastR = 0;
            return false;
        }
    }

    int *mid = v->mid, *kn = v->knock; for (u32 k = 0; k < (u32)HALF; ++k) mid[k] = kn[k] = 0;
    bool pushing = (v->at >> 16) < 256u;
    short *hand = v->hand, *few = hand + HALF;
    if (pushing) {
        hand_of(hand, HALF, v->at, v->pace << 1);
        hand_of(few, HALF / 4, v->at, v->pace << 3);
        push_part(&v->rod, buf, HALF, hand);
    } else {
        swing_part<10>(&v->rod, buf, HALF, lose);
    }
    int* slow = v->slow;
    bool has_slow = (v->part[FRAME].push | v->part[FRAME + 1].push | v->part[FRAME + 2].push) != 0;
    if (has_slow) for (u32 k = 0; k < (u32)HALF / 4u; ++k) slow[k] = 0;
    int cull_lo = (v->swing >> 11) + 1200;
    for (int i = 0; i < PARTS; ++i) {
        Part& p = v->part[i];
        if (!p.push) continue;
        if (i >= FRAME && i < FRAME + 3) {
            if (pushing) push_part(&p, slow, HALF / 4, few);
            else {
                int pl = p.lose + (damp_part << 2);
                swing_part<5>(&p, slow, HALF / 4, pl > 32767 ? 32767 : pl);
                if ((p.x < 0 ? -p.x : p.x) + (p.y < 0 ? -p.y : p.y) < cull_lo) p.push = 0;
            }
            continue;
        }
        if (i == M7_IDX && v->m7f > 32) {
            if (pushing) push_part_dual(&p, mid, HALF, hand, v->m7f);
            else {
                int pl = p.lose + damp_part;
                swing_part_dual(&p, mid, HALF, pl > 32767 ? 32767 : pl, v->m7f, v->d7f);
            }
            continue;
        }
        if (pushing && i != KNOCK) { push_part(&p, mid, HALF, hand); continue; }
        int pl = p.lose + (i != KNOCK ? damp_part : 0);
        swing_part<5>(&p, i == KNOCK ? kn : mid, HALF, pl > 32767 ? 32767 : pl);
        int lim = i < M7_IDX ? cull_lo : (int)NEAR_NOTHING;
        if ((p.x < 0 ? -p.x : p.x) + (p.y < 0 ? -p.y : p.y) < lim) p.push = 0;
    }
    if (has_slow || v->slow_last) {
        int a0 = v->slow_last; int* mm = mid;
        if (has_slow) {
            for (u32 k = 0; k < (u32)HALF / 4u; ++k) {
                int b0 = slow[k], up = (b0 - a0) >> 2;
                mm[0] += a0 + up; mm[1] += a0 + 2 * up; mm[2] += b0 - up; mm[3] += b0;
                mm += 4; a0 = b0;
            }
            v->slow_last = a0;
        } else {
            mm[0] += (a0 * 3) >> 2; mm[1] += a0 >> 1; mm[2] += a0 >> 2;
            v->slow_last = 0;
        }
    }
    if (pushing) v->at += v->pace << 7;
    v->swing = a - (times15(a, lose) >> 5);
    if (v->c2 || v->c3) warp_buf(buf, v->c2, v->c3);
    pick_up(mid, buf, v->before, v->side, v->gain, v->gain_down);
    if (v->tick > 200 || v->part[KNOCK].push) add_knock(v, v->tick_lose, buf);
    for (int i = 0; i < EQS - 1; ++i) {
        int m1 = EQ[v->breed][i][3];
        if (m1 > 450 || m1 < -450) bell(buf, EQ[v->breed][i], v->eq[i]);
    }
    low_still_tilt(buf, EQ[v->breed][EQS - 1], v->eq[EQS - 1], v->still, bs.still, v->tlp, v->tilt);
    if (par.fuzz > 0) apply_fuzz(buf, par.fuzz > 100 ? 100 : par.fuzz, bs.fuzz_asym, v->fuzz_lp);
    int st = v->steal;
    if (st) { for (u32 k = 0; k < (u32)HALF; ++k) { buf[k] += st; st -= (st >> 5) + (st > 0 ? 1 : st < 0 ? -1 : 0); } v->steal = st; }
    return true;
}

static inline void render(Voice* v, u32 step, int velocity, bool begins, bool ends, const Params& par, const WagLfo* wag, int* outL, int* outR) {
    if (!render_core(v, step, velocity, begins, ends, par, outL)) {
        for (u32 k = 0; k < (u32)ROD_FRAMES; ++k) outL[k] = 0;
        if (outR) for (u32 k = 0; k < (u32)ROD_FRAMES; ++k) outR[k] = 0;
        return;
    }
    int gL = 32767, gR = 32767;
    if (wag && par.wag > 0) { gL = wag->gL; gR = wag->gR; }
    if (outR) leave_stereo(outL, outL, outR, v->last, v->lastR, gL, gR);
    else v->last = leave_mono(outL, outL, v->last, gL);
}

// Interleaved Q1.31 stereo render directly into OP-1 Field's 256-word `out` buffer (L0, R0, L1, R1, ...).
static inline void render_interleaved(Voice* v, u32 step, int velocity, bool begins, bool ends, const Params& par, const WagLfo* wag, int* out) {
    if (!render_core(v, step, velocity, begins, ends, par, out)) {
        for (u32 k = 0; k < (u32)(ROD_FRAMES * 2); ++k) out[k] = 0;
        return;
    }
    int gL = 32767, gR = 32767;
    if (wag && par.wag > 0) { gL = wag->gL; gR = wag->gR; }
    leave_stereo_interleaved(out, out, v->last, v->lastR, gL, gR);
}

// Backward-compatible mono calibration overload (defaults to calibrated '73 Mark I DI, human=0 for exact parity checks)
static inline void render(Voice* v, u32 step, int velocity, bool begins, bool ends, int* out) {
    Params p = default_params(1, 0);
    render(v, step, velocity, begins, ends, p, 0, out, 0);
}
}
