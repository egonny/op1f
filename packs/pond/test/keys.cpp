// Every key sounds at its own pitch, also when the pitch comes later than the note or glides to it from another key.
//   keys <pond.bin>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../pond_sound.h"

static unsigned step_of(double key) { return (unsigned)(440 * pow(2, (key - 69) / 12) * 4294967296.0 / 88200); }

int main(int, char** argv) {
    std::vector<unsigned> bank(2 << 20);
    FILE* f = fopen(argv[1], "rb");
    if (!f || !fread(bank.data(), 1, bank.size() * 4, f)) return 1;
    const pond::Bank held = {bank.data()};
    fclose(f);
    static pond::Voice v;
    const int values[4] = {40, 70, 0, 0};
    int wrong = 0, tried = 0;
    double worst = 0;
    static const int LATE[] = {0, 1, 2, 5, 30, 120};
    for (int from = 21; from <= 124; from += 7) for (int key = 21; key <= 124; ++key) for (int late : LATE) {
        if (late == 0 && from != 21) continue;
        pond::forget(&v);
        std::vector<double> x;
        int out[256];
        for (int b = 0; b < late + 260; ++b) {
            double now = b >= late ? key : late == 120 ? from + (key - from) * b / 120.0 : from;
            pond::render(&v, held, values, step_of(now), 100 << 24, b == 0, false, out);
            if (b >= late + 60) for (int k = 0; k < 256; k += 2) x.push_back(out[k] / 2147483648.0);
        }
        double want = 440 * pow(2, (key - 69) / 12.0);
        auto power = [&](double hz) {
            double best = 0;
            for (double c = -30; c <= 30; c += 10) {
                double w = 2 * M_PI * hz * pow(2, c / 1200) / 88200, re = 0, im = 0;
                for (size_t i = 0; i < x.size(); i += 4) { double h = 1 - cos(2 * M_PI * i / x.size()); re += x[i] * h * cos(w * i); im += x[i] * h * sin(w * i); }
                best = fmax(best, re * re + im * im);
            }
            return best;
        };
        double own = power(want) + power(2 * want) + 1e-12, under = (key >= 48 ? power(want / 2) + power(want * 1.5) : 0);
        double ratio = 10 * log10(under / own + 1e-12);
        ++tried;
        if (ratio > worst || worst == 0) worst = ratio;
        if (ratio > (key > 110 ? 10 : key > 104 ? 0 : -10) || own < 1e-3) { ++wrong; if (wrong < 12) printf("key %d from %d, %d late: %.1f dB under, own %.4f\n", key, from, late, ratio, own); }
    }
    printf("%d plays, %d at a wrong pitch, the worst has %.1f dB between its partials\n", tried, wrong, worst);
    return wrong != 0;
}
