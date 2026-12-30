// Tiny Click (tinyclick): quickclick v6 by John Roberts (MIT, see LICENSE) made small, for OS 1.7.3 (1.7.3+0 and +1).
// https://github.com/JohnnosRepos/op1-field-packs
//
//   shift + metronome key, on any screen      the metronome off, or back on, without leaving the screen
//   shift + orange knob click, tempo screen   the same
//   beat one of every bar                     the unit's own click, a fifth higher
//
// What it does is quickclick's. What makes it small: the notice is the unit's own octave popup, borrowed while it shows,
// with a metronome over its piano, where quickclick carries a whole typeface; and nothing is logged.
// An address of the pack's own costs its file 32 bytes each time the code loads it: hence ONE_LOAD, and few of them.
// That the firmware is OS 1.7.3 is the loader's to check, by the pack's head and the sums of the table's places.
//
// Interface used (OS 1.7.3, as quickclick worked it out):
//   0x849a8bd0   byte: not 0 once the tempo settings object has been made
//   0x849a8bd8   the tempo settings object
//   0x8c0c5444   its "turn a setting" function, void (object, index, turn), 1024 a step; index 3 is the metronome's level
//   object+0x68  the level's setting: +0x0c the step (1), +0x10 the value, +0x14 least (0), +0x18 most (64),
//                byte +0x1c not 0 when the knob's direction is turned round
// And for the notice, read from the owner's own os.ldr; all of it on the display's thread:
//   screen 66    the octave popup. Each time the unit draws it, it first sets the popup's text and its colour, so what the
//                pack leaves in those two is never seen
//   0x84c9b2d4   the popup's text, a label: its table 0x848d4854, +0x60 and +0x64 where it stands across and down, +0x68
//                how it is aligned there (0 left, 1 centred, by the letters' widths with the space beside them), +0x74
//                its colour. The first three are put back at once
//   0x8fc3a436   lays a text out in a label, void (label, text); for the text the label already has it does nothing
//   0x8fc25778   draws a screen's document over what is on the screen, void (screen); of the screen it reads only the
//                second word, the document
//   0x84c96ac8   the unit's palette, a word a colour; the ninth is the light one of its texts
#pragma GCC optimize("Os")
#include "build_r6e_card.h"
#include "tinyclick_icon.h"
#include "tinyclick_measure.h"

typedef unsigned int u32;
typedef unsigned char u8;

enum { KEY_METRONOME = 1, KNOB_ORANGE = 3, CLICK0 = 54, PRESS0 = 61, SCREEN_TEMPO = 42 };
enum { BYTES_LEVEL_4 = 40 };                // the least an input or a frame of level 4 holds
enum { LEVEL_FIRST_ON = 32, STEP_MOST = 16, TRIES = 10, NOTICE_MS = 1200 };

static const u32 TEMPO_MADE = 0x849a8bd0u;
static const u32 TEMPO = 0x849a8bd8u;
static const u32 TURN_FN = 0x8c0c5444u;
static const u32 METRONOME = TEMPO + 0x68u;
static const int METRONOME_INDEX = 3;

typedef void (*TurnFn)(void* object, int index, int turn);

extern "C" const Op1fCard op1f_card_tinyclick OP1F_NAMED("op1f_card_tinyclick");

static inline u32 word(u32 at) { return *(volatile u32*)at; }
static inline int number(u32 at) { return *(volatile int*)at; }
#define ONE_LOAD(p) asm("" : "+r"(p))            // the compiler is not to know what p is, so that it keeps it in a register
static inline u8 byte(u32 at) { return *(volatile u8*)at; }

// The first four are written on the key thread and read by the frame function: single words.
static struct State {
    volatile u32 switches, on;              // switches since the start, the last one's state
    volatile u32 armed;                     // shift held when the orange knob went down on the tempo screen
    volatile int remembered;                // the level to come back to, 0 for none yet
    u32 switches_seen, until, up, turn;     // from here on the frame function's own
    int aside[2], down[2];                  // how far OFF and ON are moved to stand in the middle of the field
    u32 measured[2], white, brown;          // the piano's white and the tile's brown, as the unit drew them
    void* screen[4];                        // stands for a screen, for the unit's own draw: only its second word is read
    unsigned char part[0x60];               // stands for a part of a picture, for op1f_show
    unsigned char icon[3 * COVER_W * COVER_H];
    unsigned short seen[SEEN_W * SEEN_H];
} state;

// ---- the switch

// Off when on, on when off, through the unit's own "turn a setting", as the orange knob does it. The key thread only.
static void flip(State& s) {
    int now = number(METRONOME + 0x10), want = 0;
    if (now > 0) s.remembered = now;
    else want = s.remembered > 0 ? s.remembered : (int)LEVEL_FIRST_ON;
    for (int i = 0; i < TRIES && now != want; ++i) {
        int d = want - now;
        if (d > STEP_MOST) d = STEP_MOST;
        if (d < -STEP_MOST) d = -STEP_MOST;
        if (byte(METRONOME + 0x1c)) d = -d;
        ((TurnFn)TURN_FN)((void*)TEMPO, METRONOME_INDEX, d * 1024);
        now = number(METRONOME + 0x10);
    }
    s.on = now > 0;
    ++s.switches;
}

extern "C" int tinyclick_input(const Op1fInput* e) OP1F_NAMED("tinyclick_input");
extern "C" int tinyclick_input(const Op1fInput* e) {
    if (e->bytes < (u32)BYTES_LEVEL_4) return 0;
    const u32 what = e->what, key = e->key;
    if (what == (u32)OP1F_UP) return 1;                     // the up of a down this pack took
    if (e->thread != (u32)OP1F_KEY_THREAD || !byte(TEMPO_MADE)) return 0;     // the keyboard's keys: never ours
    State* s = &state;
    ONE_LOAD(s);
    const bool shift = what == (u32)OP1F_DOWN_SHIFT, tempo = e->screen == (u32)SCREEN_TEMPO;
    if (what == (u32)OP1F_TURN) {
        if (key == (u32)KNOB_ORANGE) s->armed = 0;          // a press that turns is the knob's own
        return 0;
    }
    if (!shift || key != (u32)KEY_METRONOME) {
        if (tempo && key == (u32)(PRESS0 + KNOB_ORANGE)) return (int)(s->armed = shift);
        if (tempo && key != (u32)(CLICK0 + KNOB_ORANGE)) return 0;
        const u32 was_armed = s->armed;
        s->armed = 0;
        if (!tempo || !was_armed) return 0;
    }
    flip(*s);
    return 1;
}

// ---- the accent: two routines on the audio thread, called by tinyclick_hook.s around the firmware's click routine,
// which adds the click into the sound's two buffers once a block. On beat one what it added is taken out again and a
// copy of it, 1.5 times as fast, mixed in. No division, nothing allocated, no log, nothing in 64 bits.
static const u32 CLICK_LEFT = 0x11902aa0u;     // the sound's two buffers, 64 samples each
static const u32 CLICK_RIGHT = 0x119029a0u;
static const u32 CLICK_START = 0x848c71fcu;    // a byte, not 0 in the block in which a click begins
static const u32 FIRST_BEAT = 0x848c71fdu;     // a byte, not 0 while the beat is the first of a bar
static const u32 COUNTING_IN = 0x84c680d4u;    // a byte, not 0 while the unit counts in
enum { CLICK_FRAMES = 64, CAP = 2048, LAG_BLOCKS = 5, STEP_Q8 = 384, LAYER_Q8 = 384 };

static struct Accent {
    u32 accent, pending, was_on, playing, cap_n, rp, blocks;
    int snap[CLICK_FRAMES];                    // the left buffer before the click
    int cap[CAP];                              // what the click added, from the first beat's start
} accent;

static int sat_add(int x, int y) {
    const int r = (int)((u32)x + (u32)y);
    if (((x ^ r) & (y ^ r)) < 0) return x < 0 ? (int)0x80000000u : 0x7fffffff;
    return r;
}

extern "C" void tinyclick_click_before(void) OP1F_NAMED("tinyclick_click_before");
extern "C" void tinyclick_click_before(void) {
    Accent* p = &accent;
    ONE_LOAD(p);
    Accent& a = *p;
    a.accent = (byte(FIRST_BEAT) && !byte(COUNTING_IN)) ? 1u : 0u;
    if (!a.accent) { a.was_on = a.playing = a.pending = 0; return; }
    if (byte(CLICK_START)) a.pending = 1;
    const volatile int* l = (const volatile int*)CLICK_LEFT;
    for (int i = 0; i < CLICK_FRAMES; ++i) a.snap[i] = l[i];
}

extern "C" void tinyclick_click_after(void) OP1F_NAMED("tinyclick_click_after");
extern "C" void tinyclick_click_after(void) {
    Accent* own = &accent;
    ONE_LOAD(own);
    Accent& a = *own;
    if (!a.accent) return;
    if (a.pending) { a.pending = a.cap_n = a.rp = a.blocks = 0; a.was_on = a.playing = 1; }
    if (!a.was_on) return;                     // a first beat that began before the pack was there: left as it is
    volatile int* l = (volatile int*)CLICK_LEFT;
    volatile int* r = (volatile int*)CLICK_RIGHT;
    const bool room = a.cap_n < (u32)CAP;      // cap_n goes up by whole blocks, and CAP is a whole number of them
    for (int i = 0; i < CLICK_FRAMES; ++i) {
        const int d = (int)((u32)l[i] - (u32)a.snap[i]);
        if (room) a.cap[a.cap_n + i] = d;
        l[i] = a.snap[i];
        r[i] = (int)((u32)r[i] - (u32)d);
    }
    if (room) a.cap_n += CLICK_FRAMES;
    ++a.blocks;
    if (!a.playing || a.blocks <= (u32)LAG_BLOCKS) return;
    for (int i = 0; i < CLICK_FRAMES; ++i) {
        const u32 pos = a.rp >> 8;
        if (pos + 1 >= a.cap_n) { a.playing = 0; break; }       // the copy has caught up with the click: it ends here
        const int p = a.cap[pos], q = a.cap[pos + 1];
        const int v = p + ((int)((u32)q - (u32)p) >> 8) * (int)(a.rp & 255u);
        const u32 left = a.cap_n - pos;
        const int gain = left >= 256u ? (int)LAYER_Q8 : (int)((LAYER_Q8 * left) >> 8);   // a fade as it catches up
        const int add = (v >> 8) * gain;
        l[i] = sat_add(l[i], add);
        r[i] = sat_add(r[i], add);
        a.rp += (u32)STEP_Q8;
    }
}

// ---- the notice: the unit's own octave popup, with ON or OFF for its number and a metronome over its piano.
typedef void (*DrawFn)(void* screen);
typedef void (*LabelSetFn)(void* label, const char* text);
static const u32 DRAW_FN = 0x8fc25778u, LABEL_SET_FN = 0x8fc3a436u;
static const u32 OCTAVE_LABEL = 0x84c9b2d4u, LABEL_KIND = 0x848d4854u, PALETTE_LIGHT = 0x84c96ac8u + 8u * 4u;
enum { SCREEN_OCTAVE = 66, L_ACROSS = 0x60 / 4, L_DOWN = 0x64 / 4, L_ALIGN = 0x68 / 4, L_COLOUR = 0x74 / 4 };
// The text starts from 264, left of the middle, as the unit lays it out leaning to the right; then it is measured and
// moved. The piano stands about (174, 97) to (212, 127), and is covered with a little to spare;
// the metronome is put in the middle of the tile as it is measured.
enum { TEXT_FROM = 264, PIANO_X = 170, PIANO_Y = 94, KEYS_Y = 123 };

static void draw(State& s, u32* label, int on, int moved) {
    const u32 across = label[L_ACROSS], down = label[L_DOWN], align = label[L_ALIGN];
    label[L_ACROSS] = (u32)(TEXT_FROM + s.aside[on]);
    label[L_DOWN] = down + (u32)s.down[on];
    label[L_ALIGN] = 1;
    // Three letters or two, in words. A moved word is laid out as another first: the same again would stay where it is.
    const u32 text = on ? 0x6e6fu : 0x66666fu;
    for (; moved >= 0; --moved) {
        const u32 now = moved ? '-' : text;
        ((LabelSetFn)LABEL_SET_FN)(label, (const char*)&now);
    }
    label[L_ACROSS] = across;
    label[L_DOWN] = down;
    label[L_ALIGN] = align;
    label[L_COLOUR] = word(PALETTE_LIGHT);
    ((DrawFn)DRAW_FN)(s.screen);
}

static void notice(State& s, void* canvas) {
    s.screen[1] = op1f_screen(SCREEN_OCTAVE);
    u32* label = (u32*)word(OCTAVE_LABEL);
    if (!s.screen[1] || !label || label[0] != LABEL_KIND) return;       // not made yet, or not as expected
    const int on = (int)s.on;
    draw(s, label, on, 0);
    if (s.measured[on] < 3) {                                           // in a word's first frames: measured, moved, drawn again over it
        if (!op1f_paint_copy(canvas, SEEN_X, SEEN_Y, SEEN_W, SEEN_H, s.seen, SEEN_W)) return;
        const unsigned short* keys = s.seen + (KEYS_Y - SEEN_Y) * SEEN_W + PIANO_X - SEEN_X;
        s.white = s.brown = keys[0];
        for (int i = 1; i < COVER_W; ++i) if (green(keys[i]) > green((unsigned short)s.white)) s.white = keys[i];
        ++s.measured[on];
        int aside, down;
        tile_middle(s.seen, &aside, &down);
        make_icon(s.icon, aside * 4 - (PIANO_X - SEEN_X) * 8, down * 4 - (PIANO_Y - SEEN_Y) * 8);
        off_middle(s.seen, &aside, &down);
        s.aside[on] += aside;
        s.down[on] += down;
        draw(s, label, on, 1);
    }
    const u32 colours[3] = { s.brown, s.white, 0 };
    for (int i = 0; i < 3; ++i) op1f_paint_mask(canvas, PIANO_X, PIANO_Y, COVER_W, COVER_H, s.icon + i * COVER_W * COVER_H, COVER_W, colours[i]);
}

extern "C" void tinyclick_frame(const Op1fFrame* now) OP1F_NAMED("tinyclick_frame");
extern "C" void tinyclick_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)BYTES_LEVEL_4) return;
    State* own = &state;
    ONE_LOAD(own);
    State& s = *own;
    const u32 n = s.switches;
    if (n != s.switches_seen) { s.switches_seen = n; s.until = now->ms + (u32)NOTICE_MS; }
    if (now->screen == (u32)SCREEN_TEMPO || (int)(s.until - now->ms) <= 0) {       // the tempo screen shows the level itself
        // A page that holds its picture (Anchor Arp, blackout) would keep the notice: the base is told that a part
        // changed, a stand-in of this pack's own, and draws the page whole again.
        if (s.up) { s.up = 0; op1f_show(s.part, (int)(s.turn ^= 1u)); }
        return;
    }
    s.up = 1;
    if (now->canvas) notice(s, now->canvas);
}
