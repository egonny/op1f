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
enum { ROD_FRAMES = 128, HALF = 64, NEAR_NOTHING = 600 };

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

struct WagLfo { u32 phase; int gL, gR, fromL, fromR; };   // the gains at this block's end, and at its start

struct Turn { int e, down; };
struct Part { int x, y, push, lose; Turn t; };
struct Voice {
    u32 sounding, step, base_step, age, noise, strike_rng, at, pace;
    u32 res_off, res_pos, res_step, res_len;
    int res_g, res_env;
    int key, breed, note, cents, let, damp_ramp, has_bend, last, lastR, steal, swing, tick, nz_lp, nz_hp, nramp, gain, still, tlp, fuzz_lp, gain_down, before;
    int side, c2, c3, tilt, lose_still, lose_loud, damp_rod, damp_part, rel_amp, rel_buzz;
    Part rod, thud;
    int eq[EQS][2];
    short hand[HALF];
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
    // The last 7 bits of the place count too: the pickup hears differences, which for a low note are a hundredth of the swing.
    return f[0] + times15(s + times15((f[3] - s) >> 1, part), part) + (((s >> 10) * (u & 127)) >> 12);
}
// y + c2 y^2 + c3 y^3. The square takes both halves of y: with the upper one alone a soft bass note had 7 bits, and hissed.
static inline int warp_rod(int y, int c2, int c3) {
    int s = y >> 15;                                       // y stays within +-2^29, so this within 15 bits
    int y2 = times15(y, s) + ((s * (y & 0x7fff)) >> 15);
    return y + times15(y2, c2) + times15(times15(y2, s), c3) * 2;
}
static __attribute__((noinline)) void warp_buf(int* out, int c2, int c3) {
    for (u32 k = HALF; k; --k) { *out = warp_rod(*out, c2, c3); ++out; }
}
static __attribute__((noinline)) void pick_up(const int* fld, int* out, int& was, int side, int g, int down) {
    int before = was;
    for (u32 k = HALF; k; --k) {
        int now = field(fld, *out + side);
        *out++ = times15((now - before) * 32, g) >> down;
        before = now;
    }
    was = before;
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
    w->fromL = w->gL; w->fromR = w->gR;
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
static __attribute__((noinline, unused)) void leave_stereo(const int* b, int* outL, int* outR, int& lastL, int& lastR, int gL, int gR, int fromL, int fromR) {
    outL += ROD_FRAMES; outR += ROD_FRAMES; b += HALF;
    int x0 = b[-1];
    int nL = times15(x0, gL), eL = nL;
    int nR = times15(x0, gR), eR = nR;
    int rL = gL << 6, rR = gR << 6, dL = gL - fromL, dR = gR - fromR;       // the gain glides over the block's 64 samples
    for (u32 k = HALF; k; --k) {
        int cL = nL, cR = nR; --b;
        rL -= dL; rR -= dR;
        if (k > 1u) { int xv = b[-1]; nL = times15(xv, rL >> 6); nR = times15(xv, rR >> 6); }
        else { nL = lastL; nR = lastR; }
        *--outL = out_q31(cL); *--outL = out_q31((cL + nL) >> 1);
        *--outR = out_q31(cR); *--outR = out_q31((cR + nR) >> 1);
    }
    lastL = eL; lastR = eR;
}
static __attribute__((noinline, unused)) void leave_stereo_interleaved(const int* b, int* out, int& lastL, int& lastR, int gL, int gR, int fromL, int fromR) {
    out += ROD_FRAMES * 2; b += HALF;
    if (gL == 32767 && gR == 32767 && fromL == 32767 && fromR == 32767) {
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
    int rL = gL << 6, rR = gR << 6, dL = gL - fromL, dR = gR - fromR;       // the gain glides over the block's 64 samples
    for (u32 k = HALF; k; --k) {
        int cL = nL, cR = nR; --b;
        rL -= dL; rR -= dR;
        if (k > 1u) { int xv = b[-1]; nL = times15(xv, rL >> 6); nR = times15(xv, rR >> 6); }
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
static inline int between(const int* row, int at, int part) { return row[at] + times15(row[at + 1] - row[at], part); }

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
        u32 kh = (u32)(note * 2654435761u);
        int key_c_q7 = ((((int)(kh >> 24) & 255) - 128) * (br == 3 ? 25 : 48)) >> 7;
        int rr_c_q7 = (((int)((rng >> 20) & 63) - 32) * 32) >> 5;
        v->cents = key_c_q7 + rr_c_q7;
    } else v->cents = 0;

    // Every key from ROD_FIRST has settings of its own, blended by bake.py; beyond the last one its own are shifted.
    int z = note - ROD_FIRST;
    z = z < 0 ? 0 : z >= RODS ? RODS - 1 : z;
    int off = note - (ROD_FIRST + z);
    off = off < -12 ? -12 : off > 12 ? 12 : off;
    v->key = z;
    v->note = note;
    const Rod& r = ROD[br][z];
    if (par.human) v->cents += r.cents;                     // the tuning of the recorded piano
    v->step = step = apply_cents(step, v->cents);

    int s = velocity >> 16, at = 0, part = 0;
    while (at < STRENGTHS - 2 && s > STRENGTH[at + 1]) ++at;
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
    int kg_eq = bs.eq_gain;

    int pm = scale12_fast(SHIFT[12 - off] >> 2, rr_tc);
    if (pm < 1024) pm = 1024; else if (pm > 16384) pm = 16384;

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

    v->rod.push = scale12_fast(scale12_fast(between(r.rod, at, part), pm), drv) << 1;

    int sw = scale12_fast(between(r.swing, at, part), drv);
    if (live && !was_damped) sw += (v->swing >> 2);
    v->swing = sw > 0x1fffffff ? 0x1fffffff : sw;

    v->at = 0;
    int pc = scale12_fast(between(r.pace, at, part), pm);
    v->pace = (u32)(pc < 4096 ? 4096 : pc);
    v->thud.x = v->thud.y = v->thud.push = 0;

    // Harmonic-subtracted inharmonic attack residual (nearest anchor, 2 velocity layers mp/f, zero comb!)
    int vel_midi = velocity >> 24;
    const ResZone& rz = RES_ZONE[br][RES_OF[br][z]][vel_midi >= ATTACK_FROM ? 1 : 0];
    int rg = scale12_fast(scale12_fast(scale12_fast(scale12_fast(between(r.res_gain, at, part), rz.level), bell_m), bs.bell_mul), kg_eq);
    int dsemi = note - (int)rz.key;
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

    v->side = scale12_fast(scale12_fast(r.side, bs.y0_mul), bark_y0);
    int c2 = r.c2;
    if (bark_d > 0) c2 = scale12_fast(c2, 4096 + bark_d * 30);
    v->c2 = c2 > 32767 ? 32767 : c2 < -32768 ? -32768 : c2;
    v->c3 = r.c3;
    v->tilt = r.tilt;
    int ls = scale12_fast(r.lose_still, bs.d0_mul);
    v->lose_still = ls > 30000 ? 30000 : ls < 1 ? 1 : ls;
    v->lose_loud = r.lose_loud;
    v->damp_rod = note >= 89 ? 0 : r.damp_rod;              // no dampers up there
    v->damp_part = note >= 89 ? 0 : r.damp_part;

    v->has_bend = r.bend[17] != 0;
    int gd = r.gain_down;
    int g_base = times15(between(r.gain, at, part), SHIFT[off + 12]);
    g_base = scale12_fast(g_base, kg_eq);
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
        v->before = field(fld, v->side);
        for (int i = 0; i < EQS; ++i) v->eq[i][0] = v->eq[i][1] = 0;
        v->still = v->tlp = v->fuzz_lp = 0;
    } else {
        v->before = field(fld, warp_rod(v->rod.x, v->c2, v->c3) + v->side);
    }
    v->let = 0; v->damp_ramp = 0; v->sounding = 1;
    v->rod.t = turn_of(v->step << 1);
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
            v->step = apply_cents(step, v->cents);          // a bend keeps the offset its strike was given
            v->rod.t = turn_of(v->step << 1);
        }
    }
    if (!v->sounding || !step) return false;
    for (u32 k = 0; k < (u32)HALF; ++k) buf[k] = 0;

    // ToneWerk-grade 2-stage damper release (skipped on undamped 88-key top extension >= F6)
    if (ends && !v->let && v->damp_rod > 0) {
        v->let = 1;
        v->damp_ramp = 0;
        if (v->thud.push == 0 && v->rel_amp > 1000 && v->swing > 0x00180000) {
            Part& kp = v->thud;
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
        const Rod& r = ROD[v->breed][v->key];
        int n = 0; u32 m = (u32)a | 1u;
        while (m < 0x40000000u && n < 15) { m <<= 1; ++n; }
        int cell = 15 - n;
        int frac = (int)((m >> 15) & 0x7fffu);
        int bend = r.bend[cell] + times15(r.bend[cell + 1] - r.bend[cell], frac);
        u32 st2 = v->step << 1;
        v->rod.t = turn_of(bend >= 0 ? st2 + times_high(st2, (u32)bend << 12) : st2 - times_high(st2, (u32)-bend << 12));
    }

    // Auto-retire silent voices (~ -80 dB)
    if (((v->let && v->damp_ramp >= 20 && v->swing < 2048 && v->thud.push == 0 && v->res_len == 0) ||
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

    // 1. The tine
    bool pushing = (v->at >> 16) < 256u;
    if (pushing) {
        hand_of(v->hand, HALF, v->at, v->pace << 1);
        push_part(&v->rod, buf, HALF, v->hand);
    } else if (v->let) {
        int rl = damp_rod + (lose >> 4);
        swing_part<6>(&v->rod, buf, HALF, rl > 32767 ? 32767 : rl);
    } else {
        swing_part<10>(&v->rod, buf, HALF, lose);
    }
    if (pushing) v->at += v->pace << 7;
    v->swing = a - (times15(a, lose) >> 5) - (v->let ? (times15(a, damp_rod) >> 1) : 0);
    if (v->swing < 0) v->swing = 0;

    // 2. Its bend and the pickup
    if (v->c2 || v->c3) warp_buf(buf, v->c2, v->c3);
    pick_up(FIELD[v->breed], buf, v->before, v->side, v->gain, v->gain_down);

    // 3. Release damper thud (KNOCK) & felt buzz (runs ONLY briefly on note-off!)
    if (v->thud.push) {
        Part& kp = v->thud;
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

    // 5. The fuzz knob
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
    int gL = 32767, gR = 32767, fromL = 32767, fromR = 32767;
    if (wag && par.wag > 0) { gL = wag->gL; gR = wag->gR; fromL = wag->fromL; fromR = wag->fromR; }
    if (outR) leave_stereo(outL, outL, outR, v->last, v->lastR, gL, gR, fromL, fromR);
    else v->last = leave_mono(outL, outL, v->last, gL);
}

static inline void render_interleaved(Voice* v, u32 step, int velocity, bool begins, bool ends, const Params& par, const WagLfo* wag, int* out) {
    if (!render_core(v, step, velocity, begins, ends, par, out)) {
        for (u32 k = 0; k < (u32)(ROD_FRAMES * 2); ++k) out[k] = 0;
        return;
    }
    int gL = 32767, gR = 32767, fromL = 32767, fromR = 32767;
    if (wag && par.wag > 0) { gL = wag->gL; gR = wag->gR; fromL = wag->fromL; fromR = wag->fromR; }
    leave_stereo_interleaved(out, out, v->last, v->lastR, gL, gR, fromL, fromR);
}

static inline void render(Voice* v, u32 step, int velocity, bool begins, bool ends, int* out) {
    Params p = default_params(1, 0);
    render(v, step, velocity, begins, ends, p, 0, out, 0);
}
}
