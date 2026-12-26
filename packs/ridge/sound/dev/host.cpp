#include "ridge_sound.h"
#include <cstring>
using namespace ridge;
extern "C" {
void note(u32 step, int vel, int blocks, int off, int* out) {
    Voice v; std::memset(&v, 0, sizeof v);
    for (int b = 0; b < blocks; ++b)
        render(&v, step, vel << 24, b == 0, b == off, out + b * ROD_FRAMES);
}
void note_ex(u32 step, int vel, int blocks, int off, int breed, int fuzz, int bell, int wag, int bark, int human, int* outL, int* outR) {
    Voice v; std::memset(&v, 0, sizeof v);
    WagLfo lfo = { 0u, 32767, 32767 };
    Params p = { fuzz, bell, wag, bark, breed, human };
    for (int b = 0; b < blocks; ++b) {
        if (wag > 0) step_wag(&lfo, wag, breed);
        render(&v, step, vel << 24, b == 0, b == off, p, wag > 0 ? &lfo : 0, outL + b * ROD_FRAMES, outR ? outR + b * ROD_FRAMES : 0);
    }
}
// Render a sequence of re-strikes on a single persistent Voice (tests in-place tine re-strike + damper release!)
void restrike_seq(u32 step, int vel, int n_strikes, int period_blocks, int hold_blocks, int breed, int fuzz, int bell, int bark, int human, int* outL) {
    Voice v; std::memset(&v, 0, sizeof v);
    Params p = { fuzz, bell, 0, bark, breed, human };
    int total = n_strikes * period_blocks + hold_blocks + 300;
    for (int b = 0; b < total; ++b) {
        bool beg = (b < n_strikes * period_blocks) && ((b % period_blocks) == 0);
        bool end = (hold_blocks < period_blocks) && (b < n_strikes * period_blocks) && ((b % period_blocks) == hold_blocks);
        if (b == n_strikes * period_blocks + hold_blocks) end = true;
        render(&v, step, vel << 24, beg, end, p, 0, outL + b * ROD_FRAMES, 0);
    }
}
int voice_bytes() { return (int)sizeof(Voice); }
}
