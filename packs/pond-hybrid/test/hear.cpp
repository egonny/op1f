// Plays pond's engine on this computer, with the unit's part (six voices, envelope, velocity) stood in for.
//   hear <pond.bin> <notes.txt> <out.wav>
// notes.txt: "knobs body tail drift felt" and "note start length key velocity" (seconds, MIDI), one a line, in order.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../pond_sound.h"

struct Note { double on, off; int key, velocity, values[4]; };

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 1;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz <= 0 || (fsz & 3)) { fclose(f); return 1; }
    std::vector<unsigned> bank((size_t)fsz / 4);
    size_t bytes = fread(bank.data(), 1, (size_t)fsz, f);
    fclose(f);
    if (!pond::bank_good(bank.data(), (unsigned)bytes)) { fprintf(stderr, "not a bank\n"); return 1; }
    const pond::Bank held = {bank.data()};
    std::vector<Note> notes;
    int values[4] = {40, 70, 20, 55};
    double end = 0;
    char line[200];
    f = fopen(argv[2], "r");
    while (fgets(line, sizeof line, f)) {
        Note n;
        double length;
        if (sscanf(line, "knobs %d %d %d %d", values, values + 1, values + 2, values + 3) == 4) continue;
        if (sscanf(line, "note %lf %lf %d %d", &n.on, &length, &n.key, &n.velocity) != 4) continue;
        n.off = n.on + length;
        memcpy(n.values, values, sizeof values);
        notes.push_back(n);
        if (n.off > end) end = n.off;
    }
    fclose(f);
    static pond::Voice voices[6];
    struct Play { int note; double level; bool let; } plays[6];
    for (int i = 0; i < 6; ++i) { memset(&voices[i], 0, sizeof voices[i]); voices[i].mark = i; plays[i] = {-1, 0, false}; }
    std::vector<short> wav;
    size_t next = 0;
    int turn = 0, peak = 0;
    for (int b = 0; b * 128 < (end + 2.5) * 88200; ++b) {
        double now = b * 128 / 88200.0;
        bool begins[6] = {};
        while (next < notes.size() && notes[next].on <= now) {
            int v = -1;
            for (int i = 0; i < 6 && v < 0; ++i) if (plays[(turn + i) % 6].note < 0) v = (turn + i) % 6;
            if (v < 0) { v = 0; for (int i = 1; i < 6; ++i) if (plays[i].note < plays[v].note) v = i; }
            plays[v] = {(int)next++, 1.0, false};
            begins[v] = true;
            turn = v + 1;
        }
        double sum[256] = {};
        for (int i = 0; i < 6; ++i) {
            if (plays[i].note < 0) continue;
            const Note& n = notes[plays[i].note];
            int out[256];
            unsigned step = (unsigned)(440.0 * pow(2, (n.key - 69) / 12.0) * 4294967296.0 / 88200);
            pond::render(&voices[i], held, n.values, step, n.velocity << 24, begins[i], now > n.off && !plays[i].let, out);
            if (now > n.off) plays[i].let = true;
            for (int k = 0; k < 256; ++k) {
                if (now > n.off) plays[i].level *= 0.99995;
                int a = out[k] < 0 ? -(out[k] >> 16) : out[k] >> 16;
                if (a > peak) peak = a;
                sum[k] += out[k] / 2147483648.0 * plays[i].level * (0.15 + 0.85 * n.velocity / 127.0) * 0.8;
            }
            if (plays[i].level < 0.0005) plays[i].note = -1;
        }
        for (int k = 0; k < 256; k += 4) for (int e = 0; e < 2; ++e) {
            double v = (sum[k + e] + sum[k + 2 + e]) * 0.36;
            if (v > 0.999) v = 0.999; else if (v < -0.999) v = -0.999;
            wav.push_back((short)(32767.0 * v));
        }
    }
    unsigned data = (unsigned)wav.size() * 2, head[11] = {0x46464952, data + 36, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, data};
    f = fopen(argv[3], "wb");
    fwrite(head, 4, 11, f);
    fwrite(wav.data(), 2, wav.size(), f);
    fclose(f);
    printf("%s: %.1f s, a voice peaks at %.1f dB\n", argv[3], wav.size() / 88200.0, 20 * log10((peak + 1) / 32768.0));
}
