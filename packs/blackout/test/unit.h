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
// The look of the unit's tape browser (blackout_stock.h), as the pack asks for it: a colour is its number and one, in FF000000.
#define UNIT_LOOKS
#include "../blackout_scene.h"
namespace blackout {
struct Like;
static u32 stock_ink(int which);
static void ink_fill(void*, void* node, u32 ink), ink_line(void*, void* node, u32 ink), ink_text(void* label, u32 ink), make_like(void* label, const Like* like, bool place);
static bool stock_like(int which, Like* like), stock_bar(int* top, int* foot), letter_box(void* label, int i, int* box);
static int label_high(void* label);
}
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
static bool full_disk;
static void* stands;                                       // the document under the page
struct Part { std::string id, text; bool on = true; int m[9] = { 1024, 0, 0, 0, 1024, 0, 0, 0, 1024 }; unsigned align = 9; unsigned ink = 0; int high = 15; bool filled = false, lined = false; };
static std::map<std::string, Part> leaf_parts;             // the browser's page, as the unit was told to draw it
static std::string leaf_svg;
static Part* part_of(const char* id) {
    static const std::string BUTTONS = " t1 t2 t3 t4 t1text t2text t3text t4text t1bg t2bg t3bg t4bg icon_ble icon_play icon_stop icon_rec icon_i icon_ii icon_left icon_right ";    // what the unit's own picture brings
    if (BUTTONS.find(" " + std::string(id) + " ") == std::string::npos && leaf_svg.find("id=\"" + std::string(id) + "\"") == std::string::npos) { printf("  no part %s\n", id); return 0; }
    leaf_parts[id].id = id;
    return &leaf_parts[id];
}
static void dump_leaf(const char* path) {                  // and into a file, with the birds' picture beside it
    FILE* f = fopen((std::string(path) + ".txt").c_str(), "w");
    for (auto& p : leaf_parts) { fprintf(f, "%s\t%d\t%u\t%u\t%d\t", p.first.c_str(), p.second.on, p.second.align, p.second.ink & 255u, p.second.high); for (int v : p.second.m) fprintf(f, "%d ", v); fprintf(f, "\t%s\n", p.second.text.c_str()); }
    fclose(f);
}
static std::string at_path(unsigned folder, const char* name) { return (folder ? "loops/" : "") + std::string(name); }          // blackout's second folder is the one the computer sees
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
        compare(browsing ? scene.picture : canvas[p]);
        if (browsing && stands && !held) for (int y = browsing == 3 ? 40 : book.notice ? 28 : 0; y < 160; ++y) if (memcmp(canvas[p] + y * 480 + (browsing == 3 ? 374 : 244), scene.picture + y * 480 + (browsing == 3 ? 374 : 244), (browsing == 3 ? 106 : 236) * 2)) { ++bad_frames; break; }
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

static void restart() {                                    // switched off and on: only the files are left
    memset(&loops, 0, sizeof loops); memset(&scene, 0, sizeof scene); memset(&kept, 0, sizeof kept); memset(&book, 0, sizeof book); memset(&page, 0, sizeof page); memset(&leaf, 0, sizeof leaf);
    memset((void*)&incoming, 0, sizeof incoming); memset((void*)safe, 0, sizeof safe);
    browsing = 0; asked_take = asked_put; ready = 0; whole_left = 3;
    pass(100); blackout_run(side, OP1F_RUN_ON); pass(100);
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
int op1f_page_hold(const Op1fCard*, unsigned redraw) { unit::hold_asked = true; if (redraw) unit::whole_left = std::max(unit::whole_left, 2); return 1; }
int op1f_page_stand_in(const Op1fCard*, unsigned, void* document) { if (document != unit::stands) unit::whole_left = 3; unit::stands = document; return 1; }
void* op1f_picture(const Op1fCard*, const char*) {
    FILE* f = fopen("../blackoutbook.svg.make", "rb");
    if (!f) return 0;
    char part[4096]; size_t n;
    unit::leaf_svg.clear(); unit::leaf_parts.clear();
    while ((n = fread(part, 1, sizeof part, f))) unit::leaf_svg.append(part, n);
    fclose(f);
    return &unit::leaf_svg;
}
void* op1f_node(void*, const char* id) { return unit::part_of(id); }
void op1f_show(void* part, int on) { if (!unit::in_frame) ++unit::bad_paints; if (((unit::Part*)part)->on != (on != 0)) unit::whole_left = 3; ((unit::Part*)part)->on = on != 0; }
void op1f_move(void* part, const int* m) { if (!unit::in_frame) ++unit::bad_paints; if (memcmp(((unit::Part*)part)->m, m, 36)) unit::whole_left = 3; memcpy(((unit::Part*)part)->m, m, 36); }
int op1f_text_set(void*, const char* id, const char* text, int, unsigned align) {
    unit::Part* p = unit::part_of(id);
    if (!unit::in_frame || !p || strlen(id) > 23 || (p->align != 9 && p->align != align)) { ++unit::bad_paints; return 0; }
    if (p->text != text) unit::whole_left = 3;
    p->text = text; p->align = align;
    return 1;
}
void* op1f_text_node(void*, const char* id) { return unit::leaf_parts.count(id) && unit::leaf_parts[id].align != 9 ? &unit::leaf_parts[id] : 0; }
namespace blackout {
static u32 stock_ink(int which) { return 0xff000000u | (u32)(which + 1); }
static void inked(void* node, u32 ink) { unit::Part* p = (unit::Part*)node; if (!unit::in_frame || !p) { ++unit::bad_paints; return; } if (p->ink != ink) unit::whole_left = 3; p->ink = ink; }
static void ink_fill(void*, void* node, u32 ink) { inked(node, ink); const std::string& id = ((unit::Part*)node)->id; if (id.size() < 3 || id.substr(id.size() - 2) != "_f") { printf("  no fill: %s\n", id.c_str()); ++unit::bad_paints; } }
static void ink_line(void*, void* node, u32 ink) { inked(node, ink); if (((unit::Part*)node)->id.find("bg") != 2) { printf("  no line\n"); ++unit::bad_paints; } }
static void ink_text(void* label, u32 ink) { inked(label, ink); }
static void make_like(void* label, const Like* like, bool) { if (like->high <= 0) ++unit::bad_paints; ((unit::Part*)label)->high = like->high; }
static bool stock_like(int which, Like* like) { like->y = which < 7 ? 41 + 22 * which : 5; like->high = which < 9 ? 15 : 10; like->scale = 0; return true; }
static bool stock_bar(int* top, int* foot) { *top = 39; *foot = 61; return true; }
static int label_high(void*) { return 10; }
static bool letter_box(void* label, int i, int* box) {
    const std::string& t = ((unit::Part*)label)->text;
    if (i >= (int)t.size()) return false;
    int x = 9 * 1024;
    for (int k = 0; k < i; ++k) x += t[k] == ' ' ? 8192 : 15053;
    box[0] = x; box[1] = x + (t[i] == ' ' ? 8192 : 15053); const int row = ((unit::Part*)label)->id.back() - '1'; box[2] = (43 + row * 22) * 1024; box[3] = (57 + row * 22) * 1024;
    return true;
}
}
int op1f_text_width(void*, const char* id) { int n = (int)unit::part_of(id)->text.size(); return n ? n * 13 - 4 : 0; }
void op1f_paint_block(void* canvas, int x, int y, int w, int h, const unsigned short* pixels, int stride, int) {
    if (!unit::in_frame || !canvas || x < 0 || y < 0 || x + w > 480 || y + h > 224) { ++unit::bad_paints; return; }
    for (int j = 0; j < h; ++j) memcpy((unsigned short*)canvas + (y + j) * 480 + x, pixels + j * stride, (size_t)w * 2);
}
int op1f_read(const Op1fCard*, unsigned folder, const char* name, void* to, unsigned room) {
    if (!unit::in_frame) ++unit::bad_paints;
    auto at = unit::files.find(unit::at_path(folder, name));
    if (at == unit::files.end()) return -1;
    if (at->second.size() > room) return -2;
    unsigned n = (unsigned)at->second.size();
    memcpy(to, at->second.data(), n);
    return (int)n;
}
int op1f_write(const Op1fCard*, unsigned folder, const char* name, const void* from, unsigned bytes) {
    if (!unit::in_frame || unit::disk) ++unit::bad_paints;
    if (!*name || strlen(name) > 39 || *name == '.' || strchr(name, '/')) { printf("  a bad name: %s\n", name); ++unit::bad_paints; return -5; }
    if (unit::full_disk) return -6;
    unit::files[unit::at_path(folder, name)] = std::string((const char*)from, bytes);
    ++unit::writes;
    return (int)bytes;
}
int op1f_list(const Op1fCard*, unsigned folder, char* names, unsigned room) {
    if (!unit::in_frame) ++unit::bad_paints;
    int n = 0;
    const std::string in = unit::at_path(folder, "");
    for (auto& f : unit::files) {
        if (in.empty() ? f.first.find('/') != std::string::npos : f.first.compare(0, in.size(), in)) continue;
        const std::string name = f.first.substr(in.size());
        if (name.size() + 1 > room) break;
        memcpy(names, name.c_str(), name.size() + 1); names += name.size() + 1; room -= (unsigned)name.size() + 1; ++n;
    }
    return n;
}
int op1f_remove(const Op1fCard*, unsigned folder, const char* name) {
    if (!unit::in_frame || unit::disk) ++unit::bad_paints;
    return unit::files.erase(unit::at_path(folder, name)) ? 0 : -1;
}
}
