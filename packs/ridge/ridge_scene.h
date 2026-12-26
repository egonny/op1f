// ridge's picture: a dog that barks when a note is played. Each breed is a Rhodes: a mop-top for '65, a beagle's grin for
// '73, a shepherd on guard for '79, a gruff schnauzer for '84.
//
// Each knob is a part of the dog in the knob's colour, with its name beside it: `fuzz` (blue) its coat, `bell` (ochre) the
// bell on its collar, `wag` (grey) its tail, `bark` (red) how hard it barks. Shift and blue changes the breed.
//
// A dog is a few round bones: tapered rods, melted together where they meet. Its outline is one line drawn round all of
// them: how far each spot of a coarse grid is from the bones, the line where that is nought, and that line again in 330 even
// steps, on which the fur puffs up. What moves are springs, 256 steps a second.
//
// Lengths that are drawn are in 1/256 of a pixel (Q8), what moves in 1/4096 of its unit (Q12), angles 65536 a circle.
#pragma once
#include "ridge_paint.h"

namespace ridge {

enum { FUZZ = 0, BELL, WAG, BARK, BREED, VALUES };
enum { BREEDS = 4, GROUND = 192, TUFTS = 11, WAVES = 14, BONES = 22, SECOND = 256, ALONE = 7 * SECOND /* until the bird dares to sit on its head */ };
enum { CELL = 5, GRID_X = 60, GRID_Y = 4, GRID_WIDE = 54, GRID_TALL = 42, CELLS = GRID_WIDE * GRID_TALL, NOWHERE = 0xffff, LONGEST = 900, STEPS = 160 };

enum { BLUE = RIDGE_565(0x4c, 0x86, 0xbd), OCHRE = RIDGE_565(0xb8, 0x90, 0x58), GREY = RIDGE_565(0xa8, 0xad, 0xab), RED = RIDGE_565(0xe6, 0x3e, 0x2c),
       PALE = RIDGE_565(0xe0, 0xe3, 0xd2), BLUE_LOW = RIDGE_565(0x26, 0x3c, 0x5c), OCHRE_LOW = RIDGE_565(0x58, 0x46, 0x2e), GREY_LOW = RIDGE_565(0x4c, 0x54, 0x56),
       GRASS = RIDGE_565(0x3c, 0x6c, 0x58), MAUVE = RIDGE_565(0x9a, 0x62, 0x8c), MAUVE_LOW = RIDGE_565(0x70, 0x45, 0x5e), RED_DEEP = RIDGE_565(0xc0, 0x34, 0x36), RED_MID = RIDGE_565(0x8a, 0x23, 0x1e), THROAT = RIDGE_565(0x4a, 0x18, 0x12), NIGHT = RIDGE_565(0x0a, 0x0b, 0x09) };

// The coat from thin to thick. The screen has so few dark shades that a plain mix of two colours strays into purple and green
// on the way, so each step is picked by hand, all of one hue.
#define SHADE(r, g, b) ((r) << 11 | (g) << 5 | (b))
static const u16 COAT[8] = {NIGHT, SHADE(1, 3, 2), SHADE(1, 4, 3), SHADE(1, 5, 4), SHADE(1, 6, 5), SHADE(1, 7, 6), SHADE(2, 9, 7), SHADE(2, 10, 8)};

// ---------------------------------------------------------------- the breeds

struct Breed {
    int hip, hip_r, chest_x, chest_y, chest_r;             // where the body's two ends stand
    int knee, tail_turn;                                   // the knee's height, in hips (Q12); which way the tail leaves
    int waist_at, waist_down, waist_r, waist_on;           // between hip and chest (Q12), and how it is tucked up
    int neck_x, neck_y, neck_r;
    int skull_x, skull_y, skull_r, snout_x, snout_y, snout_r, eye_x, eye_y;                   // these from the neck, with the head level
    int ear_x, ear_y, ear_long, ear_wide, ear_turn, ear_soft;
    int leg, tail, cuff, ruff_x, ruff_y, ruff_r;
    bool fringe, brick;
    int tilt, up, out, gap, hold, shut, hop;               // its temper: how the head is carried, thrown back and forward by a bark; the jaw; how long it stays open and how fast it shuts; how high it hops
    int corner_x, corner_y, sag_x, sag_y, front_x, front_y, ajar;                             // the mouth at rest
    int back[3];                                           // how high its back is under the line from FUZZ: bare, in half a coat and in a full one
    int curls;
    short curl[4][2];                                      // where locks lie: along from hip to chest (Q12), and down (Q8)
};

#define TEMPER(tilt, up, out, gap, hold, shut, hop) tilt * 4096, up * 4096, PART(1.0 * out / up), DEGREES(gap), (int)(hold * SECOND), PART(shut), PART(hop)
#define CURL(u, v) {PART(u), PX(v)}
static const Breed DOGS[BREEDS] = {
    {PX(147), PX(26), PX(204), PX(132), PX(25), PART(1.2), RADIANS(-3.04734), PART(.5), PX(-4.2), PX(20.5), PX(-2.4), PX(227), PX(93), PX(15),
     PX(8), PX(-15), PX(20), PX(43), PX(-4), PX(10.5), PX(22), PX(-18), PX(-9), PX(-20), PX(29), PX(10), DEGREES(14), 1, PX(11), PX(40), 0, 0, 0, 0, true, false,
     TEMPER(-1, 26, 1, 31, .2, .0232, .55), PX(26), PX(1), PX(35), PX(9), PX(50), PX(2), 0, {PX(123.2), PX(117.2), PX(111.3)}, 3, {CURL(.5, -12.62), CURL(.78, -8.32), CURL(1.05, 17.88), {0, 0}}},
    {PX(150), PX(23), PX(206), PX(121), PX(22), PART(1.52), RADIANS(-2.85885), PART(.5), PX(-3.7), PX(17.5), PX(-3.1), PX(227), PX(80), PX(13.5),
     PX(8), PX(-14), PX(20), PX(47), PX(-5), PX(9.5), PX(21), PX(-20), PX(-2), PX(-27), PX(35), PX(11.5), DEGREES(14), 1, PX(7.5), PX(52), 0, 0, 0, 0, false, false,
     TEMPER(-2, 15, 3, 33, .11, .0308, 1.0), PX(24), PX(-1), PX(34), PX(9), PX(53), PX(0), DEGREES(9), {PX(121.0), PX(114.6), PX(108.3)}, 3, {CURL(.5, -11.14), CURL(.78, -7.33), CURL(1.05, 15.73), {0, 0}}},
    {PX(155), PX(20), PX(208), PX(113), PX(22), PART(1.52), RADIANS(-2.85885), PART(.45), PX(-3.2), PX(16), PX(-3.4), PX(228), PX(72), PX(15),
     PX(7), PX(-13), PX(18.5), PX(52), PX(-4), PX(7), PX(20), PX(-18), PX(-4), PX(-26), PX(30), PX(9), DEGREES(172), 0, PX(7), PX(50), 0, PX(219), PX(108), PX(15), false, false,
     TEMPER(0, 9, 9, 33, .06, .0495, .8), PX(33), PX(3), PX(44), PX(3), PX(56), PX(0), 0, {PX(116.2), PX(108.5), PX(100.8)}, 4, {CURL(.5, -10.4), CURL(.78, -7.11), CURL(1.05, 15.73), CURL(.8, 13.07)}},
    {PX(156), PX(21), PX(206), PX(118), PX(23), PART(1.4), RADIANS(-2.70177), PART(.5), PX(-3.6), PX(17.5), PX(-2.9), PX(226), PX(80), PX(12.5),
     PX(4), PX(-16), PX(14.5), PX(46), PX(-4), PX(9), PX(22), PX(-15.5), PX(-9), PX(-30), 0, 0, 0, 0, PX(7.5), PX(35), PX(2), 0, 0, 0, false, true,
     TEMPER(0, 17, 6, 35, .1, .0383, 1.1), PX(25), PX(5), PX(40), PX(0), PX(54), PX(3), 0, {PX(117.1), PX(110.3), PX(103.7)}, 4, {CURL(.5, -10.89), CURL(.78, -7.44), CURL(1.05, 16.45), CURL(.8, 13.67)}},
};
static const char YEARS[BREEDS][3] = {"65", "73", "79", "84"};
static const u8 START[VALUES] = {30, 55, 45, 60, 1};

struct Bone { int x, y, r, x2, y2, r2, melt; };
enum { BLADES = 0, FACE, BUTTON, TULIP };                  // what grows
struct Tuft { int x, tall, bend, push, kind; };
struct Wave { int age, life, far, before, fade, strength, key; bool met; };                   // age and life in steps, far and before Q12 of a pixel
struct BarkRay { int a_off, len, w, start_off, glide_mult, delay; bool is_white; };           // one comic shout wedge (Q8 lengths, Q12 ratios)
struct BarkBurst {
    int age, dur, pump, count, prev_count, since_bark, since_white, alt_flip;
    int lock_x, lock_y, lock_a;
    bool locked;
    u32 rng;
    BarkRay ray[4], prev[4];
};
struct Bird {
    int x, y, vx, vy, puff, flap;
    int air, open, legs, duck, swell, pitch;               // eased, Q12: from sitting to level in flight, the wing from folded to beating, the legs out, crouched, puffed up; pitch: its nose up, Q12 of a degree, never down
    int wait, to_vx, to_vy;                                // steps until it jumps, and how fast it will
    bool flies, left, on_head;
};
struct Spring { int at, go; };

struct Jaw { Frame head; int x, y, open, lag; };           // it turns about its hinge; what hangs from it comes a little after

struct Pose {                                              // where its parts are now, worked out once a picture
    const Breed* b;
    int coat, fat, swing;                                  // `swing`: the tail, -1 to 1 in Q12
    Spot hip, chest, neck, skull, snout;
    Frame head;
    Jaw jaw;
    Spot knee, toe, heel;                                  // the near hind leg: toe and heel are its foot's ends
    int knee_r, shin_r, foot_r;
};

struct Scene {
    Canvas canvas;
    // the outline
    short depth[CELLS] __attribute__((aligned(4)));                                    // how far from the bones, below nought inside, Q8
    u16 next[2 * CELLS] __attribute__((aligned(4)));                                   // from each crossing of the grid to the next one
    u16 chain[2][LONGEST];
    int along[LONGEST + 1];
    int over_back;                                         // the highest the dog reaches near the line from FUZZ, now
    int spots;                                             // how many of skin are in use
    Spot raw[LONGEST + 1], even[STEPS], skin[STEPS];
    Bone bone[BONES];
    int bones;
    Pen pen[4];                                            // here and not on the stack, which is the unit's own
    // what moves
    int breed, part[VALUES], want[VALUES];                 // the knobs, Q12, gliding to where they are set
    Spring paw[2], hop, lean, tilt, toss, ear, ring;       // tilt and toss: the head, degrees; what a bark throws is apart
    int late, late_push, turn, open, jaw, keep_open, awake, look, wag, breath;
    int clock, alone, left_us;
    bool perched, ready;
    // the picture on its way
    Pose pose;
    int stage;
    Tuft tuft[TUFTS];
    Wave wave[WAVES];
    int waves;
    BarkBurst burst;
    Bird bird;
    Stamp label[4];                                        // pre-baked FUZZ, WAG, BARK, BELL static vector masks
    // 16x16 changed-tile diff state for base 33 op1f_page_hold (kept in Scene SDRAM so BSS stays tiny!)
    u32 pic_id, hashed_id;
    u32 pic_sig[BANDS][TILES_X];
    u32 disp_tiles[2][BANDS];
    u32 disp_sig[2][BANDS][TILES_X];
};

static inline Pen& fresh(Scene* s, int i) { s->pen[i].n = 0; return s->pen[i]; }

enum { HOME_X = 392 * 4096, HOME_Y = (GROUND - 8) * 4096 };

static inline int scale(int a, int part) { return ((a >> 6) * part + 32) >> 6; }              // for larger ones than by() takes
static inline void pull(Spring* s, int force) { s->go += (force + 128) >> 8; }
static inline void go(Spring* s) { s->at += (s->go + 128) >> 8; }
static inline int turn_of(int degrees) { return ((degrees >> 2) * 11651 + 32768) >> 16; }     // from Q12 of a degree

static void start_scene(Scene* s) {                        // its memory comes zeroed
    static const short GROWS[TUFTS][3] = {                 // where, how tall, and what; pixels. None where the dog sits
        {29, 7, BLADES}, {52, 17, BUTTON}, {76, 13, BLADES}, {270, 13, BLADES}, {283, 6, BLADES}, {333, 8, BLADES},
        {355, 35, FACE}, {373, 6, BLADES}, {413, 12, BLADES}, {432, 22, TULIP}, {451, 7, BLADES},
    };
    start_canvas(&s->canvas);
    // Pre-fill both framebuffers with NIGHT once so draw_backdrop() only needs to clear dirty 16-row bands!
    for (int buf = 0; buf < 2; ++buf) {
        word* cl = (word*)(void*)s->canvas.pictures[buf];
        for (u32 i = 0; i < (u32)(TALL * WIDE / 2); ++i) cl[i] = (u32)NIGHT | (u32)NIGHT << 16;
    }
    for (int i = 0; i < TUFTS; ++i) { s->tuft[i].x = GROWS[i][0] * 256; s->tuft[i].tall = GROWS[i][1] * 256; s->tuft[i].kind = GROWS[i][2]; }
    for (int i = 0; i < VALUES; ++i) s->want[i] = s->part[i] = i == BREED ? 0 : (START[i] * 5243) >> 7;
    s->breed = START[BREED];
    s->bird.x = HOME_X; s->bird.y = HOME_Y; s->bird.left = true;
    s->bird.legs = 4096;
    s->burst.rng = 0x2468ace1u;
    s->burst.since_bark = 512;
    s->burst.since_white = 512;
    s->burst.alt_flip = 1;
    // Pre-bake static vector labels once at startup (avoids re-stroking 40+ curved glyph segments every frame!)
    text(&s->canvas, 86, 73, "FUZZ", LABEL); capture_stamp(&s->canvas, &s->label[0]);
    text(&s->canvas, 34, 147, "WAG", LABEL); capture_stamp(&s->canvas, &s->label[1]);
    int bark_w = (text(&s->canvas, 0, 0, "BARK", LABEL, false) + 128) >> 8;
    text(&s->canvas, 440 - bark_w, 21, "BARK", LABEL); capture_stamp(&s->canvas, &s->label[2]);
    text(&s->canvas, 288, 155, "BELL", LABEL); capture_stamp(&s->canvas, &s->label[3]);
}

// ---------------------------------------------------------------- what moves

static Frame head_of(const Scene* s) {
    const Breed& b = DOGS[s->breed];
    int out = scale(s->toss.at < 0 ? -s->toss.at : 0, b.out);
    return frame(b.neck_x + ((s->lean.at + out) >> 4), b.neck_y - (s->hop.at >> 4), turn_of(s->tilt.at + s->toss.at));
}

static Spot mouth_of(const Scene* s) { const Breed& b = DOGS[s->breed]; return at(head_of(s), b.snout_x + PX(4), b.snout_y + PX(9)); }

static Spot head_top(const Scene* s) {
    const Breed& b = DOGS[s->breed];
    int coat = s->part[FUZZ] > PART(.4) ? (s->part[FUZZ] - PART(.4)) >> 1 : 0;
    return at(head_of(s), b.skull_x + PX(3), b.skull_y - b.skull_r - PX(8) - coat);
}

// How an ear hangs: how much of a bark and of the head's moves it takes up (Q12), and how soon it is still again. The first
// is long and heavy, the third stands up and only gives a little.
struct Hang { int takes, still; };
static const Hang EARS[BREEDS] = {{PART(.55), 17}, {PART(1), 7}, {PART(.5), 24}, {PART(1), 7}};

static inline u32 next_rng(u32* state) {
    u32 x = *state;
    if (!x) x = 0x2468ace1u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}
static inline int rng_q12(u32* state) { return (int)(next_rng(state) & 4095u); }

// Launch or flip-pump the single comic shout burst (3-4 solid teardrop wedges, center white impact flash with cooldown).
static void trigger_burst(Scene* s, int strength) {
    static const short BASE_FRAC[2][4] = {{-4096, 0, 4096, 0}, {-4096, -1365, 1365, 4096}};
    BarkBurst* bb = &s->burst;
    int bark = s->part[BARK];
    int loudness = by(strength, PART(.35) + by(bark, PART(.65)));
    int gap = bb->since_bark;
    bool is_rapid = bb->count > 0 && bb->age < by(bb->dur, PART(.85)) && gap < 82;            // < ~0.32 s
    int fresh = 4096;
    if (bb->prev_count > 0) fresh = held((gap - 31) * 44, PART(.18), 4096);                   // coherent when rapid, 100% fresh after ~0.48 s

    int count = loudness < PART(.56) ? 3 : ((next_rng(&bb->rng) & 1u) ? 3 : 4);               // strictly 3 or 4 wedges
    if (bb->prev_count > 0 && fresh < PART(.55)) count = bb->prev_count;

    int count_fan = count == 3 ? RADIANS(.42) : RADIANS(.50);
    int fan = count_fan + by(RADIANS(.12), bark) + by(RADIANS(.07), rng_q12(&bb->rng) - 2048);
    int base_len = PX(16) + by(PX(13), bark) + by(PX(6), strength);
    int base_w = PX(2.6) + by(PX(1.5), bark) + by(PX(.7), strength);

    int order[4] = {0, 1, 2, 3};
    for (int i = count - 1; i > 0; --i) {
        int j = (int)(((next_rng(&bb->rng) & 0xffffu) * (u32)(i + 1)) >> 16);
        int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
    }
    int hero_idx = order[0];

    int white_mask = 0;                                                                       // at most 1 center wedge, ~0.48 s cooldown
    if (loudness > PART(.62) && bb->since_white >= 123) {
        int slot = count == 3 ? 1 : (1 + (int)(next_rng(&bb->rng) & 1u));
        white_mask = 1 << slot;
    }

    int fan_step = count == 3 ? ((fan * 1365) >> 12) : (fan >> 2);
    int v_fresh = fresh > PART(.35) ? fresh : PART(.35);
    BarkRay next[4];
    for (int i = 0; i < count; ++i) {
        int jitter_a = by(by(fan_step, PART(.44)), rng_q12(&bb->rng) - 2048);
        int a_off = by(fan, BASE_FRAC[count - 3][i]) + jitter_a;
        int len_mult = PART(.76) + by(PART(.32), rng_q12(&bb->rng));
        if (i == hero_idx) {
            int hm = PART(.96) + by(PART(.12), rng_q12(&bb->rng));
            if (hm > len_mult) len_mult = hm;
        }
        int len = by(base_len, len_mult);
        int w_mult = PART(.82) + by(PART(.24), rng_q12(&bb->rng)) + (i == hero_idx ? PART(.06) : 0);
        int w = by(base_w, w_mult);
        int start_off = PX(10) + by(PX(5), rng_q12(&bb->rng));
        int glide_mult = PART(.86) + by(PART(.26), rng_q12(&bb->rng));
        int rank = 0;
        for (int k = 0; k < count; ++k) if (order[k] == i) { rank = k; break; }
        int delay = rank * (PART(.032) + by(PART(.012), rng_q12(&bb->rng)));

        if (bb->prev_count > 0 && i < bb->prev_count && fresh < 4096) {
            const BarkRay& p = bb->prev[i];
            a_off      = between(p.a_off,      a_off,      fresh);
            len        = between(p.len,        len,        v_fresh);
            w          = between(p.w,          w,          v_fresh);
            start_off  = between(p.start_off,  start_off,  fresh);
            glide_mult = between(p.glide_mult, glide_mult, fresh);
            delay      = between(p.delay,      delay,      fresh);
        }
        next[i].a_off = a_off;
        next[i].len = len;
        next[i].w = w;
        next[i].start_off = start_off;
        next[i].glide_mult = glide_mult;
        next[i].delay = delay;
        next[i].is_white = (white_mask & (1 << i)) != 0;
    }

    bb->alt_flip = bb->alt_flip >= 0 ? -1 : 1;
    if (is_rapid) {                                                                           // Interleaved Comic Flip-Pump: keep forward, pop into alternating gaps!
        int cap_age = by(bb->dur, PART(.20));
        if (bb->age > cap_age) bb->age = cap_age;
        bb->pump = 4096;
        for (int i = 0; i < bb->count; ++i) {
            const BarkRay& src = next[i < count ? i : count - 1];
            bb->ray[i].a_off = src.a_off + bb->alt_flip * RADIANS(.11);
            int alt_s = (((i + (bb->alt_flip > 0 ? 1 : 0)) & 1) == 0) ? PART(1.08) : PART(.88);
            bb->ray[i].len = by(src.len, alt_s);
            bb->ray[i].w = src.w;
            bb->ray[i].is_white = false;
        }
        if (white_mask != 0) {
            int mid = bb->count == 3 ? 1 : (1 + (int)(next_rng(&bb->rng) & 1u));
            bb->ray[mid].is_white = true;
        }
    } else {
        bb->age = 0;
        bb->dur = 72 + ((31 * bark + 2048) >> 12);                                            // 0.28..0.40 s at 256 Hz
        bb->pump = 0;
        bb->count = count;
        bb->locked = false;
        Spot m = mouth_of(s);
        bb->lock_x = m.x;
        bb->lock_y = m.y;
        bb->lock_a = head_of(s).turn + DEGREES(10);
        for (int i = 0; i < count; ++i) bb->ray[i] = next[i];
    }

    for (int i = 0; i < count; ++i) bb->prev[i] = next[i];
    bb->prev_count = count;
    bb->since_bark = 0;
    if (white_mask != 0) bb->since_white = 0;
}

static void strike(Scene* s, int key, int strength) {      // a key, 0 to 23; Q12
    const Breed& b = DOGS[s->breed];
    int bark = s->part[BARK], hard = by(strength, b.hop);
    int open = by(PART(.35) + by(strength, PART(.65)), PART(.62) + by(bark, PART(.38)));
    if (open >= s->jaw) { s->jaw = open; s->keep_open = by(b.hold, 2048 + (strength >> 1)); }
    if (strength > s->awake) s->awake = strength;
    s->hop.go = held(s->hop.go + scale(36 * 4096 + 120 * bark, hard), -400 * 4096, 400 * 4096);
    int step = scale(30 * 4096 + 250 * bark, hard);
    if (s->paw[0].at < 10240 && s->paw[1].at < 10240) {    // one paw, and the other a moment later
        s->turn ^= 1;
        s->paw[s->turn ^ 1].go += step;
        if (step > 150 * 4096) { s->late = 33; s->late_push = by(step >> 2, PART(.55)) << 2; }
    }
    s->lean.go = held(s->lean.go - scale(20 * 4096 + 70 * bark, strength), -240 * 4096, 240 * 4096);
    s->ear.go = held(s->ear.go + scale(scale(500 * 4096 + 900 * bark, strength), EARS[s->breed].takes), -3000 * 4096, 3000 * 4096);
    s->ring.go = held(s->ring.go + (key & 1 ? -8 : 8) * strength, -18 * 4096, 18 * 4096);
    s->look = 9 * 4096 - key * 3205;                       // up to a high note, down to a low one
    s->alone = 0;
    for (int i = 0; i < s->waves; ++i) if (s->wave[i].age < 23) return;                       // a chord is one bark
    trigger_burst(s, strength);
    if (s->waves == WAVES) return;
    Wave* w = &s->wave[s->waves++];
    w->age = w->far = w->before = 0;
    w->life = PART(.55) + by(bark, PART(.6));
    w->life = (w->life + 8) >> 4;
    w->fade = 32768;
    w->strength = strength;
    w->key = key;
    w->met = false;
}

static void move_bird(Scene* s) {
    Bird* b = &s->bird;
    b->puff -= (b->puff * 56 + 2048) >> 12;
    bool lands = b->flies && b->vy > 0 && b->y > HOME_Y - 22 * 4096;
    b->swell += (b->puff - b->swell) >> 4;
    b->air += ((b->flies ? 4096 : 0) - b->air) >> 5;
    b->open += ((b->flies || b->wait ? 4096 : 0) - b->open) >> 4;
    b->legs += ((!b->flies || lands ? 4096 : 0) - b->legs) >> (b->flies ? 6 : 4);
    b->duck += ((b->wait ? 4096 : 0) - b->duck) >> 3;
    int nose = b->wait ? 5 : !b->flies ? 0 : lands ? 13 : 3;   // it leans back to jump, climbs head up, evens out, and leans back to land
    b->pitch += (nose * 4096 + (b->flies && !lands ? held(-b->vy >> 3, 0, 11 * 4096) : 0) - b->pitch) >> 5;
    if (b->wait) {                                         // it crouches, and then it jumps
        if (b->on_head) { Spot top = head_top(s); b->x = top.x << 4; b->y = top.y << 4; }
        b->flap += 1100;
        if (--b->wait) return;
        b->vx += b->to_vx; b->vy = b->to_vy;
        b->flies = true;
    }
    bool seeks = s->perched && !s->waves;
    if (!s->perched && !b->flies) {                        // on the ground
        b->x += (HOME_X - b->x) >> 7;
        return;
    }
    Spot top = {0, 0};
    int dx = 0, dy = 0, far = 0;
    if (seeks) {
        top = head_top(s);
        dx = (top.x << 4) - b->x; dy = (top.y << 4) - b->y;
        far = length(dx >> 4, dy >> 4);
        if (far > PX(4)) b->flies = true;
    }
    if (!b->flies) {
        if (seeks) { b->x = top.x << 4; b->y = top.y << 4; b->vx = b->vy = 0; }
        return;
    }
    b->flap += b->vy > 0 && !seeks ? 800 : 1100;            // four beats a second; fewer as it glides down
    if (seeks) {                                           // to the dog's head, from above
        int over_it = far < PX(80) ? far * 5 + (far >> 2) : 26 * 4096;                       // 26 pixels at 80 away, Q12
        b->vx += (dx * 9 - ((b->vx * 269) >> 6)) >> 8;
        b->vy += ((dy - over_it) * 11 - ((b->vy * 294) >> 6)) >> 8;
        b->left = dx < 0;
        if (far < PX(3)) { b->flies = false; b->left = false; }
    } else {                                               // off, and down again to its place in the grass
        b->vx += ((HOME_X - b->x) * 5 - ((b->vx * 5) >> 1) - (b->vx >> 3)) >> 8;
        b->vy += b->vy < 0 ? 260 * 16 : (130 * 4096 - b->vy - (b->vy >> 2)) >> 8;
        if (lands && b->vy > 36 * 4096) b->vy -= b->vy >> 6;      // it brakes before it touches the ground
        b->left = true;
        if (b->y < 96 * 4096 && b->vy < 0) b->vy -= b->vy >> 3;
    }
    if (b->x > 418 * 4096 && b->vx > 0) b->vx -= b->vx >> 4;
    int prev_y = b->y;
    b->x += b->vx >> 8;
    b->y += b->vy >> 8;
    // Keep startled bird cleanly below the "BARK" label (bottom at y=32, bird wingtip reaches ~17 px above b->y -> ceiling y=58).
    enum { BIRD_TOP = 58 * 4096, SCREEN_TOP = 18 * 4096 };
    if (seeks) {
        if (b->y < SCREEN_TOP) { b->y = SCREEN_TOP; if (b->vy < 0) b->vy = 0; }
    } else if (b->y < BIRD_TOP) {
        if (prev_y >= BIRD_TOP) { b->y = BIRD_TOP; if (b->vy < 0) b->vy = 0; }
        else {                                             // startled off the dog's head: glide downward so it clears BARK
            if (b->vy < 0) b->vy = 0;
            if (b->vy < 90 * 4096) b->vy += 2048;
        }
    }
    if (!s->perched && b->y >= HOME_Y) { b->y = HOME_Y; b->vy = b->vx = 0; b->flies = false; }
}

enum { LOUD = PART(.65) };

static void move_waves(Scene* s) {
    if (!s->waves) return;
    Spot m = mouth_of(s);
    int bark = s->part[BARK], kept = 0;
    for (int i = 0; i < s->waves; ++i) {
        Wave* w = &s->wave[i];
        w->before = w->far;
        ++w->age;
        w->fade -= (w->fade * 331) >> 15;
        w->far = 12 * 4096 + (((38 * 4096 + 76 * bark) >> 8) * ((32768 - w->fade) >> 3) >> 4);
        int spent = w->age < w->life ? over(w->age, w->life) >> 4 : 4096;
        int force = by(by(w->strength, PART(.12) + bark), 4096 - by(spent, PART(.4)));
        for (int k = 0; k < TUFTS; ++k) {
            int d = (s->tuft[k].x - m.x) * 16;
            if (d <= 0 || d <= w->before || d > w->far) continue;
            int felt = force;
            if (s->tuft[k].kind == FACE) {                 // only a loud bark moves it: a hard key with the knob far up
                int loud = by(w->strength, bark) - LOUD;
                felt = loud < 0 ? 0 : by(force, PART(.55) + loud);
            }
            s->tuft[k].push += felt * 26;
        }
        Bird* b = &s->bird;
        if (!w->met && force > PART(.05)) {
            int d = length((b->x >> 4) - m.x, (b->y >> 4) - m.y) * 16 - 48 * 4096, most = 34 * 4096 + 60 * bark;
            if (s->perched ? w->age > 5 : w->far >= (d < most ? d : most)) {
                w->met = true;
                b->puff = 4096;
                if (force > PART(.3) || s->perched) {
                    int high = by(PART(.45) + force, PART(.35) + w->key * 116);
                    int vy = -(50 * (PART(.45) + force) + 110 * high), vx = 60 * force + (s->perched ? 150 * 4096 : 0);
                    if (s->perched) {
                        vy = 20 * 4096;                    // swoop off the dog's head so it clears cleanly under BARK
                    } else if (b->flies && b->y < 122 * 4096) {
                        int room = held((b->y - 58 * 4096) >> 6, 0, 4096);
                        vy = by(vy >> 4, room) << 4;       // taper upward kick smoothly near the ceiling
                    }
                    if (b->flies) { b->vy = vy; b->vx += vx; }
                    else {
                        if (!b->wait) { b->wait = 28; b->flap = 0; b->on_head = s->perched; }                      // a tenth of a second
                        b->to_vx = vx; b->to_vy = vy;
                    }
                }
                s->perched = false;
            }
        }
        if (w->age < 307) s->wave[kept++] = *w;
    }
    s->waves = kept;
}

static void step(Scene* s) {                               // 1/256 of a second
    const Breed& b = DOGS[s->breed];
    for (int i = 0; i < BREED; ++i) { int d = s->want[i] - s->part[i]; s->part[i] += d > 15 || d < -15 ? d >> 4 : d; }
    // the jaw, and the head it throws back
    if (s->keep_open > 0) --s->keep_open; else s->jaw -= (s->jaw * b.shut + 2048) >> 12;
    s->open += ((s->jaw - s->open) * (s->jaw > s->open ? 620 : 453) + 2048) >> 12;
    pull(&s->toss, 520 * (-by(b.up, s->open) - s->toss.at) - 34 * s->toss.go);
    go(&s->toss);
    if (s->awake > 0) s->awake -= ((s->awake * 21) >> 12) + 1;
    pull(&s->hop, -240 * s->hop.at - 11 * s->hop.go);
    go(&s->hop);
    if (s->late > 0 && --s->late == 0) s->paw[s->turn].go += s->late_push;
    for (int i = 0; i < 2; ++i) {
        Spring* p = &s->paw[i];
        pull(p, -150 * p->at - 12 * p->go);
        go(p);
        if (p->at < 0) p->at = p->go = 0;
    }
    pull(&s->lean, -200 * s->lean.at - 12 * s->lean.go);
    go(&s->lean);
    // where it looks: at the bird, or to the note
    int rise = held((s->bird.y - HOME_Y) >> 4, -90 * 256, 0), at_bird = 9 * 4096 + ((rise * 1547) >> 8);                     // 34 degrees for 90 pixels
    int look = s->perched ? -13 * 4096 : at_bird + scale(s->look - at_bird, s->awake < PART(.6) ? s->awake : PART(.6));
    pull(&s->tilt, 120 * (look + b.tilt - s->tilt.at) - 13 * s->tilt.go);
    go(&s->tilt);
    const Hang& hang = EARS[s->breed];
    pull(&s->ear, -170 * s->ear.at - hang.still * s->ear.go - scale(4 * s->tilt.go + ((s->toss.go * 13) >> 3) + ((s->hop.go * 3) >> 1), hang.takes));
    go(&s->ear);
    s->ear.at = held(s->ear.at, -40 * 4096, 150 * 4096);
    pull(&s->ring, -150 * s->ring.at - 5 * s->ring.go - (s->tilt.go >> 6) - (s->hop.go >> 7));
    go(&s->ring);
    if (s->ring.at > PART(1.45)) { s->ring.at = PART(1.45); if (s->ring.go > 0) s->ring.go = 0; }
    else if (s->ring.at < -PART(1.45)) { s->ring.at = -PART(1.45); if (s->ring.go < 0) s->ring.go = 0; }
    if (s->part[WAG] > PART(.02)) s->wag = (s->wag + 307 + by(461, s->part[WAG])) & 0xffff;
    s->breath = (s->breath + 107) & 0xffff;
    if (++s->clock >= 614) s->clock = 0;                   // it blinks every 2.4 seconds
    BarkBurst* bb = &s->burst;
    if (bb->since_bark < 512) ++bb->since_bark;
    if (bb->since_white < 512) ++bb->since_white;
    if (bb->count > 0) {
        ++bb->age;
        if (bb->pump > 0) { bb->pump -= ((bb->pump * 233) >> 12) + 1; if (bb->pump < 0) bb->pump = 0; }
        if (bb->age < 16 || !bb->locked) {                 // track mouth through peak head toss (~62 ms), then detach forward
            Spot m = mouth_of(s);
            bb->lock_x = m.x;
            bb->lock_y = m.y;
            bb->lock_a = head_of(s).turn + DEGREES(10);
            if (bb->age >= 16) bb->locked = true;
        }
        if (bb->age >= bb->dur) bb->count = 0;
    }
    move_waves(s);
    for (int i = 0; i < TUFTS; ++i) {
        Tuft* t = &s->tuft[i];
        if (!t->bend && !t->push) continue;
        t->push += (-90 * t->bend - ((t->push * 9) >> 1)) >> 8;
        t->bend += t->push >> 8;
        if (away(t->bend) < 200 && away(t->push) < 1600) t->bend = t->push = 0;
    }
    if (s->alone < ALONE) ++s->alone; else if (!s->waves && !s->bird.flies && !s->bird.wait) s->perched = true;
    move_bird(s);
}

static void move_scene(Scene* s, const int* values, u32 ms) {
    if (ms > 100u) ms = 100u;
    for (int i = 0; i < BREED; ++i) s->want[i] = (held(values[i], 0, 100) * 5243) >> 7;
    int breed = held(values[BREED], 0, BREEDS - 1);
    if (!s->ready) for (int i = 0; i < BREED; ++i) s->part[i] = s->want[i];
    s->ready = true;
    s->breed = breed;
    s->left_us += (int)ms * 256;
    while (s->left_us >= 1000) { s->left_us -= 1000; step(s); }
}

// ---------------------------------------------------------------- one line round all the bones

static void add(Scene* s, Spot a, int r, Spot b, int r2, int melt) {
    if (s->bones == BONES) return;
    Bone o = {a.x, a.y, r, b.x, b.y, r2, melt};
    s->bone[s->bones++] = o;
}

static inline int cell_of(int v, int from) { return ((v - from * 256) * 26215) >> 25; }     // Q8 to a line of the CELL=5 grid

static void lay(short* depth, const Bone& b) {             // melts one bone into those there are
    int more = (b.r > b.r2 ? b.r : b.r2) + b.melt + PX(3);
    int i0 = held(cell_of((b.x < b.x2 ? b.x : b.x2) - more, GRID_X), 0, GRID_WIDE - 1), i1 = held(cell_of((b.x < b.x2 ? b.x2 : b.x) + more, GRID_X) + 1, 0, GRID_WIDE - 1);
    int j0 = held(cell_of((b.y < b.y2 ? b.y : b.y2) - more, GRID_Y), 0, GRID_TALL - 1), j1 = held(cell_of((b.y < b.y2 ? b.y2 : b.y) + more, GRID_Y) + 1, 0, GRID_TALL - 1);
    int dx = b.x2 - b.x, dy = b.y2 - b.y, size = length(dx, dy), ux, uy;
    unit(dx, dy, size, &ux, &uy);
    int wider = b.r2 - b.r, taper = 0;
    if (size >= 4) { taper = away(wider) < size ? over(away(wider), size) >> 4 : 4096; if (wider < 0) taper = -taper; }
    int melt = b.melt, soft = over(256, melt) >> 6;        // 1/(4 melt), Q12
    int py = (GRID_Y + j0 * CELL) * 256 - b.y, start = (GRID_X + i0 * CELL) * 256 - b.x;
    for (int j = j0; j <= j1; ++j, py += CELL * 256) {
        int px = start, along = px * ux + py * uy, side = px * uy - py * ux;
        short* at = depth + j * GRID_WIDE + i0;
        for (int i = i0; i <= i1; ++i, ++at, px += CELL * 256, along += ux * (CELL * 256), side += uy * (CELL * 256)) {
            int t = along >> 12, d;
            if (t <= 0 || t >= size) {
                int qx = t <= 0 ? px : px - dx, qy = t <= 0 ? py : py - dy, r = t <= 0 ? b.r : b.r2, most = r + melt + (*at < PX(5) ? *at : PX(5)), n = qx * qx + qy * qy;
                if (most <= 0 || n >= most * most) continue;                               // too far off to change what is there
                d = (root((u32)n) >> 6) - r;
            }
            else d = (away(side) >> 12) - b.r - ((taper * t) >> 12);
            int was = *at, apart = melt - away(was - d), low = d < was ? d : was;
            if (apart > 0) low -= (((apart * apart) >> 6) * soft) >> 14;
            *at = (short)low;
        }
    }
}

static Spot crossing(const Scene* s, int key) {            // where the line crosses this side of a cell
    int c = key >> 1;
    int j = (c * 4855) >> 18;                              // exact c / GRID_WIDE (54) for all c < 2268
    int i = c - j * GRID_WIDE;
    int a = s->depth[c], b = s->depth[key & 1 ? c + 1 : c + GRID_WIDE], part = (over(away(a), away(a) + away(b)) * (CELL * 256)) >> 16;
    Spot p = {(GRID_X + i * CELL) * 256, (GRID_Y + j * CELL) * 256};
    if (key & 1) p.x += part; else p.y += part;
    return p;
}

static int outline(Scene* s) {                             // answers how many spots it left in raw
    enum { T = 0, R, B, L };
    static const signed char WAY[16][4] = {{-1}, {L, T, -1}, {T, R, -1}, {L, R, -1}, {R, B, -1}, {L, T, R, B}, {T, B, -1}, {L, B, -1},
                                           {B, L, -1}, {B, T, -1}, {T, R, B, L}, {B, R, -1}, {R, L, -1}, {R, T, -1}, {T, L, -1}, {-1}};
    short* depth = s->depth;
    for (int i = 0; i < CELLS / 2; ++i) ((word*)(void*)depth)[i] = (u32)PX(60) << 16 | (u32)PX(60);
    for (int i = 0; i < s->bones; ++i) lay(depth, s->bone[i]);
    for (int i = 0; i < GRID_WIDE; ++i) { short* a = depth + i; short* b = depth + CELLS - GRID_WIDE + i; if (*a < 1) *a = 1; if (*b < 1) *b = 1; }          // it always closes
    for (int j = 0; j < GRID_TALL; ++j) { short* a = depth + j * GRID_WIDE; short* b = a + GRID_WIDE - 1; if (*a < 1) *a = 1; if (*b < 1) *b = 1; }
    for (int i = 0; i < CELLS; ++i) ((word*)(void*)s->next)[i] = 0xffffffffu;
    for (int j = 0; j + 1 < GRID_TALL; ++j) for (int i = 0; i + 1 < GRID_WIDE; ++i) {
        int c = j * GRID_WIDE + i;
        const short* d = depth + c;
        int every = d[0] & d[1] & d[GRID_WIDE] & d[GRID_WIDE + 1], any = d[0] | d[1] | d[GRID_WIDE] | d[GRID_WIDE + 1];
        if (every < 0 || any >= 0) continue;               // all inside, or all outside
        int m = (d[0] < 0) | (d[1] < 0) << 1 | (d[GRID_WIDE + 1] < 0) << 2 | (d[GRID_WIDE] < 0) << 3;
        const int side[4] = {2 * c + 1, 2 * c + 2, 2 * (c + GRID_WIDE) + 1, 2 * c};
        const signed char* w = WAY[m];
        s->next[side[w[0]]] = (u16)side[w[1]];
        if (w[2] >= 0) s->next[side[w[2]]] = (u16)side[w[3]];
    }
    int best = 0, kept = 1;                                // the longest line is the dog
    for (int k = 0; k < 2 * CELLS; ++k) {
        if (!(k & 1) && ((const word*)(const void*)s->next)[k >> 1] == 0xffffffffu) { ++k; continue; }
        if (s->next[k] == NOWHERE) continue;
        u16* to = s->chain[kept ^ 1];
        int n = 0, at = k;
        while (at != NOWHERE) {
            int then = s->next[at];
            s->next[at] = NOWHERE;
            if (then != NOWHERE && n < LONGEST) to[n++] = (u16)at;
            at = then;
        }
        if (n > best) { best = n; kept ^= 1; }
    }
    for (int i = 0; i < best; ++i) s->raw[i] = crossing(s, s->chain[kept][i]);
    return best;
}

static void even_out(Scene* s, int n, Spot from) {         // the same line in STEPS even steps, the first nearest to `from`
    int first = 0, near = 1 << 30, sum = 0;
    for (int i = 0; i < n; ++i) { int d = away(s->raw[i].x - from.x) + away(s->raw[i].y - from.y); if (d < near) { near = d; first = i; } }
    s->along[0] = 0;
    for (int i = 0, a = first; i < n; ++i) {
        int b = a + 1 < n ? a + 1 : 0;
        sum += length(s->raw[b].x - s->raw[a].x, s->raw[b].y - s->raw[a].y);
        s->along[i + 1] = sum;
        a = b;
    }
    u32 stride = ((u32)(sum >> 3) * 52429u) >> 8;          // Q20: sum * 4096 / 160 (STEPS)
    u32 where = 0;
    int j = 0, a = first;
    for (int i = 0; i < STEPS; ++i, where += stride) {
        int t = (int)(where >> 12);
        while (j + 1 < n && s->along[j + 1] < t) { ++j; a = a + 1 < n ? a + 1 : 0; }
        int b = a + 1 < n ? a + 1 : 0, whole = s->along[j + 1] - s->along[j], part = t - s->along[j];
        part = whole < 1 || part <= 0 ? 0 : part >= whole ? 4096 : over(part, whole) >> 4;
        s->even[i].x = between(s->raw[a].x, s->raw[b].x, part);
        s->even[i].y = between(s->raw[a].y, s->raw[b].y, part);
    }
}

// ---------------------------------------------------------------- shapes that go with the head, as they were drawn: spots from the neck

enum { MOVE = 1, LINE, QUAD, CUBIC };
#define P2(x, y) PX(x), PX(y)
static const short FRINGE[] = {MOVE, P2(-7, -31), CUBIC, P2(2, -46), P2(30, -42), P2(35, -19), QUAD, P2(38, -6), P2(27, -9), QUAD, P2(20, -3), P2(13, -11), QUAD, P2(4, -10), P2(3, -20), QUAD, P2(-4, -22), P2(-7, -31), 0};
static const short FRINGE_LOCK[] = {MOVE, P2(27, -9), QUAD, P2(27, -20), P2(19, -27), 0};
static const short BEARD[] = {MOVE, P2(27, 2), LINE, P2(51, 4), QUAD, P2(55, 8), P2(52, 13), QUAD, P2(49, 19), P2(42, 16), QUAD, P2(36, 17), P2(33, 12), QUAD, P2(27, 10), P2(27, 2), 0};
static const short MOUSTACHE[] = {MOVE, P2(29, -10), QUAD, P2(41, -12), P2(52, -7), QUAD, P2(58, -2), P2(54, 4), QUAD, P2(41, 2), P2(30, 5), QUAD, P2(24, 4), P2(25, -2), QUAD, P2(25, -8), P2(29, -10), 0};
static const short MOUSTACHE_EDGE[] = {MOVE, P2(54, 4), QUAD, P2(45, 2), P2(35, 4), 0};
static const short TONGUE_84[] = {MOVE, P2(29, 6), CUBIC, P2(30, -8), P2(44, -7), P2(48, 6), 0};
static const short BROW[] = {MOVE, P2(12, -30.5), QUAD, P2(25, -32.5), P2(33, -27), QUAD, P2(38, -23), P2(36, -19), QUAD, P2(29, -25), P2(21, -25), QUAD, P2(15, -26), P2(12, -30.5), 0};
static const short FOLDED_EAR[] = {MOVE, P2(-13, -28), QUAD, P2(-3, -36), P2(8, -31), QUAD, P2(10, -18), P2(4, -7), QUAD, P2(1, -4), P2(-2, -8), QUAD, P2(-11, -17), P2(-13, -28), 0};

static Spot jawed(const Jaw& j, int x, int y, int part = 4096) { return at(turned(j.head, j.x, j.y, by(j.open, part)), x, y); }
static Spot hung(const Jaw& j, int x, int y) { return at(turned(j.head, j.x, j.y, j.open + by(j.lag, held((y * 293) >> 8, 0, 4096))), x, y); }                    // all of the lag from 14 pixels down

static void trace(Pen* p, const Frame& f, const short* d, const Jaw* jaw = 0) {
#define NEXT(o) (jaw ? hung(*jaw, d[o], d[(o) + 1]) : at(f, d[o], d[(o) + 1]))
    while (*d) {
        int what = *d++;
        if (what <= LINE) { p->to(NEXT(0)); d += 2; }
        else if (what == QUAD) { Spot a = NEXT(0), b = NEXT(2); p->quad(a, b); d += 4; }
        else { Spot a = NEXT(0), b = NEXT(2), e = NEXT(4); p->cubic(a, b, e); d += 6; }
    }
#undef NEXT
}

// ---------------------------------------------------------------- the dog

static void find_pose(const Scene* s, Pose* p) {
    const Breed& b = DOGS[s->breed];
    p->b = &b;
    p->coat = s->part[FUZZ];
    int reach = by(s->part[WAG], PART(2.2)), quick = away(s->hop.go) >> 12;
    p->swing = (sine(s->wag) * (reach > 4096 ? 4096 : reach)) >> 14;
    p->fat = by(p->coat, PX(5.1) + (quick < 100 ? quick * 5 : PX(2)));
    p->hip.x = b.hip;                                      // the tail wags, not the dog
    p->hip.y = PX(GROUND - 1) - b.hip_r - by(PX(5.5), p->coat);
    p->chest.x = b.chest_x + by(s->lean.at >> 4, PART(.7));
    p->chest.y = b.chest_y - by(s->hop.at >> 4, PART(.8)) + ((sine(s->breath + RADIANS(.6)) * PX(.7)) >> 14);
    p->head = head_of(s);
    p->neck.x = p->head.x; p->neck.y = p->head.y;
    p->skull = at(p->head, b.skull_x, b.skull_y);
    p->snout = at(p->head, b.snout_x, b.snout_y);
    p->jaw.head = p->head;
    p->jaw.x = PX(12); p->jaw.y = b.snout_y + PX(2);
    int shut = 4096 - s->open * 2;
    p->jaw.open = by(b.ajar, shut > 0 ? shut : 0) + by(b.gap, s->open);
    p->jaw.lag = turn_of(held(scale(s->ear.at, PART(.1)), -5 * 4096, 10 * 4096));
    p->foot_r = (b.leg >> 1) + PX(1.8);
    p->toe.x = b.chest_x - b.leg - b.cuff - PX(3) - p->foot_r;
    p->toe.y = PX(GROUND) - p->foot_r;
    p->heel.x = p->toe.x - PX(23); p->heel.y = p->toe.y;
    p->shin_r = b.hip_r >> 1;
    p->knee.x = p->toe.x - PX(1) - p->shin_r;
    p->knee.y = PX(GROUND) - by(b.hip_r, b.knee);
    p->knee_r = p->shin_r + by(PX(2.5), p->coat);
}

static void joints(const Scene* s, const Pose& p, int on, int paw, Spot* q) {                 // a lifted paw folds: the knee comes forward, the paw hangs under it
    int z = (s->paw[paw].at * 3) >> 5, foot = PX(GROUND) - by(p.b->leg, PART(.8)), x = p.chest.x + on, y = p.chest.y + PX(8);
    q[0].x = x + PX(3); q[0].y = y;
    q[1].x = x + PX(6) + ((z * 3) >> 2); q[1].y = ((y + foot) >> 1) + PX(6) - ((z * 3) >> 2);
    q[2].x = x + PX(5) + by(z, PART(.42)); q[2].y = foot - z;
    q[3].x = x + PX(12) + by(z, PART(.36)); q[3].y = foot + PX(.5) - by(z, PART(.78));
}

static void set_bones(Scene* s, const Pose& p) {
    const Breed& b = *p.b;
    int fat = p.fat;
    s->bones = 0;
    Spot waist = {between(p.hip.x, p.chest.x, b.waist_at) + b.waist_on, between(p.hip.y, p.chest.y, b.waist_at) + b.waist_down};
    add(s, p.hip, b.hip_r + fat, waist, b.waist_r + fat, PX(2));
    add(s, waist, b.waist_r + fat, p.chest, b.chest_r + fat, PX(2));
    if (b.ruff_r) {
        Spot ruff = {b.ruff_x + (s->lean.at >> 4), b.ruff_y - by(s->hop.at >> 4, PART(.8))};
        add(s, p.chest, by(b.chest_r, PART(.8)) + fat, ruff, b.ruff_r + fat, PX(12));
    }
    Spot breast = {p.chest.x + PX(6), p.chest.y - PX(6)};
    add(s, breast, by(b.chest_r, PART(.74)) + fat, p.neck, b.neck_r + by(fat, PART(.6)), PX(12));
    if (p.coat > PART(.02)) {
        int r = by(b.skull_r, PART(.6) + by(p.coat, PART(.36)));
        add(s, at(p.head, b.skull_x - PX(3), b.skull_y - PX(7)), r, at(p.head, b.skull_x + PX(3), b.skull_y - PX(8)), r, PX(6));
    }
    if (b.brick) {
        add(s, p.neck, b.neck_r, at(p.head, PX(-1), PX(-14)), PX(12.5), PX(9));
        add(s, at(p.head, PX(-3), PX(-17)), PX(13.5), at(p.head, PX(15), PX(-18)), PX(12.5), PX(6));
        add(s, at(p.head, PX(12), PX(-8)), PX(11), at(p.head, PX(46), PX(-5)), PX(8), PX(5));
    } else {
        add(s, p.neck, b.neck_r, p.skull, by(b.skull_r, PART(.86)), PX(10));
        add(s, p.skull, b.skull_r, p.skull, b.skull_r, PX(8));
        add(s, at(p.head, b.skull_x + PX(4), b.skull_y + PX(4)), by(b.skull_r, PART(.72)), at(p.head, b.snout_x, b.snout_y - by(b.snout_r, PART(.12))), by(b.snout_r, PART(.88)), PX(12));
    }
    Spot q[4];
    joints(s, p, 0, 0, q);
    int shin = by(b.leg, PART(.8));
    add(s, q[0], b.leg + PX(3), q[1], b.leg, PX(7));
    add(s, q[1], b.leg, q[2], shin + b.cuff, PX(7));
    add(s, q[2], shin + by(b.cuff, PART(.6)), q[3], (b.leg * 3) >> 2, PX(7));
    int kr = p.shin_r;
    Spot calf = {p.knee.x - (kr >> 2), p.knee.y + by(kr, PART(.3))}, hock = {p.heel.x + PX(2), PX(GROUND - 1) - by(b.leg, PART(.85))};
    add(s, p.hip, by(b.hip_r, PART(.95)), p.knee, p.knee_r, PX(7));
    add(s, calf, by(kr, PART(.8)), hock, by(b.leg, PART(.85)), PX(4));
    add(s, p.heel, p.foot_r, p.toe, p.foot_r, PX(2.5));
    // the jaw
    int jr = by(b.snout_r, PART(.36)) + PX(1.2), fx = b.front_x - PX(3), jx = b.corner_x + PX(3);
    if (jx > PX(24)) jx = PX(24);
    add(s, jawed(p.jaw, jx, by(b.corner_y, PART(.4)) + by(b.front_y, PART(.6)) + by(jr, PART(.4))), jr, jawed(p.jaw, fx - jr, b.front_y + jr), jr, PX(9));
    int cx = ((b.corner_x + b.front_x) >> 1) - PX(13);
    add(s, jawed(p.jaw, cx, b.front_y - PX(2), 0), PX(7), jawed(p.jaw, cx, b.front_y + PX(1), 2048), PX(7), PX(6));
    add(s, jawed(p.jaw, cx, b.front_y - PX(2), 2048), PX(7), jawed(p.jaw, cx, b.front_y + PX(1), 4096), PX(7), PX(6));
}

static void grow_coat(Scene* s, const Pose& p) {           // the outline swells into round puffs, like a cloud's
    if (p.coat < PART(.02)) {
        for (int i = 0; i < STEPS; ++i) { Spot a = s->even[i], b = s->even[i + 1 < STEPS ? i + 1 : 0]; s->skin[i].x = (a.x + b.x) >> 1; s->skin[i].y = (a.y + b.y) >> 1; }
        return;
    }
    int full = by(PX(3.7), p.coat), clear = p.b->snout_r + PX(14), full_at = clear + PX(12), behind = p.hip.x + by(p.b->hip_r, PART(.6));
    int low_back = PX(GROUND - 6), low_front = PX(GROUND - 34) - by((s->paw[0].at * 3) >> 5, PART(.6));
    u32 phase = 0;
    for (int i = 0; i < STEPS; ++i, phase += 13926u) {     // 34 puffs all round (160 steps)
        Spot c = s->even[i], a = s->even[i >= 2 ? i - 2 : i + STEPS - 2], b = s->even[i < STEPS - 2 ? i + 2 : i + 2 - STEPS];
        int sx = c.x - p.snout.x, sy = c.y - p.snout.y, from_snout = sx > full_at || sx < -full_at ? PX(12) : length(sx, sy) - clear, from_ground = (c.x < behind ? low_back : low_front) - c.y;
        s->skin[i] = c;
        if (from_snout <= 0 || from_ground <= 0) continue;
        int h = full;
        if (from_snout < PX(12)) h = (h * ((from_snout * 341) >> 8)) >> 12;
        if (from_ground < PX(14)) h = (h * ((from_ground * 293) >> 8)) >> 12;
        h = (h * PUFF[(phase >> 8) & 255u]) >> 12;
        int dx = b.x - a.x, dy = b.y - a.y, ux, uy;
        unit(dx, dy, length(dx, dy), &ux, &uy);
        s->skin[i].x -= by(h, uy);
        s->skin[i].y += by(h, ux);
    }
}

static int spare(Spot* p, int n) {                         // leaves out the spots a straight line does without; answers how many stay
    int kept = 1, from = 0;
    for (int i = 1; i < n; ++i) {                          // may i go? only if all since the last kept one lie on the line to i + 1
        bool goes = i + 1 < n && i - from < 12;
        if (goes) {
            Spot a = p[kept - 1];
            int dx = p[i + 1].x - a.x, dy = p[i + 1].y - a.y, size = length(dx, dy), ux, uy;
            unit(dx, dy, size, &ux, &uy);
            for (int k = from + 1; k <= i && goes; ++k) goes = away(((p[k].x - a.x) * uy - (p[k].y - a.y) * ux) >> 12) < 64;                        // a quarter of a pixel
        }
        if (!goes) { p[kept++] = p[i]; from = i; }
    }
    return kept;
}

static void draw_far_legs(Scene* s, const Pose& p) {
    Canvas* c = &s->canvas;
    Spot shin[2] = {{p.knee.x + PX(7), p.knee.y + PX(2)}, {p.heel.x + PX(13), PX(GROUND - 9)}}, foot[2] = {{p.heel.x + PX(12), p.toe.y - PX(1)}, {p.toe.x + PX(10), p.toe.y - PX(1)}};
    int w = by(p.shin_r, PART(1.6)), f = p.foot_r * 2 - PX(1), l = by(p.b->leg, PART(1.6));
    Spot q[4];
    joints(s, p, PX(14), 1, q);
    q[0].y += PX(6);
    strokes(c, shin, 2, false, w + PX(2)); strokes(c, foot, 2, false, f + PX(2)); ink(c, BLUE_LOW);
    strokes(c, shin, 2, false, w - PX(2)); strokes(c, foot, 2, false, f - PX(2)); ink(c, NIGHT);
    strokes(c, q, 4, false, l + PX(2)); ink(c, BLUE_LOW);
    strokes(c, q, 4, false, l - PX(2)); ink(c, NIGHT);
}

static void draw_tail(Scene* s, const Pose& p, u32 skin) {
    Canvas* c = &s->canvas;
    const Breed& b = *p.b;
    Spot t[13];
    int x = p.hip.x - by(b.hip_r, b.brick ? 4096 : PART(.8)) - by(PX(5.5), p.coat), y = PX(GROUND) - by(b.hip_r, PART(.6)), turn = b.tail_turn;
    int bend = RADIANS(.035) + by(p.swing, RADIANS(.04)), piece = (b.tail * 5461 + 32768) >> 16;
    for (int i = 0; i < 13; ++i) {
        t[i].x = x; t[i].y = y;
        turn += by(bend, 4096 + i * PART(.12));
        x += (cosine(turn) * piece) >> 14;
        y += (sine(turn) * piece) >> 14;
    }
    strokes(c, t, 13, false, PX(4.4));
    ink(c, GREY);
    Spot e = t[12];
    if (s->part[WAG] > 2048 && away(p.swing) > PART(.75)) {
        int to = p.swing < 0 ? -1 : 1;
        Pen& m = fresh(s, 0);
        m.to(e.x - to * PX(5), e.y - PX(9));
        Spot m1 = {e.x - to * PX(10), e.y - PX(6)}, m2 = {e.x - to * PX(12), e.y};
        m.quad(m1, m2);
        line(c, m, PX(1.6), GREY, PART(.6));
    }
    if (p.coat > PART(.3)) {                               // a pom at its end
        int how = by(p.coat - PART(.3), PART(1.42857)), r = PX(2.4) + by(PX(6), how), h = PX(.4) + by(PX(1.9), how), from = by(p.swing, RADIANS(.8));
        Pen& m = fresh(s, 0);
        for (int i = 0; i < 56; ++i) {
            int z = r + by(h, PUFF[(i * 32) & 255]), a = from + i * 1170;
            m.to(e.x + ((cosine(a) * z) >> 14), e.y + ((sine(a) * z) >> 14));
        }
        shape(c, m, skin);
        ring(c, m, PX(2), BLUE);
    }
}

static void draw_locks(Scene* s, const Pose& p) {          // the haunch, and locks once there is a coat
    Canvas* c = &s->canvas;
    const Breed& b = *p.b;
    int kr = p.shin_r, r = p.knee_r;
    Pen& h = fresh(s, 0);
    h.to(p.knee.x - by(kr, PART(2.05)), p.knee.y + by(kr, PART(.1)));
    Spot h1 = {p.knee.x - by(kr, PART(1.45)), p.knee.y - by(kr, PART(1.15))}, h2 = {p.knee.x + by(kr, PART(.45)), p.knee.y - by(kr, PART(1.75))}, h3 = {p.knee.x + by(r, PART(.95)), p.knee.y - by(r, PART(.22))};
    h.cubic(h1, h2, h3, 4);
    line(c, h, PX(1.9), BLUE);
    if (p.coat <= PART(.25)) return;
    int show = p.coat >= PART(.55) ? 4096 : by(p.coat - PART(.25), PART(3.3333));
    for (int i = 0; i < b.curls; ++i) {
        int x = between(p.hip.x, p.chest.x, b.curl[i][0]) - PX(5.5), y = between(p.hip.y, p.chest.y, b.curl[i][0]) + b.curl[i][1];
        Pen& m = fresh(s, 0);
        m.to(x, y);
        Spot m1 = {x + PX(5.5), y + PX(6.5)}, m2 = {x + PX(11), y};
        m.quad(m1, m2);
        line(c, m, PX(1.8), BLUE, (show * 3) >> 2);
    }
}

static void draw_eye(Scene* s, const Pose& p) {            // '73 squeezes them shut on a bark, '79 narrows them
    Canvas* c = &s->canvas;
    const Breed& b = *p.b;
    Spot e = at(p.head, b.eye_x, b.eye_y);
    bool blinks = s->clock < 28;
    if (p.b == &DOGS[0]) { dot(c, e, PX(3.4), PALE); return; }
    if (blinks || (p.b == &DOGS[1] && s->open > 2048)) {
        int bow = p.b == &DOGS[1] ? PX(-5) : PX(1);
        Pen& m = fresh(s, 0);
        m.to(at(p.head, b.eye_x - PX(4.5), b.eye_y - (bow >> 2)));
        m.quad(at(p.head, b.eye_x, b.eye_y + bow), at(p.head, b.eye_x + PX(4.5), b.eye_y - (bow >> 2)));
        line(c, m, PX(2.2), PALE);
    } else if (p.b == &DOGS[2]) {
        int narrow = (s->open * 3) >> 1;
        oval(c, e, PX(3.8), between(PX(2.9), PX(1.6), narrow < 4096 ? narrow : 4096), p.head.turn + DEGREES(14), PALE);
    } else dot(c, e, PX(3.2), PALE);
}

static void draw_muzzle(Scene* s, const Pose& p) {         // '84: a beard on the jaw, a moustache over it
    Canvas* c = &s->canvas;
    if (p.jaw.open > RADIANS(.03)) {
        Pen& in = fresh(s, 0); Pen& tongue = fresh(s, 1);
        in.to(at(p.head, PX(27), PX(2))); in.to(at(p.head, PX(53), PX(2))); in.to(hung(p.jaw, PX(52), PX(4))); in.to(hung(p.jaw, PX(27), PX(6)));
        shape(c, in, THROAT);
        trace(&tongue, p.head, TONGUE_84, &p.jaw);
        shape(c, tongue, RED);
    }
    Pen& beard = fresh(s, 0); Pen& lip = fresh(s, 1); Pen& rim = fresh(s, 2);   // both are lined first and filled after: no seam until the mouth opens
    trace(&beard, p.head, BEARD, &p.jaw);
    trace(&lip, p.head, MOUSTACHE);
    ring(c, beard, PX(4), BLUE); ring(c, lip, PX(4), BLUE);
    shape(c, beard, BLUE_LOW); shape(c, lip, BLUE_LOW);
    if (s->open < PART(.1)) { trace(&rim, p.head, MOUSTACHE_EDGE); line(c, rim, PX(2), BLUE); }
}

static Spot on_curve(Spot a, Spot b, Spot e, int i) {      // i of 14 along a curve; 1/196 in Q16 is 334.4
    int u = 14 - i, wa = u * u, wb = 2 * u * i, we = i * i;
    Spot p = {((((a.x * wa + b.x * wb + e.x * we) >> 4) * 1337) >> 14), ((((a.y * wa + b.y * wb + e.y * we) >> 4) * 1337) >> 14)};
    return p;
}

static void draw_mouth(Scene* s, const Pose& p) {          // a line at rest; a bark draws its corner forward and rounds it
    Canvas* c = &s->canvas;
    const Breed& b = *p.b;
    enum { SPOTS = 15 };
    int m = by(s->open, PART(1.6));
    if (m > 4096) m = 4096;
    int e = by(by(m, m), 3 * 4096 - 2 * m);
    // spots that are mixed below are kept from the neck, in Q8, so that the products fit
    Spot corner = {b.corner_x, b.corner_y}, sag = {b.sag_x, b.sag_y}, front = {b.front_x, b.front_y}, low_front = {b.front_x - PX(4), b.front_y + PX(.5)};
    int kx = between(b.corner_x, b.front_x, p.b == &DOGS[2] ? PART(-.05) : PART(.1)) + PX(1), ky = b.front_y + PX(3), fx = b.front_x - PX(3);
    Frame level = frame(0, 0, 0);
    Jaw own = p.jaw;
    own.head = level;
    Spot back = jawed(own, kx - PX(2), ky, 2048), up_mid = {kx + PX(1), ky - PX(1)}, up_end = {fx, b.front_y + PX(1)};
    Spot low_mid = jawed(own, kx + PX(2), ky + PX(1)), low_end = jawed(own, fx - PX(2.5), b.front_y + PX(1.5));
    Pen& up = fresh(s, 0); Pen& low = fresh(s, 1);
    for (int i = 0; i < SPOTS; ++i) {
        Spot a = on_curve(corner, sag, front, i), o = on_curve(back, up_mid, up_end, i);
        up.to(at(p.head, between(a.x, o.x, e), between(a.y, o.y, e)));
        a = on_curve(corner, sag, low_front, i);
        a = jawed(own, a.x, a.y, held(((a.x - b.corner_x) * 293) >> 8, 0, 4096));
        o = on_curve(back, low_mid, low_end, i);
        low.to(at(p.head, between(a.x, o.x, e), between(a.y, o.y, e)));
    }
    bool open = p.jaw.open > RADIANS(.03);
    if (open) {
        Pen& in = fresh(s, 2); Pen& tongue = fresh(s, 3);
        in = up;
        for (int i = SPOTS - 1; i >= 0; --i) in.to(low.p[i]);
        shape(c, in, THROAT);
        int most = between(PART(.95), PART(.56), e);
        for (int i = 1; i <= 13; ++i) { int h = by(most, TONGUE[i - 1]); tongue.to(between(low.p[i].x, up.p[i].x, h), between(low.p[i].y, up.p[i].y, h)); }
        for (int i = 13; i >= 1; --i) tongue.to(low.p[i]);
        shape(c, tongue, RED);
    }
    strokes(c, up.p, up.n, false, PX(2));
    if (open) strokes(c, low.p, low.n, false, PX(2));
    ink(c, BLUE);
}

static void draw_hair(Scene* s, const Pose& p) {           // what falls over the eyes, and flies up on a bark
    Canvas* c = &s->canvas;
    Pen& m = fresh(s, 0);
    if (p.b->fringe) {
        int w = held(by(s->ear.at >> 4, PART(.4)) + ((s->open * 24) >> 4), PX(-5), PX(46));        // degrees, Q8
        Frame f = turned(p.head, 0, PX(-32), -turn_of(w * 16));
        trace(&m, f, FRINGE);
        shape(c, m, BLUE_LOW);
        ring(c, m, PX(2), BLUE);
        Pen& lock = fresh(s, 1);
        trace(&lock, f, FRINGE_LOCK);
        line(c, lock, PX(1.8), BLUE);
    }
    if (p.b->brick) {
        trace(&m, turned(p.head, PX(13), PX(-29), -turn_of(s->open * 9)), BROW);
        shape(c, m, BLUE_LOW);
        ring(c, m, PX(2), BLUE);
    }
}

static Spot draw_bell(Scene* s, const Pose& p) {           // and the collar; answers where the bell hangs
    Canvas* c = &s->canvas;
    Spot n = {between(p.neck.x, p.chest.x + PX(6), PART(.42)), between(p.neck.y, p.chest.y - PX(6), PART(.42))};
    int wide = p.b->neck_r + PX(3.5);
    Pen& collar = fresh(s, 0);
    collar.to(n.x - wide, n.y - PX(6));
    Spot c1 = {n.x + PX(2), n.y + PX(9)}, c2 = {n.x + wide + PX(1), n.y + PX(4)};
    collar.quad(c1, c2);
    line(c, collar, PX(4.5), OCHRE);
    int r = PX(5) + by(PX(8), s->part[BELL]), long_ = by(r, PART(1.7)), a = by(r, PART(.7)), b = by(r, PART(.8));
    Spot hangs = {n.x + PX(4), n.y + PX(6)};
    Frame level = frame(hangs.x, hangs.y, 0), f = turned(level, 0, PX(-2), turn_of(s->ring.at * 32));
    Pen& m = fresh(s, 0);
    m.to(at(f, -r, long_));
    m.cubic(at(f, -a, r), at(f, -b, 0), at(f, 0, 0));
    m.cubic(at(f, b, 0), at(f, a, r), at(f, r, long_));
    shape(c, m, OCHRE_LOW);
    ring(c, m, PX(2), OCHRE);
    dot(c, at(f, 0, long_ + PX(2.4)), PX(2.6), OCHRE);
    int ring_ = s->awake - PART(.3), many = s->part[BELL] < PART(.34) ? 1 : s->part[BELL] < PART(.67) ? 2 : 3;                // a bigger bell rings wider
    if (ring_ > 0) for (int k = 0; k < many; ++k) {
        int far = r + PX(7) + k * PX(5) + by(PX(5), 4096 - s->awake), show = by(ring_ * 2 < 4096 ? ring_ * 2 : 4096, 4096 - k * PART(.27));                // going out as it fades
        for (int to = 0; to < 2; ++to) {
            Pen& w = fresh(s, 0);
            for (int i = -3; i <= 3; ++i) { int a = i * DEGREES(11) + (to ? 32768 : 0); w.to(hangs.x + ((cosine(a) * far) >> 14), hangs.y + r + ((sine(a) * far) >> 14)); }
            line(c, w, PX(2), OCHRE, show);
        }
    }
    hangs.x += r; hangs.y += r;
    return hangs;
}

static void draw_ear(Scene* s, const Pose& p) {            // hangs from the head and flies up with a bark
    Canvas* c = &s->canvas;
    const Breed& b = *p.b;
    Pen& m = fresh(s, 0);
    if (b.brick) {
        int w = held(by(s->ear.at >> 4, PART(.45)), PX(-7), PX(42));
        trace(&m, turned(p.head, PX(-4), PX(-31), turn_of(w * 16)), FOLDED_EAR);
        shape(c, m, BLUE_LOW);
        ring(c, m, PX(2), BLUE);
        return;
    }
    Spot root_ = at(p.head, b.ear_x, b.ear_y);
    int l = b.ear_long, w = b.ear_wide;
    if (b.ear_soft) {
        int fast = away(s->ear.go) >> 12;
        l += by(l, fast > 1500 ? PART(.3) : (fast * 839) >> 10);
        Frame f = frame(root_.x, root_.y, b.ear_turn + turn_of(s->ear.at));
        m.to(at(f, by(w, PART(-.35)), PX(-1)));
        m.cubic(at(f, by(w, PART(-1.05)), by(l, PART(.3))), at(f, by(w, PART(-1.15)), by(l, PART(.95))), at(f, 0, l));
        m.cubic(at(f, by(w, PART(.95)), by(l, PART(.98))), at(f, by(w, PART(.8)), by(l, PART(.4))), at(f, by(w, PART(.7)), PX(-1)));
        shape(c, m, BLUE_LOW);
        line(c, m, PX(2), BLUE);
        return;
    }
    Frame f = frame(root_.x, root_.y, b.ear_turn + p.head.turn + turn_of(held(s->ear.at >> 2, -10 * 4096, 16 * 4096)));
    m.to(at(f, -w, PX(-4)));
    m.quad(at(f, by(w, PART(-.95)), l >> 1), at(f, 0, l));
    m.quad(at(f, by(w, PART(.9)), l >> 1), at(f, w, PX(-4)));
    Pen& far = fresh(s, 1);
    far = m;
    for (int i = 0; i < far.n; ++i) { far.p[i].x += PX(9); far.p[i].y -= PX(1.5); }
    shape(c, far, NIGHT);
    line(c, far, PX(2), BLUE_LOW);
    shape(c, m, BLUE_LOW);
    line(c, m, PX(2), BLUE);
}

// ---------------------------------------------------------------- what is round it

static void petals(Canvas* c, Spot a, int many, int apart, int far, int size, int turn, u32 colour) {
    for (int k = 0; k < many; ++k) {
        int w = turn + k * apart;
        Spot q = {a.x + ((cosine(w) * far) >> 14), a.y + ((sine(w) * far) >> 14)};
        stroke(c, q, q, size * 2);
    }
    ink(c, colour);
}

static void draw_grass(Scene* s) {                         // a few thick tufts, and three flowers. One has a face, and does not care to be barked at
    Canvas* c = &s->canvas;
    for (int i = 0; i < TUFTS; ++i) {
        const Tuft& t = s->tuft[i];
        int h = t.tall, lean = held(by(t.bend >> 4, over(h, h + PX(6)) >> 4) * (t.kind == BLADES ? 2 : 4), -(h >> 2), by(h, PART(.45))), foot = PX(GROUND);
        if (t.kind == BLADES) {
            int side = i & 1 ? -1 : 1;
            for (int k = -1; k <= 1; ++k) {                // the middle one the tallest, those beside it curling away
                int high = k == 0 ? h : k == side ? by(h, PART(.72)) : by(h, PART(.5)), out = k * PX(5);
                Pen& b = fresh(s, 0);
                b.to(t.x + k * PX(1.5), foot);
                Spot by_way = {t.x + k * PX(2), foot - by(high, PART(.7))}, tip = {t.x + out + lean + (k ? 0 : side * PX(1)), foot - high + (away(lean) >> 2)};
                b.quad(by_way, tip, 2);
                strokes(c, b.p, b.n, false, PX(2));
            }
            ink(c, GRASS);
            continue;
        }
        lean += (sine(s->breath + i * 9000) * (h >> 5)) >> 14;                                      // they sway a little as it breathes
        Spot head = {t.x + lean, foot - h + (away(lean) >> 2)};
        Pen& stem = fresh(s, 0);
        stem.to(t.x, foot);
        Spot half = {t.x, foot - (h >> 1)};
        stem.quad(half, head);
        strokes(c, stem.p, stem.n, false, PX(2));
        ink(c, GRASS);
        if (t.kind != BUTTON) {                            // a leaf
            int to = t.kind == FACE ? 1 : -1;
            Spot leaf = {t.x + to * PX(4.5) + (lean >> 3), foot - PX(6)};
            oval(c, leaf, PX(5), PX(2), to * DEGREES(-35), GRASS);
        }
        if (t.kind == BUTTON) {
            petals(c, head, 5, 13107, PX(3.2), PX(2.1), lean * 4, MAUVE);
            dot(c, head, PX(1.6), PALE);
        } else if (t.kind == TULIP) {
            Pen& cup = fresh(s, 1);
            cup.to(head.x - PX(5), head.y - PX(6)); cup.to(head.x - PX(2.5), head.y - PX(3)); cup.to(head.x, head.y - PX(7)); cup.to(head.x + PX(2.5), head.y - PX(3)); cup.to(head.x + PX(5), head.y - PX(6));
            Spot right = {head.x + PX(6), head.y + PX(4)}, low = {head.x, head.y + PX(4)}, left = {head.x - PX(6), head.y + PX(4)};
            cup.quad(right, low); cup.quad(left, cup.p[0]);
            shape(c, cup, RED_DEEP);
        } else {
            petals(c, head, 8, 8192, PX(7.6), PX(3.1), 4096 + lean * 4, PALE);
            dot(c, head, PX(6), OCHRE);
            bool shut = away(lean) > PX(2.5) || s->clock < 30;
            int ex = head.x - PX(1), ey = head.y - PX(1.2);                                           // looking at the dog
            for (int k = -1; k <= 1; k += 2) {
                if (shut) bar(c, ex + k * PX(2.4) - PX(1.4), ey - 128, ex + k * PX(2.4) + PX(1.4), ey + 160);
                else { Spot e = {ex + k * PX(2.4), ey}; stroke(c, e, e, PX(2.2)); }
            }
            bar(c, ex - PX(1.8), head.y + PX(2.2), ex + PX(1.8), head.y + PX(3.3));
            ink(c, NIGHT);
        }
    }
}

static void draw_barks(Scene* s, const Pose&) {            // single comic shout burst: 3-4 solid teardrop wedges, zero alpha blending
    static const short CAP_FWD[7]  = {0, 2048, 3547, 4096, 3547, 2048, 0};                    // cos(+90°..-90°), Q12
    static const short CAP_PERP[7] = {4096, 3547, 2048, 0, -2048, -3547, -4096};              // sin(+90°..-90°), Q12
    const BarkBurst& bb = s->burst;
    if (bb.count <= 0 || bb.age >= bb.dur) return;
    Canvas* c = &s->canvas;
    int u = over(bb.age, bb.dur) >> 4;
    int base_glide = PX(20) + by(PX(13), s->part[BARK]);
    int pump_scale = 4096 + by(PART(.22), bb.pump);
    int pump_fwd = by(PX(5), bb.pump);
    for (int i = 0; i < bb.count; ++i) {
        const BarkRay& r = bb.ray[i];
        int d = r.delay;
        if (u <= d) continue;
        int span = 4096 - by(d, PART(1.05));
        if (u - d >= span) continue;
        int lu = over(u - d, span) >> 4;
        int a = bb.lock_a + by(r.a_off, PART(.95) + by(PART(.09), lu));
        int pop = lu < PART(.13) ? PART(.48) + by(PART(.52), (lu * 7884) >> 10) : 4096;
        if (pop > 4096) pop = 4096;
        int shrink = 4096;
        if (lu >= PART(.42)) {
            int rem = 4096 - lu;
            int sh = (rem * 7060) >> 12;
            if (sh > 4096) sh = 4096;
            shrink = sh + by(4096 - sh, by(sh, PART(.18)));                                   // smooth ~sh^0.86 taper
        }
        int sc = by(by(pop, shrink), pump_scale);
        int len = by(r.len, sc);
        int w = by(r.w, sc);
        if (len < PX(1.5) || w < PX(.7)) continue;
        int r1 = r.start_off + by(r.len, pop) + by(by(base_glide, r.glide_mult), lu) + pump_fwd;
        int r0 = r1 - len;
        int fx = cosine(a), fy = sine(a);
        int px = -fy, py = fx;
        int x0 = bb.lock_x + ((r0 * fx + 8192) >> 14), y0 = bb.lock_y + ((r0 * fy + 8192) >> 14);
        int x1 = bb.lock_x + ((r1 * fx + 8192) >> 14), y1 = bb.lock_y + ((r1 * fy + 8192) >> 14);
        Pen& q = fresh(s, 0);
        q.to(x0, y0);
        for (int k = 0; k < 7; ++k) {
            int fw = by(w, CAP_FWD[k]), sp = by(w, CAP_PERP[k]);
            q.to(x1 + ((fw * fx + sp * px + 8192) >> 14), y1 + ((fw * fy + sp * py + 8192) >> 14));
        }
        u32 col;
        if (r.is_white && (lu < PART(.18) || bb.pump > PART(.55))) col = PALE;
        else if (lu < PART(.64)) col = RED;
        else if (lu < PART(.86)) col = RED_DEEP;
        else col = RED_MID;
        fill_ink(c, q.p, q.n, col);
    }
}

// The bird is one outline, forward and down from its middle, in Q8: sitting, and level in flight. What is between is
// between the two. From the brow over the crown, the back, the tail, the belly and the breast to the brow again.
static const short SITS[19][2] = {
    {PX(9.5), PX(-6.5)}, {PX(9.5), PX(-10.5)}, {PX(6.5), PX(-12.3)}, {PX(3.8), PX(-12)}, {PX(.2), PX(-11.5)}, {PX(-.5), PX(-7.5)}, {PX(-3.5), PX(-5)},
    {PX(-6.5), PX(-3)}, {PX(-11), PX(-3.5)}, {PX(-15.5), PX(-6)}, {PX(-16), PX(-5)}, {PX(-16), PX(-4)}, {PX(-15.5), PX(-3)},
    {PX(-11), PX(1.5)}, {PX(-8), PX(7)}, {PX(0), PX(7)}, {PX(8), PX(7)}, {PX(9.5), PX(0)}, {PX(9.5), PX(-6.5)}};
static const short FLIES[19][2] = {                        // as round as it sits, only level
    {PX(10), PX(-3.5)}, {PX(10), PX(-7.5)}, {PX(7.5), PX(-9.3)}, {PX(4.8), PX(-9)}, {PX(1.5), PX(-8.6)}, {PX(-2), PX(-7.5)}, {PX(-6), PX(-4)},
    {PX(-8), PX(-2)}, {PX(-10), PX(-1.8)}, {PX(-13), PX(-2)}, {PX(-13.7), PX(-.7)}, {PX(-13.7), PX(.7)}, {PX(-13), PX(2)},
    {PX(-10), PX(3)}, {PX(-7), PX(7)}, {PX(-0.5), PX(7)}, {PX(6.5), PX(7)}, {PX(10), PX(2.5)}, {PX(10), PX(-3.5)}};

static void draw_bird(Scene* s) {
    Canvas* c = &s->canvas;
    const Bird& b = s->bird;
    int to = b.left ? -1 : 1, x = b.x >> 4, y = b.y >> 4, air = b.air, puff = 4096 + by(b.swell, PART(.14)), low = by(b.duck, PART(.16));
    int rest = s->perched || b.vy < 0 ? 0 : held(b.vy >> 6, 0, PART(.7)), beat = by(sine(b.flap) >> 2, 4096 - rest);      // falling, it holds its wings out
    Frame f = frame(x, y, -to * turn_of(b.pitch));
#define SPOT(dx, dy) at(f, to * (dx), dy)
    if (b.legs > PART(.05)) {                              // they trail as it leaves, and are drawn in
        int in = 4096 - b.legs, drop = PX(5.5) + by(PX(3.5), 4096 - by(in, in));
        for (int k = -1; k <= 3; k += 4) stroke(c, SPOT(k * 256 - by(PX(2), in), PX(5)), SPOT(k * 256 - by(PX(8), in), drop), PX(1.4));
        ink(c, PALE);
    }
    f.y += by(PX(8), low);                                 // crouching, the body sinks between them, lower and wider
    stroke(c, SPOT(between(PX(8), PX(8.5), air), between(PX(-7.5), PX(-4.8), air)), SPOT(between(PX(14), PX(14.3), air), between(PX(-6.3), PX(-3.6), air)), PX(2.4));
    ink(c, OCHRE);
    Pen& body = fresh(s, 0);
    Spot q[19];
    for (int i = 0; i < 19; ++i) q[i] = SPOT(by(between(SITS[i][0], FLIES[i][0], air), puff + (low >> 1)), by(between(SITS[i][1], FLIES[i][1], air), puff - low));
    body.to(q[0]);
    for (int i = 1; i < 19; i += 3) body.cubic(q[i], q[i + 1], q[i + 2]);
    shape(c, body, PALE);
    dot(c, SPOT(between(PX(6), PX(6.6), air), between(PX(-8.3), PX(-5.8), air)), PX(1.2), NIGHT);
    // The wing: a flat leaf that turns about the shoulder and never changes its shape, as the ears and the tail do. Folded it
    // lies along the body; its lower edge is the one line it is drawn with, there and in the air.
    static const short LEAF[5][2] = {{0, 0}, {PX(2.5), PX(7)}, {PX(14), PX(0)}, {PX(7.5), PX(-4)}, {0, 0}};                                   // along it, and down from it
    int raised = between(DEGREES(-14), DEGREES(28) + by(DEGREES(12), rest) + by(DEGREES(58), beat), b.open), co = cosine(raised), si = sine(raised);
    Spot l[5];
    for (int i = 0; i < 5; ++i) {
        int u = LEAF[i][0], v = LEAF[i][1];
        l[i] = SPOT(PX(2.5) - ((u * co + v * si) >> 14), PX(-3) + ((v * co - u * si) >> 14));
    }
    Pen& w = fresh(s, 1);
    w.to(l[0]);
    w.quad(l[1], l[2]);
    line(c, w, PX(1.4) + by(PX(1), b.open), NIGHT);
    w.quad(l[3], l[4]);
    shape(c, w, PALE);
    if (!b.flies && !b.wait && b.puff > PART(.35)) {
        static const int AT[3] = {RADIANS(-2.3), RADIANS(-1.6), RADIANS(2.6)};
        for (int i = 0; i < 3; ++i) {
            int co = cosine(AT[i]), si = sine(AT[i]), near = PX(13), far = near + PX(4);
            stroke(c, SPOT((co * near) >> 14, (si * near) >> 14), SPOT((co * far) >> 14, (si * far) >> 14), PX(1.4));
        }
        ink(c, PALE);
    }
#undef SPOT
}

static int line_to(const Breed& b) { return (between(b.hip, b.chest_x, PART(.35)) + 128) & ~255; }

static int line_end(const Scene* s, const Pose& p) {
    const int* back = p.b->back;
    int rest = p.coat < 2048 ? between(back[0], back[1], p.coat * 2) : between(back[1], back[2], p.coat * 2 - 4096), now = s->over_back - PX(4.5);
    return rest - PX(5.5) < now ? rest - PX(5.5) : now;
}

static void draw_names(Scene* s, const Pose& p, Spot bell, bool shift) {                      // each beside its part, and led to it
    Canvas* c = &s->canvas;
    if (shift) {
        text(c, 34, 21, "BREED", LABEL);
        text(c, 34, 41, YEARS[p.b - DOGS], NUMBER);
        ink(c, BLUE);
    } else {
        // it stands still where the dog at rest leaves it a gap, and gives way when the dog comes nearer
        int x = line_to(*p.b), end = line_end(s, p);
        bar(c, PX(127), PX(77), x + 256, PX(79));
        if (end > PX(79)) bar(c, x - 256, PX(77), x + 256, end);
        ink(c, BLUE_LOW);
        draw_stamp(c, &s->label[0], BLUE);
    }
    draw_stamp(c, &s->label[1], GREY);
    // BARK bar is drawn directly onto the display canvas via op1f_paint_box in ridge.cpp
    // so bands 1..6 don't stretch across empty space from x=86 to x=454!
    draw_stamp(c, &s->label[2], RED);
    int x = (bell.x + PX(9) + 128) & ~255;                 // from the bell's side, below it, to its name
    if (x > PX(272)) x = PX(272);
    int from = bell.y + PX(13) + by(PX(8), s->part[BELL]);
    if (from > PX(151)) from = PX(151);
    bar(c, x - 256, from, x + 256, PX(161));
    bar(c, x - 256, PX(159), PX(283), PX(161));
    ink(c, OCHRE_LOW);
    draw_stamp(c, &s->label[3], OCHRE);
}

static void shape_dog(Scene* s) {
    Pose& p = s->pose;
    find_pose(s, &p);
    set_bones(s, p);
    int n = outline(s);
    s->spots = 0;
    if (n <= 8) return;
    int count;
    if (p.coat < PART(.02) && n <= STEPS) {                // bare coat (FUZZ=0 default): skip even_out() & grow_coat() completely!
        for (int i = 0; i < n; ++i) {
            Spot a = s->raw[i], b = s->raw[i + 1 < n ? i + 1 : 0];
            s->skin[i].x = (a.x + b.x) >> 1;
            s->skin[i].y = (a.y + b.y) >> 1;
        }
        count = n;
    } else {
        even_out(s, n, at(p.head, p.b->snout_x + p.b->snout_r, p.b->snout_y));
        grow_coat(s, p);
        count = STEPS;
    }
    int x = line_to(*p.b), high = PX(GROUND);              // the skin just under the line: between its spots too, as the back slopes
    for (int i = 0; i < count; ++i) {
        Spot a = s->skin[i], b = s->skin[i + 1 < count ? i + 1 : 0];
        if (away(a.x - x) > PX(12)) continue;
        for (int k = 0; k < 4096; k += 512) {              // one beside it counts as so much lower
            int aside = away(between(a.x, b.x, k) - x) - 256, y = between(a.y, b.y, k) + (aside > 0 ? aside : 0);
            if (aside < PX(6) && y < high) high = y;
        }
    }
    s->over_back = high;
    s->spots = spare(s->skin, count);
}

static void draw_stage0(Scene* s) {                        // Stage 0: shape_dog + clear dirty 16x16 tiles + grass + tail + far legs + body fill
    shape_dog(s);
    Canvas* c = &s->canvas;
    const Pose& p = s->pose;
    int buf = paint_index(c);
    const u32 night2 = (u32)NIGHT | (u32)NIGHT << 16;
    for (int b = 0; b < BANDS; ++b) {
        u32 m = c->tiles[buf][b];
        if (!m) continue;
        c->tiles[buf][b] = 0u;
        int y0 = b * BAND_H;
        while (m) {
            int t0 = ctz32(m);
            int len = ctz32(~(m >> t0));
            m &= ~(((1u << len) - 1u) << t0);
            int x0 = t0 << 4;
            int w_words = len << 3;                        // len * 16 pixels / 2 pixels per u32 word
            for (int r = 0; r < BAND_H; ++r) {
                word* dst = (word*)(void*)(c->picture + (y0 + r) * WIDE + x0);
                for (int k = 0; k < w_words; ++k) dst[k] = night2;
            }
        }
    }
    u32 skin = COAT[(p.coat * 7 + 2048) >> 12];
    draw_grass(s);
    draw_tail(s, p, skin);
    draw_far_legs(s, p);
    if (s->spots) fill_ink(c, s->skin, s->spots, skin);
}

static void draw_stage1(Scene* s, bool shift) {            // Stage 1: body outline + features + barks + bird + labels + flip
    Canvas* c = &s->canvas;
    const Pose& p = s->pose;
    if (s->spots) {
        strokes(c, s->skin, s->spots, true, PX(2));
        ink(c, BLUE);
    }
    draw_locks(s, p);
    draw_eye(s, p);
    if (p.b->brick) draw_muzzle(s, p); else draw_mouth(s, p);
    oval(c, at(p.head, p.b->snout_x + by(p.b->snout_r, PART(.62)), p.b->snout_y - by(p.b->snout_r, PART(.62))), PX(6), PX(4.8), p.head.turn + DEGREES(18), PALE);
    draw_hair(s, p);
    Spot bell = draw_bell(s, p);
    draw_ear(s, p);
    draw_barks(s, p);
    draw_bird(s);
    draw_names(s, p, bell, shift);
}

static inline u32 rotl32(u32 v, int n) { return (v << n) | (v >> (32 - n)); }

// Fast lossless 32-bit tile hash + exact all-NIGHT detector (returns 0 iff all 256 pixels of the 16x16 tile equal NIGHT).
static u32 tile_sig(const u16* pic, int tx, int b) {
    const u32 night2 = (u32)NIGHT | ((u32)NIGHT << 16);
    u32 h1 = 0x811c9dc5u, h2 = 0x9e3779b9u, diff = 0u;
    const u16* p = pic + (b * BAND_H) * WIDE + (tx << 4);
    for (int r = 0; r < BAND_H; ++r, p += WIDE) {
        const word* w = (const word*)(const void*)p;
        u32 v0 = w[0], v1 = w[1], v2 = w[2], v3 = w[3];
        u32 v4 = w[4], v5 = w[5], v6 = w[6], v7 = w[7];
        diff |= (v0 ^ night2) | (v1 ^ night2) | (v2 ^ night2) | (v3 ^ night2)
              | (v4 ^ night2) | (v5 ^ night2) | (v6 ^ night2) | (v7 ^ night2);
        u32 r0 = v0 + rotl32(v1, 7) + rotl32(v2, 13) + rotl32(v3, 21);
        u32 r1 = v4 + rotl32(v5, 9) + rotl32(v6, 17) + rotl32(v7, 25);
        h1 = (rotl32(h1, 5) ^ r0) * 0x85ebca6bu;
        h2 = (rotl32(h2, 7) + r1) * 0xc2b2ae35u;
    }
    if (!diff) return 0u;
    u32 h = (h1 ^ rotl32(h2, 11)) * 0x27d4eb2du;
    h ^= h >> 15;
    return h ? h : 1u;
}

// Compute tile signatures once per completed picture (prunes any all-NIGHT tiles out of `tiles[sb]`).
static inline void hash_shown_tiles(Scene* s) {
    if (s->hashed_id == s->pic_id) return;
    s->hashed_id = s->pic_id;
    const u16* pic = shown(&s->canvas);
    int sb = shown_index(&s->canvas);
    for (int b = 0; b < BANDS; ++b) {
        u32 m = s->canvas.tiles[sb][b], live = 0u;
        while (m) {
            int tx = ctz32(m);
            m &= m - 1u;
            u32 sig = tile_sig(pic, tx, b);
            s->pic_sig[b][tx] = sig;
            if (sig) live |= (1u << tx);
        }
        s->canvas.tiles[sb][b] = live;
    }
}

// Balanced 2-stage render (30 fps at 60 Hz display refresh, paired with op1f_page_hold 16x16 changed-tile diff blit!).
static bool draw_some(Scene* s, bool shift) {
    if (s->stage == 0) { draw_stage0(s); s->stage = 1; return false; }
    draw_stage1(s, shift);
    turn_over(&s->canvas);
    s->pic_id++;
    s->stage = 0;
    return true;
}

static inline void draw_scene(Scene* s, bool shift) { while (!draw_some(s, shift)) {} }

}  // namespace ridge
