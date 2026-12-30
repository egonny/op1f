// blackout's page: birds on the wires between power poles, drawn for sixty frames a second.
//
// How it keeps up. The page is a list of small things (a bird, a stretch of wire between two poles, a letter), each in a
// place of its own in the list. A frame makes the list anew, compares it with the last one, and paints only the tiles of
// 16 by 16 pixels where the two differ, into a picture of its own; those tiles then go to the unit's screen, which has
// two pictures, so that each tile is sent once to either. Birds are shapes made beforehand (blackout_shapes.h), put down
// at sixteenths of a pixel.
//
// Places and sizes are in sixteenths of a pixel (Q4) unless they say otherwise. Whole numbers only, nothing divided.
#pragma once
#include "blackout_loop.h"
#include "blackout_shapes.h"

namespace blackout {

typedef signed short s16;

enum { WIDE = 480, TALL = 224, TILE = 16, ACROSS = 30, DOWN = 14 };
enum { LEFT = 34, RIGHT = 450, FLOOR = 190, CEILING = 58, VIEW_BARS = 2, WIRES = 24, FLIGHTS = 96, FALLS = 2, BEATS = 16, IN_VIEW = 9 /* beats, one of them half scrolled away */, CELLS = 24 /* a beat's wire in parts of four pulses */ };
enum { CALM_MS = TAP_MS, BACK_MS = 500, LAND_MS = 240, RETURN_MS = 500, FALL_MS = 500, LINGER_MS = 300, DARK_MS = 650, LIGHTS_MS = 300, FULL_MS = 1500, GLOW_MS = 120 /* a key hit shortly is lit this long at least */, PLUCK_MS = 700, FADE_MS = 400, PASSING = 8 /* wires strung for a moment, at most */, AIR = 9 * 16 };

struct Tint { u8 r, g, b; };
static const Tint BLUE = { 0x3d, 0x60, 0x87 }, OCHRE = { 0x8b, 0x66, 0x3c }, GREY = { 0xa1, 0xa3, 0xa5 }, RED = { 0xef, 0x3e, 0x24 }, LIGHT = { 0xcd, 0xd0, 0xc2 },
                  SLATE = { 0x5b, 0x67, 0x70 }, DIM = { 0x38, 0x3e, 0x43 }, TAG_BLUE = { 0x2c, 0x43, 0x62 }, LIT_BLUE = { 0x4d, 0x7e, 0xa9 }, BLACK = { 0, 0, 0 },
                  WIRE = { 0x42, 0x4c, 0x54 } /* slate, a little darker: they are drawn thicker than they were */,
                  AMBER = { 0xea, 0xb1, 0x4e };                                                          // what sounds now: the ochre of the knobs, lit up; nearly as bright as the birds, and yellower than HOLD

enum { THIN_WIRE = 20, FULL_WIRE = 24 };                   // how thick, Q4: the others, and the one last played
enum { NOTHING, BOX, SHAPED, SPAN, TAG, CURRENT };
enum { FLIPPED = 1 };

struct Item {                                              // 16 bytes, compared as four words
    u8 kind, id, flags, strength;                          // strength 0 to 16
    s16 x, y, w, h;
    u16 colour; s16 more;
};
typedef u32 __attribute__((may_alias)) word;

// The places in the list, each written once a frame at most, from the back of the picture to the front.
enum { POLE_PARTS = 3, AT_POLES = 0, AT_HEAD = AT_POLES + BEATS * POLE_PARTS, AT_FALLS = AT_HEAD + 2, AT_WIRES = AT_FALLS + FALLS * BEATS, AT_LIVE = AT_WIRES + WIRES * BEATS, AT_PASSING = AT_LIVE + WIRES * IN_VIEW, AT_LABELS = AT_PASSING + PASSING * (IN_VIEW + 3),
       AT_TOP = AT_LABELS + WIRES * 3, AT_WORDS = AT_TOP + 24, AT_COUNTER = AT_WORDS + 14, AT_KEYS = AT_COUNTER + 7, AT_TAG = AT_KEYS + 30,
       AT_BIRDS = AT_TAG + 10, AT_FLIGHTS = AT_BIRDS + NOTES, ITEMS = AT_FLIGHTS + FLIGHTS, SEEN = (ITEMS + 31) >> 5 };

struct Span4 { u8 x0, y0, x1, y1; };                       // the tiles a thing touches, the last ones included; x0 255: none

struct Flight { u32 from; s16 x, y, way; u8 size, dark; bool on; };
struct Wire { bool on; int y, open; u32 until; };          // y and open Q8

struct Scene {
    u16 picture[WIDE * TALL] __attribute__((aligned(4)));
    Item items[ITEMS];
    u32 seen[SEEN], held[SEEN];                            // a bit for each place: written in this frame; in use since the last
    Span4 where[ITEMS];
    u16 used[ITEMS];                                       // the places of the list with something in them
    int count, top;                                        // top: the notes looked through last time
    u32 dirty[DOWN], owed[2][DOWN];                        // tiles, a bit each: to paint; to send to each of the screen's two pictures
    bool whole[2];

    bool ready;                                            // it has been on the screen: what changes from now on moves
    int host;
    u32 ms;
    u8 there[NOTES];                                       // each note's bird was there
    u16 born[NOTES];
    u32 since[NOTES];
    u8 landing[NOTES];                                     // 1 played in, 2 come back
    Wire wires[128];
    u8 strikes[128];                                       // as counted when last looked at
    u32 struck[128], heard[128];                           // and when each was played last, and was last held
    struct { bool on; int y; u32 from; } falls[FALLS];
    Flight flights[FLIGHTS];
    int view;                                              // the pulse at the left edge, Q4
    int view_bars;
    u32 hold_count, hold_from, back_from, cleared, blackouts, cut_ms, last_now, lost, full_from;
    int hold_kind, hold_note, nerve, back_nerve, origin;
    bool dark, full;                                       // full: a note found no room just now
    u32 painted, sent;                                     // pixels, for the log
};

// ---------------------------------------------------------------- the picture

static inline u16 packed(const Tint& t) { return (u16)(((t.r >> 3) << 11) | ((t.g >> 2) << 5) | (t.b >> 3)); }
static inline u32 spread_out(u32 c) { return (c | c << 16) & 0x07e0f81fu; }
static inline void blend(u16* at, u32 ink, int cover) {    // ink spread out, cover 0 to 32
    u32 under = spread_out(*at);
    under = (under + (((ink - under) * (u32)cover) >> 5)) & 0x07e0f81fu;
    *at = (u16)(under | under >> 16);
}
// For a thin line that is nearly level. It lies now on one row of pixels, now on two, half on each; two halves are seen as
// much less light than one whole, and the line looks beaded. So a pixel covered in part gets as much as the eye needs to
// see that part (the 2.2th root), and what is put down is rounded, not cut off, which on dark colours would tint it.
static const u8 SEEN_AS[33] = { 0, 7, 9, 11, 12, 14, 15, 16, 17, 18, 19, 20, 20, 21, 22, 23, 23, 24, 25, 25, 26, 26, 27, 28, 28, 29, 29, 30, 30, 31, 31, 32, 32 };
static inline void blend_even(u16* at, u32 ink, int cover) {
    u32 under = spread_out(*at);
    under = (under + (((ink - under) * (u32)cover + 0x02008010u) >> 5)) & 0x07e0f81fu;
    *at = (u16)(under | under >> 16);
}
struct Cut { int x0, y0, x1, y1; };                        // pixels; x1 and y1 are past the end

static void paint_box(u16* picture, const Item* m, const Cut& c) {
    int l = m->x, t = m->y, r = l + m->w, b = t + m->h;
    int x0 = l >> 4, x1 = (r + 15) >> 4, y0 = t >> 4, y1 = (b + 15) >> 4;
    if (x0 < c.x0) x0 = c.x0;
    if (y0 < c.y0) y0 = c.y0;
    if (x1 > c.x1) x1 = c.x1;
    if (y1 > c.y1) y1 = c.y1;
    u32 ink = spread_out(m->colour);
    for (int y = y0; y < y1; ++y) {
        int tall = (b < (y + 1) * 16 ? b : (y + 1) * 16) - (t > y * 16 ? t : y * 16);
        u16* at = picture + y * WIDE;
        for (int x = x0; x < x1; ++x) {
            int in = ((r < (x + 1) * 16 ? r : (x + 1) * 16) - (l > x * 16 ? l : x * 16)) * tall;
            if (in >= 256 && m->strength == 16) at[x] = m->colour;
            else blend(at + x, ink, (in * m->strength + 64) >> 7);
        }
    }
}

static void paint_shape(u16* picture, const Item* m, const Cut& c) {
    const Shape* s = &SHAPE[m->id];
    int fx = m->x & 15, fy = m->y & 15, left = m->x >> 4, top = m->y >> 4, w = s->w, h = s->h, flip = m->flags & FLIPPED;
    int x0 = left < c.x0 ? c.x0 : left, y0 = top < c.y0 ? c.y0 : top, x1 = left + w + (fx ? 1 : 0), y1 = top + h + (fy ? 1 : 0);
    if (x1 > c.x1) x1 = c.x1;
    if (y1 > c.y1) y1 = c.y1;
    u32 ink = spread_out(m->colour);
    int strength = m->strength;
    for (int y = y0; y < y1; ++y) {
        int j = y - top;
        const u8* row = j < h ? COVER + s->at + j * w : 0;
        const u8* above = fy && j > 0 ? COVER + s->at + (j - 1) * w : 0;
        u16* at = picture + y * WIDE;
        for (int x = x0; x < x1; ++x) {
            int i = x - left, k = flip ? w - 1 - i : i, kb = flip ? k + 1 : k - 1, in;
            if (!(fx | fy)) in = row[k] << 8;
            else {
                bool here = i < w, before = fx && i > 0;
                int now = row ? (here ? row[k] * (16 - fx) : 0) + (before ? row[kb] * fx : 0) : 0;
                int up = above ? (here ? above[k] * (16 - fx) : 0) + (before ? above[kb] * fx : 0) : 0;
                in = now * (16 - fy) + up * fy;
            }
            if (in < 1024) continue;
            if (in >= 65000 && strength == 16) at[x] = m->colour;
            else blend(at + x, ink, ((in >> 5) * strength + 512) >> 10);
        }
    }
}

static int wires_end = RIGHT;                              // no wire is drawn from there on; the browser's small ones go further
static void paint_span(u16* picture, const Item* m, const Cut& c) {                                       // x, w: where from and how far; h: how deep it hangs
    int left = m->x >> 4, x0 = left < LEFT ? LEFT : left, x1 = left + m->w, scale = m->w > 52 ? 0 : m->w > 26 ? 1 : m->w > 13 ? 2 : 3;
    if (x1 > wires_end) x1 = wires_end;
    if (x0 < c.x0) x0 = c.x0;
    if (x1 > c.x1) x1 = c.x1;
    u32 ink = spread_out(m->colour);
    for (int x = x0; x < x1; ++x) {
        int mid = m->y * 16 + ((m->h * HANG[(x - left) << scale]) >> 4), t = mid - m->more * 8, b = mid + m->more * 8;
        int y0 = t >> 8, y1 = (b + 255) >> 8;
        if (y0 < c.y0) y0 = c.y0;
        if (y1 > c.y1) y1 = c.y1;
        for (int y = y0; y < y1; ++y) {
            int in = (b < (y + 1) << 8 ? b : (y + 1) << 8) - (t > y << 8 ? t : y << 8);
            blend_even(picture + y * WIDE + x, ink, (SEEN_AS[(in + 4) >> 3] * m->strength + 8) >> 4);
        }
    }
}

// Current in a wire: the parts of a beat's stretch that are lit, a bit each. Its item holds two times 24 of them: lit in
// w and id, and of those the ones that sound now in more and flags; strength is the stretch's length.
static inline u32 lit_of(const Item* m) { return (u32)(u16)m->w | (u32)m->id << 16; }
static inline u32 hot_of(const Item* m) { return (u32)(u16)m->more | (u32)m->flags << 16; }
static void paint_live(u16* picture, const Item* m, const Cut& c) {
    int left = m->x >> 4, x0 = left < LEFT ? LEFT : left, x1 = left + m->strength, scale = m->strength > 52 ? 0 : 1;
    if (x1 > RIGHT) x1 = RIGHT;
    if (x0 < c.x0) x0 = c.x0;
    if (x1 > c.x1) x1 = c.x1;
    const u32 bits = lit_of(m), hot = hot_of(m), ink = spread_out(m->colour), amber = spread_out(packed(AMBER));
    for (int x = x0; x < x1; ++x) {
        int i = (x - left) << scale, cell = (i * 15124) >> 16;                                           // 24 / 104
        if (!((bits >> cell) & 1u)) continue;
        int mid = m->y * 16 + ((m->h * HANG[i]) >> 4), t = mid - 256, b = mid + 256, y0 = t >> 8, y1 = (b + 255) >> 8;
        if (y0 < c.y0) y0 = c.y0;
        if (y1 > c.y1) y1 = c.y1;
        for (int y = y0; y < y1; ++y) {
            int in = (b < (y + 1) << 8 ? b : (y + 1) << 8) - (t > y << 8 ? t : y << 8);
            blend(picture + y * WIDE + x, (hot >> cell) & 1u ? amber : ink, (in + 4) >> 3);
        }
    }
}

static void paint_tag(u16* picture, const Item* m, const Cut& c) {                                       // whole pixels; more: how much of it is filled, Q4
    int x0 = m->x < c.x0 ? c.x0 : m->x, y0 = m->y < c.y0 ? c.y0 : m->y, x1 = m->x + m->w, y1 = m->y + m->h;
    int right = x1 - 1, foot = y1 - 1, full = m->x * 16 + m->more;
    if (x1 > c.x1) x1 = c.x1;
    if (y1 > c.y1) y1 = c.y1;
    u32 ink = spread_out(m->colour), lit = spread_out(packed(LIT_BLUE));
    for (int y = y0; y < y1; ++y) {
        int j = y - m->y < foot - y ? y - m->y : foot - y;
        for (int x = x0; x < x1; ++x) {
            int i = x - m->x < right - x ? x - m->x : right - x, in = i < 3 && j < 3 ? (CORNER[j * 3 + i] + 4) >> 3 : 32;
            u16* at = picture + y * WIDE + x;
            blend(at, ink, in);
            int over = full - x * 16;
            if (over > 0) blend(at, lit, over >= 16 ? in : (in * over) >> 4);
        }
    }
}

static Span4 touched(const Item* m) {
    int x0, y0, x1, y1;                                    // pixels, the last ones included
    if (m->kind == BOX) { x0 = m->x >> 4; y0 = m->y >> 4; x1 = (m->x + m->w - 1) >> 4; y1 = (m->y + m->h - 1) >> 4; }
    else if (m->kind == SHAPED) { x0 = m->x >> 4; y0 = m->y >> 4; x1 = x0 + SHAPE[m->id].w; y1 = y0 + SHAPE[m->id].h; }
    else if (m->kind == SPAN) {
        int low = m->h < 0 ? m->h : 0, high = m->h > 0 ? m->h : 0;
        x0 = m->x >> 4; x1 = x0 + m->w - 1; y0 = (m->y + low - 16) >> 4; y1 = (m->y + high + 16) >> 4;
        if (x0 < LEFT) x0 = LEFT;
        if (x1 > wires_end - 1) x1 = wires_end - 1;
    } else if (m->kind == CURRENT) {
        int low = m->h < 0 ? m->h : 0, high = m->h > 0 ? m->h : 0, a = 0, b = CELLS;
        const u32 bits = lit_of(m);
        while (a < CELLS && !((bits >> a) & 1u)) ++a;
        while (b > a && !((bits >> (b - 1)) & 1u)) --b;
        x0 = (m->x >> 4) + ((a * m->strength * 2731) >> 16) - 1; x1 = (m->x >> 4) + ((b * m->strength * 2731) >> 16) + 1;
        y0 = (m->y + low - 16) >> 4; y1 = (m->y + high + 16) >> 4;
        if (x0 < LEFT) x0 = LEFT;
        if (x1 > RIGHT - 1) x1 = RIGHT - 1;
    } else { x0 = m->x; y0 = m->y; x1 = x0 + m->w - 1; y1 = y0 + m->h - 1; }
    Span4 none = { 255, 0, 0, 0 };
    if (m->kind == NOTHING || x1 < 0 || y1 < 0 || x0 >= WIDE || y0 >= TALL || x1 < x0 || y1 < y0) return none;
    Span4 s = { (u8)(limited(x0, 0, WIDE - 1) >> 4), (u8)(limited(y0, 0, TALL - 1) >> 4), (u8)(limited(x1, 0, WIDE - 1) >> 4), (u8)(limited(y1, 0, TALL - 1) >> 4) };
    return s;
}

static inline void mark(u32* tiles, const Span4& s) {
    if (s.x0 == 255) return;
    u32 bits = (2u << s.x1) - (1u << s.x0);
    for (int y = s.y0; y <= s.y1; ++y) tiles[y] |= bits;
}

static bool next_part(u32* tiles, int* row, Span4* s) {    // the tiles taken as few boxes as will do
    while (*row < DOWN && !tiles[*row]) ++*row;
    if (*row >= DOWN) return false;
    u32 bits = tiles[*row];
    int a = 0;
    while (!((bits >> a) & 1u)) ++a;
    int b = a;
    while (b + 1 < ACROSS && ((bits >> (b + 1)) & 1u)) ++b;
    u32 run = (2u << b) - (1u << a);
    int y = *row;
    while (y < DOWN && (tiles[y] & run) == run) tiles[y++] &= ~run;
    s->x0 = (u8)a; s->x1 = (u8)b; s->y0 = (u8)*row; s->y1 = (u8)(y - 1);
    return true;
}

static Scene* drawing;                                     // whose list is being written

// One thing into its place in the list. Only where it is not what stood there does anything need painting.
static void commit(Item* place, const Item* n) {
    Scene* s = drawing;
    int i = (int)(place - s->items);
    word* a = (word*)(void*)place;
    const word* b = (const word*)(const void*)n;
    s->seen[i >> 5] |= 1u << (i & 31);
    if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]) return;
    if (place->kind) mark(s->dirty, s->where[i]);
    for (int k = 0; k < 4; ++k) a[k] = b[k];
    s->where[i] = touched(place);
    mark(s->dirty, s->where[i]);
}

static void paint_changes(Scene* s) {
    const Item* now = s->items;
    s->count = 0;
    for (int w = 0; w < SEEN; ++w) {
        u32 seen = s->seen[w], gone = s->held[w] & ~seen;  // what stood there and was not written again
        for (int i = w * 32; gone; gone >>= 1, ++i) if (gone & 1u) { mark(s->dirty, s->where[i]); s->items[i].kind = NOTHING; }
        s->held[w] = seen;
        s->seen[w] = 0;
        for (int i = w * 32; seen; seen >>= 1, ++i) if ((seen & 1u) && s->where[i].x0 != 255) s->used[s->count++] = (u16)i;
    }
    for (int y = 0; y < DOWN; ++y) { s->owed[0][y] |= s->dirty[y]; s->owed[1][y] |= s->dirty[y]; }
    int row = 0;
    Span4 part;
    while (next_part(s->dirty, &row, &part)) {
        Cut c = { part.x0 * TILE, part.y0 * TILE, (part.x1 + 1) * TILE, (part.y1 + 1) * TILE };
        for (int y = c.y0; y < c.y1; ++y) {
            word* at = (word*)(void*)(s->picture + y * WIDE + c.x0);
            for (int n = (c.x1 - c.x0) >> 1; n > 0; --n) *at++ = 0;
        }
        s->painted += (u32)((c.x1 - c.x0) * (c.y1 - c.y0));
        for (int k = 0; k < s->count; ++k) {
            int i = s->used[k];
            const Span4& w = s->where[i];
            if (w.x0 > part.x1 || w.x1 < part.x0 || w.y0 > part.y1 || w.y1 < part.y0) continue;
            const Item* m = &now[i];
            if (m->kind == SHAPED) paint_shape(s->picture, m, c);
            else if (m->kind == BOX) paint_box(s->picture, m, c);
            else if (m->kind == SPAN) paint_span(s->picture, m, c);
            else if (m->kind == CURRENT) paint_live(s->picture, m, c);
            else paint_tag(s->picture, m, c);
        }
    }
}

// ---------------------------------------------------------------- what is on it

static u32 power;                                          // 0 to 16: the lights

static u16 lit(const Tint& t) {
    Tint u = { (u8)((t.r * power) >> 4), (u8)((t.g * power) >> 4), (u8)((t.b * power) >> 4) };
    return packed(u);
}
static Tint between(const Tint& a, const Tint& b, int part) {                                            // part Q12
    int k = part >> 8;
    Tint u = { (u8)(a.r + (((b.r - a.r) * k) >> 4)), (u8)(a.g + (((b.g - a.g) * k) >> 4)), (u8)(a.b + (((b.b - a.b) * k) >> 4)) };
    return u;
}
static u16 mixed(const Tint& a, const Tint& b, int part) { return packed(between(a, b, part)); }
static int smooth(int u) { u = limited(u, 0, 4096); return (((u * u) >> 12) * (12288 - 2 * u)) >> 12; }  // Q12
static inline int wave(u32 turn) { return WAVE[(turn >> 10) & 63u]; }                                     // 65536 a circle, Q8

static void put(Item* m, int kind, int x, int y, int w, int h, u16 colour, int more = 0, int strength = 16) {
    Item n;
    n.kind = (u8)kind; n.id = n.flags = 0; n.strength = (u8)strength; n.x = (s16)x; n.y = (s16)y; n.w = (s16)w; n.h = (s16)h; n.colour = colour; n.more = (s16)more;
    commit(m, &n);
}
static void put_shape(Item* m, int id, int x, int y, u16 colour, int strength = 16, bool flip = false) { // x, y: Q4, where its own spot comes
    Item n;
    n.kind = SHAPED; n.id = (u8)id; n.flags = flip ? FLIPPED : 0; n.strength = (u8)strength; n.w = n.h = n.more = 0;
    n.x = (s16)(x - (flip ? SHAPE[id].w - SHAPE[id].ax : SHAPE[id].ax) * 16); n.y = (s16)(y - SHAPE[id].ay * 16); n.colour = colour;
    commit(m, &n);
}
static int text_wide(const Face& f, const char* words) { int n = 0; while (words[n]) ++n; return n ? ((n - 1) * f.step + f.wide + 128) >> 8 : 0; }
static void text(Item* m, int most, const Face& f, int x, int y, const char* words, u16 colour) {        // whole pixels
    for (int n = 0, at = x * 256; *words && n < most; ++words, at += f.step, ++n) {
        u8 id = f.glyph[(*words - 32) & 63];
        if (id != 255) put_shape(m + n, id, ((at + 128) >> 8) * 16, y * 16, colour);
    }
}

static const char* const GRID_SAID[GRIDS] = { "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "FREE" };
static const char NAMES[12][3] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static void draw_top(Item* list, const Loop* b, bool shift, bool set_mode) {
    text(list + AT_TOP, 5, HEAD_FACE, 24, 14, GRID_SAID[b->grid], lit(set_mode ? LIT_BLUE : BLUE));
    int tens = 0, ones = b->swing;
    while (ones >= 10) { ones -= 10; ++tens; }
    char swing[4] = { (char)('0' + tens), (char)('0' + ones), '%', 0 };
    text(list + AT_TOP + 5, 3, HEAD_FACE, 152, 14, swing, lit(OCHRE));
    if (shift && b->bars * 2 <= BARS_MOST) {
        put(list + AT_TOP + 8, TAG, 262, 13, 84, 21, lit(GREY));
        text(list + AT_TOP + 9, 6, TAG_FACE, 268, 17, "DOUBLE", 0);
    } else {
        char bars[7] = { (char)('0' + b->bars), ' ', 'B', 'A', 'R', b->bars > 1 ? 'S' : (char)0, 0 };
        text(list + AT_TOP + 9, 6, HEAD_FACE, 262, 14, bars, lit(GREY));
    }
    if (b->hold) {
        put(list + AT_TOP + 15, TAG, 397, 13, 59, 21, lit(RED));
        text(list + AT_TOP + 16, 4, TAG_FACE, 403, 17, "HOLD", 0);
    } else {
        put_shape(list + AT_TOP + 15, HOLD_OFF, 397 * 16, 13 * 16, lit(DIM));
        text(list + AT_TOP + 16, 4, TAG_FACE, 403, 17, "HOLD", lit(DIM));
    }
}

static void draw_counter(Item* list, const Loop* b) {
    Item* at = list + AT_COUNTER;
    bool red = b->recording || b->state == ARMED || b->state == COUNTIN, still = b->state == STOPPED;
    u16 colour = lit(red ? RED : still ? GREY : LIGHT);
    if (red) put_shape(at, SIGN_REC, 375 * 16, 210 * 16, colour);
    else if (still) put(at, BOX, 371 * 16, 206 * 16, 8 * 16 + 8, 8 * 16 + 8, colour);
    else put_shape(at, SIGN_PLAY, 370 * 16, 204 * 16, colour);
    int left = place_of(b), bar = 1, beat = 1, part = 1, step = step_of(b);
    while (left >= BAR) { left -= BAR; ++bar; }
    while (left >= BEAT) { left -= BEAT; ++beat; }
    while (left >= step) { left -= step; ++part; }
    char said[7] = { (char)('0' + bar), '.', (char)('0' + beat), '.', 0, 0, 0 };
    int n = 4;
    if (part > 9) { said[n++] = '1'; part -= 10; }         // triplet thirty-seconds: twelve a beat
    said[n] = (char)('0' + part);
    text(at + 1, 6, COUNT_FACE, 390, 202, said, colour);
}

static void draw_keys(Item* list, const Loop* b, const u32* used, const u32* sounding_now, const u32* held_now, const Tint& held_in) {
    Item* at = list + AT_KEYS;
    for (int o = 0; o < 2; ++o) {
        int x = (184 + o * 56) * 16;
        put_shape(at + o * 3, KEY_CAPS, x, 197 * 16, lit(SLATE));
        put_shape(at + o * 3 + 1, KEY_HOLES, x, 197 * 16, 0);
        put_shape(at + o * 3 + 2, KEY_PILLS, x, 197 * 16, lit(GREY));
    }
    static const u8 WHERE[12] = { 0, 1 | 128, 1, 2 | 128, 2, 3 | 128, 3, 4, 5 | 128, 5, 6 | 128, 6 };     // from F: the lower row's keys, 128 the upper row's
    for (int k = 0; k < 24; ++k) {
        int note = b->base + k, o = k >= 12, w = WHERE[k - o * 12];
        if (note < 0 || note > 127) continue;
        bool is_held = (held_now[note >> 5] >> (note & 31)) & 1u, sounds = (sounding_now[note >> 5] >> (note & 31)) & 1u, in = (used[note >> 5] >> (note & 31)) & 1u;
        if (!is_held && !sounds && !in) continue;
        u16 colour = lit(is_held ? held_in : sounds ? AMBER : LIGHT);
        int x = 184 + o * 56 + (w & 127) * 8;
        put_shape(at + 6 + k, w & 128 ? KEY_ROUND : KEY_LONG, x * 16, (w & 128 ? 197 : 205) * 16, colour);
    }
}

struct Mapped { int per_pulse, span; };                    // Q16 pixels a pulse; pixels a beat

static inline int across(const Scene* s, const Mapped& m, int pulse) { return LEFT * 16 + (((pulse * 16 - s->view) * (m.per_pulse >> 4)) >> 12); }      // Q4

static void draw_poles(const Scene* s, Item* list, const Mapped& m) {
    int first = 0;
    while ((first + 1) * BEAT * 16 <= s->view) ++first;
    for (int k = first; k <= first + 9; ++k) {
        int x = across(s, m, k * BEAT);
        if (x < LEFT * 16 - 8 || x > RIGHT * 16 + 8) continue;
        Item* at = list + AT_POLES + (k & 15) * POLE_PARTS;
        if (k & 3) { put(at, BOX, x - 11, (CEILING + 6) * 16, 22, (FLOOR - CEILING - 2) * 16, lit(DIM)); continue; }
        put(at, BOX, x - 19, (CEILING - 10) * 16, 38, (FLOOR - CEILING + 14) * 16, lit(SLATE));
        put_shape(at + 1, POLE_TOP, x - 8, (CEILING - 10) * 16, lit(SLATE));
        if (x > (RIGHT - 8) * 16 || (k >> 2) > 7) continue;
        char bar[2] = { (char)('1' + (k >> 2)), 0 };
        text(at + 2, 1, BAR_FACE, (x >> 4) + 20, CEILING - 12, bar, lit(GREY));
    }
}

// Which parts of the wires in view are lit: from the bird of each note held longer than a sixteenth to where its key was
// let go, or to where the same sound is struck again. On the synth only; a drum's length is not what one hears.
static u32 lit_parts[WIRES][IN_VIEW], hot_parts[WIRES][IN_VIEW];
static inline int beat_of(int cell) { return (cell * 2731) >> 16; }                                       // over 24
static void find_current(const Loop* b, const u8* row_of, int size, int pos, int first_beat) {
    static u32 begins[WIRES][BARS_MOST * 4];
    for (int k = 0; k < WIRES; ++k) {
        for (int i = 0; i < IN_VIEW; ++i) lit_parts[k][i] = hot_parts[k][i] = 0;
        for (int i = 0; i < BARS_MOST * 4; ++i) begins[k][i] = 0;
    }
    const int top = b->top, all = size >> 2;
    bool any = false;
    for (int i = 0; i < top; ++i) {
        const Note* n = &b->notes[i];
        if (!alive(b, n) || n->at >= size || n->eff >= size || row_of[n->note] == 255) continue;
        int cell = n->eff >> 2, beat = beat_of(cell);
        begins[row_of[n->note]][beat] |= 1u << (cell - beat * CELLS);
        any |= n->len > SIXTEENTH;
    }
    if (!any) return;
    u32 rings[4] = { 0, 0, 0, 0 };
    if (b->state == PLAYING) for (int i = 0; i < SOUNDING; ++i) if (sounding[i].left) rings[(sounding[i].note >> 5) & 3] |= 1u << (sounding[i].note & 31);
    for (int i = 0; i < top; ++i) {
        const Note* n = &b->notes[i];
        if (n->len <= SIXTEENTH || !alive(b, n) || n->at >= size || n->eff >= size || row_of[n->note] == 255) continue;
        const int row = row_of[n->note], start = n->eff >> 2, wanted = (n->eff + n->len + 2) >> 2;
        int end = start + 1;
        while (end < wanted) {                             // up to the next of its kind
            int cell = end >= all ? end - all : end, beat = beat_of(cell), in = cell - beat * CELLS;
            u32 rest = begins[row][beat] >> in;
            if (rest) { while (!(rest & 1u)) { rest >>= 1; ++end; } break; }
            end += CELLS - in;
        }
        if (end > wanted) end = wanted;
        if (end - start <= SIXTEENTH / 4) continue;
        int ago = pos - n->eff, late = live[n->note] && n->early < 0 ? -n->early : 0;                     // late: a key still held is that far behind its line
        if (ago < 0) ago += size;
        const bool hot = b->state == PLAYING && ago <= (end - start) * 4 + 4 + late && (live[n->note] || (rings[n->note >> 5] >> (n->note & 31)) & 1u);
        for (int at = (n->at >> 2) + 3; at < end;) {       // from the bird's feet
            int cell = at >= all ? at - all : at, beat = beat_of(cell), in = cell - beat * CELLS, many = end - at < CELLS - in ? end - at : CELLS - in, seen = beat - first_beat;
            if (seen >= 0 && seen < IN_VIEW) {
                u32 bits = ((1u << many) - 1u) << in;
                lit_parts[row][seen] |= bits;
                if (hot) hot_parts[row][seen] |= bits;
            }
            at += many;
        }
    }
}

static int over(u32 n, u32 d) {                            // n / d, where that is below 2^20: the unit has no division
    u32 q = 0;
    for (int i = 19; i >= 0; --i) if ((n >> i) >= d) { n -= d << i; q |= 1u << i; }
    return (int)q;
}

// Where the wire of a sound that is not in the loop hangs for a moment, Q8: by its pitch, between the wires that are
// there, none of which moves for it; where there are none, by its key.
static int passing_place(const Scene* s, const Loop* b, const u8* order, int shown, int note) {
    if (!shown) return (176 * 256) - limited(note - b->base, 0, 23) * 1070;
    int k = 0;
    while (k < shown && order[k] < note) ++k;
    if (k == 0) { int d = order[0] - note, y = s->wires[order[0]].y; return y + over((u32)(7 * 256 * d), (u32)(d + 3)); }
    int below = order[k - 1], d = note - below, y = s->wires[below].y;
    if (k == shown) { int room = y - (CEILING + 12) * 256; return y - over((u32)((room < 8 * 256 ? 8 * 256 : room) * d), (u32)(d + 6)); }
    int gap = y - s->wires[order[k]].y;                    // below 0 while wires that came back slide past each other
    return gap > 0 ? y - over((u32)(gap * d), (u32)(order[k] - below)) : y;
}

static int lifted_by(const Scene* s, int x) {              // how far a bird at x is from sitting to hovering, Q12: those by the playhead first
    int away = x - s->origin;
    away = limited(((away < 0 ? -away : away) * 410) >> 9, 0, 4096);
    return limited(((s->nerve - ((2253 * away) >> 12)) * 9102) >> 12, 0, 4096);
}

static int pose_of(int e, int beat) {                      // beat Q8, -256 to 256
    if (e < 330) return 0;
    if (e < 620) return 1;
    if (e < 1030) return 2;
    if (e < 1440) return 3;
    if (e < 1950) return beat < 0 ? 4 : 5;
    return 6 + limited(((beat + 256) * 5) >> 9, 0, 4);
}

static int size_of(int velocity, int squeeze) {            // which of the made sizes; squeeze Q8
    int size = ((184 + ((velocity * 97) >> 7)) * squeeze) >> 8;                                          // 0.72 to 1.10, Q8
    return limited(((size - 143) * 2133) >> 16, 0, SIZES - 1);
}

static void fly(Scene* s, int x, int y, int way, int size, u32 from, bool dark) {
    Flight* f = 0;
    for (int i = 0; i < FLIGHTS; ++i) if (!s->flights[i].on) { f = &s->flights[i]; break; }
    if (!f) return;
    f->on = true; f->from = from; f->x = (s16)x; f->y = (s16)y; f->way = (s16)way; f->size = (u8)size; f->dark = dark;
}

static void start_scene(Scene* s) {
    s->ready = false;
    s->whole[0] = s->whole[1] = true;
    for (int y = 0; y < DOWN; ++y) s->dirty[y] = (1u << ACROSS) - 1u;
}

static void follow_hold(Scene* s, u32 ms, int head) {
    u32 count = holding.count;
    int kind = holding.kind;
    if (count != s->hold_count) {                          // one begun
        s->hold_count = count;
        s->hold_from = ms;
        s->hold_kind = kind;
        s->hold_note = holding.note;
        s->nerve = 0;
        s->origin = head;
        s->back_nerve = -1;
    }
    if (s->hold_kind == HOLD_NONE) return;
    if (kind != HOLD_NONE && s->back_nerve < 0) {
        int t = limited((int)(ms - s->hold_from) - CALM_MS, 0, HOLD_MS - CALM_MS);
        s->nerve = limited((t * 3356) >> 10, 0, 4096);     // 4096 / 1250
        return;
    }
    if (s->back_nerve < 0) { s->back_nerve = s->nerve; s->back_from = ms; }
    int back = (int)(ms - s->back_from);
    if (back >= BACK_MS || s->back_nerve == 0) { s->hold_kind = HOLD_NONE; s->nerve = 0; return; }
    s->nerve = (s->back_nerve * (4096 - ((back * 8389) >> 10))) >> 12;
}

static void lights(Scene* s, const Loop* b, u32 ms) {
    power = 16;
    if (s->dark) {
        u32 t = ms - s->cut_ms;
        if (t >= (u32)(DARK_MS + LIGHTS_MS) || b->state != STOPPED || any_note(b)) s->dark = false;
        else power = t < (u32)DARK_MS ? 0 : ((t - (u32)DARK_MS) * 55u) >> 10;                                                 // up again in one go, while the last birds leave
    } else if (s->hold_kind == HOLD_ALL) power = 16u - (u32)((7 * s->nerve) >> 12);
}

// The page as it is now, painted into the scene's own picture. `us` is a pulse's length.
static void draw_scene(Scene* s, const Loop* b, int host, u32 ms, u32 us, bool shift, bool off) {
    int dt = s->ready ? limited((int)(ms - s->ms), 0, 100) : 100;
    if (host != s->host) s->ready = false;
    s->host = host;
    s->ms = ms;
    Item* list = s->items;
    drawing = s;
    const bool set_mode = snapping && !lifted;
    const bool erase_mode = lifted && !(lift.all && lift.done);                                                               // after a blackout the keys still held say nothing more

    const int bars = b->bars, size = bars * BAR, state = b->state, pos = place_of(b);
    const u32 edit = b->now;
    const bool running = state == PLAYING && !b->waits, one = bars == 1;
    const Mapped map = { one ? 70997 : 35499, one ? 104 : 52 };
    int start = 0;                                         // two bars are in view, those the playhead is in
    while (pos >= (start + VIEW_BARS) * BAR && start + VIEW_BARS < bars) start += VIEW_BARS;
    if (start > bars - VIEW_BARS) start = bars > VIEW_BARS ? bars - VIEW_BARS : 0;
    int wanted = start * BAR * 16, step = wanted - s->view;
    if (!s->ready || s->view_bars != bars || (step < 64 && step > -64)) s->view = wanted;
    else s->view += (step * limited(dt * 3, 1, 256)) >> 8;
    s->view_bars = bars;

    const int head = across(s, map, pos);
    bool cleared = s->ready && b->cleared != s->cleared, cut = s->ready && b->blackouts != s->blackouts;
    s->cleared = b->cleared;
    s->blackouts = b->blackouts;
    const int was_nerve = s->nerve, was_kind = s->hold_kind, was_note = s->hold_note;
    follow_hold(s, ms, head);
    if (cleared || cut) { s->hold_kind = HOLD_NONE; s->nerve = 0; }
    if (cut) { s->dark = true; s->cut_ms = ms; }
    lights(s, b, ms);
    if (!s->ready) for (int i = 0; i < FLIGHTS; ++i) s->flights[i].on = false;

    // the sounds in the loop, from the lowest up
    u32 used[4] = { 0, 0, 0, 0 }, sounds[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < b->top; ++i) {
        const Note* n = &b->notes[i];
        if ((n->flags & USED) && n->born <= edit && (n->gone == 0 || n->gone > edit) && n->at < size) used[n->note >> 5] |= 1u << (n->note & 31);
    }
    u8 order[128];
    int count = 0, chosen_at = 0;
    for (int n = 0; n < 128; ++n) {
        bool in = (used[n >> 5] >> (n & 31)) & 1u;
        Wire* w = &s->wires[n];
        if (in) w->until = ms + LINGER_MS;
        if (in || (w->on && s->ready && !s->dark && (int)(w->until - ms) > 0)) {
            if (n <= b->chosen) chosen_at = count;
            order[count++] = (u8)n;
        } else if (w->on) {                                // its last bird gone, it comes down
            w->on = false;
            if (!s->ready || s->dark) continue;
            int k = s->falls[0].on && (!s->falls[1].on || s->falls[1].from < s->falls[0].from) ? 1 : 0;
            s->falls[k].on = true; s->falls[k].y = w->y; s->falls[k].from = ms;
        }
    }
    int first = count > WIRES ? limited(chosen_at - WIRES / 2, 0, count - WIRES) : 0, shown = count > WIRES ? WIRES : count;
    const bool many = shown > 8;
    const int close = CLOSE[shown], squeeze = many ? 256 : close >= 17 * 16 ? 256 : (close * 241) >> 8;
    int chosen = b->chosen;
    if (count && (chosen < 0 || !((used[chosen >> 5] >> (chosen & 31)) & 1u))) {
        bool there = false;
        for (int k = 0; k < count; ++k) there |= order[k] == chosen;
        if (!there) chosen = order[first];
    }
    const int ease = limited((dt * 100) >> 6, 1, 256);
    static u8 row_of[128];
    for (int n = 0; n < 128; ++n) row_of[n] = 255;
    int y = (FLOOR - 7) * 256;
    for (int k = 0; k < shown; ++k) {
        int note = order[first + k];
        Wire* w = &s->wires[note];
        row_of[note] = (u8)k;
        int open = !many || note == chosen ? 256 : 0;
        if (!w->on || !s->ready) { w->on = true; w->y = y; w->open = open; }
        int d = open - w->open;
        w->open = d > -12 && d < 12 ? open : w->open + ((d * ease) >> 8);
        d = y - w->y;
        w->y = d > -24 && d < 24 ? y : w->y + ((d * ease) >> 8);
        y -= close * 16 + (many && close < 384 ? ((384 - close) * w->open) >> 4 : 0);
    }

    // which birds came, went, and hop now
    static s16 shake[WIRES][BEATS];
    for (int k = 0; k < shown; ++k) for (int i = 0; i < BEATS; ++i) shake[k][i] = 0;
    u32 by_hand[4] = { 0, 0, 0, 0 };                       // what is played on the keys now
    for (int n = 0; n < 128; ++n) {
        u8 strikes_now = strikes[n];
        if (!s->ready) s->struck[n] = s->heard[n] = ms - 10000u;
        else if (strikes_now != s->strikes[n]) s->struck[n] = ms;
        s->strikes[n] = strikes_now;
        u32 since = ms - s->struck[n];
        if (live[n] || since < (u32)GLOW_MS) { by_hand[n >> 5] |= 1u << (n & 31); s->heard[n] = ms; }
        if (since >= (u32)PLUCK_MS || b->recording || row_of[n] == 255) continue;                         // only heard, not kept: its wire is plucked, all along
        int by = (SHAKE[since >> 4] * struck_with[n]) >> 15;
        for (int i = 0; i < BEATS; ++i) shake[row_of[n]][i] = (s16)by;
    }
    const u32 per = (us * 1049u) >> 12;                    // a pulse in ms, Q8
    const bool back = edit < s->last_now || !b->recording; // what comes now was undone before, or copied
    s->last_now = edit;
    const int notes = b->top, looked = notes > s->top ? notes : s->top;
    s->top = notes;
    for (int i = 0; i < looked; ++i) {
        const Note* n = &b->notes[i];
        bool in = (n->flags & USED) && n->born <= edit && (n->gone == 0 || n->gone > edit) && n->at < size;
        int note = n->note, x = across(s, map, n->at) + (one ? 208 : 104);
        if (s->there[i] && (!in || s->born[i] != n->born)) {
            s->there[i] = 0;
            if (s->ready && (cut || row_of[note] != 255) && x > (LEFT - 8) * 16 && x < (RIGHT + 8) * 16 && n->gone && n->at < size) {
                const Wire* w = &s->wires[note];
                int from = (w->y >> 4) - 4, size_ = size_of(n->velocity, squeeze), mix = ((n->at >> 3) * 7 + note * 5) & 15, off_ = x - 242 * 16;
                bool hovers = was_nerve > 2048 && (cut || (cleared && note == was_note)) && was_kind != HOLD_NONE;
                if (cut) fly(s, x, from - (hovers ? AIR : 0), ((off_ * 90) >> 8) * 2 + (mix - 8) * 60, size_, ms + (u32)(mix * 23), true);
                else if (w->open > 128 && !(n->flags & REPLACED)) {       // one played over by its like just makes way
                    int away = x - s->origin;
                    u32 wait = cleared ? (u32)(((away < 0 ? -away : away) * 27) >> 8) : 0u;
                    fly(s, x, from - (hovers ? AIR : 0), 46 * 16, size_, ms + wait, false);
                    s->wires[note].until = ms + wait + LINGER_MS;
                }
            }
        }
        if (in && !s->there[i]) {
            s->there[i] = 1;
            s->born[i] = n->born;
            s->since[i] = s->ready ? ms : ms - 10000u;
            s->landing[i] = n->flags & MOVED && n->born == edit ? 3 : back ? 2 : 1;
        }
        int row = row_of[note];
        if (!in || row == 255) continue;
        int ago = pos - n->eff;
        if (ago < 0) ago += size;
        u32 since = running ? ((u32)ago * per) >> 8 : 9999u;
        if (since < 170u) sounds[note >> 5] |= 1u << (note & 31);
        if (since < 700u) {
            int beat = 0;
            while ((beat + 1) * BEAT <= n->at) ++beat;
            shake[row][beat & 15] = (s16)(shake[row][beat & 15] + ((SHAKE[since >> 4] * n->velocity) >> 15));
        }
        if (x < (LEFT - 2) * 16 || x > (RIGHT + 2) * 16) continue;

        const Wire* w = &s->wires[note];
        const bool concerned = s->hold_kind == HOLD_ALL || (s->hold_kind == HOLD_SOUND && note == s->hold_note);
        const int e = concerned ? lifted_by(s, x) : 0;
        int depth = 24 + ((40 * w->open) >> 8), in_span = (x >> 4) - LEFT + ((s->view * (map.per_pulse >> 4)) >> 16);
        while (in_span >= map.span) in_span -= map.span;
        if (concerned) depth -= (depth * ((smooth(s->nerve) * 5) >> 3)) >> 12;
        int ground = (w->y >> 4) + ((depth * HANG[in_span << (one ? 0 : 1)]) >> 8);
        int beat = wave((u32)(ms * 219u) + (u32)(n->at * 391 + note * 17700));
        Item* at = list + AT_BIRDS + i;
        const bool now = since < 170u;
        u16 colour = now ? packed(AMBER) : mixed(LIGHT, LIT_BLUE, smooth(e));
        if (power < 16 && !concerned) colour = lit(now ? AMBER : LIGHT);
        if (power == 0) continue;
        int up = (AIR * smooth(((e - 1229) * 5851) >> 12)) >> 12;
        if (w->open < 128) {
            int d = limited(((n->velocity * 4) >> 7) + (now ? 1 : 0), 0, 4);
            put_shape(at, DOT_0 + d, x, ground - up, colour);
            continue;
        }
        int sprite = size_of(n->velocity, many ? limited(w->open, 160, 256) : squeeze) * POSES;
        u32 age = ms - s->since[i];
        if (s->landing[i] == 1 && age < (u32)LAND_MS) {    // comes down where it was played, and settles on the grid
            int u = (int)((age * 17476u) >> 10), left = 4096 - u, high = (17 * 16 * ((left * left) >> 12)) >> 12;
            int early = (((n->early * map.per_pulse) >> 12) * left) >> 12;
            put_shape(at, sprite + pose_of(u < 2700 ? 4096 : 1700, wave(age * 420u)), x - early, ground - high, packed(RED));
        } else if (s->landing[i] == 3 && age < (u32)LAND_MS) {                                           // set on the grid: a hop over from where it sat
            int u = (int)((age * 17476u) >> 10), left = 4096 - u, high = (28 * 16 * ((u * left) >> 12)) >> 12;
            int early = (((n->early * map.per_pulse) >> 12) * left) >> 12;
            put_shape(at, sprite + pose_of(1700, wave(age * 420u)), x - early, ground - high, mixed(LIGHT, LIT_BLUE, left));
        } else if (s->landing[i] == 2 && age < (u32)RETURN_MS) {                                         // back from where it flew to
            int u = (int)((age * 8389u) >> 10), left = 4096 - u, high = (44 * 16 * ((left * left) >> 12)) >> 12;
            put_shape(at, sprite + pose_of(u < 3200 ? 4096 : 1700, wave(age * 219u)), x + ((20 * 16 * left) >> 12), ground - high, mixed(LIGHT, LIT_BLUE, left),
                      limited(u >> 6, 1, 16));
        } else if (e > 0) put_shape(at, sprite + pose_of(e, beat), x, ground - up + ((13 * wave((u32)(ms * 63u) + (u32)(n->at * 391)) * (smooth(e) >> 4)) >> 16), colour);
        else {
            int hop = since < 240u ? HOP[since >> 4] : 0;
            u32 look = (ms >> 10) * 7u + n->at * 5u + (u32)note * 3u;
            bool looks = s->hold_kind == HOLD_NONE && !now && ((look ^ look >> 4) & 15u) == 0;           // now and then one looks back
            put_shape(at, sprite, x & ~15, (ground - hop + (hop ? 0 : 8)) & (hop ? ~0 : ~15), colour, 16, looks);
        }
    }

    if (power) {
        const Tint& ink = b->recording || state == ARMED || state == COUNTIN ? RED : erase_mode ? LIT_BLUE : running ? LIGHT : GREY;
        draw_poles(s, list, map);
        put(list + AT_HEAD, BOX, head - 16, 46 * 16, 32, 148 * 16, lit(ink));
        put_shape(list + AT_HEAD + 1, MARKER, head, 42 * 16, lit(ink));
        int first_beat = 0;
        while ((first_beat + 1) * BEAT * 16 <= s->view) ++first_beat;
        const bool current = host != DRUMS;
        if (current) find_current(b, row_of, size, pos, first_beat);
        for (int k = 0; k < FALLS; ++k) {
            if (!s->falls[k].on) continue;
            int t = (int)(ms - s->falls[k].from);
            if (t >= FALL_MS || s->dark) { s->falls[k].on = false; continue; }
            int u = (t * 8389) >> 10;
            for (int i = 0; i < 9; ++i) {
                int x = across(s, map, (first_beat + i) * BEAT);
                if (x < RIGHT * 16) put(list + AT_FALLS + k * BEATS + ((first_beat + i) & 15), SPAN, x, (s->falls[k].y >> 4) + ((960 * ((u * u) >> 12)) >> 12), map.span,
                                       64 + ((192 * u) >> 12), lit(LIT_BLUE), 19, limited(16 - (u >> 8), 1, 16));
            }
        }
        // what is played, not kept, and not in the loop: a wire for as long as it is held
        int passing_at[PASSING], passings = 0;
        for (int n = 0; n < 128 && passings < PASSING && !b->recording && !s->dark; ++n) {
            u32 since = ms - s->heard[n];
            if (since >= (u32)FADE_MS || row_of[n] != 255 || (used[n >> 5] >> (n & 31)) & 1u) continue;
            const int hangs_at = passing_place(s, b, order + first, shown, n), left = 4096 - (int)((since * 10486u) >> 10);
            const u32 hit = ms - s->struck[n];
            const int hang = 40 + (hit < (u32)PLUCK_MS ? (SHAKE[hit >> 4] * struck_with[n]) >> 15 : 0);
            Item* at = list + AT_PASSING + passings * (IN_VIEW + 3);
            for (int i = 0; i < IN_VIEW; ++i) {
                int x = across(s, map, (first_beat + i) * BEAT);
                if (x < RIGHT * 16) put(at + i, SPAN, x, hangs_at >> 4, map.span, hang, lit(GREY), 19, limited(left >> 8, 1, 16));
            }
            char said[5] = { 0, 0, 0, 0, 0 };
            int name = n, octave = -1, c = 1;
            while (name >= 12) { name -= 12; ++octave; }
            said[0] = NAMES[name][0];
            if (NAMES[name][1]) said[c++] = '#';
            if (octave >= 0) said[c] = (char)('0' + octave);
            text(at + IN_VIEW, 3, LABEL_FACE, 27 - text_wide(LABEL_FACE, said), ((hangs_at + 128) >> 8) - 5, said, lit(between(BLACK, AMBER, left)));
            passing_at[passings++] = hangs_at;
        }
        for (int k = 0; k < shown; ++k) {
            int note = order[first + k];
            const Wire* w = &s->wires[note];
            const bool mine = note == chosen, erases = (erase_mode && (mine || lifted_all)) || (set_mode && mine), concerned = s->hold_kind == HOLD_ALL || (s->hold_kind == HOLD_SOUND && note == s->hold_note);
            int depth = 24 + ((40 * w->open) >> 8);
            if (concerned) depth -= (depth * ((smooth(s->nerve) * 5) >> 3)) >> 12;
            u16 colour = lit(erases ? LIT_BLUE : !mine ? WIRE : current ? SLATE : GREY);                               // on the synth light grey is current; there the last one played is only thicker
            for (int i = 0; i < 9; ++i) {
                int beat = first_beat + i, x = across(s, map, beat * BEAT);
                if (x >= RIGHT * 16) break;
                const int hang = depth + ((shake[k][beat & 15] * (102 + ((154 * w->open) >> 8))) >> 8);
                put(list + AT_WIRES + k * BEATS + (beat & 15), SPAN, x, w->y >> 4, map.span, hang, colour, mine ? FULL_WIRE : THIN_WIRE);
                if (!current || !lit_parts[k][i]) continue;
                const u32 bits = lit_parts[k][i], hot = hot_parts[k][i];
                Item n;
                n.kind = CURRENT; n.id = (u8)(bits >> 16); n.flags = (u8)(hot >> 16); n.strength = (u8)map.span; n.x = (s16)x; n.y = (s16)(w->y >> 4); n.h = (s16)hang;
                n.w = (s16)bits; n.more = (s16)hot;
                n.colour = lit(between(LIGHT, SLATE, concerned ? smooth(s->nerve) : 0));                  // it goes out as the birds leave the wire
                commit(list + AT_LIVE + k * IN_VIEW + i, &n);
            }
            if (w->open <= 153) continue;
            bool covered = false;                          // a passing one's name stands there now
            for (int i = 0; i < passings; ++i) { int d = passing_at[i] - w->y; covered |= d < 13 * 256 && d > -13 * 256; }
            if (covered) continue;
            char said[5] = { NAMES[0][0], 0, 0, 0, 0 };
            int name = note, octave = -1, twice = 0;
            while (name >= 12) { name -= 12; ++octave; }
            for (int j = 0; j < shown; ++j) {
                int other = order[first + j] - note;
                if (other && (other < 0 ? -other : other) == 12) twice = 1;
                for (int d = 24; d < 128; d += 12) if (other == d || other == -d) twice = 1;
            }
            int at = 0;
            said[at++] = NAMES[name][0];
            if (NAMES[name][1]) said[at++] = '#';
            if (twice && at < 3 && octave >= 0) said[at++] = (char)('0' + octave);
            said[at] = 0;
            text(list + AT_LABELS + k * 3, 3, LABEL_FACE, 27 - text_wide(LABEL_FACE, said), ((w->y + 128) >> 8) - 5, said, lit(!b->recording && (by_hand[note >> 5] >> (note & 31)) & 1u ? AMBER : mine ? LIGHT : GREY));
        }
        draw_top(list, b, shift && !erase_mode && !set_mode, set_mode);
        draw_counter(list, b);
        int held_note = erase_mode ? eraser.note : set_mode ? set_note : -1;
        u32 held_now[4] = { 0, 0, 0, 0 };
        if (held_note >= 0) held_now[held_note >> 5] = 1u << (held_note & 31);
        for (int i = 0; i < 4; ++i) {                      // played by hand: red where it is recorded, amber where it is only heard
            if (!b->recording) sounds[i] |= by_hand[i];
            else if (held_note < 0) held_now[i] = by_hand[i];
        }
        draw_keys(list, b, used, sounds, held_now, (erase_mode && eraser.note >= 0) || (set_mode && set_note >= 0) ? LIT_BLUE : RED);
        const char* words = off ? "SWITCHED OFF" : 0;
        if (state == COUNTIN) {
            int left = b->countin < 0 ? 0 : b->countin, beat = 0;
            while (left >= BEAT) { left -= BEAT; ++beat; }
            char big[2] = { (char)('4' - limited(beat, 0, 3)), 0 };
            text(list + AT_WORDS, 1, BIG_FACE, 224, 94, big, lit(RED));
        } else if (words) text(list + AT_WORDS, 14, WORD_FACE, 240 - (text_wide(WORD_FACE, words) >> 1), 110, words, lit(GREY));
    }
    for (int i = 0; i < FLIGHTS; ++i) {
        Flight* f = &s->flights[i];
        if (!f->on) continue;
        int t = (int)(ms - f->from);
        if (t < 0) t = 0;
        int u = (t * 3813) >> 10, high = ((f->dark ? 230 : 120) * ((1434 * u + 2662 * ((u * u) >> 12)) >> 8)) >> 12;
        int fy = f->y - high, seen = f->dark ? 16 : limited(fy / 16 - 48, 0, 16);
        if (u >= 4096 || seen == 0 || fy < -80) { f->on = false; continue; }
        int fx = f->x + ((f->way * ((u * (1638 + ((2458 * u) >> 12))) >> 12)) >> 12);
        put_shape(list + AT_FLIGHTS + i, f->size * POSES + pose_of(4096, wave((u32)(ms * 219u) + (u32)(f->x * 24))), fx, fy, packed(LIT_BLUE), seen, f->way < 0 && t > 90);
    }
    if (erase_mode && !s->dark) {
        const char* words = lifted_all ? "ERASE ALL" : "ERASE";
        int wide = lifted_all ? 119 : 70;
        put(list + AT_TAG, TAG, 24, 199, wide, 21, packed(TAG_BLUE), s->hold_kind == HOLD_NONE ? 0 : (wide * 16 * s->nerve) >> 12);
        text(list + AT_TAG + 1, 9, TAG_FACE, 30, 203, words, packed(LIGHT));
    }
    if (set_mode && !s->dark && !s->full) {
        put(list + AT_TAG, TAG, 24, 199, 58, 21, packed(TAG_BLUE), 0);
        text(list + AT_TAG + 1, 9, TAG_FACE, 30, 203, "SNAP", packed(LIGHT));
    }
    if (lost_notes != s->lost) { s->full = s->ready; s->full_from = ms; }
    s->lost = lost_notes;
    if (s->full && ms - s->full_from >= (u32)FULL_MS) s->full = false;
    if (s->full && !erase_mode && power) {
        put(list + AT_TAG, TAG, 24, 199, 119, 21, lit(RED));
        text(list + AT_TAG + 1, 9, TAG_FACE, 30, 203, "LOOP FULL", 0);
    }
    s->ready = true;
    paint_changes(s);
}

}  // namespace blackout
