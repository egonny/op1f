// The notice's metronome, drawn from its outline into covers (0 to 255 a pixel) for op1f_paint_mask: drawn once, it takes
// a fifth of the room its pixels would. The shape is the one printed on the unit's metronome key, as the OP-1 Field guide
// draws it (page "tempo"): a tapered case, and a stick with a ball at its end that swings out of it.
#pragma once

enum { COVER_W = 46, COVER_H = 37 };                        // what it is painted over: the popup's piano and a little more

// Lengths in eighths of a pixel. (x, y) goes from the stick's foot; `more` is the gap around the stick and the ball.
static inline bool in_pendulum(int x, int y, int more) {
    enum { DX = 116, DY = -168, LONG = 204 };               // from the foot to the ball's middle
    const int along = x * DX + y * DY, off = x * DY - y * DX, r = 10 + more, ball = 29 + more;
    if (along < 0) return x * x + y * y <= r * r;
    return (along <= LONG * LONG && off <= r * LONG && off >= -r * LONG) || (x - DX) * (x - DX) + (y - DY) * (y - DY) <= ball * ball;
}

// Three covers, one behind the other: all of it, for the tile's brown; the case less the gap, white; the pendulum, black.
// `left` and `top`: where the case's middle comes, in the cover. The ball swings out to the right of it, and isn't counted.
static void make_icon(unsigned char* to, int left, int top) {
    enum { ALL = COVER_W * COVER_H };
    top = (top - 136 + 4) & ~7;                             // the case's head, on a whole pixel
    for (int py = 0; py < COVER_H * 8; py += 8) for (int px = 0; px < COVER_W * 8; px += 8, ++to) {
        int white = 0, black = 0;
        for (int k = 0; k < 64; k += 4) {                   // sixteen samples a pixel
            const int x = px + (k >> 3 & 6) + 1 - left, y = py + (k >> 1 & 6) + 1 - top;
            int half = 27 + (y * 89 >> 8);
            if (half > 110) half = 110;
            if (in_pendulum(x, y - 220, 0)) black += 16;
            else if (y >= 0 && y < 272 && x <= half && x >= -half && !in_pendulum(x, y - 220, 7)) white += 16;
        }
        to[0] = 255;
        to[ALL] = (unsigned char)(white - (white >> 8));
        to[2 * ALL] = (unsigned char)(black - (black >> 8));
    }
}
