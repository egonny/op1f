// ridgeback's sound (Hybrid v20): 4-era physical-model + inharmonic-residual Rhodes for OP-1 Field (Blackfin BF707).
//   - Breeds: '65 Sparkletop, '73 Mark I, '79 Mark II, '84 Mark V — each with its own
//             signed Alnico dipole pickup curve FIELD[4], 12-anchor physical table ROD[4][12],
//             era SVF body/cabinet voicing, and zero-seam harmonic-subtracted inharmonic attack residuals.
//   - Ground-up Hybrid Split (ZERO handoff, ZERO crossfade seam!):
//       1. Continuous Physical Dipole (t = 0 .. inf): renders 100% of fundamental & integer harmonics H1..H32,
//          velocity bark dynamics, pitch glide, in-place live tine re-strike, stretch tuning, and 2-stage damper.
//       2. Post-EQ Inharmonic Attack Residual (0 .. 140-200 ms, 8-bit u-law): purely the harmonic-notched
//          felt/neoprene hammer impact, tine bell doublet, tonebar clink, and 3rd cantilever modes. Decays
//          naturally to -38..-68 dB with a smooth 70 ms raised-cosine tail (and damper-coupled release on note-off).
//   - Blackfin BF707 purity: zero floats, zero 64-bit __muldi3, zero runtime divisions; Voice < 900 bytes.
#pragma once
#include "ridge_rods.h"
namespace ridge {
typedef unsigned int u32;
enum { ROD_FRAMES = 128, HALF = 64, PARTS = 7, BODY_END = 6, KNOCK = 6, FRAME = 3, NEAR_NOTHING = 600 };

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

// Fast, overflow-safe Q12 multiply (q12 in 0..32767 -> 0..8.0x) using ZERO 64-bit __muldi3 on Blackfin.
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

// Single-instruction saturating Q24 -> Q1.31 output shift on Blackfin.
static inline int out_q31(int x) {
#ifdef __bfin__
    int y;
    asm("%0 = %1 << 7 (S);" : "=d"(y) : "d"(x));
    return y;
#else
    if (x > 16777215) return 2147483647;
    if (x < -16777216) return -2147483647 - 1;
    return x << 7;
#endif
}

struct Params {
    int fuzz;   // 0..100 (0 = clean DI, 25 = warm preamp glow, 100 = driven amp crunch)
    int bell;   // 0..100 (55 = calibrated 1:1 V8 Pro inharmonic bell/hammer residual)
    int wag;    // 0..100 (0 = centered mono, 60 = classic crossfed Suitcase stereo)
    int bark;   // 0..100 (60 = calibrated neutral dipole pickup drive)
    int breed;  // 0='65 Sparkletop, 1='73 Mark I, 2='79 Mark II, 3='84 Mark V
    int human;  // 1 = live realism (stretch, micro-variation, re-strike, felt buzz), 0 = calibration DI
};
static inline Params default_params(int breed = 1, int human = 1) { Params p = { 0, 55, 0, 60, breed, human }; return p; }

struct WagLfo { u32 phase; int gL, gR; };

struct Turn { int e, down; };
struct Part { int x, y, push, lose; Turn t; };
struct Voice {
    u32 sounding, step, base_step, age, noise, strike_rng, at, pace;
    u32 res_off, res_pos, res_step, res_len;
    int res_g, res_env;
    int key, key_w, breed, note, let, damp_ramp, has_bend, last, lastR, steal, swing, tick, nz_lp, nz_hp, nramp, gain, still, tlp, fuzz_lp, gain_down, prev_y, before;
    int side, c2, c3, tilt, lose_still, lose_loud, damp_rod, damp_part, rel_amp, rel_buzz, roar, lin_h1;
    Part rod, part[PARTS];
    int eq[EQS][2];
    short hand[HALF + HALF / 4 + 4];
    int mid[HALF], slow[HALF / 4], slow_last;
};

static Turn turn_of(u32 inc) {
    u32 x = times_high(inc, 3373259426u);  // pi/4 * inc in Q30
    u32 e;
    if (inc < 0x18000000u) {
        u32 q = times_high(x, x) << 2;
        u32 s = 1073741824u - times_high(q, 715827883u);
        e = times_high(x, s) << 2;
    } else {
        u32 q = times_high(x, x) << 2;
        u32 s = 1073741824u - times_high(q, 214748365u);
        s = 1073741824u - times_high(times_high(q, s) << 2, 715827883u);
        e = times_high(x, s) << 2;
    }
    int down = 0;
    while (e < 0x20000000u && down < 14) { e <<= 1; ++down; }
    Turn t = { (int)((e + 0x4000u) >> 15), down };
    if (t.e > 32767) t.e = 32767;
    return t;
}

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
static __attribute__((noinline)) void push_part(Part* p, int* to, u32 n, const short* hand) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1, g = p->push;
    if (d >= 0) for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) >> d; y -= times15(x, e) >> d; *to++ += x; }
    else for (u32 k = n; k; --k) { y += times15(g, *hand++); x += times15(y, e) * 2; y -= times15(x, e) * 2; *to++ += x; }
    p->x = x; p->y = y;
}
static __attribute__((noinline)) void hand_of(short* to, u32 n, u32 at, u32 pace) {
    for (u32 k = n; k; --k) { u32 i = at >> 16; *to++ = i < 256u ? PUSH[i] : (short)0; at += pace; }
}
// Per-breed signed Alnico dipole flux lookup: y in Q26 ([-16, +16) mapped to 512 intervals -> 1 lookup, zero extra cycles!)
static inline int field(const int* fld, int y) {
    if (y < -0x3fc00000) y = -0x3fc00000; else if (y > 0x3fbfffff) y = 0x3fbfffff;
    int u = y + 0x40000000;
    const int* f = fld + ((u >> 22) << 1);
    int part = (u >> 7) & 0x7fff, s = f[1];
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
static __attribute__((noinline)) void pick_up(const int* fld, const int* mid, int* out, int& prev_y, int& was, int side, int lin_h1, int g, int down) {
    int py = prev_y, f_prev = was;
    if (lin_h1) {
        for (u32 k = HALF; k; --k) {
            int cy = *out + *mid++;
            int f_cur = field(fld, cy + side);
            int df = (f_cur - f_prev) - (times15(cy - py, lin_h1) << 2);
            *out++ = times15(df * 32, g) >> down;
            py = cy; f_prev = f_cur;
        }
    } else {
        for (u32 k = HALF; k; --k) {
            int cy = *out + *mid++;
            int f_cur = field(fld, cy + side);
            *out++ = times15((f_cur - f_prev) * 32, g) >> down;
            py = cy; f_prev = f_cur;
        }
    }
    prev_y = py; was = f_prev;
}
// Post-EQ harmonic-subtracted inharmonic attack residual player (8-bit u-law + linear interp + damper release).
static __attribute__((noinline)) void add_residual(Voice* v, int* out, int damp_part) {
    const unsigned char* rp = RES_DATA + v->res_off;
    u32 pos = v->res_pos, step = v->res_step, lim = (u32)(v->res_len - 1u) << 16;
    int rg = v->res_g;
    if (v->let) {
        int env = v->res_env;
        for (u32 k = 0; k < (u32)HALF; ++k) {
            if (pos >= lim || env < 128) { v->res_len = 0; break; }
            u32 idx = pos >> 16;
            int s0 = ULAW[rp[idx]], s1 = ULAW[rp[idx + 1u]];
            int s = s0 + (((s1 - s0) * (int)((pos >> 1) & 0x7fffu)) >> 15);
            out[k] += times15(rg, times15(s, env));
            pos += step;
            env -= times15(env, damp_part) >> 5;
        }
        v->res_env = env;
    } else {
        for (u32 k = 0; k < (u32)HALF; ++k) {
            if (pos >= lim) { v->res_len = 0; break; }
            u32 idx = pos >> 16;
            int s0 = ULAW[rp[idx]], s1 = ULAW[rp[idx + 1u]];
            int s = s0 + (((s1 - s0) * (int)((pos >> 1) & 0x7fffu)) >> 15);
            out[k] += times15(rg, s);
            pos += step;
        }
    }
    v->res_pos = pos;
}
// Bandpassed felt damper release buzz: runs ONLY for ~14 ms on note-off (ZERO cycles during strike or sustain!).
static __attribute__((noinline)) void add_release_buzz(Voice* v, int* out) {
    int tick = v->tick, lp = v->nz_lp, hp = v->nz_hp, nr = v->nramp;
    u32 noise = v->noise;
    for (u32 k = HALF; k; --k) {
        noise = noise * 1664525u + 1013904223u;
        int n = (int)noise >> 16;
        lp += times15(n - lp, REL_BUZZ_NFA);
        hp += times15(lp - hp, NZ_HP);
        int tk = nr < 32767 ? times15(tick, nr) : tick;
        *out++ += times15(tk, lp - hp);
        if (nr < 32767) { nr += 1638; if (nr > 32767) nr = 32767; }
        int dt = times15(tick, REL_BUZZ_LOSE);
        tick -= dt ? dt : (tick > 0 ? 1 : 0);
    }
    v->tick = tick; v->nz_lp = lp; v->nz_hp = hp; v->nramp = nr; v->noise = noise;
}
static __attribute__((noinline)) void bell(int* b, const int* c, int* s) {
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
    int pre = 2048 + fuzz * 180 + f2 * 7;
    if (pre > 32000) pre = 32000;
    int post = FUZZ_POST[fuzz];
    int lp_mix = fuzz * 65;
    int asym_eff = times15(asym, fuzz * 327);
    int off = sat_lut(asym_eff);
    int wet = fuzz * 1310;
    int lp = flp;
    if (wet < 32767) {
        for (u32 k = HALF; k; --k) {
            int x = *b;
            int u = times15(x >> 5, pre) + asym_eff;
            int y = times15((sat_lut(u) - off) << 7, post);
            lp += times15(y - lp, FUZZ_LP);
            y += times15(lp - y, lp_mix);
            *b++ = x + times15(y - x, wet);
        }
    } else {
        for (u32 k = HALF; k; --k) {
            int x = *b;
            int u = times15(x >> 5, pre) + asym_eff;
            int y = times15((sat_lut(u) - off) << 7, post);
            lp += times15(y - lp, FUZZ_LP);
            *b++ = y + times15(lp - y, lp_mix);
        }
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
static inline int wag_shape(u32 ph16, int wave) {
    int s = sin_q15(ph16);
    if (wave == 1) {
        s += s >> 2;
        if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
    } else if (wave == 2) {
        int q = (int)(ph16 & 0xffffu);
        int tri = q < 16384 ? (q * 2) : (q < 49152 ? (65534 - q * 2) : (q * 2 - 131070));
        s = (s + tri) >> 1;
    }
    return s;
}
static inline void step_wag(WagLfo* w, int wag, int breed) {
    const BreedSpec& bs = BREED_SPEC[breed & 3];
    w->phase = (w->phase + (u32)bs.wag_inc) & 0xffffu;
    if (wag <= 0) { w->gL = w->gR = 32767; return; }
    int wave = bs.wag_wave;
    int lfoL = wag_shape(w->phase, wave);
    u32 phR = (w->phase + (wave == 0 ? 10922u : 32768u)) & 0xffffu;
    int lfoR = wag_shape(phR, wave);
    int depth = wag * (wave == 0 ? 180 : 154);
    if (depth > 18000) depth = 18000;
    int tL = 32767 - times15(depth, (32767 - lfoL) >> 1);
    int tR = 32767 - times15(depth, (32767 - lfoR) >> 1);
    int sh_up = (wave == 1 || wave == 2) ? 1 : 2;
    int sh_dn = (wave == 0 || wave == 1) ? 3 : (wave == 2 ? 1 : 2);
    w->gL += (tL - w->gL) >> (tL > w->gL ? sh_up : sh_dn);
    w->gR += (tR - w->gR) >> (tR > w->gR ? sh_up : sh_dn);
}

static __attribute__((noinline, unused)) int leave_mono(const int* b, int* out, int last, int g) {
    out += ROD_FRAMES; b += HALF; int next = times15(b[-1], g), end = next;
    for (u32 k = HALF; k; --k) {
        int x = next; --b; next = k > 1u ? times15(b[-1], g) : last;
        *--out = out_q31(x); *--out = out_q31((x + next) >> 1);
    }
    return end;
}
static __attribute__((noinline, unused)) void leave_stereo(const int* b, int* outL, int* outR, int& lastL, int& lastR, int gL, int gR) {
    outL += ROD_FRAMES; outR += ROD_FRAMES; b += HALF;
    int x0 = b[-1];
    int nL = times15(x0, gL), eL = nL;
    int nR = times15(x0, gR), eR = nR;
    for (u32 k = HALF; k; --k) {
        int cL = nL, cR = nR; --b;
        if (k > 1u) { int xv = b[-1]; nL = times15(xv, gL); nR = times15(xv, gR); }
        else { nL = lastL; nR = lastR; }
        *--outL = out_q31(cL); *--outL = out_q31((cL + nL) >> 1);
        *--outR = out_q31(cR); *--outR = out_q31((cR + nR) >> 1);
    }
    lastL = eL; lastR = eR;
}
static __attribute__((noinline, unused)) void leave_stereo_interleaved(const int* b, int* out, int& lastL, int& lastR, int gL, int gR) {
    out += ROD_FRAMES * 2; b += HALF;
    if (gL == 32767 && gR == 32767) {
        int n = b[-1], e = n;
        for (u32 k = HALF; k; --k) {
            int c = n; --b;
            n = k > 1u ? b[-1] : lastL;
            int o1 = out_q31(c);
            int o0 = out_q31((c + n) >> 1);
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
        *--out = out_q31(cR);
        *--out = out_q31(cL);
        *--out = out_q31((cR + nR) >> 1);
        *--out = out_q31((cL + nL) >> 1);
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

static void tune(Voice* v) {
    const Rod& r0 = ROD[v->breed][v->key];
    const Rod& r1 = v->key_w ? ROD[v->breed][v->key + 1] : r0;
    int w = v->key_w;
    for (int i = 0; i < BODY_END; ++i) {
        Part& p = v->part[i];
        if (!p.push) continue;
        u32 rat0 = r0.ratio[i], rat1 = r1.ratio[i];
        if (!rat0) {
            if (!w || r0.turn[i][1] == r1.turn[i][1]) {
                p.t.e = lerp15(r0.turn[i][0], r1.turn[i][0], w);
                p.t.down = r0.turn[i][1];
            } else {
                const Rod& rn = w >= 16384 ? r1 : r0;
                p.t.e = rn.turn[i][0]; p.t.down = rn.turn[i][1];
            }
            continue;
        }
        u32 rat = (w && rat1) ? (u32)lerp15((int)rat0, (int)rat1, w) : rat0;
        u32 inc = times_high(v->step, rat << 10);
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

    u32 rng = v->strike_rng ? v->strike_rng : (0x9e3779b9u ^ step);
    rng = rng * 1664525u + 1013904223u;
    v->strike_rng = rng;

    v->base_step = step;
    if (par.human) {
        int stretch_q7 = (note - 69) * (int)bs.stretch;
        u32 kh = (u32)(note * 2654435761u);
        int key_c_q7 = ((((int)(kh >> 24) & 255) - 128) * (br == 3 ? 25 : 48)) >> 7;
        int rr_c_q7 = (((int)((rng >> 20) & 63) - 32) * 32) >> 5;
        step = apply_cents(step, stretch_q7 + key_c_q7 + rr_c_q7);
    }
    v->step = step;

    // Seamless 88-key bracketing anchor interpolation via INV_SPAN
    int z = 0, w = 0;
    if (note <= ROD_KEY[0]) {
        z = 0; w = 0;
    } else if (note >= ROD_KEY[RODS - 1]) {
        z = RODS - 1; w = 0;
    } else {
        while (z < RODS - 2 && note >= ROD_KEY[z + 1]) ++z;
        w = (note - ROD_KEY[z]) * (int)INV_SPAN[z];
        if (w > 32767) w = 32767;
    }
    int off0 = note - ROD_KEY[z];
    int cl0 = off0 < -12 ? -12 : off0 > 12 ? 12 : off0;
    int off1 = w ? (note - ROD_KEY[z + 1]) : cl0;
    int cl1 = off1 < -12 ? -12 : off1 > 12 ? 12 : off1;
    v->key = z;
    v->key_w = w;
    v->note = note;
    const Rod& r0 = ROD[br][z];
    const Rod& r1 = w ? ROD[br][z + 1] : r0;

    int s = velocity >> 16, at = 0, part = 0;
    while (at < 3 && s > STRENGTH[at + 1]) ++at;
    if (s > STRENGTH[at]) { part = ((s - STRENGTH[at]) * PER_STRENGTH[at]) >> 8; if (part > 32767) part = 32767; }

    int rr_spd = 4096, rr_tc = 4096;
    if (par.human) {
        rr_spd = 4096 + (((int)((rng >> 12) & 63) - 32) * 3) / 2;
        rr_tc  = 4096 + (((int)((rng >> 4) & 63) - 32) * 5) / 2;
    }

    int bark_d = par.bark - 60;
    int bark_drv = 4096 + bark_d * (bark_d >= 0 ? 52 : 31);
    int bark_y0  = 4096 + bark_d * (bark_d >= 0 ? 36 : 19);
    int bell_d = par.bell - 55;
    int bell_m = bell_d >= 0 ? (4096 + bell_d * 140) : (4096 + bell_d * 74);
    if (bell_m < 0) bell_m = 0;

    int drv = scale12_fast(scale12_fast(bs.drv_mul, bark_drv), rr_spd);
    if (drv > 24576) drv = 24576;
    int v_q12 = velocity >> 19; if (v_q12 < 0) v_q12 = 0; else if (v_q12 > 4096) v_q12 = 4096;
    int v_hi = v_q12 - 2350;
    int ff_q12 = v_hi > 0 ? ((v_hi * v_hi) >> 9) : 0;

    int nk_g = note < 12 ? 12 : note > 120 ? 120 : note;
    int kg_eq = scale12_fast(KEY_GAIN[br][nk_g - 12], bs.eq_gain);

    int pm0 = scale12_fast(SHIFT[12 - cl0] >> 2, rr_tc);
    int pm1 = scale12_fast(SHIFT[12 - cl1] >> 2, rr_tc);
    if (pm0 < 1024) pm0 = 1024; else if (pm0 > 16384) pm0 = 16384;
    if (pm1 < 1024) pm1 = 1024; else if (pm1 > 16384) pm1 = 16384;

    bool live = same_key_restrike && par.human;
    bool was_damped = v->let != 0;
    if (live) {
        if (was_damped) {
            v->rod.x >>= 3;
            v->rod.y >>= 3;
        } else {
            v->rod.x = (v->rod.x * 5) >> 4;
            v->rod.y = (v->rod.y * 5) >> 4;
        }
        v->steal = 0;
    } else {
        v->rod.x = v->rod.y = 0;
        v->steal = v->last;
    }

    int rod0 = scale12_fast(between(r0.rod, at, part), pm0);
    int rod1 = w ? scale12_fast(between(r1.rod, at, part), pm1) : rod0;
    v->rod.push = scale12_fast(lerp15(rod0, rod1, w), drv) << 1;

    int sw0 = between(r0.swing, at, part);
    int sw1 = w ? between(r1.swing, at, part) : sw0;
    int sw = scale12_fast(lerp15(sw0, sw1, w), drv);
    if (live && !was_damped) sw += (v->swing >> 2);
    v->swing = sw > 0x1fffffff ? 0x1fffffff : sw;

    v->at = 0;
    int pc0 = scale12_fast(between(r0.pace, at, part), pm0);
    int pc1 = w ? scale12_fast(between(r1.pace, at, part), pm1) : pc0;
    int pc = lerp15(pc0, pc1, w);
    v->pace = (u32)(pc < 4096 ? 4096 : pc);

    // Pre-dipole body/frame modes (0..5)
    for (int i = 0; i < BODY_END; ++i) {
        Part& p = v->part[i];
        if (live && !was_damped) { p.x >>= 2; p.y >>= 2; }
        else { p.x = p.y = 0; }
        int pv0 = scale12_fast(between(r0.push[i], at, part), pm0);
        int pv1 = w ? scale12_fast(between(r1.push[i], at, part), pm1) : pv0;
        int pv = scale12_fast(lerp15(pv0, pv1, w), drv);
        p.push = (pv > 128 || pv < -128) ? pv : 0;
        p.lose = lerp15(r0.lose[i], r1.lose[i], w);
    }
    v->part[KNOCK].x = v->part[KNOCK].y = v->part[KNOCK].push = 0;

    // Harmonic-subtracted inharmonic attack residual (nearest anchor, 2 velocity layers mp/f, zero comb!)
    int z_res = (w >= 16384 && z < RODS - 1) ? (z + 1) : z;
    int vel_midi = velocity >> 24;
    int layer = vel_midi >= 74 ? 1 : 0;
    const ResZone& rz = RES_ZONE[br][z_res][layer];
    int rg0 = between(r0.res_gain, at, part);
    int rg1 = w ? between(r1.res_gain, at, part) : rg0;
    int rg = scale12_fast(scale12_fast(scale12_fast(lerp15(rg0, rg1, w), bell_m), bs.bell_mul), kg_eq);
    int dsemi = note - ROD_KEY[z_res];
    if (dsemi < -6) dsemi = -6; else if (dsemi > 6) dsemi = 6;
    int r_step = scale12_fast((int)rz.rate_q16, RES_PITCH[dsemi + 6]);
    u32 r_pos = 0u;
    if (par.human) {
        u32 kh_b = (u32)(note * 2246822519u + (u32)br * 3266489917u);
        int key_sp = 4096 + ((((int)((kh_b >> 22) & 255) - 128) * 48) >> 7); // +-1.2% per-key tuning spring
        int rr_sp  = 4096 + (((int)((rng >> 16) & 63) - 32) * (same_key_restrike ? 2 : 1));
        int rr_gn  = 4096 + (((int)((rng >> 8)  & 63) - 32) * (same_key_restrike ? 14 : 8));
        r_step = scale12_fast(scale12_fast(r_step, key_sp), rr_sp);
        rg = scale12_fast(rg, rr_gn);
        r_pos = (u32)((rng >> 2) & 3u) << 16;
    }
    if (rg > 256 && rz.len > 4u) {
        v->res_off = rz.off;
        v->res_len = (u32)rz.len;
        v->res_pos = r_pos;
        v->res_step = (u32)(r_step < 4096 ? 4096 : r_step);
        v->res_g = rg;
        v->res_env = 32767;
    } else {
        v->res_len = 0;
    }

    v->tick = 0;
    v->noise = par.human ? (22222u ^ rng) : (22222u + (step >> 7));
    v->nz_lp = v->nz_hp = v->nramp = 0;

    int side_raw = lerp15(r0.side, r1.side, w);
    v->side = scale12_fast(scale12_fast(side_raw, bs.y0_mul), bark_y0);
    v->lin_h1 = (int)bs.lin_h1;
    int c2 = lerp15(r0.c2, r1.c2, w);
    if (bark_d > 0) c2 = scale12_fast(c2, 4096 + bark_d * 30);
    v->c2 = c2 > 32767 ? 32767 : c2 < -32768 ? -32768 : c2;
    int c3 = lerp15(r0.c3, r1.c3, w);
    v->c3 = c3 > 32767 ? 32767 : c3 < -32768 ? -32768 : c3;
    v->tilt = lerp15(r0.tilt, r1.tilt, w);
    int ls = scale12_fast(lerp15(r0.lose_still, r1.lose_still, w), bs.d0_mul);
    v->lose_still = ls > 30000 ? 30000 : ls < 1 ? 1 : ls;
    int ll = lerp15(r0.lose_loud, r1.lose_loud, w);
    v->lose_loud = ll > 32767 ? 32767 : ll < 0 ? 0 : ll;

    if (note >= 89) {
        v->damp_rod = 0; v->damp_part = 0;
    } else {
        v->damp_rod = lerp15(r0.damp_rod, r1.damp_rod, w);
        v->damp_part = lerp15(r0.damp_part, r1.damp_part, w);
    }

    int rr_init = bs.atk_punch > 0 ? scale12_fast(v_q12, bs.atk_punch) : 0;
    v->roar = rr_init > 6144 ? 6144 : rr_init;
    v->has_bend = ((r0.bend[0] | r0.bend[8] | r0.bend[17]) | (r1.bend[0] | r1.bend[8] | r1.bend[17])) != 0;

    int g0 = times15(between(r0.gain, at, part), SHIFT[cl0 + 12]);
    int gd = r0.gain_down;
    int g_base;
    if (w) {
        int g1 = times15(between(r1.gain, at, part), SHIFT[cl1 + 12]);
        int gd1 = r1.gain_down;
        if (gd1 < gd) { g0 >>= (gd - gd1); gd = gd1; }
        else if (gd < gd1) { g1 >>= (gd1 - gd); }
        g_base = lerp15(g0, g1, w);
    } else {
        g_base = g0;
    }
    g_base = scale12_fast(g_base, kg_eq);
    if (ff_q12 > 0 && bs.ff_comp > 0) {
        int cmp = 4096 - scale12_fast(ff_q12 > 4096 ? 4096 : ff_q12, bs.ff_comp);
        if (cmp < 1638) cmp = 1638;
        g_base = scale12_fast(g_base, cmp);
    }
    if (bark_d != 0) {
        int bark_comp = bark_d > 0 ? (4096 - bark_d * 18) : (4096 - bark_d * 14);
        if (bark_comp < 2600) bark_comp = 2600;
        g_base = scale12_fast(g_base, bark_comp);
    }
    v->gain_down = gd - 1;
    while (g_base > 32767) { g_base >>= 1; --v->gain_down; }
    while (v->gain_down < 0) { g_base = g_base > 16383 ? 16383 : g_base; g_base <<= 1; ++v->gain_down; }
    v->gain = g_base;

    int ra = scale12_fast(scale12_fast(120000 + (s * 2), bs.kn_mul), bs.eq_gain);
    if (ra > 145000) ra = 145000;
    v->rel_amp = note >= 60 ? (ra >> 1) : ra;
    v->rel_buzz = bs.rel_buzz;

    const int* fld = FIELD[br];
    if (!live) {
        v->prev_y = 0;
        v->before = field(fld, v->side);
        for (int i = 0; i < EQS; ++i) v->eq[i][0] = v->eq[i][1] = 0;
        v->still = v->tlp = v->fuzz_lp = v->slow_last = 0;
    } else {
        int y0 = warp_rod(v->rod.x, v->c2, v->c3);
        v->prev_y = y0;
        v->before = field(fld, y0 + v->side);
    }
    v->let = 0; v->damp_ramp = 0; v->sounding = 1; tune(v);
}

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

    // ToneWerk-grade 2-stage damper release (skipped on undamped 88-key top extension >= F6)
    if (ends && !v->let && v->damp_rod > 0) {
        v->let = 1;
        v->damp_ramp = 0;
        if (v->part[KNOCK].push == 0 && v->rel_amp > 1000 && v->swing > 0x00180000) {
            Part& kp = v->part[KNOCK];
            int nk = v->note < 28 ? 28 : v->note > 96 ? 96 : v->note;
            u32 thump_hz = (u32)(74 + (((nk - 28) * 78) >> 6));
            kp.x = 0;
            kp.y = v->rel_amp;
            kp.push = v->rel_amp;
            kp.t = turn_of(thump_hz * 97391u);
            kp.lose = REL_LOSE;
        }
        if (par.human && v->tick < 400 && v->swing > 0x00400000 && v->rel_buzz > 0) {
            int bz = scale12_fast(v->swing >> 11, v->rel_buzz);
            if (bz > 160000) bz = 160000;
            v->tick = bz;
            v->nramp = 0;
        }
    }

    const BreedSpec& bs = BREED_SPEC[v->breed];
    int a = v->swing, lose = v->lose_still + (times15(a, v->lose_loud) >> 11);
    int damp_part = 0, damp_rod = 0;
    if (v->let) {
        if (v->damp_ramp < 100) ++v->damp_ramp;
        int d_sc = v->damp_ramp <= 1 ? 3072
                 : v->damp_ramp <= 18 ? 4096
                 : v->damp_ramp < 46 ? (4096 - ((v->damp_ramp - 18) * 112))
                 : 960;
        damp_rod = scale12_fast(v->damp_rod, d_sc);
        damp_part = scale12_fast(v->damp_part, d_sc);
    }
    if (lose > 32767) lose = 32767;
    if (damp_rod > 32767) damp_rod = 32767;

    if (v->has_bend) {
        const Rod& r0 = ROD[v->breed][v->key];
        int n = 0; u32 m = (u32)a | 1u;
        while (m < 0x40000000u && n < 15) { m <<= 1; ++n; }
        int cell = 15 - n;
        int frac = (int)((m >> 15) & 0x7fffu);
        int bend = r0.bend[cell] + times15(r0.bend[cell + 1] - r0.bend[cell], frac);
        if (v->key_w) {
            const Rod& r1 = ROD[v->breed][v->key + 1];
            int bend1 = r1.bend[cell] + times15(r1.bend[cell + 1] - r1.bend[cell], frac);
            bend = lerp15(bend, bend1, v->key_w);
        }
        u32 st2 = v->step << 1;
        v->rod.t = turn_of(bend >= 0 ? st2 + times_high(st2, (u32)bend << 12) : st2 - times_high(st2, (u32)-bend << 12));
    }

    // Auto-retire silent voices (~ -80 dB)
    if (((v->let && v->damp_ramp >= 20 && v->swing < 2048 && v->part[KNOCK].push == 0 && v->res_len == 0) ||
         (!v->let && v->age > 600u && v->swing < 2048 && v->res_len == 0)) &&
        v->tick <= 200 && v->steal == 0) {
        int la = v->last < 0 ? -v->last : v->last;
        int lr = v->lastR < 0 ? -v->lastR : v->lastR;
        if (la < 1024 && lr < 1024) {
            v->sounding = 0;
            v->last = v->lastR = 0;
            return false;
        }
    }

    // 1. Pre-dipole tine fundamental + body/frame modes (0..5) -> buf[] & mid[]
    int* mid = v->mid;
    for (u32 k = 0; k < (u32)HALF; ++k) mid[k] = 0;
    bool pushing = (v->at >> 16) < 256u;
    short *hand = v->hand, *few = hand + HALF;
    if (pushing) {
        hand_of(hand, HALF, v->at, v->pace << 1);
        hand_of(few, HALF / 4, v->at, v->pace << 3);
        push_part(&v->rod, buf, HALF, hand);
    } else if (v->let) {
        int rl = damp_rod + (lose >> 4);
        swing_part<6>(&v->rod, buf, HALF, rl > 32767 ? 32767 : rl);
    } else {
        swing_part<10>(&v->rod, buf, HALF, lose);
    }
    int* slow = v->slow;
    bool has_slow = (v->part[FRAME].push | v->part[FRAME + 1].push | v->part[FRAME + 2].push) != 0;
    if (has_slow) for (u32 k = 0; k < (u32)HALF / 4u; ++k) slow[k] = 0;
    int cull_lo = (v->swing >> 11) + 1200;
    for (int i = 0; i < BODY_END; ++i) {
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
        if (pushing) { push_part(&p, mid, HALF, hand); continue; }
        int pl = p.lose + damp_part;
        swing_part<5>(&p, mid, HALF, pl > 32767 ? 32767 : pl);
        if ((p.x < 0 ? -p.x : p.x) + (p.y < 0 ? -p.y : p.y) < cull_lo) p.push = 0;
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
    v->swing = a - (times15(a, lose) >> 5) - (v->let ? (times15(a, damp_rod) >> 1) : 0);
    if (v->swing < 0) v->swing = 0;

    // 2. Per-breed signed dipole pickup with folded fast attack punch (v->roar) & breed gain
    if (v->c2 || v->c3) warp_buf(buf, v->c2, v->c3);
    int g_eff = v->gain, gd_eff = v->gain_down;
    if (v->roar > 16) {
        g_eff = scale12_fast(g_eff, 4096 + v->roar);
        while (g_eff > 32767 && gd_eff > 0) { g_eff >>= 1; --gd_eff; }
        if (g_eff > 32767) g_eff = 32767;
        v->roar -= (v->roar >> 3) + 1;
    }
    pick_up(FIELD[v->breed], mid, buf, v->prev_y, v->before, v->side, v->lin_h1, g_eff, gd_eff);

    // 3. Release damper thud (KNOCK) & felt buzz (runs ONLY briefly on note-off!)
    if (v->part[KNOCK].push) {
        Part& kp = v->part[KNOCK];
        swing_part<5>(&kp, buf, HALF, kp.lose);
        if ((kp.x < 0 ? -kp.x : kp.x) + (kp.y < 0 ? -kp.y : kp.y) < (int)NEAR_NOTHING) kp.push = 0;
    }
    if (v->tick > 200) add_release_buzz(v, buf);

    // 4. Era body/cabinet bell EQs (0..2) -> post-bell-EQ harmonic-subtracted residual -> anti-aliasing & cab LP!
    for (int i = 0; i < EQS - 1; ++i) {
        int m1 = EQ[v->breed][i][3];
        if (m1 > 450 || m1 < -450) bell(buf, EQ[v->breed][i], v->eq[i]);
    }
    if (v->res_len) add_residual(v, buf, damp_part);
    low_still_tilt(buf, EQ[v->breed][EQS - 1], v->eq[EQS - 1], v->still, bs.still, v->tlp, v->tilt);

    // 6. Optional user FUZZ preamp saturation (+ jointly-fitted subtle core edge on '79 Mark II; continuous 0->1!)
    int fz_eff = par.fuzz + (int)bs.core_fuzz;
    if (fz_eff > 0) apply_fuzz(buf, fz_eff > 100 ? 100 : fz_eff, bs.fuzz_asym, v->fuzz_lp);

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

static inline void render_interleaved(Voice* v, u32 step, int velocity, bool begins, bool ends, const Params& par, const WagLfo* wag, int* out) {
    if (!render_core(v, step, velocity, begins, ends, par, out)) {
        for (u32 k = 0; k < (u32)(ROD_FRAMES * 2); ++k) out[k] = 0;
        return;
    }
    int gL = 32767, gR = 32767;
    if (wag && par.wag > 0) { gL = wag->gL; gR = wag->gR; }
    leave_stereo_interleaved(out, out, v->last, v->lastR, gL, gR);
}

static inline void render(Voice* v, u32 step, int velocity, bool begins, bool ends, int* out) {
    Params p = default_params(1, 0);
    render(v, step, velocity, begins, ends, p, 0, out, 0);
}
}
