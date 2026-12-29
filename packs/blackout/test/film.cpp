// Films blackout's own page from the pretend unit.   ./film <1 to 4> | ffmpeg ...   (see film.sh)
#include "unit.h"
using namespace unit;
static bool rolling;
static void keep(const unsigned short* screen) { static int n; if (rolling && n++ % 2 == 0) to_wire(stdout, screen); }          // thirty a second
static Loop& L = loops[0];
static void to_pos(int pos) { for (int i = 0; i < 20000 && L.pos != pos; ++i) pass(1); }
static void put(int at, int key, int velocity, int len = 24) { add_note(&L, at, 53 + key, velocity, len, 0); }

int main(int argc, char** argv) {
    int which = argc > 1 ? atoi(argv[1]) : 1;
    begin();
    after_frame = keep;
    if (which == 1) {                                      // a session: rec, count-in, play, overdub
        rolling = true;
        pass(500); tap(33); pass(700); tap(34); pass(1960);
        const int on[] = { 0, 96, 190, 290, 384, 482, 576, 670 };
        for (int i = 0; i < 8; ++i) { to_pos(on[i] % 768); hit(i & 1 ? 7 : 0, 70, i & 1 ? 110 : 90); }
        for (int i = 0; i < 16; ++i) { to_pos((i * 48 + (i % 3) * 3) % 768); hit(12, 40, i & 1 ? 45 : 90); }
        tap(33); pass(4200);
    } else if (which == 2) {                               // ten sounds in four bars
        L.bars = 4;
        srand(5);
        for (int i = 0; i < 64; ++i) for (int k = 0; k < 10; ++k) if (rand() % 7 == 0) put(i * 24, k * 2 + (k > 4), 30 + rand() % 97);
        end_edit(&L); pass(500); rolling = true; tap(34); pass(9000);
    } else if (which == 6) {                               // the synth: chords, held, each struck a little unevenly
        const int chord[4][3] = { { 0, 4, 7 }, { 0, 4, 9 }, { 0, 5, 9 }, { 2, 5, 7 } };
        rolling = true;
        pass(300); tap(33); pass(300); tap(34); pass(1950);
        for (int c = 0; c < 4; ++c) {
            if (c) to_pos(c * 192 + (c & 1 ? 5 : -4));
            for (int k = 0; k < 3; ++k) { note(true, chord[c][k], 80 + k * 12); pass(10); }
            to_pos(c * 192 + (c == 3 ? 90 : 165));
            for (int k = 0; k < 3; ++k) note(false, chord[c][k]);
        }
        const int tune[] = { 12, 16, 14, 12 };
        for (int i = 0; i < 8; ++i) { to_pos(i * 96 + 48); hit(tune[i & 3], 60, 70); }
        tap(33); pass(4500);
    } else if (which == 7) {                               // played along, not recorded: stopped, then over the loop
        for (int i = 0; i < 8; ++i) { put(i * 96, i & 1 ? 7 : 0, 100); put(i * 96 + 48, 12, 70); }
        std::vector<Note> kept(L.notes, L.notes + L.top); int top = L.top; L.top = 0;
        pass(500); rolling = true; pass(400);               // first with nothing in the loop
        for (int k : { 0, 4, 7, 12, 16 }) { hit(k, 160); pass(120); }
        pass(400); note(true, 3); note(true, 7); note(true, 10); note(true, 14); pass(900); note(false, 3); note(false, 7); note(false, 10); note(false, 14); pass(800);
        L.top = top; end_edit(&L); pass(900);
        const int keys[] = { 0, 7, 12, 4, 9 };
        for (int k : keys) { hit(k, 200); pass(300); }
        note(true, 0); note(true, 4); note(true, 7); pass(900); note(false, 0); note(false, 4); note(false, 7); pass(700);
        tap(34); for (int i = 0; i < 8; ++i) { pass(300); hit(keys[i % 5], 180); } pass(600);
    } else if (which == 5) {                               // played freely, then set on the grid: one sound stopped, one while it plays
        L.grid = 2; srand(4);
        for (int i = 0; i < 16; ++i) { int off = rand() % 17 - 8; add_note(&L, i * 48 + 9 + off, 62, 60 + i % 3 * 25, 12, STRAIGHT); if (i % 2 == 0) add_note(&L, i * 48 + 9 - off, 53, 110, 24, STRAIGHT); if (i % 4 == 2) add_note(&L, i * 48 + 8, 57, 100, 24, STRAIGHT); }
        end_edit(&L); pass(500); rolling = true;
        pass(900); down(61); pass(500); note(true, 9); pass(500); note(false, 9); pass(700); note(true, 0); pass(500); note(false, 0); pass(500); lift_up(61); pass(800);
        tap(34); pass(400); down(61); pass(100); note(true, 4); pass(3300); note(false, 4); lift_up(61); pass(900);
    } else {
        for (int i = 0; i < 32; ++i) { if (i % 4 == 0) put(i * 24, 0, 115); if (i % 8 == 4) put(i * 24, 4, 100); if (i % 2) put(i * 24, 9, 50 + i % 3 * 25); if (i == 13 || i == 27) put(i * 24, 14, 90); }
        end_edit(&L); pass(500); rolling = true;
        if (which == 3) {
            pass(400); down(10); pass(150); note(true, 9); pass(1300); note(false, 9); pass(900);
            note(true, 9); pass(1600); note(false, 9); pass(100); lift_up(10); pass(1500); down(38); tap(36); lift_up(38); pass(1300);
        } else {
            tap(34); pass(900); down(38); down(10); pass(1200); lift_up(10); lift_up(38); pass(900);
            down(38); down(10); pass(1800); lift_up(10); lift_up(38); pass(3500);
        }
    }
    return bad_frames != 0;
}
