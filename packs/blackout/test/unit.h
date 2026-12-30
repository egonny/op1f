// A pretend OP-1 Field for blackout.cpp, on a computer: its clock, keys, knobs, files, and a screen with two pictures.
// Time passes only in `pass`. After each frame the screen is compared with the page drawn whole.
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
namespace unit { static unsigned tempo_level = 16384, tempo_type = 0, tape_does = 0, tape_period = 60211200 /* 120 a minute */, words_read; static unsigned word(unsigned at); }
#define UNIT_WORD(type, at) ((type)unit::word(at))
#include "../blackout.cpp"

const Op1fCard op1f_card_blackout = {};
const unsigned op1f_hold_1 = 1, op1f_level_6 = 1;

namespace unit {

struct Sound { double ms; bool on; int note, velocity; };
static std::vector<Sound> sounds;
static std::map<std::string, std::string> files;
static std::string said;
static double now_us, next_pulse, next_frame, pulse_length = 500000.0 / 96, frame_length = 1e6 / 60;
static unsigned restarts, ticks, pulse, jumped, frames, disk, clock_kind, writes, side;                             // side: whose clock and keys, 0 the synth's, 1 the drums'
static double tape_from, tape_since;                        // the frame it started at, and when
static unsigned tape_flags = OP1F_TAPE_PLAYS | OP1F_TAPE_NORMAL | OP1F_TAPE_MOVES;
static bool shift, up = true, hold_asked, in_frame, talk;
static int whole_left = 3, bad_frames, bad_paints, wrong_ends;
static unsigned short canvas[2][480 * 224];
static bool holds[2];
static unsigned painted_now, painted_most, sent_most;
static double painted_all;
static unsigned painted_frames;
static int playing_now[128];
static void (*after_frame)(const unsigned short*) = 0;

static unsigned word(unsigned at) {                        // what the pack reads of the unit's own
    ++words_read;
    if (at == METRONOME_LEVEL) return tempo_level;
    if (at == METRONOME_TYPE) return tempo_type;
    if (at == TAPE_DOES) return tape_does;
    if (at == PERIOD) return tape_period;
    printf("  read from somewhere else: %x\n", at); ++bad_paints;
    return 0;
}

static void tick_once() {
    Op1fTick t = {};
    t.bytes = 32; t.pulse = pulse; t.count = ticks++; t.tempo = 12000; t.us = (unsigned)pulse_length; t.clock = clock_kind; t.jumped = jumped; t.host = side;
    jumped = 0;
    pulse = (pulse + 1) % 48;
    blackout_tick(&t);
}

static void compare(const unsigned short* screen) {        // with the same list painted whole
    static blackout::Scene other;
    memcpy(&other, &scene, sizeof scene);
    memcpy(other.seen, other.held, sizeof other.seen);
    for (int y = 0; y < blackout::DOWN; ++y) other.dirty[y] = (1u << blackout::ACROSS) - 1u;
    memset(other.picture, 0x55, sizeof other.picture);
    blackout::paint_changes(&other);
    if (memcmp(other.picture, screen, sizeof other.picture)) {
        if (!bad_frames++) for (int i = 0; i < 480 * 224; ++i) if (other.picture[i] != screen[i]) { printf("  first difference: frame %u, x %d y %d\n", frames, i % 480, i / 480); break; }
    }
}

static void frame_once() {
    Op1fFrameHeld f = {};
    Op1fFrame* n = (Op1fFrame*)&f;
    int p = frames & 1;
    bool held = up && hold_asked && whole_left <= 0;
    if (!held) memset(canvas[p], 0, sizeof canvas[p]);
    if (whole_left > 0) --whole_left;
    n->bytes = sizeof f; n->frame = frames; n->ms = (unsigned)(now_us / 1000); n->shift = shift; n->disk = disk;
    n->page = up ? &op1f_card_blackout : 0;
    n->canvas = canvas[p];
    f.held = held; f.picture = p;
    hold_asked = false;
    painted_now = 0;
    in_frame = true;
    blackout_frame(n);
    in_frame = false;
    if (up && ready) {
        compare(canvas[p]);
        if (held) { painted_most = std::max(painted_most, scene.painted); sent_most = std::max(sent_most, scene.sent); painted_all += scene.painted; ++painted_frames; }
        if (after_frame) after_frame(canvas[p]);
    }
    ++frames;
}

static void pass(double ms) {
    double end = now_us + ms * 1000;
    for (;;) {
        double t = std::min(next_pulse, next_frame);
        if (t > end) break;
        now_us = t;
        if (next_pulse <= next_frame) { next_pulse += pulse_length; tick_once(); } else { next_frame += frame_length; frame_once(); }
    }
    now_us = end;
}

static int input(int what, int key, int turn = 0) {
    Op1fInput e = {};
    e.bytes = 40; e.what = what; e.key = key; e.turn = turn; e.shift = shift; e.mine = up;
    return blackout_input(&e);
}
static void down(int key) { if (key == 38) { shift = true; input(OP1F_DOWN, key); } else input(shift ? OP1F_DOWN_SHIFT : OP1F_DOWN, key); }
static void lift_up(int key) { if (key == 38) shift = false; input(OP1F_UP, key); }
static void tap(int key) { down(key); pass(30); lift_up(key); pass(10); }
static void turn(int knob, int clicks) { for (int i = 0; i < abs(clicks); ++i) { input(OP1F_TURN, knob, clicks > 0 ? 1024 : -1024); pass(12); } }

static void note(bool is_down, int key, int velocity = 100, int octave = 53) {                           // key 0 to 23
    Op1fKey e = {};
    e.bytes = 32; e.what = is_down ? OP1F_DOWN : OP1F_UP; e.key = key; e.note = key + octave; e.velocity = is_down ? velocity : 0; e.shift = shift; e.host = side;
    if (!blackout_key(&e)) printf("  a key was not taken\n");
}
static void hit(int key, double ms = 60, int velocity = 100) { note(true, key, velocity); pass(ms); note(false, key); }

static void show_page(bool shown) {
    up = shown;
    whole_left = 3;
    blackout_shown(0, shown ? OP1F_SHOWN_UP : 0);
}

static void begin() {
    blackout_run(0, OP1F_RUN_ON);
    show_page(true);
    pass(100);
    blackout_run(0, OP1F_RUN_ON);
    pass(100);
}

static void to_wire(FILE* f, const unsigned short* screen) {                                             // 24 bits a pixel
    static unsigned char rgb[480 * 224 * 3];
    for (int i = 0; i < 480 * 224; ++i) {
        unsigned c = screen[i];
        rgb[i * 3] = (unsigned char)((c >> 11) * 255 / 31); rgb[i * 3 + 1] = (unsigned char)((c >> 5 & 63) * 255 / 63); rgb[i * 3 + 2] = (unsigned char)((c & 31) * 255 / 31);
    }
    fwrite(rgb, 1, sizeof rgb, f);
}

}  // namespace unit

// ---------------------------------------------------------------- what the pack asks of the unit

extern "C" {
void op1f_log(int, const char*, int, const char* format, ...) {
    if (!unit::in_frame) { printf("  logged outside a frame\n"); ++unit::bad_paints; }
    char line[400];
    va_list more;
    va_start(more, format);
    vsnprintf(line, sizeof line, format, more);
    va_end(more);
    unit::said = line;
    if (unit::talk) printf("  log: %s\n", line);
}
unsigned op1f_ms() { return (unsigned)(unit::now_us / 1000); }
unsigned op1f_mask() { return 0; }
void op1f_unmask(unsigned) {}
int op1f_note_on(const Op1fCard*, unsigned n, unsigned v, unsigned) {
    if (unit::in_frame) ++unit::bad_paints;
    unit::sounds.push_back({ unit::now_us / 1000, true, (int)n, (int)v });
    ++unit::playing_now[n];
    return 1;
}
int op1f_note_off(const Op1fCard*, unsigned n, unsigned) {
    if (unit::in_frame) ++unit::bad_paints;
    unit::sounds.push_back({ unit::now_us / 1000, false, (int)n, 0 });
    if (--unit::playing_now[n] < 0) { ++unit::wrong_ends; unit::playing_now[n] = 0; }
    return 1;
}
int op1f_tape_now(Op1fTapeNow* t) {                         // a block at a time, as the unit reads it
    t->place = (unsigned)((unit::tape_from + (unit::now_us - unit::tape_since) * 0.0441) / 64) * 64;
    t->fraction = 0; t->flags = unit::tape_flags; t->bytes = 32;
    return 0;
}
int op1f_seq_restart(const Op1fCard*) { ++unit::restarts; unit::pulse = 0; unit::jumped = 1; return 1; }
int op1f_page_hold(const Op1fCard*, unsigned) { unit::hold_asked = true; return 1; }
int op1f_page_stand_in(const Op1fCard*, unsigned, void*) { return 1; }
void op1f_paint_block(void* canvas, int x, int y, int w, int h, const unsigned short* pixels, int stride, int) {
    if (!unit::in_frame || !canvas || x < 0 || y < 0 || x + w > 480 || y + h > 224) { ++unit::bad_paints; return; }
    for (int j = 0; j < h; ++j) memcpy((unsigned short*)canvas + (y + j) * 480 + x, pixels + j * stride, (size_t)w * 2);
}
int op1f_read(const Op1fCard*, unsigned, const char* name, void* to, unsigned room) {
    auto at = unit::files.find(name);
    if (at == unit::files.end()) return -1;
    unsigned n = std::min<unsigned>(room, (unsigned)at->second.size());
    memcpy(to, at->second.data(), n);
    return (int)n;
}
int op1f_write(const Op1fCard*, unsigned, const char* name, const void* from, unsigned bytes) {
    if (!unit::in_frame || unit::disk) ++unit::bad_paints;
    unit::files[name] = std::string((const char*)from, bytes);
    ++unit::writes;
    return (int)bytes;
}
}
