// Where the popup's tile and text stand, measured in a copy of the popup as the unit just drew it: SEEN_W by SEEN_H pixels from
// (SEEN_X, SEEN_Y). Light is the frame, the piano's keys and the letters; the tile and the field are darker.
#pragma once

enum { SEEN_X = 160, SEEN_Y = 80, SEEN_W = 160, SEEN_H = 64, CORNER = 11 };        // CORNER: rows in which the field's round corners lie

static inline int green(unsigned short p) { return p >> 5 & 63; }                  // six bits, the finest of the three

static int light(const unsigned short* p, int step) {       // how many pixels from here on are light
    int n = 0;
    while (n < 24 && green(*p) >= 38) { p += step; ++n; }
    return n;
}

// Twice the middle of the tile, across and down, from the copy's corner: its edges, looked for from the frame around it.
static inline void tile_middle(const unsigned short* seen, int* across, int* down) {
    const unsigned short* middle = seen + SEEN_H / 2 * SEEN_W;
    *across = light(middle, 1) + 65 - light(middle + 64, -1);
    *down = light(seen + 10, SEEN_W) + SEEN_H - light(seen + (SEEN_H - 1) * SEEN_W + 10, -SEEN_W);      // left of the piano
}

// How far the letters are to be moved to stand in the middle of the field: aside, and down.
static inline void off_middle(const unsigned short* seen, int* aside, int* down) {
    const unsigned short* middle = seen + SEEN_H / 2 * SEEN_W;
    const int a = 64 + light(middle + 64, 1), b = SEEN_W - 1 - light(middle + SEEN_W - 1, -1);      // the field's edges
    const int c = light(seen + a + 10, SEEN_W), d = SEEN_H - 1 - light(seen + (SEEN_H - 1) * SEEN_W + a + 10, -SEEN_W);
    int left = 999, right = 0, top = 0, foot = 0;
    for (int y = c + CORNER; y <= d - CORNER; ++y) for (int x = a + 2; x <= b - 2; ++x) if (green(seen[y * SEEN_W + x]) >= 38) {
        if (x < left) left = x;
        if (x > right) right = x;
        if (!top) top = y;
        foot = y;
    }
    *aside = *down = 0;
    if (!top) return;
    *aside = (a + b - left - right) >> 1;
    *down = (c + d - top - foot) >> 1;
}
