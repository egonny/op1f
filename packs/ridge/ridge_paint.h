// What ridge's picture is painted with: smooth lines with round ends, smooth fills, and the unit's lettering.
//
// Whole numbers only, and no division: the unit's compiler would call helpers the unit does not have. Lengths are in 1/256
// of a pixel (Q8), fractions in 1/4096 (Q12), angles 65536 a circle.
//
// A shape is first laid into a mask, how much of each pixel it covers, and then inked in one go. Where strokes of one line
// meet, the mask keeps the larger of the two, so joints are not darker and a see-through line stays even.
#pragma once
#include "ridge_tables.h"

namespace ridge {

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef u32 __attribute__((may_alias)) word;                // several pixels at once

enum { WIDE = 480, TALL = 224, AREA_WIDE = WIDE + 4 };

// Constants only: the compiler works these out, so no fraction reaches the unit.
#define PX(v) ((int)((v) * 256.0 + ((v) < 0 ? -0.5 : 0.5)))
#define PART(v) ((int)((v) * 4096.0 + ((v) < 0 ? -0.5 : 0.5)))
#define DEGREES(v) ((int)((v) * 65536.0 / 360.0 + ((v) < 0 ? -0.5 : 0.5)))
#define RADIANS(v) ((int)((v) * 10430.378350 + ((v) < 0 ? -0.5 : 0.5)))
#define RIDGE_565(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

struct Spot { int x, y; };

struct Canvas {
    u16 pictures[2][WIDE * TALL] __attribute__((aligned(4)));                             // one is shown while the other is painted
    u16* picture;                                          // the one being painted
    u8 mask[WIDE * TALL] __attribute__((aligned(4)));                                  // clear between shapes
    short area[AREA_WIDE * TALL] __attribute__((aligned(4)));                          // the same: what each edge of a fill adds, Q8
    int x0, y0, x1, y1;                                    // what of the mask is in use; x1 and y1 are the last ones
};

static inline int held(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
static inline int away(int v) { return v < 0 ? -v : v; }
static inline int by(int v, int part) { return (v * part + 2048) >> 12; }                  // v up to 2^18
static inline int between(int a, int b, int part) { return a + by(b - a, part); }

static int sine(int turn) {                                // Q14
    int i = (turn >> 6) & 1023, f = turn & 63;
    return SINE[i] + (((SINE[i + 1] - SINE[i]) * f + 32) >> 6);
}
static inline int cosine(int turn) { return sine(turn + 16384); }

static int root(u32 n) {                                   // the square root of n, Q6
    int up = 0, down = 0;
    if (n == 0) return 0;
    if (n > 262143u) {
        if (n >= 1u << 26) { n >>= 8; up = 4; }
        if (n >= 1u << 22) { n >>= 4; up += 2; }
        while (n > 262143u) { n >>= 2; ++up; }
    } else if (n < 65536u) {
        if (n < 256u) { n <<= 8; down = 4; }
        while (n < 65536u) { n <<= 2; ++down; }
    }
    return (int)((u32)ROOT_FAR[n >> 8] << up) >> down;
}

static int over(int a, int b) {                            // a / b in Q16, for a no larger than b, b from 1 to 32767
    int shift = 8;
    while (b >= 512) { b >>= 1; ++shift; }
    if (b < 256) {
        do { b <<= 1; --shift; } while (b < 256);
        if (b == 256) return shift >= 0 ? (a << 16) >> shift : (a << 16) << -shift;          // a power of two, exactly
    }
    int v = a * (int)INVERSE[b - 256];
    return shift >= 0 ? v >> shift : v << -shift;
}

static int length(int dx, int dy) {                        // Q8 in, Q8 out
    dx = away(dx); dy = away(dy);
    if (dx < 32768 && dy < 32768) return (root((u32)(dx * dx) + (u32)(dy * dy)) + 32) >> 6;
    dx >>= 3; dy >>= 3;
    return root((u32)(dx * dx) + (u32)(dy * dy)) >> 3;
}

static void unit(int dx, int dy, int size, int* ux, int* uy) {                            // its direction, Q12
    if (size < 4) { *ux = 4096; *uy = 0; return; }
    while (size > 32767) { dx >>= 1; dy >>= 1; size >>= 1; }
    int x = over(away(dx), size) >> 4, y = over(away(dy), size) >> 4;
    *ux = dx < 0 ? -x : x;
    *uy = dy < 0 ? -y : y;
}

// ---------------------------------------------------------------- the mask

static void clean(Canvas* c) { c->x0 = WIDE; c->y0 = TALL; c->x1 = c->y1 = -1; }
static void start_canvas(Canvas* c) { c->picture = c->pictures[0]; clean(c); }
static inline const u16* shown(const Canvas* c) { return c->pictures[c->picture == c->pictures[0] ? 1 : 0]; }
static inline void turn_over(Canvas* c) { c->picture = c->pictures[c->picture == c->pictures[0] ? 1 : 0]; }

static inline void use(Canvas* c, int x0, int y0, int x1, int y1) {
    if (x0 < c->x0) c->x0 = x0;
    if (y0 < c->y0) c->y0 = y0;
    if (x1 > c->x1) c->x1 = x1;
    if (y1 > c->y1) c->y1 = y1;
}

// A stroke with round ends; from a spot to itself it is a disc.
static void stroke(Canvas* c, Spot a, Spot b, int width) {
    int dx = b.x - a.x, dy = b.y - a.y, half = width >> 1, reach = half + 128, most = width > 255 ? 255 : width;
    int x0 = ((dx < 0 ? b.x : a.x) - reach) >> 8, x1 = ((dx < 0 ? a.x : b.x) + reach) >> 8;
    int y0 = ((dy < 0 ? b.y : a.y) - reach) >> 8, y1 = ((dy < 0 ? a.y : b.y) + reach) >> 8;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDE - 1) x1 = WIDE - 1;
    if (y1 > TALL - 1) y1 = TALL - 1;
    if (x0 > x1 || y0 > y1) return;
    use(c, x0, y0, x1, y1);
    int size = length(dx, dy), ux, uy, far = reach * reach, near = half > 128 ? (half - 128) * (half - 128) : 0;
    unit(dx, dy, size, &ux, &uy);
    int px = x0 * 256 + 128 - a.x, py = y0 * 256 + 128 - a.y;
    for (int y = y0; y <= y1; ++y, py += 256) {
        int along = px * ux + py * uy, side = px * uy - py * ux, qx = px;
        u8* at = c->mask + y * WIDE + x0;
        for (int x = x0; x <= x1; ++x, ++at, qx += 256, along += ux * 256, side += uy * 256) {
            int d = away(side) >> 12, t = along >> 12, in;
            if (d >= reach) continue;
            if (t < 0 || t > size) {                       // round an end: most are far off or well inside
                if (t <= -reach || t - size >= reach) continue;
                int ex = t < 0 ? qx : qx - dx, ey = t < 0 ? py : py - dy, n = ex * ex + ey * ey;
                if (n >= far) continue;
                in = n <= near ? most : reach - (root((u32)n) >> 6);
                if (in <= 0) continue;
            } else in = reach - d;
            if (in > most) in = most;
            if (in > *at) *at = (u8)in;
        }
    }
}

static void strokes(Canvas* c, const Spot* p, int n, bool closed, int width) {
    for (int i = 0; i + 1 < n; ++i) stroke(c, p[i], p[i + 1], width);
    if (closed && n > 1) stroke(c, p[n - 1], p[0], width);
}

static void bar(Canvas* c, int left, int top, int right, int bottom) {                    // an upright box, its edges anywhere
    int x0 = held(left >> 8, 0, WIDE), x1 = held((right - 1) >> 8, -1, WIDE - 1), y0 = held(top >> 8, 0, TALL), y1 = held((bottom - 1) >> 8, -1, TALL - 1);
    if (x0 > x1 || y0 > y1) return;
    use(c, x0, y0, x1, y1);
    for (int y = y0; y <= y1; ++y) {
        int from = y * 256 > top ? y * 256 : top, to = y * 256 + 256 < bottom ? y * 256 + 256 : bottom, tall = to - from;
        for (int x = x0; x <= x1; ++x) {
            from = x * 256 > left ? x * 256 : left; to = x * 256 + 256 < right ? x * 256 + 256 : right;
            int in = (tall * (to - from)) >> 8;
            u8* at = c->mask + y * WIDE + x;
            if (in > 255) in = 255;
            if (in > *at) *at = (u8)in;
        }
    }
}

// One edge of a fill: each pixel gets the height the edge covers in it, so that a sum from the left tells what is inside.
static void edge(Canvas* c, Spot a, Spot b) {
    int sign = 1;
    if (a.y > b.y) { Spot t = a; a = b; b = t; sign = -1; }
    int tall = b.y - a.y, wide = b.x - a.x, y = a.y < 0 ? 0 : a.y, end = b.y > TALL * 256 ? TALL * 256 : b.y;
    if (y >= end || tall > 32767) return;
    int x = y == a.y ? a.x : a.x + ((wide * (over(y - a.y, tall) >> 4)) >> 12);
    while (y < end) {
        int row = y >> 8, next = (row + 1) << 8;
        if (next > end) next = end;
        int to = next == b.y ? b.x : a.x + ((wide * (over(next - a.y, tall) >> 4)) >> 12), d = (next - y) * sign;
        int l = held(x < to ? x : to, 0, WIDE * 256 - 1), r = held(x < to ? to : x, 0, WIDE * 256 - 1);
        short* at = c->area + row * AREA_WIDE;
        int i = l >> 8, last = r >> 8;
        if (i == last) {
            int right = (d * (((l + r) >> 1) - i * 256)) >> 8;
            at[i] = (short)(at[i] + d - right);
            at[i + 1] = (short)(at[i + 1] + right);
        } else {
            int before = 0;
            for (int k = i; k <= last; ++k) {
                int from = k == i ? l : k * 256, till = k == last ? r : k * 256 + 256;
                int all = k == last ? d : (d * over(till - l, r - l)) >> 16, some = all - before;
                int right = (some * (((from + till) >> 1) - k * 256)) >> 8;
                at[k] = (short)(at[k] + some - right);
                at[k + 1] = (short)(at[k + 1] + right);
                before = all;
            }
        }
        x = to;
        y = next;
    }
}

static void fill(Canvas* c, const Spot* p, int n) {
    int left = p[0].x, right = left, top = p[0].y, bottom = top;
    for (int i = 0; i < n; ++i) {
        edge(c, p[i], p[i + 1 < n ? i + 1 : 0]);
        if (p[i].x < left) left = p[i].x;
        if (p[i].x > right) right = p[i].x;
        if (p[i].y < top) top = p[i].y;
        if (p[i].y > bottom) bottom = p[i].y;
    }
    int x0 = held(left >> 8, 0, WIDE - 1), x1 = held(right >> 8, 0, WIDE - 1), y0 = held(top >> 8, 0, TALL), y1 = held(bottom >> 8, -1, TALL - 1);
    if (y0 > y1) return;
    use(c, x0, y0, x1, y1);
    for (int y = y0; y <= y1; ++y) {
        short* from = c->area + y * AREA_WIDE;
        u8* at = c->mask + y * WIDE;
        int sum = 0;
        for (int x = x0; x <= x1; ++x) {
            if (!(x & 3)) {                                // between two edges it is all or nothing: four at a time
                int all = sum < 0 ? -sum : sum;
                if (all == 0 || all >= 255) while (x + 3 <= x1 && !*(const word*)(const void*)(from + x) && !*(const word*)(const void*)(from + x + 2)) {
                    if (all) *(word*)(void*)(at + x) = 0xffffffffu;
                    x += 4;
                }
                if (x > x1) break;
            }
            sum += from[x];
            from[x] = 0;
            int in = sum < 0 ? -sum : sum;
            if (in > 255) in = 255;
            if (in > at[x]) at[x] = (u8)in;
        }
        from[x1 + 1] = 0;
    }
}

static inline void dab(u16* at, u32 colour, int cover) {   // cover 0 to 32
    u32 under = *at, a = (under | under << 16) & 0x07e0f81fu, b = (colour | colour << 16) & 0x07e0f81fu;
    a = (a + (((b - a) * (u32)cover + 0x02008010u) >> 5)) & 0x07e0f81fu;
    *at = (u16)(a | a >> 16);
}

static void ink(Canvas* c, u32 colour, int strength = 4096) {                             // the mask onto the picture; the mask is clear after
    const u32 both = colour | colour << 16;
    const bool solid = strength >= 4096;
    for (int y = c->y0, last = c->x1, first = c->x0, bottom = c->y1; y <= bottom; ++y) {
        u8* from = c->mask + y * WIDE;
        u16* to = c->picture + y * WIDE;
        for (int x = first; x <= last; ++x) {
            if (!(x & 3)) {                                // four at a time where there is nothing, or all of them
                word* four = (word*)(void*)(from + x);
                while (x + 3 <= last && !*four) { x += 4; ++four; }
                while (solid && x + 3 <= last && *four == 0xffffffffu) {
                    word* pair = (word*)(void*)(to + x);
                    pair[0] = pair[1] = both;
                    *four++ = 0;
                    x += 4;
                }
                if (x > last) break;
            }
            int m = from[x];
            if (!m) continue;
            from[x] = 0;
            int cover = ((m + (m >> 7)) * strength + 16384) >> 15;
            if (cover >= 32) to[x] = (u16)colour;
            else if (cover > 0) dab(to + x, colour, cover);
        }
    }
    clean(c);
}

// ---------------------------------------------------------------- outlines made of curves

struct Frame { int x, y, c, s, turn; };                    // something that turns: where its nought is, and how far round

static Frame frame(int x, int y, int turn) { Frame f = {x, y, cosine(turn), sine(turn), turn}; return f; }
static inline Spot at(const Frame& f, int x, int y) {
    Spot p = {f.x + ((x * f.c - y * f.s + 8192) >> 14), f.y + ((x * f.s + y * f.c + 8192) >> 14)};
    return p;
}
static Frame turned(const Frame& f, int x, int y, int turn) {                             // the same, turned further about a spot of its own
    Spot pivot = at(f, x, y);
    Frame g = frame(0, 0, f.turn + turn);
    Spot off = at(g, x, y);
    g.x = pivot.x - off.x; g.y = pivot.y - off.y;
    return g;
}

struct Pen {
    enum { MOST = 96 };
    Spot p[MOST];
    int n;
    Pen() : n(0) {}
    void to(Spot a) { if (n < MOST) p[n++] = a; }
    void to(int x, int y) { Spot a = {x, y}; to(a); }
    void quad(Spot b, Spot e, int bits = 3) {              // a curve by way of b, in 2^bits pieces
        Spot a = p[n - 1];
        int all = 1 << bits, half = 1 << (2 * bits - 1);
        for (int i = 1; i <= all; ++i) {
            int u = all - i, wa = u * u, wb = 2 * u * i, we = i * i;
            to((a.x * wa + b.x * wb + e.x * we + half) >> (2 * bits), (a.y * wa + b.y * wb + e.y * we + half) >> (2 * bits));
        }
    }
    void cubic(Spot b, Spot d, Spot e, int bits = 3) {
        Spot a = p[n - 1];
        int all = 1 << bits, half = 1 << (3 * bits - 1);
        for (int i = 1; i <= all; ++i) {
            int u = all - i, wa = u * u * u, wb = 3 * u * u * i, wd = 3 * u * i * i, we = i * i * i;
            to((a.x * wa + b.x * wb + d.x * wd + e.x * we + half) >> (3 * bits), (a.y * wa + b.y * wb + d.y * wd + e.y * we + half) >> (3 * bits));
        }
    }
};

static void line(Canvas* c, const Pen& p, int width, u32 colour, int strength = 4096) { strokes(c, p.p, p.n, false, width); ink(c, colour, strength); }
static void shape(Canvas* c, const Pen& p, u32 colour) { if (p.n > 2) { fill(c, p.p, p.n); ink(c, colour); } }
static void ring(Canvas* c, const Pen& p, int width, u32 colour) { strokes(c, p.p, p.n, true, width); ink(c, colour); }
static void dot(Canvas* c, Spot a, int radius, u32 colour) { stroke(c, a, a, radius * 2); ink(c, colour); }

static void oval(Canvas* c, Spot a, int wide, int high, int turn, u32 colour) {
    Frame f = frame(a.x, a.y, turn);
    Spot p[24];
    for (int i = 0; i < 24; ++i) p[i] = at(f, (wide * cosine(i * 2731)) >> 14, (high * sine(i * 2731)) >> 14);
    fill(c, p, 24);
    ink(c, colour);
}

// ---------------------------------------------------------------- the letters

// The unit's own letters, redrawn from its pages: strokes along their middle on a grid 18 high, a digit or a letter from a for
// each of x and y. ( before a spot makes a round corner of it. On the unit's pages a label is 10.5 pixels tall with strokes of
// 1.5, a large number 34 with strokes of 2.25.
static const char GLYPHS[][48] = {
    "A0i 0h 70 a0 hh hi/3c ec", "B09 00 (e0 (e9 09/09 (e9 (ei 0i 09", "D0i 00 (e0 (ei 0i", "Ed0 00 0i di/09 b9", "Fd0 00 0i/09 b9",
    "Ge5 (e0 (00 (0i (ei e9 79", "K00 0i/e0 e1 09 eh ei", "L00 0i ci", "R0i 00 (e0 (e9 09/79 eh ei", "U00 (0i (ei e0",
    "W00 01 4i 5i 80 90 ci di h1 h0", "Z00 d0 d1 0h 0i di",
    "305 (00 (f0 (f9 49/49 (f9 (fi (0i 0d", "4di d0 c0 0b 0c hc", "5e0 00 0d (09 (f9 (fi 0i", "68i (fi (f9 (09 (0i 8i/1b d1 d0", "700 e0 e1 4h 4i",
    "870 (f0 (f9 (09 (00 70/79 (f9 (fi (0i (09 79", "970 (00 (09 (f9 (f0 70/e7 2h 2i",
};

struct Face { int unit, width, gap; };                     // Q8 of a pixel: a step of the grid, a stroke, and from one letter's edge to the next's
static const Face LABEL = {128, PX(1.5), PX(1.8)}, NUMBER = {448, PX(2.25), PX(2.5)};

static void leg(Canvas* c, Spot a, Spot b, int width) {    // level and upright ones end square
    int half = width >> 1;
    if (a.x == b.x || a.y == b.y) bar(c, (a.x < b.x ? a.x : b.x) - half, (a.y < b.y ? a.y : b.y) - half, (a.x < b.x ? b.x : a.x) + half, (a.y < b.y ? b.y : a.y) + half);
    else stroke(c, a, b, width);
}

// x and y are the top left of the first letter, whole pixels; answers how wide it is, Q8. The colour is inked by the caller.
static int text(Canvas* c, int x, int y, const char* words, const Face& f, bool draw = true) {
    int half = f.width >> 1, left = x * 256 + half, top = y * 256 + half, round = (f.unit * 9) >> 1;
    for (; *words; ++words) {
        const char* g = 0;
        for (u32 i = 0; i < sizeof GLYPHS / sizeof GLYPHS[0]; ++i) if (GLYPHS[i][0] == *words) { g = GLYPHS[i] + 1; break; }
        if (!g) continue;
        int widest = 0, spots = 0;
        Spot a = {0, 0}, corner = {0, 0};
        bool turning = false;
        while (*g) {
            if (*g == '/') { spots = 0; ++g; continue; }
            if (*g == ' ') { ++g; continue; }
            bool bends = *g == '(';
            if (bends) ++g;
            int gx = *g <= '9' ? *g - '0' : *g - 'a' + 10, gy = g[1] <= '9' ? g[1] - '0' : g[1] - 'a' + 10;
            g += 2;
            if (gx > widest) widest = gx;
            Spot b = {left + gx * f.unit, top + gy * f.unit};
            if (draw && spots) {
                Spot from = a;
                if (turning) {                             // round the corner before, towards this one
                    from.x = corner.x + held(b.x - corner.x, -round, round);
                    from.y = corner.y + held(b.y - corner.y, -round, round);
                    Spot last = a;
                    for (int k = 1; k <= 6; ++k) {         // a quarter of a circle
                        int s = sine(k * 2731), o = 16384 - cosine(k * 2731);
                        Spot q = {a.x + (((corner.x - a.x) * s + (from.x - corner.x) * o) >> 14), a.y + (((corner.y - a.y) * s + (from.y - corner.y) * o) >> 14)};
                        stroke(c, last, q, f.width);
                        last = q;
                    }
                }
                Spot to = b;
                if (bends) { to.x = b.x + held(from.x - b.x, -round, round); to.y = b.y + held(from.y - b.y, -round, round); }
                if (to.x != from.x || to.y != from.y) leg(c, from, to, f.width);
                a = to;
            } else a = b;
            corner = b;
            turning = bends;
            ++spots;
        }
        left += widest * f.unit + f.width + f.gap;
    }
    return left - half - f.gap - x * 256;
}

}  // namespace ridge
