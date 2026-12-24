// The picture runs for a while in every breed, with a checksum of all it draws. Compiled twice: for this computer, and for
// the Blackfin, where GDB's simulator (bfin-elf-run) runs it. The two must agree to the last bit. The simulator needs the
// calls 0x701 (print), 0x702 (stop) and 0x704 (cycles so far) added to bfin_syscall. (It is the BF533's: cycles are a guide.)
#include "../ridge_scene.h"
using namespace ridge;

#ifdef __bfin__
static int ask(int what, int a, int b, int c) {
    int words[3] = {a, b, c}, back;
    asm volatile("P0 = %1; R0 = %2; EXCPT 0; %0 = R0;" : "=d"(back) : "d"(what), "d"(words) : "P0", "R0", "memory", "R1", "CC");
    return back;
}
static u32 cycles() { return (u32)ask(0x704, 0, 0, 0); }
static void put(const char* text) { int n = 0; while (text[n]) ++n; ask(0x701, 1, (int)text, n); }
#else
#include <cstdio>
static u32 cycles() { return 0; }
static void put(const char* text) { fputs(text, stdout); }
#endif

static void say(const char* what, u32 v) {
    char out[12];
    for (int i = 0; i < 8; ++i) { u32 d = v >> (28 - 4 * i) & 15u; out[i] = (char)(d < 10u ? '0' + d : 'a' + d - 10u); }
    out[8] = '\n';
    out[9] = 0;
    put(what);
    put(out);
}

static Scene scene;

static void test() {
    static const int KNOBS[4][5] = {{0, 0, 0, 0, 1}, {30, 55, 45, 60, 0}, {100, 100, 100, 100, 2}, {60, 55, 45, 100, 3}};
    for (int k = 0; k < 4; ++k) {
        u32* words = (u32*)(void*)&scene;
        for (u32 i = 0; i < sizeof scene / 4u; ++i) words[i] = 0;
        start_scene(&scene);
        u32 sum = 0, most_moved = 0, most_drawn[3] = {0, 0, 0}, all = 0;
        for (int f = 0; f < 64; ++f) {
            if (f % 8 == 3) strike(&scene, (f >> 3) * 3, 4000);
            u32 from = cycles();
            move_scene(&scene, KNOBS[k], 33);
            u32 moved = cycles();
            u32 drawn = moved;
            for (int part = 0; part < 3; ++part) {
                draw_some(&scene, f > 50);
                u32 now = cycles();
                if (now - drawn > most_drawn[part]) most_drawn[part] = now - drawn;
                drawn = now;
            }
            if (moved - from > most_moved) most_moved = moved - from;
            all += (drawn - from) >> 6;
            const word* p = (const word*)(const void*)shown(&scene.canvas);
            for (u32 i = 0; i < (u32)(WIDE * TALL / 2); ++i) sum = (sum << 5 | sum >> 27) ^ p[i];
        }
        say("picture ", sum);
        say("  most cycles to move ", most_moved);
        say("  most cycles to shape the dog ", most_drawn[0]);
        say("  to draw what is behind, and it ", most_drawn[1]);
        say("  and what is on it ", most_drawn[2]);
        say("  cycles in all, on average ", all);
    }
}

#ifdef __bfin__
extern "C" void run() { test(); ask(0x702, 0, 0, 0); for (;;) {} }
#else
int main() { test(); }
#endif
