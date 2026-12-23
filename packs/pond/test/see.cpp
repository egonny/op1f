// Draws pond's picture on this computer, as the unit's screen shows it.
//   see <script.txt> <out folder>
// script.txt, one a line, times in ms: "set body tail drift felt", "at ms strike string strength", "at ms knob n value",
// "shot ms name". Writes name.ppm for each shot; with "film ms" also film_N.ppm, thirty a second, up to then.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../pond_scene.h"

struct Event { int ms, kind, a, b; char name[40]; };

static void write(const pond::Scene* s, const char* folder, const char* name) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s.ppm", folder, name);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 480 224 255\n");
    for (int i = 0; i < 480 * 224; ++i) {
        unsigned c = s->picture[i];
        unsigned char rgb[3] = {(unsigned char)((c >> 11) * 255 / 31), (unsigned char)((c >> 5 & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    FILE* f = fopen(argv[1], "r");
    if (!f) return 1;
    int values[4] = {40, 70, 20, 55}, last = 0, film = 0;
    std::vector<Event> events;
    char line[200];
    while (fgets(line, sizeof line, f)) {
        Event e = {};
        if (sscanf(line, "set %d %d %d %d", values, values + 1, values + 2, values + 3) == 4 || sscanf(line, "film %d", &film) == 1) continue;
        if (sscanf(line, "at %d strike %d %d", &e.ms, &e.a, &e.b) == 3) e.kind = 0;
        else if (sscanf(line, "at %d knob %d %d", &e.ms, &e.a, &e.b) == 3) e.kind = 1;
        else if (sscanf(line, "shot %d %39s", &e.ms, e.name) == 2) e.kind = 2;
        else continue;
        events.push_back(e);
        if (e.ms > last) last = e.ms;
    }
    fclose(f);
    if (film > last) last = film;
    pond::Scene* s = (pond::Scene*)calloc(1, sizeof(pond::Scene));
    pond::start_scene(s);
    for (int ms = 0, n = 0, frame = 0; ms <= last; ms += n++ % 3 ? 17 : 16) {
        for (Event& e : events) if (e.kind < 2 && e.ms >= 0 && e.ms <= ms) {
            if (e.kind == 0) pond::strike(s, e.a, e.b); else values[e.a] = e.b;
            e.ms = -1;
        }
        pond::move_scene(s, values, values, n ? 17 : 0, 16384);
        pond::draw_scene(s, 17);
        for (Event& e : events) if (e.kind == 2 && e.ms >= 0 && e.ms <= ms) { write(s, argv[2], e.name); e.ms = -1; }
        if (ms < film && n % 2 == 0) { char name[40]; snprintf(name, sizeof name, "film_%03d", frame++); write(s, argv[2], name); }
    }
    printf("scene %zu bytes\n", sizeof(pond::Scene));
}
