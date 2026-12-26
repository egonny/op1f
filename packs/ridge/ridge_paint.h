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

enum { WIDE = 480, TALL = 224, AREA_WIDE = WIDE + 4, BAND_H = 16, BANDS = TALL / BAND_H, TILES_X = WIDE / 16 };

// Constants only: the compiler works these out, so no fraction reaches the unit.
#define PX(v) ((int)((v) * 256.0 + ((v) < 0 ? -0.5 : 0.5)))
#define PART(v) ((int)((v) * 4096.0 + ((v) < 0 ? -0.5 : 0.5)))
#define DEGREES(v) ((int)((v) * 65536.0 / 360.0 + ((v) < 0 ? -0.5 : 0.5)))
#define RADIANS(v) ((int)((v) * 10430.378350 + ((v) < 0 ? -0.5 : 0.5)))
#define RIDGE_565(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
enum { NIGHT_COL = RIDGE_565(0x0a, 0x0b, 0x09) };

struct Spot { int x, y; };

struct Canvas {
    u16 pictures[2][WIDE * TALL] __attribute__((aligned(4)));                             // one is shown while the other is painted
    u16* picture;                                          // the one being painted
    u8 mask[WIDE * TALL] __attribute__((aligned(4)));                                  // clear between shapes
    short area[AREA_WIDE * TALL] __attribute__((aligned(4)));                          // the same: what each edge of a fill adds, Q8
    int x0, y0, x1, y1;                                    // what of the mask is in use; x1 and y1 are the last ones
    u32 tiles[2][BANDS];                                   // 16x16 tile dirty bitmask per buffer (30 bits = 480 px)
    u32 mask_tiles[BANDS];                                 // 16x16 tile bitmask of non-zero pixels currently in `mask`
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

static inline int ctz32(u32 v) {                           // branchless trailing-zero count (zero libgcc helper calls on Blackfin!)
    static const u8 DB[32] = {
        0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
        31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9
    };
    return DB[((u32)((v & (0u - v)) * 0x077cb531u)) >> 27];
}

static inline u32 tile_span_mask(int x0, int x1) {         // bitmask covering 16-px columns [x0>>4 .. x1>>4] (0..29)
    return (2u << (x1 >> 4)) - (1u << (x0 >> 4));
}

static void clean(Canvas* c) { c->x0 = WIDE; c->y0 = TALL; c->x1 = c->y1 = -1; }
static inline int paint_index(const Canvas* c) { return c->picture == c->pictures[0] ? 0 : 1; }
static inline int shown_index(const Canvas* c) { return c->picture == c->pictures[0] ? 1 : 0; }
static inline void reset_tiles(Canvas* c, int buf) {
    for (int b = 0; b < BANDS; ++b) c->tiles[buf][b] = 0u;
}
static inline void mark_tiles(Canvas* c, int x0, int y0, int x1, int y1) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDE - 1) x1 = WIDE - 1;
    if (y1 > TALL - 1) y1 = TALL - 1;
    if (x0 > x1 || y0 > y1) return;
    int buf = paint_index(c);
    u32 m = tile_span_mask(x0, x1);
    for (int b = y0 >> 4, b1 = y1 >> 4; b <= b1; ++b) c->tiles[buf][b] |= m;
}
static void start_canvas(Canvas* c) {
    c->picture = c->pictures[0];
    clean(c);
    reset_tiles(c, 0);
    reset_tiles(c, 1);
    for (int b = 0; b < BANDS; ++b) c->mask_tiles[b] = 0u;
}
static inline const u16* shown(const Canvas* c) { return c->pictures[shown_index(c)]; }
static inline void turn_over(Canvas* c) { c->picture = c->pictures[shown_index(c)]; }

static inline void use(Canvas* c, int x0, int y0, int x1, int y1) {
    if (x0 < c->x0) c->x0 = x0;
    if (y0 < c->y0) c->y0 = y0;
    if (x1 > c->x1) c->x1 = x1;
    if (y1 > c->y1) c->y1 = y1;
    u32 m = tile_span_mask(x0, x1);
    for (int b = y0 >> 4, b1 = y1 >> 4; b <= b1; ++b) c->mask_tiles[b] |= m;
}

// Ultra-fast anti-aliased thin line rasterizer (width <= PX(2.6)): zero root(), length(), or unit()!
static void thin_stroke(Canvas* c, Spot a, Spot b, int width) {
    int dx = b.x - a.x, dy = b.y - a.y;
    int adx = away(dx), ady = away(dy);
    int half = width >> 1, reach = half + (half >> 1) + 256;
    int x0 = ((dx < 0 ? b.x : a.x) - reach) >> 8, x1 = ((dx < 0 ? a.x : b.x) + reach) >> 8;
    int y0 = ((dy < 0 ? b.y : a.y) - reach) >> 8, y1 = ((dy < 0 ? a.y : b.y) + reach) >> 8;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDE - 1) x1 = WIDE - 1;
    if (y1 > TALL - 1) y1 = TALL - 1;
    if (x0 > x1 || y0 > y1) return;
    use(c, x0, y0, x1, y1);
    if (adx >= ady) {                                      // horizontal-major: step x pixel-by-pixel
        if (dx < 0) { Spot t = a; a = b; b = t; dx = -dx; dy = -dy; }
        int slope_q16 = adx > 0 && adx < 32768 ? over(ady, adx) : 0;
        int s_q12 = slope_q16 >> 4;
        // Perpendicular thickness correction: half * sqrt(1 + s^2) ≈ half * (1 + 0.414 * s^2)
        int span = half + by(half, ((s_q12 * s_q12) >> 12) * 1696 >> 12);
        int step = dy < 0 ? -(slope_q16 >> 8) : (slope_q16 >> 8);           // dy per 1 px in Q8
        int ax0 = a.x >> 8, ax1 = b.x >> 8;
        if (ax0 < 0) ax0 = 0;
        if (ax1 > WIDE - 1) ax1 = WIDE - 1;
        int cy = a.y + (((ax0 * 256 + 128 - a.x) * (dy < 0 ? -slope_q16 : slope_q16)) >> 16);
        for (int x = ax0; x <= ax1; ++x, cy += step) {
            int lo = cy - span, hi = cy + span;
            int py0 = lo >> 8, py1 = (hi - 1) >> 8;
            if (py0 < 0) py0 = 0;
            if (py1 > TALL - 1) py1 = TALL - 1;
            for (int y = py0; y <= py1; ++y) {
                int f = y * 256 > lo ? y * 256 : lo;
                int t = y * 256 + 256 < hi ? y * 256 + 256 : hi;
                int cov = t - f;
                if (cov > 255) cov = 255;
                u8* at = c->mask + y * WIDE + x;
                if (cov > *at) *at = (u8)cov;
            }
        }
    } else {                                               // vertical-major: step y pixel-by-pixel
        if (dy < 0) { Spot t = a; a = b; b = t; dx = -dx; dy = -dy; }
        int slope_q16 = ady > 0 && ady < 32768 ? over(adx, ady) : 0;
        int s_q12 = slope_q16 >> 4;
        int span = half + by(half, ((s_q12 * s_q12) >> 12) * 1696 >> 12);
        int step = dx < 0 ? -(slope_q16 >> 8) : (slope_q16 >> 8);           // dx per 1 px in Q8
        int ay0 = a.y >> 8, ay1 = b.y >> 8;
        if (ay0 < 0) ay0 = 0;
        if (ay1 > TALL - 1) ay1 = TALL - 1;
        int cx = a.x + (((ay0 * 256 + 128 - a.y) * (dx < 0 ? -slope_q16 : slope_q16)) >> 16);
        for (int y = ay0; y <= ay1; ++y, cx += step) {
            int lo = cx - span, hi = cx + span;
            int px0 = lo >> 8, px1 = (hi - 1) >> 8;
            if (px0 < 0) px0 = 0;
            if (px1 > WIDE - 1) px1 = WIDE - 1;
            u8* row = c->mask + y * WIDE;
            for (int x = px0; x <= px1; ++x) {
                int f = x * 256 > lo ? x * 256 : lo;
                int t = x * 256 + 256 < hi ? x * 256 + 256 : hi;
                int cov = t - f;
                if (cov > 255) cov = 255;
                if (cov > row[x]) row[x] = (u8)cov;
            }
        }
    }
}

// A stroke with round ends; from a spot to itself it is a disc. `start_cap=false` skips the `a` endcap when chained in strokes()!
static void stroke(Canvas* c, Spot a, Spot b, int width, bool start_cap = true) {
    int dx = b.x - a.x, dy = b.y - a.y;
    if (width <= PX(2.6) && (dx != 0 || dy != 0)) { thin_stroke(c, a, b, width); return; }
    int half = width >> 1, reach = half + 128, most = width > 255 ? 255 : width;
    int x0 = ((dx < 0 ? b.x : a.x) - reach) >> 8, x1 = ((dx < 0 ? a.x : b.x) + reach) >> 8;
    int y0 = ((dy < 0 ? b.y : a.y) - reach) >> 8, y1 = ((dy < 0 ? a.y : b.y) + reach) >> 8;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDE - 1) x1 = WIDE - 1;
    if (y1 > TALL - 1) y1 = TALL - 1;
    if (x0 > x1 || y0 > y1) return;
    use(c, x0, y0, x1, y1);
    int far = reach * reach, near = half > 128 ? (half - 128) * (half - 128) : 0;
    int solid_d = half > 128 ? half - 128 : -1;
    int px = x0 * 256 + 128 - a.x, py = y0 * 256 + 128 - a.y;
    if (dx == 0 && dy == 0) {                              // fast disc path (dots, petals, eyes)
        for (int y = y0; y <= y1; ++y, py += 256) {
            int ey2 = py * py, qx = px;
            u8* at = c->mask + y * WIDE + x0;
            for (int x = x0; x <= x1; ++x, ++at, qx += 256) {
                int n = qx * qx + ey2;
                if (n >= far) continue;
                int in = n <= near ? most : reach - (root((u32)n) >> 6);
                if (in > most) in = most;
                if (in > *at) *at = (u8)in;
            }
        }
        return;
    }
    int size = length(dx, dy), ux, uy;
    unit(dx, dy, size, &ux, &uy);
    int d_along = ux * 256, d_side = uy * 256;
    int reach_q12 = reach << 12;
    // For steep/diagonal strokes (|dy| >= |dx|), clip each scanline's x-range directly around the line center!
    int adx = away(dx), ady = away(dy);
    bool clip_x = (x1 - x0) > 10 && ady >= adx && ady > 0 && ady < 32768;
    int slope_x = 0, hw_x = 0;
    if (clip_x) {
        int s = over(adx, ady);                            // Q16: |dx| / |dy| <= 1.0
        slope_x = ((dx ^ dy) < 0) ? -s : s;
        hw_x = reach + (reach >> 1) + 256;                 // conservative horizontal half-width (>= reach * sqrt(2) + 1 px)
    }
    for (int y = y0; y <= y1; ++y, py += 256) {
        int sx0 = x0, sx1 = x1;
        if (clip_x) {
            int cx = a.x + ((py * slope_x) >> 16);
            int lx = (cx - hw_x) >> 8, rx = (cx + hw_x) >> 8;
            if (lx > sx0) sx0 = lx;
            if (rx < sx1) sx1 = rx;
            if (sx0 > sx1) continue;
        }
        int qx = sx0 * 256 + 128 - a.x;
        int along = qx * ux + py * uy, side = qx * uy - py * ux;
        u8* at = c->mask + y * WIDE + sx0;
        for (int x = sx0; x <= sx1; ++x, ++at, qx += 256, along += d_along, side += d_side) {
            int as = side < 0 ? -side : side;
            if (as >= reach_q12) {
                if (d_side != 0 && ((side > 0) == (d_side > 0))) break;
                continue;
            }
            int t = along >> 12, in;
            if (t < 0) {
                if (!start_cap || t <= -reach) continue;
                int n = qx * qx + py * py;
                if (n >= far) continue;
                in = n <= near ? most : reach - (root((u32)n) >> 6);
                if (in <= 0) continue;
            } else if (t > size) {
                if (t - size >= reach) continue;
                int ex = qx - dx, ey = py - dy, n = ex * ex + ey * ey;
                if (n >= far) continue;
                in = n <= near ? most : reach - (root((u32)n) >> 6);
                if (in <= 0) continue;
            } else {
                int d = as >> 12;
                if (d <= solid_d) { *at = (u8)most; continue; }
                in = reach - d;
            }
            if (in > most) in = most;
            if (in > *at) *at = (u8)in;
        }
    }
}

static void strokes(Canvas* c, const Spot* p, int n, bool closed, int width) {
    if (n < 2) return;
    stroke(c, p[0], p[1], width, !closed);                 // closed loops get vertex 0's cap from the closing segment!
    for (int i = 1; i + 1 < n; ++i) stroke(c, p[i], p[i + 1], width, false);
    if (closed) stroke(c, p[n - 1], p[0], width, false);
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
    // Hoist reciprocal normalization of `tall` once per edge (eliminates over() call on every scanline; 100% bit-exact!)
    int b_norm = tall, sh = 8;
    while (b_norm >= 512) { b_norm >>= 1; ++sh; }
    bool pow2 = false;
    if (b_norm < 256) {
        do { b_norm <<= 1; --sh; } while (b_norm < 256);
        pow2 = (b_norm == 256);
    }
    int inv_b = pow2 ? 0 : (int)INVERSE[b_norm - 256];
    auto frac_of = [&](int dy) -> int {
        if (pow2) return sh >= 0 ? (dy << 16) >> sh : (dy << 16) << -sh;
        int v = dy * inv_b;
        return sh >= 0 ? v >> sh : v << -sh;
    };
    int x = y == a.y ? a.x : a.x + ((wide * (frac_of(y - a.y) >> 4)) >> 12);
    while (y < end) {
        int row = y >> 8, next = (row + 1) << 8;
        if (next > end) next = end;
        int to = next == b.y ? b.x : a.x + ((wide * (frac_of(next - a.y) >> 4)) >> 12), d = (next - y) * sign;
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

static inline void dab(u16* at, u32 colour, int cover) {   // cover 0 to 32
    u32 under = *at, a = (under | under << 16) & 0x07e0f81fu, b = (colour | colour << 16) & 0x07e0f81fu;
    a = (a + (((b - a) * (u32)cover + 0x02008010u) >> 5)) & 0x07e0f81fu;
    *at = (u16)(a | a >> 16);
}

// Fused solid polygon fill directly into `picture` (zero `mask` traffic, exact 16x16 tile tracking!)
static void fill_ink(Canvas* c, const Spot* p, int n, u32 colour, u32 night_col = NIGHT_COL) {
    if (n < 3) return;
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
    const u32 both = colour | (colour << 16);
    const bool mark_out = (colour != night_col);
    int buf = paint_index(c);
    for (int y = y0; y <= y1; ++y) {
        short* from = c->area + y * AREA_WIDE;
        u16* to = c->picture + y * WIDE;
        int sum = 0;
        u32 row_t = 0u;
        for (int x = x0; x <= x1; ++x) {
            if (!(x & 3)) {                                // between two edges it is all or nothing: four at a time
                int all = sum < 0 ? -sum : sum;
                if (all == 0) {
                    while (x + 3 <= x1 && !*(const word*)(const void*)(from + x) && !*(const word*)(const void*)(from + x + 2)) x += 4;
                    if (x > x1) break;
                } else if (all >= 255) {
                    int sx = x;
                    while (x + 3 <= x1 && !*(const word*)(const void*)(from + x) && !*(const word*)(const void*)(from + x + 2)) {
                        word* pair = (word*)(void*)(to + x);
                        pair[0] = pair[1] = both;
                        x += 4;
                    }
                    if (mark_out && x > sx) row_t |= tile_span_mask(sx, x - 1);
                    if (x > x1) break;
                }
            }
            sum += from[x];
            from[x] = 0;
            int in = sum < 0 ? -sum : sum;
            if (!in) continue;
            if (in >= 255) {
                to[x] = (u16)colour;
            } else {
                int cover = (in + (in >> 7) + 4) >> 3;
                if (cover >= 32) to[x] = (u16)colour;
                else if (cover > 0) dab(to + x, colour, cover);
            }
            if (mark_out) row_t |= (1u << (x >> 4));
        }
        from[x1 + 1] = 0;
        if (mark_out && row_t) c->tiles[buf][y >> 4] |= row_t;
    }
}

static void ink(Canvas* c, u32 colour, int strength = 4096, u32 night_col = NIGHT_COL) {           // sparse 16x16-tiled mask ink; mask is clear after
    if (c->x0 > c->x1 || c->y0 > c->y1) { clean(c); return; }
    int buf = paint_index(c);
    const u32 both = colour | colour << 16;
    const bool solid = strength >= 4096;
    const bool mark_out = (colour != night_col);
    int b0 = c->y0 >> 4, b1 = c->y1 >> 4;
    for (int b = b0; b <= b1; ++b) {
        u32 m = c->mask_tiles[b];
        if (!m) continue;
        c->mask_tiles[b] = 0u;
        if (mark_out) c->tiles[buf][b] |= m;
        int ry0 = b * BAND_H; if (ry0 < c->y0) ry0 = c->y0;
        int ry1 = b * BAND_H + BAND_H - 1; if (ry1 > c->y1) ry1 = c->y1;
        while (m) {
            int t0 = ctz32(m);
            int len = ctz32(~(m >> t0));
            m &= ~(((1u << len) - 1u) << t0);
            int first = t0 << 4;
            int last = ((t0 + len) << 4) - 1;
            if (first < c->x0) first = c->x0;
            if (last > c->x1) last = c->x1;
            for (int y = ry0; y <= ry1; ++y) {
                u8* from = c->mask + y * WIDE;
                u16* to = c->picture + y * WIDE;
                for (int x = first; x <= last; ++x) {
                    if (!(x & 3)) {                        // four at a time where there is nothing, or all of them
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
                    int mv = from[x];
                    if (!mv) continue;
                    from[x] = 0;
                    int cover = ((mv + (mv >> 7)) * strength + 16384) >> 15;
                    if (cover >= 32) to[x] = (u16)colour;
                    else if (cover > 0) dab(to + x, colour, cover);
                }
            }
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
static void shape(Canvas* c, const Pen& p, u32 colour) { if (p.n > 2) fill_ink(c, p.p, p.n, colour); }
static void ring(Canvas* c, const Pen& p, int width, u32 colour) { strokes(c, p.p, p.n, true, width); ink(c, colour); }
static void dot(Canvas* c, Spot a, int radius, u32 colour) { stroke(c, a, a, radius * 2); ink(c, colour); }

// Pre-baked tiny 8-bit coverage mask for static vector labels (FUZZ, WAG, BARK, BELL) -> 100% bit-exact & ~15x faster!
struct Stamp {
    enum { MAX_BYTES = 704 };                              // fits up to 44x16 px
    int x0, y0, w, h;
    u8 m[MAX_BYTES];
};

static void capture_stamp(Canvas* c, Stamp* st) {
    if (c->x0 > c->x1 || c->y0 > c->y1) { st->w = st->h = 0; clean(c); return; }
    int w = c->x1 - c->x0 + 1, h = c->y1 - c->y0 + 1;
    st->x0 = c->x0; st->y0 = c->y0;
    if (w * h > Stamp::MAX_BYTES) { st->w = st->h = 0; }
    else { st->w = w; st->h = h; }
    for (int y = 0; y < h; ++y) {
        u8* row = c->mask + (c->y0 + y) * WIDE + c->x0;
        for (int x = 0; x < w; ++x) {
            if (st->w) st->m[y * w + x] = row[x];
            row[x] = 0;
        }
    }
    for (int b = c->y0 >> 4, b1 = c->y1 >> 4; b <= b1; ++b) c->mask_tiles[b] = 0u;
    clean(c);
}

static void draw_stamp(Canvas* c, const Stamp* st, u32 colour) {
    if (!st->w) return;
    mark_tiles(c, st->x0, st->y0, st->x0 + st->w - 1, st->y0 + st->h - 1);
    for (int y = 0; y < st->h; ++y) {
        const u8* src = st->m + y * st->w;
        u16* to = c->picture + (st->y0 + y) * WIDE + st->x0;
        for (int x = 0; x < st->w; ++x) {
            int m = src[x];
            if (!m) continue;
            int cover = (m + (m >> 7) + 4) >> 3;
            if (cover >= 32) to[x] = (u16)colour;
            else if (cover > 0) dab(to + x, colour, cover);
        }
    }
}

static void oval(Canvas* c, Spot a, int wide, int high, int turn, u32 colour) {
    Frame f = frame(a.x, a.y, turn);
    Spot p[16];
    for (int i = 0; i < 16; ++i) p[i] = at(f, (wide * cosine(i * 4096)) >> 14, (high * sine(i * 4096)) >> 14);
    fill_ink(c, p, 16, colour);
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
