// Per-synth cent detune pack for open-field (OP-1 Field OS 1.7.3).
//
// Controls on Shift + T2 (synth playmode screen, screen 49):
//   - Click the grey knob to toggle it between stock "BEND RANGE" and "DETUNE".
//   - Turn the grey knob while "DETUNE" is shown to adjust -100 to +100 cents (1 cent per detent).
//   - Hold the grey knob still for 0.5 s to reset the active synth slot to 0 cents.
//   - Releasing Shift (leaving screen 49) automatically returns the grey knob to "BEND RANGE".

#pragma GCC optimize("Os")
#include "build_r6e_card.h"

typedef unsigned int u32;
typedef unsigned char u8;
typedef signed char i8;

// OS 1.7.3 firmware RAM words.
enum : u32 {
    SYNTH_DETUNE_WORD = 0x848c51e4u,   // synth-only cent index into RATIOS (1200 = 0 cents, valid 0..2399)
    SHOWN_SYNTH_SLOT  = 0x11904704u    // currently selected synth slot (0..7)
};

// OS 1.7.3 display-thread functions used by screen 49's draw method.
typedef u32 (*PlaymodeSlotFn)(void* screen, void* context);
typedef void (*ScreenVoidFn)(void* screen);
typedef void (*LabelSetFn)(void* label, const char* text);

#define STOCK_PLAYMODE_SLOT   ((PlaymodeSlotFn)0x8fc254f8u)
#define STOCK_PLAYMODE_UPDATE ((ScreenVoidFn)0x8fc31d64u)
#define STOCK_SCREEN_RENDER   ((ScreenVoidFn)0x8fc25778u)
#define STOCK_LABEL_SET       ((LabelSetFn)0x8fc3a436u)

enum {
    SYNTH_SLOTS     = 8,
    DETUNE_CENTER   = 1200,
    DETUNE_MAX_IDX  = 2399,
    CENTS_MIN       = -100,
    CENTS_MAX       = 100,

    MODE_SYNTH      = 0,
    SCREEN_PLAYMODE = 49,

    KNOB_GREY       = 2,
    KEY_GREY_CLICK  = 56,
    KEY_GREY_PRESS  = 63,
    DETENT          = 1024,
    HOLD_RESET_MS   = 500,

    INPUT_LEVEL_2   = 36
};

static const char KEPT_KEY[] = "detune_cents";

extern "C" const Op1fCard op1f_card_detune OP1F_NAMED("op1f_card_detune");

#define RD32(a) (*(volatile u32*)(a))
#define RD_S32(a) (*(volatile int*)(a))
#define WR_S32(a, v) (*(volatile int*)(a) = (v))

// Single global struct keeps relocation count minimal on Blackfin.
static struct State {
    volatile u32 now_ms;
    volatile u32 grey_down_ms;
    volatile int turn_total;
    volatile u32 load_mask;
    volatile u8 detune_mode;
    volatile u8 grey_held;
    volatile u8 grey_turned;
    volatile u8 grey_reset;

    u8 started;
    u8 save_mask;
    i8 cents[SYNTH_SLOTS];
    int base_detune;
    int last_written;
    int seen_turn;
    int turn_accum;
} g;

static int clamp_int(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static u32 active_synth_slot() {
    u32 s = RD32(SHOWN_SYNTH_SLOT);
    return s < (u32)SYNTH_SLOTS ? s : 0u;
}

// Formats -100..+100 without division; if `label` is set, emits sign and " cent"/" cents".
static void fmt_cents(char* out, int v, int label) {
    char* p = out;
    int orig = v;
    if (v < 0) { *p++ = '-'; v = -v; }
    else if (label && v > 0) { *p++ = '+'; }
    int h = 0;
    if (v >= 100) { *p++ = '1'; v -= 100; h = 1; }
    int tens = 0;
    while (v >= 10) { v -= 10; ++tens; }
    if (h || tens) *p++ = (char)('0' + tens);
    *p++ = (char)('0' + v);
    if (label) {
        const char* sfx = " cents";
        while (*sfx) *p++ = *sfx++;
        if (orig == 1 || orig == -1) --p;
    }
    *p = 0;
}

// Parses a bare JSON integer ("-100".."100").
static int parse_cents(const char* p) {
    int neg = (*p == '-');
    if (neg) ++p;
    int v = 0;
    while (*p >= '0' && *p <= '9') {
        v = v * 10 + (*p - '0');
        ++p;
    }
    return clamp_int(neg ? -v : v, CENTS_MIN, CENTS_MAX);
}

// ---------------------------------------------------------------- keeps callback (display thread)

extern "C" void detune_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("detune_changed");
extern "C" void detune_changed(unsigned where, unsigned which, unsigned how) {
    if (where == (unsigned)OP1F_KEEP_SYNTH && which < (unsigned)SYNTH_SLOTS &&
        how != (unsigned)OP1F_KEPT_ENGINE && how != (unsigned)OP1F_KEPT_SAVED) {
        g.load_mask = g.load_mask | (1u << which);
    }
}

// ---------------------------------------------------------------- input callback (key/audio thread)

extern "C" int detune_input(const Op1fInput* e) OP1F_NAMED("detune_input");
extern "C" int detune_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_2) return 0;
    State* s = &g;
    u32 what = e->what, key = e->key;
    int on_pm = (e->mode == (u32)MODE_SYNTH && e->screen == (u32)SCREEN_PLAYMODE);

    if (what == (u32)OP1F_UP && key == (u32)KEY_GREY_PRESS) {
        if (!s->grey_held) return 0;
        u8 clean = !s->grey_turned && !s->grey_reset;
        s->grey_held = 0;
        if (clean && on_pm) s->detune_mode ^= 1u;
        return 1;
    }

    if (!on_pm) return 0;

    if ((what == (u32)OP1F_DOWN || what == (u32)OP1F_DOWN_SHIFT) && key == (u32)KEY_GREY_PRESS) {
        s->grey_held = 1;
        s->grey_turned = 0;
        s->grey_reset = 0;
        s->grey_down_ms = s->now_ms;
        return 1;
    }

    if (key == (u32)KEY_GREY_CLICK) return 1;

    if (what == (u32)OP1F_TURN && key == (u32)KNOB_GREY) {
        if (s->grey_held) s->grey_turned = 1;
        if (!s->detune_mode) return 0;
        s->turn_total = s->turn_total + e->turn;
        return 1;
    }

    return 0;
}

// ---------------------------------------------------------------- display-thread helpers

static __attribute__((noinline)) void consume_inputs(State* s, int on_pm) {
    u32 slot = active_synth_slot();

    int total = s->turn_total;
    int delta = total - s->seen_turn;
    s->seen_turn = total;
    if (delta != 0) {
        s->turn_accum += delta;
        int steps = 0;
        while (s->turn_accum >= DETENT) { s->turn_accum -= DETENT; ++steps; }
        while (s->turn_accum <= -DETENT) { s->turn_accum += DETENT; --steps; }
        if (steps != 0) {
            int next = clamp_int((int)s->cents[slot] + steps, CENTS_MIN, CENTS_MAX);
            if (next != (int)s->cents[slot]) {
                s->cents[slot] = (i8)next;
                s->save_mask |= (u8)(1u << slot);
            }
        }
    }

    if (on_pm && s->grey_held && !s->grey_turned && !s->grey_reset &&
        (s->now_ms - s->grey_down_ms) >= (u32)HOLD_RESET_MS) {
        s->grey_reset = 1;
        if (s->cents[slot] != 0) {
            s->cents[slot] = 0;
            s->save_mask |= (u8)(1u << slot);
        }
    }
}

// ---------------------------------------------------------------- screen 49 draw hook (display thread)

extern "C" void detune_playmode_draw(void* scr, void* ctx) OP1F_NAMED("detune_playmode_draw");
extern "C" void detune_playmode_draw(void* scr, void* ctx) {
    State* s = &g;
    u32* o = (u32*)scr;
    o[5] = STOCK_PLAYMODE_SLOT(scr, ctx);

    if (s->started) consume_inputs(s, 1);

    if (!s->detune_mode) {
        STOCK_PLAYMODE_UPDATE(scr);
        STOCK_LABEL_SET((void*)o[8], "bend range");
    } else {
        STOCK_LABEL_SET((void*)o[8], "detune");
        char val[16];
        fmt_cents(val, (int)s->cents[active_synth_slot()], 1);
        STOCK_LABEL_SET((void*)o[9], val);
    }

    STOCK_SCREEN_RENDER(scr);
}

// ---------------------------------------------------------------- frame callback (display thread)

extern "C" void detune_frame(const Op1fFrame* now) OP1F_NAMED("detune_frame");
extern "C" void detune_frame(const Op1fFrame* now) {
    State* s = &g;
    s->now_ms = now->ms;

    if (!s->started) {
        s->started = 1;
        s->load_mask = 0xffu;
        int cur = RD_S32(SYNTH_DETUNE_WORD);
        s->base_detune = (cur >= 0 && cur <= DETUNE_MAX_IDX) ? cur : DETUNE_CENTER;
        s->last_written = s->base_detune;
    }

    int live_word = RD_S32(SYNTH_DETUNE_WORD);
    if (live_word != s->last_written && live_word >= 0 && live_word <= DETUNE_MAX_IDX) {
        s->base_detune = live_word;
    }

    int on_pm = (now->mode == (u32)MODE_SYNTH && now->screen == (u32)SCREEN_PLAYMODE);
    if (!on_pm) {
        s->detune_mode = 0;
        s->turn_accum = 0;
    }

    consume_inputs(s, on_pm);

    if (s->load_mask || s->save_mask) {
        char buf[16];
        const Op1fCard* card = &op1f_card_detune;
        const char* key = KEPT_KEY;
        for (u32 i = 0; i < (u32)SYNTH_SLOTS; ++i) {
            u32 bit = 1u << i;
            if (s->load_mask & bit) {
                int got = op1f_value_get(card, OP1F_KEEP_SYNTH, i, key, buf, sizeof buf);
                if (got == OP1F_NOT_NOW) continue;
                s->load_mask = s->load_mask & ~bit;
                s->save_mask &= (u8)~bit;
                s->cents[i] = (i8)(got >= 0 ? parse_cents(buf) : 0);
            } else if (s->save_mask & bit) {
                fmt_cents(buf, (int)s->cents[i], 0);
                if (op1f_value_set(card, OP1F_KEEP_SYNTH, i, key, buf) != OP1F_NOT_NOW) {
                    s->save_mask &= (u8)~bit;
                }
            }
        }
    }

    int target = clamp_int(s->base_detune + (int)s->cents[active_synth_slot()], 0, DETUNE_MAX_IDX);
    if (target != s->last_written || RD_S32(SYNTH_DETUNE_WORD) != target) {
        WR_S32(SYNTH_DETUNE_WORD, target);
        s->last_written = target;
    }
}
