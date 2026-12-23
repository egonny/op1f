// The engine and the picture run for a while, with a checksum of all they make. Compiled twice: for this computer, and
// for the Blackfin, where GDB's simulator (bfin-elf-run) runs it. The two must agree to the last bit. The simulator needs
// the calls 0x701 (print), 0x702 (stop), 0x703 (instructions so far) and 0x704 (cycles so far) added to bfin_syscall.
#include "../pond_scene.h"
using namespace pond;

#ifdef __bfin__
#ifndef COUNT
#define COUNT 0x703
#endif
extern "C" const u32 bank_file[];
extern "C" u32 bank_bytes;
static int ask(int what, int a, int b, int c) {
    int words[3] = {a, b, c}, back;
    asm volatile("P0 = %1; R0 = %2; EXCPT 0; %0 = R0;" : "=d"(back) : "d"(what), "d"(words) : "P0", "R0", "memory", "R1", "CC");
    return back;
}
static u32 cycles() { return (u32)ask(COUNT, 0, 0, 0); }
static void put(const char* text) { int n = 0; while (text[n]) ++n; ask(0x701, 1, (int)text, n); }
#else
#include <cstdio>
#include <cstdlib>
static u32 bank_file[4 << 20];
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

static Voice voice;
static Scene scene;
static int out[256];

static void test() {
    static const struct { u32 step; int velocity, knobs[4]; } plays[] = {
        {21426141u, 80 << 24, {40, 70, 20, 55}}, {2678268u, 127 << 24, {100, 100, 100, 0}}, {8025735u, 30 << 24, {0, 0, 0, 100}},
        {171409126u, 100 << 24, {100, 50, 100, 20}}, {600000000u, 127 << 24, {100, 100, 100, 0}},
    };
    const Bank held = {bank_file};
    u32 sum = 0, most = 0, all = 0, blocks = 0;
    for (u32 p = 0; p < 5u; ++p) {
        u32 top = 0;
        for (u32 b = 0; b < 1200u; ++b) {
            u32 from = cycles();
            render(&voice, held, plays[p].knobs, plays[p].step, plays[p].velocity, b == 0, b == 1000, out);
            u32 took = cycles() - from;
            if (took > top) top = took;
            all += took;
            ++blocks;
            for (u32 k = 0; k < 256u; ++k) sum = (sum << 5 | sum >> 27) ^ (u32)out[k];
        }
        say("most cycles a block ", top);
        if (top > most) most = top;
    }
    say("sound ", sum);
    u32 mean = 0;
    while (all >= blocks) { all -= blocks; ++mean; }
    say("mean cycles a block ", mean);
    sum = 0; most = 0;
    start_scene(&scene);
    int values[4] = {80, 85, 40, 60};
    for (u32 f = 0; f < 60u; ++f) {
        if (f % 4u == 0) strike(&scene, (int)(f * 5u % 24u), 230);
        if (f == 30u) values[FELT] = 20;
        u32 from = cycles();
        move_scene(&scene, values, values, 33, f < 10u ? (int)f * 1638 : 16384);
        draw_scene(&scene, 33);
        u32 took = cycles() - from;
        if (took > most) most = took;
        for (u32 i = 0; i < (u32)(WIDE * TALL); ++i) sum = (sum << 5 | sum >> 27) ^ scene.picture[i];
    }
    say("picture ", sum);
    say("most cycles a picture ", most);
}

#ifdef __bfin__
extern "C" void run() { test(); ask(0x702, 0, 0, 0); for (;;) {} }
extern "C" u32 __umodsi3(u32 a, u32 b) { while (a >= b) a -= b; return a; }
extern "C" int __modsi3(int a, int b) { while (a >= b) a -= b; return a; }
#else
int main(int, char** argv) {
    FILE* f = fopen(argv[1], "rb");
    if (!f || !fread(bank_file, 1, sizeof bank_file, f)) return 1;
    test();
}
#endif
