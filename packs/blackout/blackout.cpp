// blackout: a sequencer for the OP-1 Field that works as a KO II's does. Choose the grid and the length, press rec, play;
// it goes round on the grid, and more can be played over it. Its page shows birds on the wires between power poles.
//
// This file stands between the unit and the loop (blackout_loop.h) and the page (blackout_scene.h).
//
// Threads: `key` and `input` come on the key thread or the audio thread, `tick` on the sequencer's, `click` on the audio
// thread, `shown` and `frame` on the display's. See blackout_loop.h for who may change what.

#include "build_r6e_card.h"
#include "blackout_scene.h"

using namespace blackout;

extern "C" const Op1fCard op1f_card_blackout OP1F_NAMED("op1f_card_blackout");
extern "C" int op1f_tape_now(Op1fTapeNow* now) OP1F_NAMED("op1f_tape_now") __attribute__((weak));       // from base 71 on

enum { SEQUENCER_ASK = 0, FOLDER = 0, FRAME_LEVEL_4 = 40, INPUT_LEVEL_2 = 36, TICK_LEVEL_5 = 32, KEY_LEVEL_5 = 32, BLOCK_LEVEL_6 = 36, BLOCK_FRAMES = 64 };
enum { KEY_LIFT = 10, KEY_DROP = 11, KEY_REC = 33, KEY_PLAY = 34, KEY_STOP = 35, KEY_LEFT = 36, KEY_RIGHT = 37, KEY_SHIFT = 38, KEY_TAPS = 54 /* to 57, a knob pressed and let go */, KEY_BLUE_PUSH = 61, KEY_RED_PUSH = 64 };
enum { A_CLICK = 1024, KNOBS = 4, DOUBLE_CLICKS = 3, SETTLE_MS = 3000, SAY_MS = 5000 };
static const char LOG_FILE[] = "op1f/blackout.cpp", SAVED[] = "blackout.bin";

// ---------------------------------------------------------------- what the loop asks for

static volatile u32 refused;
static void blackout::sound_begin(u32 note, u32 velocity) { if (!op1f_note_on(&op1f_card_blackout, note, velocity, 0)) refused = refused + 1; }
static void blackout::sound_end(u32 note) { op1f_note_off(&op1f_card_blackout, note, 0); }
static void blackout::clock_restart() { op1f_seq_restart(&op1f_card_blackout); }
static u32 blackout::mask() { return op1f_mask(); }
static void blackout::unmask(u32 was) { op1f_unmask(was); }
static u32 blackout::clock_ms() { return op1f_ms(); }

#ifndef UNIT_WORD
#define UNIT_WORD(type, at) (*(const volatile type*)(at))
#endif

// Where the tape is in its beat, for a count-in to begin with it. The tape's beats are counted from its start, at the
// tempo of now: PERIOD is the length of a pulse in frames, Q18, as OS 1.7.3 keeps it; only read. Frames are Q8 here, in
// which the longest tape just fits. A tick finds the tape up to a block of 64 frames further or less far than the one
// before did, so what counts as on the beat is a pulse and a block wide: no beat slips through between two ticks.
// At another speed than the normal one the tape's frames are not the tempo's, and an older base does not tell the place:
// then the unit's own count is followed, which starts with the tape, to its next eighth.
static u32 clock_kind_now, pulse_now;                      // of the tick under way
enum : u32 { PERIOD = 0x84d20e80u };
static int blackout::tape_beat() {
    if (clock_kind_now != (u32)OP1F_CLOCK_TAPE) return TAPE_STILL;
    Op1fTapeNow tape;
    tape.bytes = sizeof tape;
    const u32 period = UNIT_WORD(u32, PERIOD), beat = (period >> 5) * 3u, reach = (period >> 11) + (32u << 8);
    if (!&op1f_tape_now || op1f_tape_now(&tape) != 0 || !(tape.flags & (u32)OP1F_TAPE_NORMAL) || tape.place >= (u32)OP1F_TAPE_FRAMES || beat < (1u << 16))
        return pulse_now == 0 ? TAPE_ON_BEAT : TAPE_BETWEEN;
    u32 in = tape.place << 8, part = beat;
    while (part <= in >> 1) part <<= 1;
    for (; part >= beat; part >>= 1) if (in >= part) in -= part;                                            // what is left over whole beats
    return in <= reach || beat - in <= reach ? TAPE_ON_BEAT : TAPE_BETWEEN;
}

// ---------------------------------------------------------------- the sequencer

static volatile u32 pulse_us = 5208, shown_how, shown_where, ready;

extern "C" int blackout_key(const Op1fKey* e) OP1F_NAMED("blackout_key");
extern "C" int blackout_key(const Op1fKey* e) {
    if (!ready || e->bytes < (u32)KEY_LEVEL_5 || e->host >= (u32)HOSTS || (e->what != (u32)OP1F_DOWN && e->what != (u32)OP1F_UP)) return 0;
    bool down = e->what == (u32)OP1F_DOWN;
    if (down && (e->velocity == 0 || e->velocity > 127u)) return 0;
    return key_event((int)e->host, down, e->key, (int)e->note, (int)e->velocity, e->from == (u32)OP1F_FROM_MIDI) ? 1 : 0;
}

extern "C" void blackout_tick(const Op1fTick* now) OP1F_NAMED("blackout_tick");
extern "C" void blackout_tick(const Op1fTick* now) {
    if (!ready || now->bytes < (u32)TICK_LEVEL_5 || now->host >= (u32)HOSTS) return;
    if (pulse_us != now->us) {
        pulse_us = now->us;
        int pulses = 1;
        while (pulses < 12 && (u32)pulses * now->us < 30000u) ++pulses;
        chord_pulses = pulses;
    }
    clock_kind_now = now->clock;
    pulse_now = now->pulse;
    tick((int)now->host, now->count, (int)now->pulse, now->jumped != 0);
}

extern "C" void blackout_run(unsigned host, unsigned how) OP1F_NAMED("blackout_run");
extern "C" void blackout_run(unsigned host, unsigned how) {
    if (!ready || host >= (u32)HOSTS) return;
    run((int)host);
    enabled[host] = how == (u32)OP1F_RUN_ON;
}

// An octave key: the page's small keyboard shows at once which notes the keys reach now. What sounds is left alone.
extern "C" int blackout_octave(unsigned host, int steps) OP1F_NAMED("blackout_octave");
extern "C" int blackout_octave(unsigned host, int steps) {
    if (ready && host < (u32)HOSTS && host != (u32)DRUMS) loops[host].base = limited(loops[host].base + 12 * limited(steps, -10, 10), PLACE_OF_KEY - 60, PLACE_OF_KEY + 60);
    return 1;
}

extern "C" int blackout_playing(unsigned host) OP1F_NAMED("blackout_playing");
extern "C" int blackout_playing(unsigned host) { return host < (u32)HOSTS && loops[host].state == PLAYING; }

extern "C" void blackout_shown(unsigned where, unsigned how) OP1F_NAMED("blackout_shown");
extern "C" void blackout_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
    on_page = (how & (u32)OP1F_SHOWN_UP) != 0;
    if (!on_page) lifted = lifted_all = snapping = 0;
}

// The metronome, while counting in and recording: laid over the master, higher on the one. Its level and which of the two
// sounds are those of the unit's tempo screen, looked up where OS 1.7.3 keeps them; they are only ever read. While the
// tape plays or records the unit's own metronome is heard, and this one is silent.
enum : u32 { METRONOME_LEVEL = 0x84be196eu /* 16 bits, 0 to full */, METRONOME_TYPE = 0x848c7200u /* 0 or 1 */, TAPE_DOES = 0x11905a04u /* 1 records, 2 plays */ };
static u32 clicks_heard;
static int tone, tone_before, tone_turn, tone_loud, tone_rings;                                              // rings: the high ring of the one, not the beep
static int knock_first, knock_second, knock_open;         // the knock's filter: its two stages, Q8 finer than a sample, and how far it is open
static int click_level() {
    u32 tape = UNIT_WORD(u32, TAPE_DOES);
    return tape == 1u || tape == 2u ? 0 : limited(UNIT_WORD(u16, METRONOME_LEVEL), 0, 32767);
}
static inline void lay_over(const Op1fBlock* now, int i, int add) {                                        // on both sides, held at full
    int* side[2] = { now->left + i, now->right + i };
    for (int k = 0; k < 2; ++k) {
        int a = *side[k], sum = (int)((u32)a + (u32)add);
        if (a >= 0 && add >= 0 && sum < 0) sum = 0x7fffffff;
        if (a < 0 && add < 0 && sum >= 0) sum = (int)0x80000000u;
        *side[k] = sum;
    }
}
static inline int part_of(int v, int q15) { return (((v >> 8) * q15) >> 7) + (((v & 255) * q15) >> 15); }  // v x q15, for a v of 24 bits
static inline int held_in(int v) { return limited(v, -(32767 << 8), 32767 << 8); }

// The unit's own knock: one block at a steady height, through two smoothing stages of which the first is pushed on by 1.4
// times what lies between them. The level opens the stages: turned up, it is brighter. The unit adds its own behind the
// master's last stage, where no pack comes; ahead of that stage a quarter of the height is enough.
static void knock(const Op1fBlock* now, int height) {
    int first = knock_first, second = knock_second;
    const int open = knock_open;
    for (int i = 0; i < BLOCK_FRAMES; ++i) {
        int push = held_in(part_of(held_in(first - second), 22937) * 2);
        first = held_in(first + part_of(held_in(held_in((height << 8) - first) + push), open));
        second = held_in(second + part_of(held_in(first - second), open));
        lay_over(now, i, second * 64);
    }
    if (!height && first > -512 && first < 512 && second > -512 && second < 512) first = second = 0;
    knock_first = first; knock_second = second;
}
extern "C" void blackout_click(const Op1fBlock* now) OP1F_NAMED("blackout_click");
extern "C" void blackout_click(const Op1fBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_6 || now->frames != (u32)BLOCK_FRAMES) return;
    int height = 0;
    if (clicks_heard != click_count) {
        clicks_heard = click_count;
        int level = click_level();
        bool beeps = UNIT_WORD(u32, METRONOME_TYPE) != 0;
        if (level && !beeps) { knock_open = level; height = 6553; }
        tone_turn = click_loud ? 32102 : 32501;            // the beep, a turning pair: next = turn x this - the one before; 2 cos(w) in Q14: 1.4 kHz, 0.9 kHz
        tone = click_loud ? 6500 : 4190;                   // sin(w) in Q15
        tone_before = 0;
        tone_loud = beeps ? (level * (click_loud ? 7800 : 5100)) >> 15 << 12 : 0;                                   // finer, so that it fades evenly
        tone_rings = !beeps;
        if (level && !beeps && click_loud) {               // the one of a bar: a short ring of 2.2 kHz on top of the knock, whatever the level
            tone_turn = 31171;
            tone = 10104;
            tone_loud = (limited(level * 4, 0, 32767) * 5000) >> 15 << 12;
        }
    }
    if (height || knock_first || knock_second) knock(now, height);
    if (tone_loud < 8 << 12) return;
    for (int i = 0; i < BLOCK_FRAMES; ++i) {
        int next = ((tone_turn * tone) >> 14) - tone_before;
        tone_before = tone;
        tone = limited(next, -32767, 32767);
        int wave = tone_rings ? tone : limited(tone * 6, -20000, 20000);                                           // a square, nearly, for the beep
        lay_over(now, i, (wave * (tone_loud >> 12) >> 15) * 65536);
        tone_loud -= tone_loud >> (tone_rings ? 9 : 11);   // over 12 ms or 46 ms
    }
}

// ---------------------------------------------------------------- the page's keys and knobs

static volatile int shift_down;
static int turned[KNOBS], doubling;
static bool arrow_taken[2];

static int turn_knob(const Op1fInput* e) {
    u32 knob = e->key & 3u;
    if (e->key > 7u) return 0;
    if (knob == 3u) return 1;                              // HOLD is pressed, not turned
    bool shift = e->key > 3u || e->shift || shift_down;    // with shift the unit may count the knobs from 4
    if (knob == 0 && snapping && !shift) return 1;         // held in, it does not move the play line by accident
    turned[knob] += e->turn;
    int by = turned[knob] >> 10;
    turned[knob] -= by * A_CLICK;
    if (!by) return 1;
    if (knob == 2 && shift) {                              // doubling is asked for, not brushed against
        doubling = by > 0 ? doubling + by : 0;
        if (doubling < DOUBLE_CLICKS) return 1;
        doubling = -1000;                                  // once until shift is let go
        by = 1;
    } else if (knob == 2) doubling = 0;
    tell(E_TURN, (int)knob, limited(by, -100, 100) + 128, shift && (knob == 0 || knob == 2));
    return 1;
}

extern "C" int blackout_input(const Op1fInput* e) OP1F_NAMED("blackout_input");
extern "C" int blackout_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_2) return 0;
    if (e->key == (u32)KEY_SHIFT && e->what != (u32)OP1F_TURN) {
        shift_down = e->what != (u32)OP1F_UP;
        doubling = 0;
        return e->what == (u32)OP1F_UP ? 0 : (int)OP1F_SEEN;
    }
    if (e->key == (u32)KEY_LIFT && e->what == (u32)OP1F_UP) {
        if (!lifted) return 0;
        tell(E_LIFTED);
        lifted = lifted_all = 0;
        return 1;
    }
    if (e->key == (u32)KEY_BLUE_PUSH && e->what == (u32)OP1F_UP) {
        if (!snapping) return 0;
        tell(E_SNAPPED);
        snapping = 0;
        return 1;
    }
    if ((e->key == (u32)KEY_LEFT || e->key == (u32)KEY_RIGHT) && e->what == (u32)OP1F_UP) {
        bool ours = arrow_taken[e->key - KEY_LEFT];
        arrow_taken[e->key - KEY_LEFT] = false;
        return ours;
    }
    if (!e->mine || !ready) return 0;
    u32 host = shown_where & 1u;
    bool on = enabled[host] != 0;
    if (e->what == (u32)OP1F_TURN) return on ? turn_knob(e) : 1;
    bool down = e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT, shift = e->what == (u32)OP1F_DOWN_SHIFT;
    int what = -1;
    switch (e->key) {
    case KEY_LIFT:
        if (down && on) { lifted_all = shift; lifted = 1; tell(E_LIFT, shift); }
        return 1;
    case KEY_DROP: return 1;                               // nothing to put back here, and the screen beneath is not to
    case KEY_BLUE_PUSH:                                    // held in: a key sets its sound on the grid that blue has chosen
        if (down && on) { snapping = 1; tell(E_SNAP); }
        return 1;
    case KEY_TAPS: case KEY_TAPS + 1: case KEY_TAPS + 2: case KEY_TAPS + 3: return 1;
    case KEY_LEFT: case KEY_RIGHT:                         // undo and redo, the way the tape's arrows go; without shift the octave, the unit's
        if (!shift) return 0;
        arrow_taken[e->key - KEY_LEFT] = true;
        what = e->key == (u32)KEY_LEFT ? E_UNDO : E_REDO;
        break;
    case KEY_REC: what = E_REC; break;
    case KEY_PLAY: what = E_PLAY; break;
    case KEY_STOP: what = E_STOP; break;
    case KEY_RED_PUSH:
        if (down && on) tell(E_TURN, 3, loops[host].hold ? 127 : 129);
        return 1;
    default: return 0;
    }
    if (down && on) tell(what);
    return 1;
}

// ---------------------------------------------------------------- kept on the unit

enum { MAGIC = 0x4b434c42 /* "BLCK" */, FILE_VERSION = 1 };
struct Kept { u16 at, len; u8 note, velocity, straight, none; };
// hold: 1 or 0, and above its lowest 8 bits the keyboard's first note and 64, 0 where it was not kept yet. The unit keeps
// its octave when it is switched off, and tells it only with a key; until then the page's keyboard goes by this.
struct File { u32 magic, version; struct { int bars, grid, swing, hold; } set[HOSTS]; int count[HOSTS]; Kept notes[HOSTS * NOTES]; };
enum { HEAD_BYTES = 8 + HOSTS * 20 };

// Put together at the top of the page's own picture, which is then painted there again: it needs no memory of its own.
static Scene scene;
static_assert(sizeof(File) <= WIDE * TILE * 2 * 2, "the file fits into two rows of tiles");
static File* borrowed() { scene.dirty[0] = scene.dirty[1] = (1u << ACROSS) - 1u; return (File*)(void*)scene.picture; }

static void load() {
    File& file = *borrowed();
    int got = op1f_read(&op1f_card_blackout, FOLDER, SAVED, &file, sizeof file);
    if (got < (int)HEAD_BYTES || file.magic != (u32)MAGIC || file.version != (u32)FILE_VERSION) return;
    int all = 0;
    for (int h = 0; h < HOSTS; ++h) { if (file.count[h] < 0 || file.count[h] > NOTES) return; all += file.count[h]; }
    if (got != (int)HEAD_BYTES + all * (int)sizeof(Kept)) return;
    const Kept* k = file.notes;
    for (int h = 0; h < HOSTS; ++h) {
        Loop* b = &loops[h];
        b->bars = limited(file.set[h].bars, 1, BARS_MOST);
        b->grid = limited(file.set[h].grid, 0, GRIDS - 1);
        b->swing = limited(file.set[h].swing, SWING_LEAST, SWING_MOST);
        b->hold = (file.set[h].hold & 255) != 0;
        int base = (file.set[h].hold >> 8) - 64;
        if (base >= PLACE_OF_KEY - 60 && base <= PLACE_OF_KEY + 60) b->base = base;
        for (int i = 0; i < file.count[h]; ++i, ++k)
            if (k->at < BARS_MOST * BAR && k->note < 128 && k->velocity && k->velocity < 128) add_note(b, k->at, k->note, k->velocity, k->len, k->straight ? STRAIGHT : 0, i);
        end_edit(b);
        b->floor = b->now;                                 // undo does not go back before the start
    }
}

static void save() {
    File& file = *borrowed();
    Kept* k = file.notes;
    file.magic = MAGIC;
    file.version = FILE_VERSION;
    for (int h = 0; h < HOSTS; ++h) {
        const Loop* b = &loops[h];
        file.set[h].bars = b->bars; file.set[h].grid = b->grid; file.set[h].swing = b->swing; file.set[h].hold = (b->hold ? 1 : 0) | (b->base + 64) << 8;
        int n = 0;
        for (int i = 0; i < b->top; ++i) {
            const Note* from = &b->notes[i];
            if (!alive(b, from)) continue;
            k->at = from->at; k->len = from->len; k->note = from->note; k->velocity = from->velocity; k->straight = (from->flags & STRAIGHT) != 0; k->none = 0;
            ++k; ++n;
        }
        file.count[h] = n;
    }
    int bytes = (int)HEAD_BYTES + (int)(k - file.notes) * (int)sizeof(Kept);
    int answer = op1f_write(&op1f_card_blackout, FOLDER, SAVED, &file, (u32)bytes);
    if (answer != bytes) op1f_log(2, LOG_FILE, 2, "blackout: %s could not be written (answer %d)", SAVED, answer);
}

// ---------------------------------------------------------------- the page

static struct { u32 stood, was_on, changes, changed_at, unsaved, said_at, frames, most_painted, most_sent, hold_mark; } page;

static u32 all_changes() { return loops[0].changes + loops[1].changes + (u32)loops[0].base + (u32)loops[1].base; }        // the octave is kept too

static void show(const Op1fFrame* now) {
    if (!page.was_on) start_scene(&scene);
    op1f_page_hold(&op1f_card_blackout, 0);
    u32 host = shown_where & 1u, picture = op1f_frame_picture(now) & 1u;
    scene.painted = scene.sent = 0;
    draw_scene(&scene, &loops[host], (int)host, now->ms, pulse_us, now->shift != 0, (shown_how & (u32)OP1F_SHOWN_OFF) != 0);
    u32* owed = scene.owed[picture];
    if (!op1f_frame_held(now) || scene.whole[picture]) {   // the unit began the picture anew: all of it
        op1f_paint_block(now->canvas, 0, 0, WIDE, TALL, scene.picture, WIDE, -1);
        for (int y = 0; y < DOWN; ++y) owed[y] = 0;
        scene.whole[picture] = false;
        scene.sent = WIDE * TALL;
    } else {
        int row = 0;
        Span4 part;
        while (next_part(owed, &row, &part)) {
            int x = part.x0 * TILE, y = part.y0 * TILE, w = (part.x1 + 1) * TILE - x, h = (part.y1 + 1) * TILE - y;
            op1f_paint_block(now->canvas, x, y, w, h, scene.picture + y * WIDE + x, WIDE, -1);
            scene.sent += (u32)(w * h);
        }
    }
    ++page.frames;
    if (scene.painted > page.most_painted) page.most_painted = scene.painted;
    if (scene.sent > page.most_sent) page.most_sent = scene.sent;
}

extern "C" void blackout_frame(const Op1fFrame* now) OP1F_NAMED("blackout_frame");
extern "C" void blackout_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!ready) {
        start_loops();
        load();
        page.changes = all_changes();
        page.hold_mark = op1f_hold_1;
        ready = 1;
    }
    if (!page.stood && op1f_page_stand_in(&op1f_card_blackout, SEQUENCER_ASK, 0)) page.stood = 1;
    bool on = now->page == &op1f_card_blackout && now->canvas != 0 && (shown_how & (u32)OP1F_SHOWN_UP);
    if (on && !page.was_on) { page.frames = page.most_painted = page.most_sent = 0; page.said_at = now->ms; }
    if (on) show(now);
    page.was_on = on;
    if (on && now->ms - page.said_at >= (u32)SAY_MS) {     // how fast the page really is, for whoever reads the log
        op1f_log(3, LOG_FILE, 1, "blackout: %u frames in %u ms, at most %u pixels painted and %u sent in one; %u notes refused, %u lost, %u events lost",
                 page.frames, now->ms - page.said_at, page.most_painted, page.most_sent, refused, lost_notes, lost_events);
        page.said_at = now->ms;
        page.frames = page.most_painted = page.most_sent = 0;
    }
    u32 changes = all_changes();
    if (changes != page.changes) { page.changes = changes; page.changed_at = now->ms; page.unsaved = 1; }
    if (loops[0].recording || loops[1].recording) page.changed_at = now->ms;                                                  // and not at once when it ends: a write takes a while
    if (page.unsaved && !now->disk && now->ms - page.changed_at >= (u32)SETTLE_MS) { page.unsaved = 0; save(); }
}
