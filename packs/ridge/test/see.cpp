// Draws ridge's picture on this computer, as the unit's screen shows it.
//   see <script.txt> <out folder>
// script.txt, one a line, times in ms: "at ms strike key strength" (0 to 23, 0 to 100), "at ms knob n value", "at ms shift 0 or 1",
// "shot ms name". Writes name.ppm for each shot; with "film ms" also film_N.ppm, twenty a second, up to then.
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../ridge_scene.h"

struct Event { int ms, kind, a, b; char name[40]; };

static void write(const ridge::Scene* s, const char* folder, const char* name) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s.ppm", folder, name);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 480 224 255\n");
    for (int i = 0; i < 480 * 224; ++i) {
        unsigned c = ridge::shown(&s->canvas)[i];
        unsigned char rgb[3] = {(unsigned char)((c >> 11) * 255 / 31), (unsigned char)((c >> 5 & 63) * 255 / 63), (unsigned char)((c & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    FILE* f = fopen(argv[1], "r");
    if (!f) return 1;
    int values[ridge::VALUES], last = 0, film = 0, shift = 0;
    for (int i = 0; i < ridge::VALUES; ++i) values[i] = ridge::START[i];
    std::vector<Event> events;
    char row[200];
    while (fgets(row, sizeof row, f)) {
        Event e = {};
        if (sscanf(row, "film %d", &film) == 1) continue;
        if (sscanf(row, "at %d strike %d %d", &e.ms, &e.a, &e.b) == 3) e.kind = 0;
        else if (sscanf(row, "at %d knob %d %d", &e.ms, &e.a, &e.b) == 3) e.kind = 1;
        else if (sscanf(row, "at %d shift %d", &e.ms, &e.a) == 2) e.kind = 3;
        else if (sscanf(row, "shot %d %39s", &e.ms, e.name) == 2) e.kind = 2;
        else continue;
        events.push_back(e);
        if (e.ms > last) last = e.ms;
    }
    fclose(f);
    if (film > last) last = film;
    ridge::Scene* s = (ridge::Scene*)calloc(1, sizeof(ridge::Scene));
    ridge::start_scene(s);
    for (int ms = 0, frame = 0; ms <= last; ms += 10) {
        for (Event& e : events) if (e.kind != 2 && e.ms >= 0 && e.ms <= ms) {
            if (e.kind == 0) ridge::strike(s, e.a, e.b * 4096 / 100); else if (e.kind == 1) values[e.a] = e.b; else shift = e.a;
            e.ms = -1;
        }
        ridge::move_scene(s, values, ms ? 10 : 0);
        bool drawn = false;
        for (Event& e : events) if (e.kind == 2 && e.ms >= 0 && e.ms <= ms) {
            if (!drawn) ridge::draw_scene(s, shift != 0);
            drawn = true;
            write(s, argv[2], e.name);
            e.ms = -1;
        }
        if (ms < film && ms % 50 == 0) { ridge::draw_scene(s, shift != 0); char name[40]; snprintf(name, sizeof name, "film_%03d", frame++); write(s, argv[2], name); }
    }
    printf("scene %zu bytes\n", sizeof(ridge::Scene));
}
