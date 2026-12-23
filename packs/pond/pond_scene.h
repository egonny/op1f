// pond's picture: bulrushes in still water, the low notes' tall ones at the left. A note bends its bulrush and a ring goes
// out over the water; what it reaches moves.
//
// Each knob is a part of the pond in the knob's colour, with its name beside it as on the unit's own pages: `body` (blue)
// how far the rings go, `tail` (ochre) how tall the bulrushes stand, `drift` (grey) how far their leaves fall away, `felt`
// (red) their heads, from a hard thin spike to thick down that lets go of its seeds. While a knob turns only its part
// keeps its colour, and a pop-up at the right shows the number.
//
// Whole numbers only. It draws into its own 480 by 224 picture. Lengths are in 1/256 of a pixel, angles 1024 a circle,
// unless said. Lines are two pixels wide and stand on whole pixels wherever they are still.
#pragma once
#include "pond_sound.h"

namespace pond {

enum { WIDE = 480, TALL = 224, KEYS = 24, N = 16, RINGS = 6, PADS = 4, SEEDS = 16, GLINTS = 9, TOUCHED_MS = 1500, NAME_WIDE = 64, NAME_TALL = 16, BY_FELT = 10 /* the bulrush whose head has felt's name */ };

#define POND_565(r, g, b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
enum { BLUE = POND_565(0x4c, 0x86, 0xbd), OCHRE = POND_565(0xb8, 0x90, 0x58), GREY = POND_565(0xa8, 0xad, 0xab), RED = POND_565(0xe6, 0x3e, 0x2c),
       BLUE_LOW = POND_565(0x26, 0x40, 0x5c), OCHRE_LOW = POND_565(0x58, 0x46, 0x2e), GREY_LOW = POND_565(0x4c, 0x54, 0x56), RED_LOW = POND_565(0x72, 0x22, 0x1c),
       RED_DEEP = POND_565(0xa8, 0x2c, 0x22), RED_DARK = POND_565(0x4a, 0x18, 0x16), INK = POND_565(0x0c, 0x0c, 0x0a), STEEL = POND_565(0x8a, 0x8e, 0x90),
       PALE = POND_565(0xe0, 0xe3, 0xd2), GREEN = POND_565(0x5a, 0x82, 0x6c), GREEN_LOW = POND_565(0x18, 0x26, 0x20) };
static const u16 BRIGHT[VALUES] = {BLUE, OCHRE, GREY, RED}, LOW[VALUES] = {BLUE_LOW, OCHRE_LOW, GREY_LOW, RED_LOW};
static const char NAMES[VALUES][6] = {"BODY", "TAIL", "DRIFT", "FELT"};

struct Spot { int x, y; };
struct Ring { int x, y, age, life, reach, strength, far; };                    // age and life in ms, strength Q8, far: the crest now
struct Pad { int up, rise, tilt, turn, away, go; };                            // Q8 of a pixel; the tilt Q12 of a pixel a pixel
struct Seed { int x, y, go, rise, age; };                                      // the speeds in Q8 of a pixel a 16 ms

struct Scene {
    u16 picture[WIDE * TALL];
    Ring ring[RINGS];
    Pad pad[PADS];
    Seed seed[SEEDS];
    int lit[N];                                            // ms it still shines after a note
    int bend[N], push[N];                                  // how far each top is out, Q12 of a pixel, and how fast
    int hum[N];                                            // the stem's quick shiver after a strike
    int values[VALUES], set[VALUES], risen, touched, touched_ms, pop_ms, ready, say_loading;
    u32 clock, still_ms, dice;
    int name_wide[VALUES];
    u8 name[VALUES][NAME_WIDE * NAME_TALL];                // the names as painted once: how much of each pixel
};

static inline int wave_at(u32 angle) { return SINE[angle & 1023u]; }

static int root(u32 n) {                                   // the square root of n, Q6
    int up = 0, down = 0;
    if (n == 0) return 0;
    while (n > 262143u) { n >>= 2; ++up; }
    while (n < 65536u) { n <<= 2; ++down; }
    return (int)((u32)ROOT_FAR[n >> 8] << up) >> down;
}

static int over(int a, int b) {                            // a / b in Q16, for a no larger than b, b from 1 to 32767
    int shift = 8;
    while (b >= 512) { b >>= 1; ++shift; }
    while (b < 256) { b <<= 1; --shift; }
    int v = a * (int)INVERSE[b - 256];
    return shift >= 0 ? v >> shift : v << -shift;
}

// ---------------------------------------------------------------- painting

static inline void dab(u16* at, u32 colour, int cover) {   // cover 0 to 32
    u32 under = *at, a = (under | under << 16) & 0x07e0f81fu, b = (colour | colour << 16) & 0x07e0f81fu;
    a = (a + (((b - a) * (u32)cover) >> 5)) & 0x07e0f81fu;
    *at = (u16)(a | a >> 16);
}

// A smooth line. Each pixel row (or column) along it belongs to one piece of a longer line, so joints are not darker.
static void line(Scene* s, Spot a, Spot b, int width, u32 colour, int cover) {
    int dx = b.x - a.x, dy = b.y - a.y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    bool steep = ay > ax;
    int from = steep ? a.y : a.x, to = steep ? b.y : b.x, side = steep ? a.x : a.y, move = steep ? dx : dy, along = steep ? dy : dx;
    if (along < 0) { from = to; to = steep ? a.y : a.x; side = steep ? b.x : b.y; move = -move; along = -along; }
    if (along == 0 || along > 32767) return;
    int slope = over(move, along);                         // Q16
    int tilt = slope >> 8, half = (width * (256 + ((tilt * tilt * 105) >> 16))) >> 9;
    int most = steep ? TALL : WIDE, across = steep ? WIDE : TALL, step = steep ? 1 : WIDE;
    int i = (from + 127) >> 8, end = (to + 127) >> 8;
    if (i < 0) i = 0;
    if (end > most) end = most;
    if (i >= end) return;
    int c = side * 256 + ((i * 256 + 128 - from) * (slope >> 2) >> 6);       // Q16
    for (; i < end; ++i, c += slope) {
        int middle = c >> 8, j = (middle - half) >> 8, last = (middle + half) >> 8;
        if (j < 0) j = 0;
        if (last >= across) last = across - 1;
        u16* at = s->picture + (steep ? i * WIDE + j : j * WIDE + i);
        for (; j <= last; ++j, at += step) {
            int d = j * 256 + 128 - middle, in = half + 128 - (d < 0 ? -d : d);
            if (in <= 0) continue;
            if (in > 256) in = 256;
            if (in > 2 * half) in = 2 * half;
            dab(at, colour, (in * cover) >> 8);
        }
    }
}

static void disc(Scene* s, Spot at, int radius, u32 colour) {
    int x0 = (at.x - radius) >> 8, x1 = (at.x + radius) >> 8, y0 = (at.y - radius) >> 8, y1 = (at.y + radius) >> 8;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > WIDE - 1) x1 = WIDE - 1;
    if (y1 > TALL - 1) y1 = TALL - 1;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            int dx = (x * 256 + 128 - at.x) >> 3, dy = (y * 256 + 128 - at.y) >> 3;
            int in = radius + 128 - (root((u32)(dx * dx + dy * dy)) >> 3);
            if (in > 0) dab(s->picture + y * WIDE + x, colour, in > 256 ? 32 : in >> 3);
        }
}

static void fill(Scene* s, const Spot* p, int n, u32 colour, int cover) {
    int low = TALL << 8, high = 0;
    for (int i = 0; i < n; ++i) { if (p[i].y < low) low = p[i].y; if (p[i].y > high) high = p[i].y; }
    int y0 = low >> 8, y1 = high >> 8;
    if (y0 < 0) y0 = 0;
    if (y1 > TALL - 1) y1 = TALL - 1;
    for (int y = y0; y <= y1; ++y) {
        int cut[8], cuts = 0, at = y * 256 + 128;
        for (int i = 0; i < n; ++i) {
            Spot a = p[i], b = p[i + 1 < n ? i + 1 : 0];
            if ((a.y <= at) == (b.y <= at) || cuts == 8) continue;
            if (a.y > b.y) { Spot t = a; a = b; b = t; }
            int part = over(at - a.y, b.y - a.y), x = a.x + (((b.x - a.x) * (part >> 4)) >> 12), j = cuts++;
            for (; j > 0 && cut[j - 1] > x; --j) cut[j] = cut[j - 1];
            cut[j] = x;
        }
        for (int c = 0; c + 1 < cuts; c += 2)
            for (int x = held((cut[c] + 128) >> 8, 0, WIDE), end = held((cut[c + 1] + 128) >> 8, 0, WIDE); x < end; ++x) dab(s->picture + y * WIDE + x, colour, cover);
    }
}

// The letters: strokes on a grid of 4 by 6, corners cut, as the unit's own. A space lifts the pen.
static const char GLYPHS[][56] = {
    "A05 01 10 30 41 46/06 05/03 43", "B00 30 41 42 33 03/33 44 45 36 06 00", "D00 30 41 45 36 06 00", "E40 00 06 46/03 33", "F40 00 06/03 33",
    "G41 30 10 01 05 16 36 45 43 23", "H00 06/40 46/03 43", "I00 06", "L00 06 46", "M06 00 23 40 46", "N06 00 46 40", "O10 30 41 45 36 16 05 01 10",
    "R06 00 30 41 42 33 03/23 46", "S41 30 10 01 02 13 33 44 45 36 16 05", "T00 40/20 26", "U00 05 16 36 45 40", "Y00 23 40/23 26",
    "010 20 31 35 26 16 05 01 10", "101 10 16", "201 10 20 31 32 05 06 36", "300 30 12 22 33 35 26 16 05", "420 04 34/22 26", "530 00 02 22 33 35 26 06",
    "620 10 01 05 16 26 35 33 02", "700 30 31 16", "810 20 31 32 23 34 35 26 16 05 04 13 02 01 10/13 23", "934 23 13 02 01 10 20 31 35 26 16",
};

static int text(Scene* s, int x, int y, const char* words, int unit, int width, u32 colour, bool draw) {       // answers where it ends
    for (; *words; ++words) {
        const char* g = 0;
        for (u32 i = 0; i < sizeof GLYPHS / sizeof GLYPHS[0]; ++i) if (GLYPHS[i][0] == *words) { g = GLYPHS[i] + 1; break; }
        int widest = 0;
        if (!g) { x += unit * 3; continue; }
        Spot from = {0, 0};
        bool down = false;
        for (; *g; ++g) {
            if (*g == '/') { down = false; continue; }
            if (*g == ' ') continue;
            int gx = *g++ - '0', gy = *g - '0';
            if (gx > widest) widest = gx;
            Spot to = {x + gx * unit, y + gy * unit};
            if (down && draw) {                            // each stroke a little longer, so that corners close
                Spot a = from, b = to;
                int half = width >> 1;
                if (a.y == b.y) { if (a.x < b.x) { a.x -= half; b.x += half; } else { a.x += half; b.x -= half; } }
                else if (a.x == b.x) { if (a.y < b.y) { a.y -= half; b.y += half; } else { a.y += half; b.y -= half; } }
                line(s, a, b, width, colour, 32);
            }
            from = to;
            down = true;
        }
        x += (widest + 2) * unit + (widest == 0 ? unit >> 1 : 0);
    }
    return x;
}

static void number(char* to, int v) {                      // 0 to 100
    int n = 0, tens = 0;
    if (v >= 100) { to[n++] = '1'; v -= 100; to[n++] = '0'; }
    else { while (v >= 10) { v -= 10; ++tens; } if (tens) to[n++] = (char)('0' + tens); }
    to[n++] = (char)('0' + v);
    to[n] = 0;
}

static void box(Scene* s, int x, int y, int w, int h, u32 colour) {
    for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) if (i >= 0 && i < WIDE && j >= 0 && j < TALL) s->picture[j * WIDE + i] = (u16)colour;
}

static void span(Scene* s, int y, int from, int to, u32 colour) {                // one row, its ends smooth
    if (from < 0) from = 0;
    if (to > WIDE * 256 - 1) to = WIDE * 256 - 1;
    if (y < 0 || y >= TALL || to <= from) return;
    int x = from >> 8, end = to >> 8;
    u16* at = s->picture + y * WIDE + x;
    if (x == end) { dab(at, colour, (to - from) >> 3); return; }
    dab(at, colour, (256 - (from & 255)) >> 3);
    for (++at, ++x; x < end; ++x) *at++ = (u16)colour;
    dab(at, colour, (to & 255) >> 3);
}

static void oval(Scene* s, int x, int y, int wide, int high, u32 colour) {
    for (int row = (y - high) >> 8; row <= (y + high) >> 8; ++row) {
        int d = (row * 256 + 128 - y) >> 4, h = high >> 4;
        if (d >= h || d <= -h) continue;
        int half = (wide * (over(root((u32)(h * h - d * d)) >> 6, h) >> 4)) >> 12;
        span(s, row, x - half, x + half, colour);
    }
}

static void slab(Scene* s, int x, int y, int w, int h, int r, u32 colour) {     // a box with round corners, whole pixels
    for (int j = 0; j < h; ++j) {
        int d = j < r ? r - j : j >= h - r ? j - (h - r) + 1 : 0, in = 0;
        if (d) in = (r << 8) - (root((u32)(r * r * 4 - (2 * d - 1) * (2 * d - 1))) << 1);
        span(s, y + j, (x << 8) + in, ((x + w) << 8) - in, colour);
    }
}

static void put_name(Scene* s, int i, int x, int y, u32 colour) {
    const u8* from = s->name[i];
    int wide = s->name_wide[i];
    if (x < 0 || y < 0 || x + wide > WIDE || y + NAME_TALL > TALL) return;
    u16* at = s->picture + y * WIDE + x;
    for (int j = 0; j < NAME_TALL; ++j, at += WIDE, from += NAME_WIDE) for (int k = 0; k < wide; ++k) if (from[k]) dab(at + k, colour, from[k]);
}

// ---------------------------------------------------------------- the pond

static inline int reed_x(int i) { return REED_X[i] << 8; }
static inline int reed_foot(int i) { return REED_FOOT[i] << 8; }

static int reed_tall(const Scene* s, int i) {              // by `tail`, and by how far they have come out of the water
    int off = 100 - s->values[TAIL], whole = (6 << 8) + ((REED_TALL[i] * (122 - ((off * 7) >> 6) - ((off * off * 21) >> 12))) >> 1);  // 85 of 100 at 50, half at 0
    return (whole * (s->risen >> 2)) >> 12;
}

static inline int ring_reach(int body) { return (20 << 8) + body * 256; }        // 20 to 120 pixels

static u32 roll(Scene* s) { s->dice = s->dice * 1103515245u + 12345u; return s->dice >> 16; }

static void start_scene(Scene* s) {                        // its memory comes zeroed
    static const u8 START[VALUES] = {40, 70, 20, 55};
    for (int i = 0; i < VALUES; ++i) {
        s->values[i] = s->set[i] = START[i];
        s->name_wide[i] = held((text(s, 256, 256, NAMES[i], 512, 448, 0xffffu, true) >> 8) - 2, 0, NAME_WIDE);
        for (int y = 0; y < NAME_TALL; ++y) for (int x = 0; x < NAME_WIDE; ++x) {
            u16* at = s->picture + y * WIDE + x;
            s->name[i][y * NAME_WIDE + x] = (u8)(((*at & 31) * 33) >> 5);
            *at = 0;
        }
    }
    s->touched = -1;
    s->dice = 7;
}

static void strike(Scene* s, int key, int strength) {      // a key, 0 to 23; Q8
    int i = held((key * 171) >> 8, 0, N - 1);              // two bulrushes for three keys
    int far = (3 * 256 + (reed_tall(s, i) >> 4)) * strength >> 8;               // three pixels and more, up to twelve
    s->push[i] += (key & 1 ? -1 : 1) * ((far * REED_PUSH[i]) >> 8);
    int most = (14 * REED_PUSH[i]);
    s->push[i] = held(s->push[i], -most, most);
    s->hum[i] = strength;
    s->lit[i] = 420;
    Ring* r = &s->ring[0];
    for (int n = 0; n < RINGS; ++n) {                      // the bulrush's own ring begins again; else a free one; else the oldest
        Ring* o = &s->ring[n];
        if (o->life && o->x == reed_x(i) && o->age < 160) { r = o; break; }
        if (r->life && (!o->life || o->age > r->age)) r = o;
    }
    r->x = reed_x(i); r->y = reed_foot(i);
    r->age = 0; r->far = 0;
    r->life = 800 + s->values[BODY] * 18;
    r->reach = ring_reach(s->values[BODY]);
    r->strength = strength;
    int loose = s->values[FELT] - 45;                      // soft down lets go of some of its seeds
    for (int n = 0; n < SEEDS && loose > 0; ++n) {
        Seed* e = &s->seed[n];
        if (e->age) continue;
        loose -= 18;
        e->x = reed_x(i) + (int)(roll(s) & 1023u) - 512;
        e->y = reed_foot(i) - ((reed_tall(s, i) * 3) >> 2) - (int)(roll(s) & 2047u);
        e->go = 24 + (int)(roll(s) & 63u);
        e->rise = 60 + (int)(roll(s) & 63u);
        e->age = 1;
    }
}

static const short PAD_AT[PADS][5] = {{374, 193, 11, 587, 18}, {398, 201, 15, 391, 15}, {294, 201, 13, 848, 16}, {254, 206, 25, 98, 10}};      // far ones first: place, size, turn, how lightly it rides (Q4)

static void move_scene(Scene* s, const int* values, const int* set, u32 ms, int risen) {
    if (ms > 100u) ms = 100u;
    for (int i = 0; i < VALUES; ++i) {
        int now = held(set[i], 0, 100);
        if (s->ready && now != s->set[i]) { s->touched = i; s->touched_ms = TOUCHED_MS; }
        s->set[i] = now;
        int heard = held(values[i], 0, 100);
        if (heard != s->values[i]) s->still_ms = 100;      // an LFO's doing: drawn as well
        s->values[i] = heard;
    }
    s->ready = 1;
    s->risen = risen;
    s->clock += ms;
    if (s->touched >= 0 && (s->touched_ms -= (int)ms) <= 0) s->touched = -1;
    s->pop_ms = s->touched < 0 ? 0 : held(s->pop_ms + (int)ms, 0, 140);
    int rub = 14 + (((100 - s->values[TAIL]) * 60) >> 6);  // how soon they come to rest, Q12: half a second to over two
    for (int i = 0; i < N; ++i) {
        s->lit[i] = s->lit[i] > (int)ms ? s->lit[i] - (int)ms : 0;
        s->hum[i] = s->hum[i] > 6 ? s->hum[i] - ((s->hum[i] * (int)ms * 14) >> 12) - 1 : 0;
        if (!s->bend[i] && !s->push[i]) continue;
        for (u32 left = ms; left >= 4u; left -= 4u) {
            s->push[i] -= (s->bend[i] * REED_PULL[i] + 32768) >> 16;
            s->push[i] -= (s->push[i] * rub + 2048) >> 12;
            s->bend[i] += s->push[i];
        }
        if (s->bend[i] < 500 && s->bend[i] > -500 && s->push[i] < 40 && s->push[i] > -40) s->bend[i] = s->push[i] = 0;
    }
    for (int n = 0; n < SEEDS; ++n) {
        Seed* e = &s->seed[n];
        if (!e->age) continue;
        e->age += (int)ms;
        e->x += (e->go * (int)ms) >> 4;
        e->y -= (e->rise * (int)ms) >> 4;
        if (e->rise > -26) e->rise -= 1 + ((int)ms >> 4);  // up on the strike's breath, then slowly down
        if (e->age > 2600 || e->x > (WIDE - 4) << 8 || e->y < 1024) e->age = 0;
    }
    for (int n = 0; n < RINGS; ++n) {
        Ring* r = &s->ring[n];
        if (!r->life) continue;
        r->age += (int)ms;
        if (r->age >= r->life) { r->life = 0; continue; }
        int part = over(r->age, r->life) >> 2, left = 16384 - part, before = r->far;                                 // quick at first, then slower
        r->far = (r->reach * ((16384 - ((left * left) >> 14)) >> 4)) >> 10;
        int force = (r->strength * left) >> 14;            // what the crest passes now moves: bulrushes a little, pads a lot
        for (int i = 0; i < N; ++i) {
            int d = reed_x(i) - r->x, off = d < 0 ? -d : d;
            if (off > 256 && off > before && off <= r->far) s->push[i] += ((d > 0 ? force : -force) * REED_PUSH[i]) >> 7;
        }
        for (int p = 0; p < PADS; ++p) {
            int dx = (PAD_AT[p][0] << 8) - r->x, dy = (((PAD_AT[p][1] << 8) - r->y) * 11) >> 2, d = (root((u32)((dx >> 5) * (dx >> 5) + (dy >> 5) * (dy >> 5))) >> 1) - (PAD_AT[p][2] << 8);        // to its near edge
            if (d < 256) d = 256;
            if (d > before && d <= r->far) {
                Pad* q = &s->pad[p];
                int lift = (force * PAD_AT[p][4]) >> 4, side = dx > 0 ? lift : -lift;
                q->rise += lift * 3;
                q->turn -= (side * 3) >> 1;
                q->go += side * 2;
            }
        }
    }
    for (u32 left = ms; left >= 4u; left -= left < 8u ? left : 4u) for (int p = 0; p < PADS; ++p) {                     // they ride it out: slowly, and still after a swing or two
        Pad* q = &s->pad[p];
        q->rise -= (q->up * 9 + q->rise * 14 + 512) >> 10;
        q->up = held(q->up + ((q->rise * 5 + 64) >> 7), -900, 900);
        q->turn -= (q->tilt * 9 + q->turn * 16 + 512) >> 10;
        q->tilt = held(q->tilt + ((q->turn * 5 + 64) >> 7), -450, 450);
        q->go -= (q->away * 3 + q->go * 11 + 512) >> 10;
        q->away = held(q->away + ((q->go * 5 + 64) >> 7), -900, 900);
    }
}

static void ellipse(Scene* s, int x, int y, int wide, int width, u32 colour, int cover) {                               // as a ring on the water is seen
    int high = (wide * 93) >> 8, step = wide < (20 << 8) ? 64 : wide < (70 << 8) ? 32 : 16;
    Spot p = {x + wide, y};
    for (int a = step; a <= 1024; a += step) {
        Spot q = {x + ((wide * (wave_at((u32)a + 256u) >> 2)) >> 12), y + ((high * (wave_at((u32)a) >> 2)) >> 12)};
        line(s, p, q, width, colour, cover);
        p = q;
    }
}

static void draw_pads(Scene* s) {
    for (int n = 0; n < PADS; ++n) {
        const short* d = PAD_AT[n];
        const Pad* q = &s->pad[n];
        u32 slow = (s->clock * 164u) >> 10;
        int x = (d[0] << 8) + q->away + ((wave_at(slow + (u32)d[3]) * 300) >> 14), y = (d[1] << 8) - q->up;
        int turn = d[3] + ((wave_at(slow + (u32)d[3]) * 10) >> 14) + (q->away >> 6), wide = d[2] << 8;
        Spot p[20];
        p[0].x = x; p[0].y = y;
        for (int k = 0; k <= 18; ++k) {
            u32 a = (u32)(turn + 42 + k * 52);
            int px = (wide * (wave_at(a + 256u) >> 2)) >> 12, py = (wide * (wave_at(a) >> 2)) >> 12;
            p[k + 1].x = x + px;
            p[k + 1].y = y + ((py * 108) >> 8) + (((px >> 2) * q->tilt) >> 10);
        }
        fill(s, p, 20, GREEN_LOW, 32);                     // not see-through: the rings go under it
        for (int k = 0; k < 4; ++k) {                      // veins, to a little inside the rim
            int to = 3 + k * 5 - (k == 3);
            Spot v = {p[0].x + (((p[to].x - p[0].x) * 170) >> 8), p[0].y + (((p[to].y - p[0].y) * 170) >> 8)};
            line(s, p[0], v, 256, GREEN, 20);
        }
        for (int k = 0; k < 20; ++k) line(s, p[k], p[k + 1 < 20 ? k + 1 : 0], 448, GREEN, 32);
    }
}

// The colour of a knob's part: only the turned one keeps its own.
static inline u32 shade(const Scene* s, int knob) { return s->touched >= 0 && s->touched != knob ? LOW[knob] : BRIGHT[knob]; }

static void draw_water(Scene* s) {
    static const short AT[GLINTS][3] = {{88, 194, 17}, {150, 206, 11}, {206, 195, 21}, {330, 214, 14}, {262, 164, 9}, {352, 187, 19}, {404, 170, 13}, {440, 212, 15}, {436, 184, 10}};
    for (int n = 0; n < GLINTS; ++n) {                     // light on the water, longer and shorter
        int wide = (AT[n][2] * (22000 + wave_at((s->clock >> 3) + (u32)n * 377u))) >> 15, x = AT[n][0] + ((wave_at((s->clock >> 5) + (u32)n * 211u) * 3) >> 14);
        box(s, x - (wide >> 1), AT[n][1], wide, 1, BLUE_LOW);
    }
    for (int n = 0; n < RINGS; ++n) {
        const Ring* r = &s->ring[n];
        if (!r->life || r->far < 900) continue;
        int left = 32 - (over(r->age, r->life) >> 11), cover = (left * (150 + ((r->strength * 106) >> 8))) >> 8;
        if (cover < 3) continue;
        ellipse(s, r->x, r->y, r->far, 512, BLUE, cover);
        if (r->far > (20 << 8) && r->age * 2 < r->life) ellipse(s, r->x, r->y, r->far - (11 << 8), 384, BLUE, cover >> 1);                         // a second crest
    }
}

static int reed_at(const Scene* s, int i, int tall, int part) {                  // how far out it is at a part of its height, Q8
    int breeze = (wave_at((s->clock >> 2) + (u32)i * 70u) * (110 + s->values[DRIFT] * 6)) >> 14;
    int out = (s->bend[i] >> 4) + ((breeze * (tall >> 8)) >> 7);
    int hum = s->hum[i] ? (s->hum[i] * 2 * (wave_at(s->clock * 11u) >> 7)) >> 7 : 0;
    return ((out * ((part * part) >> 8)) >> 8) + ((hum * (wave_at((u32)part * 2u) >> 7)) >> 7);
}

static void draw_leaf(Scene* s, int i, int tall, u32 colour, Spot* tip) {        // from beside the stem at `drift` 0 to half fallen at 100
    int drift = s->values[DRIFT], side = i & 1 && i > 1 && i != N - 1 ? -1 : 1;
    int long_ = (tall * 3) >> 2, sway = (wave_at((s->clock >> 1) + (u32)i * 90u) * (40 + drift * 5)) >> 14;
    int out = side * (700 + ((drift * (tall + 7000)) >> 8)) + sway + (s->bend[i] >> 6), fall = (drift * 143) >> 7;            // Q8 of its length
    Spot a = {reed_x(i) + side * 256, reed_foot(i)}, b = a;
    for (int k = 1; k <= 5; ++k) {
        int t = k * 51, t2 = (t * t) >> 8, t3 = (t2 * t) >> 8;
        b.x = reed_x(i) + side * 256 + ((out * t2) >> 8);
        b.y = reed_foot(i) - ((long_ * (t - ((fall * t3) >> 8))) >> 8);
        line(s, a, b, 640 - k * 60, colour, 32);
        a = b;
    }
    *tip = b;
}

static void draw_reed(Scene* s, int i) {
    int tall = reed_tall(s, i), x = reed_x(i), foot = reed_foot(i), felt = s->values[FELT];
    bool lit = s->lit[i] > 0;
    if (tall < 512) return;
    u32 stem = lit ? (u32)PALE : shade(s, TAIL);
    int under = tall >> 2, away = reed_at(s, i, tall, 128);                      // what the water shows of it
    Spot w0 = {x, foot + 768}, w1 = {x + away, foot + 768 + (under >> 1)}, w2 = {x - away, foot + 768 + under};
    line(s, w0, w1, 512, OCHRE_LOW, 20);
    line(s, w1, w2, 512, OCHRE_LOW, 9);
    int spike = 768 + (tall >> 4), head = 2000 + ((tall * 46) >> 8) + felt * 6;
    if (head > (tall * 5) >> 3) head = (tall * 5) >> 3;
    if (spike > tall >> 2) spike = tall >> 2;
    int top = tall - spike, low = top - head;
    Spot a = {x, foot};
    for (int k = 1; k <= 5; ++k) {                         // the stem, up to a little into the head
        int at = ((low + 512) * k * 51) >> 8;
        Spot b = {x + reed_at(s, i, tall, over(at, tall) >> 8), foot - at};
        line(s, a, b, 512, stem, 32);
        a = b;
    }
    int x0 = x + reed_at(s, i, tall, over(low, tall) >> 8), x1 = x + reed_at(s, i, tall, over(top, tall) >> 8), x2 = x + reed_at(s, i, tall, 256);
    Spot p = {x1, foot - top + 256}, q = {x2, foot - tall};
    line(s, p, q, 384, stem, 32);
    int half = ((300 + felt * 11) * (200 + (tall >> 9))) >> 8, down = felt > 50 ? (felt - 46) >> 2 : 0;                        // half as thick as it is
    bool others = s->touched >= 0 && s->touched != FELT;
    u32 skin = lit ? (u32)RED : others ? (u32)RED_DARK : (u32)RED_DEEP, light = lit ? (u32)PALE : others ? (u32)RED_LOW : (u32)RED;
    int y0 = foot - top, y1 = foot - low, slope = over(x0 > x1 ? x0 - x1 : x1 - x0, y1 - y0 > 256 ? y1 - y0 : 257);
    if (x0 < x1) slope = -slope;
    for (int y = y0 >> 8; y <= y1 >> 8; ++y) {
        int at = y * 256 + 128, e = at - y0 < y1 - at ? at - y0 : y1 - at, w = half, c = x1 + (((at - y0) * (slope >> 4)) >> 12);
        if (e < 0) continue;
        if (e < half) { int r = half >> 2, d = (half - e) >> 2; w = root((u32)(r * r - d * d)) >> 4; }
        if (down) {                                        // fluff: a soft edge, hair by hair
            int more = 256 + ((y * 5 + i) & 3) * 90;
            int l = (c - w - more) >> 8, r = (c + w + more) >> 8;
            if (y >= 0 && y < TALL && l >= 0 && r < WIDE) { dab(s->picture + y * WIDE + l, light, down); dab(s->picture + y * WIDE + r, light, down); }
        }
        span(s, y, c - w, c + w, skin);
        if (w > 300) span(s, y, c - ((w * 5) >> 3), c - (w >> 3), light);         // where the light falls on it
    }
}

static void dot(Scene* s, int x, int y, u32 colour) { Spot at = {x, y}; disc(s, at, 832, colour); }

static void dashes(Scene* s, int x, int to, int y, u32 colour) { for (; x < to; x += 7) box(s, x, y, to - x < 4 ? to - x : 4, 1, colour); }

static void draw_names(Scene* s, Spot leaf) {              // each beside its part, and led to it
    int tall = reed_tall(s, 0), foot = REED_FOOT[0], top = foot - (tall >> 8);
    u32 c = shade(s, TAIL);                                // measured from the water to the tip
    box(s, 71, top, 2, foot - top, c);
    dot(s, 72 << 8, top << 8, c);
    dot(s, 72 << 8, foot << 8, c);
    dashes(s, 79, REED_X[0] - 3, top, c);
    put_name(s, TAIL, 24, held(((top + foot) >> 1) - 7, 0, TALL), c);

    c = shade(s, BODY);                                    // as far as a ring goes
    int reach = ring_reach(s->values[BODY]), mx = 176 << 8, my = 178 << 8;
    ellipse(s, mx, my, reach, 384, s->touched == BODY ? (u32)BLUE : (u32)BLUE_LOW, 32);
    int x = (mx - ((reach * 181) >> 8)) & ~255, y = (my + ((((reach * 93) >> 8) * 181) >> 8)) & ~255;
    box(s, 74, 212, (x >> 8) - 73, 2, c);
    box(s, (x >> 8) - 1, y >> 8, 2, 213 - (y >> 8), c);
    dot(s, x, y, c);
    put_name(s, BODY, 24, 206, c);

    c = shade(s, FELT);
    tall = reed_tall(s, BY_FELT);
    x = REED_X[BY_FELT]; y = REED_FOOT[BY_FELT] - (tall >> 8);
    box(s, x - 1, y - 24, 2, 18, c);
    box(s, x - 1, y - 24, 12, 2, c);
    put_name(s, FELT, x + 16, y - 31, c);

    c = shade(s, DRIFT);
    x = leaf.x >> 8; y = leaf.y >> 8;
    dot(s, x << 8, y << 8, c);
    if (x + 6 < 404) box(s, x + 6, y - 1, 404 - x - 6, 2, c);
    put_name(s, DRIFT, 410, y - 8, c);
}

// The pop-up, as the unit's own pages have it: the knob's name, its number, and the knob.
static void draw_pop(Scene* s) {
    static const u16 TILE[VALUES] = {POND_565(0x2c, 0x42, 0x60), POND_565(0x92, 0x6c, 0x3c), POND_565(0x6c, 0x76, 0x7a), RED};
    int i = s->touched, left = 140 - s->pop_ms, x = 396 + ((left * left * 90) >> 14), y = 14, value = s->set[i];
    slab(s, x, y, 70, 196, 6, PALE);
    slab(s, x + 5, y + 5, 60, 58, 4, TILE[i]);
    put_name(s, i, x + 35 - (s->name_wide[i] >> 1), y + 26, PALE);
    slab(s, x + 5, y + 68, 60, 40, 4, INK);
    char digits[5];
    number(digits, value);
    int unit = value == 100 ? 896 : 1024, wide = text(s, 0, 0, digits, unit, 0, 0, false) - unit * 2;
    text(s, ((x + 35) << 8) - (wide >> 1), (y + 88) * 256 - unit * 3, digits, unit, 576, PALE, true);
    int mx = (x + 35) << 8, my = (y + 168) << 8;
    oval(s, mx, my + 512, 27 << 8, 15 << 8, STEEL);
    oval(s, mx, my, 27 << 8, 15 << 8, PALE);
    u32 turn = 540u - (u32)((value * 573) >> 7);           // a mark goes round it, from the left by the front to the right
    dot(s, mx + ((21 * wave_at(turn + 256u)) >> 6), my + ((11 * wave_at(turn)) >> 6), TILE[i]);
    oval(s, mx, my, 15 << 8, 8 << 8, STEEL);
    slab(s, x + 20, y + 136, 30, 32, 0, STEEL);
    slab(s, x + 25, y + 136, 9, 38, 0, GREY);
    oval(s, mx, (y + 136) << 8, 15 << 8, 9 << 8, GREY);
    oval(s, mx, (y + 134) << 8, 11 << 8, 7 << 8, i == FELT ? (u32)RED_DEEP : (u32)TILE[i]);
    oval(s, mx, (y + 131) << 8, 11 << 8, 7 << 8, BRIGHT[i]);
}

// Whether it was drawn anew: a pond in which nothing moves but the breeze is, ten times a second.
static bool draw_scene(Scene* s, u32 ms) {
    bool moves = s->touched >= 0 || s->risen < 16384;
    for (int i = 0; i < N && !moves; ++i) moves = s->bend[i] || s->push[i] || s->lit[i];
    for (int i = 0; i < RINGS && !moves; ++i) moves = s->ring[i].life != 0;
    for (int i = 0; i < SEEDS && !moves; ++i) moves = s->seed[i].age != 0;
    for (int i = 0; i < PADS && !moves; ++i) moves = s->pad[i].up > 90 || s->pad[i].up < -90 || s->pad[i].rise > 50 || s->pad[i].rise < -50;
    s->still_ms = moves ? 100u : s->still_ms + ms;
    if (s->still_ms < 100u) return false;
    if (!moves) s->still_ms = 0;
    u32* clear = (u32*)s->picture;
    for (u32 i = 0; i < (u32)(TALL * WIDE / 2); ++i) clear[i] = 0;
    draw_water(s);
    draw_pads(s);
    Spot leaf = {0, 0}, other;
    bool there = s->risen > 12000;
    for (int near = 0; near < 2; ++near) for (int i = 0; i < N; ++i) {
        if ((REED_FOOT[i] >= 176) != (near == 1)) continue;
        int tall = reed_tall(s, i);
        if (tall > 512) draw_leaf(s, i, tall, s->touched == DRIFT || i == N - 1 ? shade(s, DRIFT) : (u32)GREY_LOW, i == N - 1 ? &leaf : &other);
        draw_reed(s, i);
    }
    for (int n = 0; n < SEEDS; ++n) {
        const Seed* e = &s->seed[n];
        if (!e->age) continue;
        Spot at = {e->x + (wave_at((u32)e->age + (u32)n * 300u) >> 5), e->y}, up = {at.x + 300, at.y - 900};
        u32 colour = e->age > 1900 ? (u32)RED_LOW : (u32)PALE;
        disc(s, at, 330, colour);
        line(s, at, up, 256, colour, 18);
    }
    if (there) draw_names(s, leaf);
    if (s->touched >= 0) draw_pop(s);
    if (s->risen == 0 && s->say_loading) text(s, 199 << 8, 126 << 8, "LOADING", 384, 384, BLUE, true);
    return true;
}

// ---------------------------------------------------------------- which key

static int string_of(u32 step, int octave) {               // the key that plays it, 0 to 23 from the left; `octave` is the keyboard's, -4 to 4
    int key = note_of(step) - 53 - 12 * octave;
    while (key < 0) key += 12;                             // not one of the keys (MIDI, a sequence): the same note of theirs
    while (key >= KEYS) key -= 12;
    return key;
}

}  // namespace pond
