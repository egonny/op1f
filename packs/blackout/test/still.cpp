// Brings the pretend unit to the moments the manual shows and lists what is on the page then, for writeup/screens.py.
#include "unit.h"
using namespace unit;
static Loop& L = loops[0];
static Loop& D = loops[1];
static void to_pos(Loop& b, int pos) { for (int i = 0; i < 20000 && b.pos != pos; ++i) pass(1); }
static void put(Loop& b, int at, int key, int velocity, int len = 12) { add_note(&b, at, 53 + key, velocity, len, 0); }

static const char* pixels;                                 // a folder for the same moments as the unit's screen has them, to compare with
static void picture(const char* name) {                    // everything in the list, from the back to the front
    pass(17);
    printf("picture %s\n", name);
    for (int i = 0; i < blackout::ITEMS; ++i) {
        blackout::Item m = scene.items[i];
        if (!m.kind || !((scene.held[i >> 5] >> (i & 31)) & 1u)) continue;
        if (m.kind == blackout::SHAPED) {                  // where its own spot is, not its corner
            const blackout::Shape& s = blackout::SHAPE[m.id];
            m.x = (short)(m.x + (m.flags & blackout::FLIPPED ? s.w - s.ax : s.ax) * 16); m.y = (short)(m.y + s.ay * 16);
        }
        printf("%d %d %d %d %d %d %d %d %d %d\n", m.kind, m.id, m.flags, m.strength, m.x, m.y, m.w, m.h, m.colour, m.more);
    }
    if (!pixels) return;
    FILE* f = fopen((std::string(pixels) + "/" + name + ".rgb").c_str(), "wb");
    to_wire(f, scene.picture);
    fclose(f);
}
static void browser(const char* name) {                       // the browser: what blackout paints, and what the unit was told to draw
    pass(60); picture(name);
    printf("leaf\n");
    for (auto& p : leaf_parts) { printf("%s\t%d\t%u\t%u\t%d\t", p.first.c_str(), p.second.on, p.second.align, p.second.ink & 255u, p.second.high); for (int v : p.second.m) printf("%d ", v); printf("\t%s\n", p.second.text.c_str()); }
}
static void still(Loop& b) { while (b.state != STOPPED) tap(35); tap(35); pass(300); }
static void empty(Loop& b) { still(b); black_out(&b, 0); b.bars = 2; b.grid = GRID_FIRST; b.swing = STRAIGHT_SWING; pass(2500); }
static void to_drums() { side = 1; blackout_run(0, OP1F_RUN_STOP); blackout_run(1, OP1F_RUN_ON); up = true; blackout_shown(1, OP1F_SHOWN_UP); whole_left = 3; pass(200); }
static void beat() {                                       // kick, snare, rim and hat
    for (int at : { 0, 144, 240, 384, 552, 624 }) put(D, at, 0, 115);
    for (int at : { 96, 288, 480, 672 }) put(D, at, 2, 105);
    for (int at : { 168, 528, 720 }) put(D, at, 7, 70);
    for (int i = 0; i < 16; ++i) put(D, i * 48, 9, i & 1 ? 60 : 95);
    end_edit(&D);
}

int main(int argc, char** argv) {
    pixels = argc > 1 ? argv[1] : 0;
    begin();
    // the synth
    note(true, 3); note(true, 7); note(true, 10); note(true, 14); pass(60); picture("play-along"); note(false, 3); note(false, 7); note(false, 10); note(false, 14); pass(900);
    const int chord[4][3] = { { 0, 4, 7 }, { 0, 4, 9 }, { 0, 5, 9 }, { 2, 5, 7 } };
    for (int c = 0; c < 4; ++c) for (int k = 0; k < 3; ++k) put(L, c * 192, chord[c][k], 85 + k * 12, c == 3 ? 90 : 165);
    for (int i = 0; i < 4; ++i) put(L, i * 192 + 144, 12, 75);
    end_edit(&L); L.chosen = 65; pass(800); tap(34); to_pos(L, 290); picture("chords");
    empty(L);
    // the drums
    to_drums();
    tap(33); tap(34); pass(1150); picture("count-in"); still(D);
    beat(); D.chosen = 62; pass(1500); tap(34); to_pos(D, 240); picture("blackout"); still(D);
    for (int i = 9; i < 16; ++i) for (int j = 0; j < D.top; ++j) if (D.notes[j].note == 62 && D.notes[j].at == i * 48) D.notes[j].flags = 0;
    pass(900); tap(34); tap(33); to_pos(D, 9 * 48 + 4); note(true, 9); pass(110); picture("record"); note(false, 9); empty(D);
    beat(); pass(900); down(38); pass(60); picture("length"); lift_up(38);
    tap(34); to_pos(D, 150); down(10); pass(30); note(true, 9); to_pos(D, 345); picture("erase"); note(false, 9); lift_up(10); empty(D);
    beat(); srand(4); for (int i = 0; i < D.top; ++i) if (D.notes[i].note == 62) { D.notes[i].at += rand() % 15 + 3; D.notes[i].eff = D.notes[i].at; D.notes[i].flags |= STRAIGHT; }
    pass(900); down(61); pass(200); note(true, 9); pass(110); picture("snap"); note(false, 9); lift_up(61); empty(D);
    beat(); for (int at : { 0, 384 }) put(D, at, 16, 100); for (int at : { 336, 720 }) put(D, at, 13, 80); end_edit(&D);
    pass(900); down(38); down(10); pass(1500); pass(560); picture("dark"); lift_up(10); lift_up(38); pass(2600);
    beat(); srand(8); for (int k : { 1, 4, 5, 11, 13, 14, 16, 18, 21 }) for (int i = 0; i < 32; ++i) if (rand() % 6 == 0) put(D, i * 24, k, 30 + rand() % 97);
    end_edit(&D); D.chosen = 55; pass(1500); tap(34); to_pos(D, 480); pass(60); picture("many"); empty(D);
    // the patterns
    beat(); pass(5000);
    const std::string kept_as = files["loops/" + std::string(kept.name[1]) + ".drum"];
    for (const char* other : { "CHORUS", "FILL", "VERSE" }) files["loops/" + std::string(other) + ".drum"] = kept_as;
    down(38); tap(11); lift_up(38); turn(0, -9); browser("patterns");
    tap(7); turn(0, 2); browser("name"); tap(8);
    tap(9); down(7); browser("delete"); lift_up(7);
    return bad_frames != 0;
}
