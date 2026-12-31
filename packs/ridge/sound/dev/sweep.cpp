#include "ridge_sound.h"
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace ridge;
int main() {
    Voice v; int outL[128], outR[128];
    const char* bnames[4] = { "'65 Sparkletop", "'73 Mark I    ", "'79 Mark II   ", "'84 Mark V    " };
    int total_hit = 0;
    for (int br = 0; br < 4; ++br) {
        double top = 0; int hit = 0, worst_k = 0, worst_v = 0;
        Params p = default_params(br, 1);
        for (int k = 12; k <= 120; ++k) {
            u32 step = (u32)(440 * pow(2, (k - 69) / 12.0) * 4294967296.0 / 88200);
            for (int vel = 1; vel <= 127; vel = vel == 1 ? 30 : vel + 32) {
                std::memset(&v, 0, sizeof v);
                for (int b = 0; b < 90; ++b) {
                    render(&v, step, vel << 24, b == 0, b == 65, p, 0, outL, 0);
                    for (int i = 0; i < 128; ++i) {
                        double a = fabs(outL[i] / 2147483648.0);
                        if (a > top) { top = a; worst_k = k; worst_v = vel; }
                        if (outL[i] >= 2147000000 || outL[i] <= -2147000000) ++hit;
                    }
                }
            }
        }
        printf("breed %d (%s): loudest %.2f (k=%d v=%d) clipped %d\n", br, bnames[br], top, worst_k, worst_v, hit);
        total_hit += hit;
    }
    // Extreme knobs + stereo wag + rapid re-strike stress test across all 4 breeds
    double xtop = 0; int xhit = 0;
    WagLfo lfo = { 0u, 32767, 32767, 32767, 32767 };
    for (int br = 0; br < 4; ++br) {
        Params xp = { 100, 100, 100, 100, br, 1 };
        for (int k = 28; k <= 96; k += 8) {
            u32 step = (u32)(440 * pow(2, (k - 69) / 12.0) * 4294967296.0 / 88200);
            std::memset(&v, 0, sizeof v);
            for (int b = 0; b < 120; ++b) {
                step_wag(&lfo, 100, br);
                bool beg = (b == 0 || b == 25 || b == 50); // rapid in-place re-strike test!
                render(&v, step, 127 << 24, beg, b == 85, xp, &lfo, outL, outR);
                for (int i = 0; i < 128; ++i) {
                    double aL = fabs(outL[i] / 2147483648.0), aR = fabs(outR[i] / 2147483648.0);
                    if (aL > xtop) xtop = aL;
                    if (aR > xtop) xtop = aR;
                    if (outL[i] >= 2147000000 || outL[i] <= -2147000000 || outR[i] >= 2147000000 || outR[i] <= -2147000000) ++xhit;
                }
            }
        }
    }
    printf("extreme knobs + rapid re-strike (100/100/100/100): loudest %.2f clipped %d | voice_bytes %zu\n", xtop, xhit, sizeof v);
    return (total_hit + xhit) > 0 ? 1 : 0;
}
