// ridgeback's sound: a modelled Rhodes. A rod and the parts that shake with it, all struck by one push of the hammer, in
// front of a pickup. Whole numbers only; lengths and the pickup's sound Q24. The rod and the pickup run at 88.2 kHz, the rest at 44.1.
#pragma once
#include "ridge_rods.h"
namespace ridge {
typedef unsigned int u32;
enum { ROD_FRAMES = 128, HALF = 64, PARTS = 13, KNOCK = 12, FRAME = 2, NEAR_NOTHING = 600 };
#ifdef __bfin__
static inline int times15(int a, int b) { int y; asm("A1 = %2.L * %1.L (M, IS);\n\tA1 = A1 >>> 15;\n\t%0 = (A1 += %1.H * %2.L);" : "=W"(y) : "d"(a), "d"(b) : "A1"); return y; }
#else
static inline int times15(int a, int b) { return (int)(((long long)a * (short)b) >> 15); }
#endif
static inline u32 times_high(u32 a, u32 b) { u32 al = a & 0xffffu, ah = a >> 16, bl = b & 0xffffu, bh = b >> 16, mid = ah * bl + ((al * bl) >> 16), low = al * bh + (mid & 0xffffu); return ah * bh + (mid >> 16) + (low >> 16); }
struct Turn { int e, down; };
struct Part { int x, y, push, lose; Turn t; };
struct Voice {
    u32 sounding, step, age, noise, at, pace; int key, let, last, steal, swing, tick, n1, n2, d1, gain, still, half_was, past[6], gain_down, before, mid_last, knock_last;
    Part rod, part[PARTS]; int eq[EQS][2]; short hand[ROD_FRAMES + HALF + HALF / 4 + 4]; int mid[HALF], knock[HALF], slow[HALF / 4], slow_last;
};
// 2 sin(half the angle a sample turns; `inc`, 2^32 a circle): t.e / 2^14 >> t.down
static Turn turn_of(u32 inc) {
    u32 x = times_high(inc, 3373259426u), q = times_high(x, x) << 2, s = 1073741824u - times_high(q, 102261126u);
    s = 1073741824u - times_high(times_high(q, s) << 2, 214748365u);
    s = 1073741824u - times_high(times_high(q, s) << 2, 715827883u);
    u32 e = times_high(x, s) << 2; int down = 0;
    while (e < 0x20000000u && down < 14) { e <<= 1; ++down; }
    Turn t = { (int)((e + 0x4000u) >> 15), down };
    if (t.e > 32767) t.e = 32767;
    return t;
}
// It fades a little every sample: in steps, the pickup would hear each step as a click.
static __attribute__((noinline)) void swing_part(Part* p, int* to, u32 n, int lose, int far) {
    int x = p->x, y = p->y, e = p->t.e, d = p->t.down - 1;
    if (d >= 0) for (u32 k = n; k; --k) { x += times15(y, e) >> d; y -= (times15(x, e) >> d) + (times15(y, lose) >> far); *to++ += x; }
    else for (u32 k = n; k; --k) { x += times15(y, e) * 2; y -= (times15(x, e) * 2) + (times15(y, lose) >> far); *to++ += x; }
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
static inline int field(int y) {
    int at = y + (1 << 30);
    if (at < 0) at = 0; else if (at > 0x7fdfffff) at = 0x7fdfffff;
    const int* f = FIELD + ((at >> 21) << 1); int part = (at >> 6) & 0x7fff, s = f[1];
    return f[0] + times15(s + times15((f[3] - s) >> 1, part), part);
}
// How the field changes as the rod moves is what the pickup hears.
static __attribute__((noinline)) void pick_up(const int* mid, int* out, int& mid_last, int& was, int side, int g, int down) {
    int a = mid_last + side, before = was;
    for (u32 k = HALF; k; --k) {
        int b = *mid++ + side, now = field(out[0] + ((a + b) >> 1));
        out[0] = times15((now - before) * 64, g) >> down; before = now;
        now = field(out[1] + b);
        out[1] = times15((now - before) * 64, g) >> down; before = now; a = b; out += 2;
    }
    mid_last = a - side; was = before;
}
static __attribute__((noinline)) void add_knock(Voice* v, int lose, int* out) {
    int a = v->knock_last, tick = v->tick, n1 = v->n1, n2 = v->n2, d1 = v->d1; u32 noise = v->noise;
    for (u32 k = 0; k < (u32)HALF; ++k) {
        noise = noise * 1664525u + 1013904223u;
        int n = (int)noise >> 16, d = (n - n2) >> 1, b = v->knock[k] + times15(tick, (d + d1) >> 1);
        n2 = n1; n1 = n; d1 = d; tick -= times15(tick, lose);
        out[0] += (a + b) >> 1; out[1] += b; a = b; out += 2;
    }
    v->knock_last = a; v->tick = tick; v->n1 = n1; v->n2 = n2; v->d1 = d1; v->noise = noise;
}
// 88.2 to 44.1 kHz, what lies above 22 kHz mostly taken out.
static __attribute__((noinline)) void halve(int* b, int* past) {
    int p0 = past[0], p1 = past[1], p2 = past[2], p3 = past[3], p4 = past[4], p5 = past[5]; int* to = b;
    for (u32 k = HALF; k; --k) {
        int p6 = b[0], mid = p2 + p4, far = p0 + p6;
        p0 = p2; p1 = p3; p2 = p4; p3 = p5; p4 = p6; p5 = b[1]; b += 2;
        *to++ = (p1 >> 1) + ((mid * 9 - far) >> 5);
    }
    past[0] = p0; past[1] = p1; past[2] = p2; past[3] = p3; past[4] = p4; past[5] = p5;
}
static __attribute__((noinline)) void bell(int* b, const int* c, int* s) {        // Simper's filters, at 44.1 kHz
    int i1 = s[0], i2 = s[1], a1 = c[0], a2 = c[1], a3 = c[2], m1 = c[3];
    for (u32 k = HALF; k; --k) {
        int x = *b, v3 = x - i2, v1 = times15(i1, a1) + times15(v3, a2), v2 = i2 + times15(i1, a2) + times15(v3, a3);
        i1 = 2 * v1 - i1; i2 = 2 * v2 - i2;
        *b++ = x + times15(v1, m1) * 8;
    }
    s[0] = i1; s[1] = i2;
}
static __attribute__((noinline)) int low_and_still(int* b, const int* c, int* s, int still) {
    int i1 = s[0], i2 = s[1], a1 = c[0], a2 = c[1], a3 = c[2];
    for (u32 k = HALF; k; --k) {
        int x = *b, v3; still += times15(x - still, STILL); v3 = x - still - i2;
        int v1 = times15(i1, a1) + times15(v3, a2), v2 = i2 + times15(i1, a2) + times15(v3, a3);
        i1 = 2 * v1 - i1; i2 = 2 * v2 - i2; *b++ = v2;
    }
    s[0] = i1; s[1] = i2; return still;
}
static __attribute__((noinline)) int leave(const int* b, int* out, int last) {    // and back to 88.2, from the end so that it fits in place
    out += ROD_FRAMES; b += HALF; int next = b[-1], end = next;
    for (u32 k = HALF; k; --k) {
        int x = next; --b; next = k > 1u ? b[-1] : last;
        int y = x > 16777215 ? 16777215 : x < -16777215 ? -16777215 : x, z = (x + next) >> 1; z = z > 16777215 ? 16777215 : z < -16777215 ? -16777215 : z;
        *--out = y * 128; *--out = z * 128;
    }
    return end;
}
static int rod_near(u32 step, int& off) {                  // the nearest rod that was measured, and how many keys away it is
    int octave = 0, n = 0, z = 0;
    while (step >= KEY_ABOVE[11] && octave < 10) { step >>= 1; ++octave; }
    while (n < 11 && step >= KEY_ABOVE[n]) ++n;
    n += octave * 12;
    while (z < RODS - 1 && 2 * n > ROD_KEY[z] + ROD_KEY[z + 1]) ++z;
    off = n - ROD_KEY[z]; return z;
}
static inline int between(const int* five, int at, int part) { return five[at] + times15(five[at + 1] - five[at], part); }
static void tune(Voice* v) {
    const Rod& r = ROD[v->key];
    for (int i = 0; i < PARTS; ++i) {
        Part& p = v->part[i];
        if (!p.push) continue;
        if (!r.ratio[i]) { p.t.e = r.turn[i][0]; p.t.down = r.turn[i][1]; continue; }
        u32 inc; { inc = times_high(v->step, r.ratio[i] << 10); inc = inc >= (0x73000000u >> 7) ? 0u : inc << 7; }
        if (inc) p.t = turn_of(inc); else p.push = p.x = p.y = 0;
    }
}
static void strike(Voice* v, u32 step, int velocity) {
    int off; v->key = rod_near(step, off); v->step = step; v->steal = v->last;
    const Rod& r = ROD[v->key]; int s = velocity >> 16, at = 0, part = 0;
    while (at < 3 && s > STRENGTH[at + 1]) ++at;
    if (s > STRENGTH[at]) { part = ((s - STRENGTH[at]) * PER_STRENGTH[at]) >> 8; if (part > 32767) part = 32767; }
    for (int i = 0; i < PARTS; ++i) { Part& p = v->part[i]; p.x = p.y = 0; p.push = between(r.push[i], at, part); p.lose = r.lose[i]; }
    v->part[KNOCK].y = v->part[KNOCK].push;
    v->rod.x = v->rod.y = 0; v->rod.push = between(r.rod, at, part); v->swing = between(r.swing, at, part);
    v->at = 0; v->pace = (u32)between(r.pace, at, part);
    v->tick = between(r.tick, at, part); v->noise = 22222u + (step >> 7); v->n1 = v->n2 = v->d1 = 0;
    off = off < -12 ? -12 : off > 12 ? 12 : off;
    int g = times15(between(r.gain, at, part), SHIFT[off + 12]); v->gain_down = r.gain_down - 1; while (g > 32767) { g >>= 1; --v->gain_down; }
    while (v->gain_down < 0) { g = g > 16383 ? 16383 : g; g <<= 1; ++v->gain_down; }
    v->gain = g; v->before = field(r.side); v->mid_last = v->knock_last = 0;
    for (int i = 0; i < EQS; ++i) v->eq[i][0] = v->eq[i][1] = 0;
    for (int i = 0; i < 6; ++i) v->past[i] = 0;
    v->still = v->half_was = v->slow_last = 0;
    v->let = 0; v->sounding = 1; tune(v);
}
static void render(Voice* v, u32 step, int velocity, bool begins, bool ends, int* out) {
    if (begins) { v->age = 0; v->sounding = 0; }
    ++v->age;
    if (step) {
        u32 d = step > v->step ? step - v->step : v->step - step;
        if (v->age < 12u && (!v->sounding || d > v->step >> 7)) strike(v, step, velocity);      // the unit's pitch may settle a few blocks late
        else if (d && v->sounding) { v->step = step; tune(v); }
    }
    for (u32 k = 0; k < (u32)ROD_FRAMES; ++k) out[k] = 0;
    if (!v->sounding || !step) return;
    if (ends) v->let = 1;
    const Rod& r = ROD[v->key];
    int a = v->swing, lose = r.lose_still + (times15(a, r.lose_loud) >> 13), n = 0;             // loud notes fade faster
    if (v->let) lose += DAMPED_ROD;
    if (lose > 32767) lose = 32767;
    u32 m = (u32)a | 1u; while (m < 0x40000000u && n < 15) { m <<= 1; ++n; }                    // and the magnet pulls their pitch
    int cell = 15 - n, bend = r.bend[cell] + times15(r.bend[cell + 1] - r.bend[cell], (int)((m >> 15) & 0x7fffu));
    v->rod.t = turn_of(bend >= 0 ? step + times_high(step, (u32)bend << 12) : step - times_high(step, (u32)-bend << 12));
    int *mid = v->mid, *kn = v->knock; for (u32 k = 0; k < (u32)HALF; ++k) mid[k] = kn[k] = 0;
    bool pushing = (v->at >> 16) < 256u;
    short *all = v->hand, *hand = all + ROD_FRAMES, *few = hand + HALF;                          // the push, at each of the three speeds
    if (pushing) { hand_of(all, ROD_FRAMES, v->at, v->pace); hand_of(few, HALF / 4, v->at, v->pace << 3); for (u32 k = 0; k < (u32)HALF; ++k) hand[k] = all[2 * k]; push_part(&v->rod, out, ROD_FRAMES, all); } else swing_part(&v->rod, out, ROD_FRAMES, lose, 11);
    int* slow = v->slow; for (u32 k = 0; k < (u32)HALF / 4u; ++k) slow[k] = 0;
    for (int i = 0; i < PARTS; ++i) {
        Part& p = v->part[i];
        if (!p.push) continue;
        if (i >= FRAME && i < FRAME + 7) {               // the frame's slow tones: a quarter of the steps, a line between them
            if (pushing) push_part(&p, slow, HALF / 4, few); else swing_part(&p, slow, HALF / 4, p.lose + (v->let ? (int)DAMPED * 4 : 0), 5);
            continue;
        }
        if (pushing && i != KNOCK) { push_part(&p, mid, HALF, hand); continue; }
        swing_part(&p, i == KNOCK ? kn : mid, HALF, p.lose + (v->let ? (int)DAMPED : 0), 5);
        if ((p.x < 0 ? -p.x : p.x) + (p.y < 0 ? -p.y : p.y) < (i == KNOCK ? 400 : (int)NEAR_NOTHING)) p.push = 0;
    }
    { int a0 = v->slow_last; int* m = mid; for (u32 k = 0; k < (u32)HALF / 4u; ++k) { int b0 = slow[k], up = (b0 - a0) >> 2; m[0] += a0 + up; m[1] += a0 + 2 * up; m[2] += b0 - up; m[3] += b0; m += 4; a0 = b0; } v->slow_last = a0; }
    if (pushing) v->at += v->pace << 7;
    v->swing = a - (times15(a, lose) >> 5);
    pick_up(mid, out, v->mid_last, v->before, r.side, v->gain, v->gain_down);
    if (v->tick > 200 || v->part[KNOCK].push || v->knock_last) add_knock(v, r.tick_lose, out);
    halve(out, v->past);
    for (int i = 0; i < EQS - 1; ++i) bell(out, EQ[i], v->eq[i]);
    v->still = low_and_still(out, EQ[EQS - 1], v->eq[EQS - 1], v->still);
    int st = v->steal;                                     // what the voice's last note left off at fades out
    if (st) { for (u32 k = 0; k < (u32)HALF; ++k) { out[k] += st; st -= (st >> 5) + (st > 0 ? 1 : st < 0 ? -1 : 0); } v->steal = st; }
    v->last = leave(out, out, v->last);
}
}
