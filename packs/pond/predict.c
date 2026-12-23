/* 8-bit signed 4-tap LPC encoder with perceptual noise shaping for pond PND6.
 * Outputs 8-bit signed residuals (-128..127), 4 Q12 weights + power-of-two shift per block. */
#include <math.h>
#include <string.h>

#define TAPS 4
#define LONGEST 480

static int clipped(long v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : (int)v; }

void predict8(const int* pcm, int blocks, int block, double fine, double shape, const int* before, short* heads, short* pasts, signed char* out_codes) {
    int past[TAPS], all = blocks * block;
    double wrong[TAPS] = {0};
    memcpy(past, before, sizeof past);
    for (int b = 0; b < blocks; ++b) {
        int from = b * block - block / 2, to = (b + 1) * block + block / 2;
        if (from < 0) from = 0;
        if (to > all) to = all;
        int size = to - from;
        double x[2 * LONGEST], r[TAPS + 1] = {0}, a[TAPS + 1], left;
        for (int i = 0; i < size; ++i) x[i] = pcm[from + i] * (0.5 - 0.5 * cos(2 * M_PI * (i + 0.5) / size));
        for (int k = 0; k <= TAPS; ++k) for (int i = k; i < size; ++i) r[k] += x[i] * x[i - k];
        double plain = r[0], step = 1;
        for (int go = 0; go < 2; ++go) {
            memset(a, 0, sizeof a);
            left = r[0] = plain * (1 + 1e-7) + size * (go ? step * step / 32 : 30.0);
            for (int i = 1; i <= TAPS; ++i) {
                double g = r[i], old[TAPS + 1];
                for (int k = 1; k < i; ++k) g -= a[k] * r[i - k];
                g /= left;
                memcpy(old, a, sizeof a);
                a[i] = g;
                for (int k = 1; k < i; ++k) a[k] = old[k] - g * old[i - k];
                left *= 1 - g * g;
            }
            if (go == 0) step = fmax(1, exp2(floor(log2(sqrt(left / size * 8 / 3) / fine + 1e-9))));
        }
        int weights[TAPS];
        double shaped[TAPS], part = 1;
        for (int k = 0; k < TAPS; ++k) {
            weights[k] = clipped(lrint(a[k + 1] * 4096));
            shaped[k] = a[k + 1] * (part *= shape);
            heads[b * (TAPS + 1) + k] = (short)weights[k];
            pasts[b * TAPS + k] = (short)past[k];
        }
        for (int shift = (int)lrint(log2(step));; ++shift) {
            int p[TAPS], good = 1;
            double e[TAPS];
            signed char* out = out_codes + b * block;
            memcpy(p, past, sizeof p);
            memcpy(e, wrong, sizeof e);
            for (int i = 0; i < block && good; ++i) {
                int guess = 0, wave = pcm[b * block + i];
                double want = wave;
                for (int k = 0; k < TAPS; ++k) { guess += weights[k] * p[k]; want += shaped[k] * e[k]; }
                guess >>= 12;
                int code = (int)floor((want - guess) / (1 << shift) + 0.5);
                if (code > 127 || code < -128) { good = 0; break; }
                int y = clipped(guess + code * (1 << shift));
                for (int k = TAPS - 1; k > 0; --k) { p[k] = p[k - 1]; e[k] = e[k - 1]; }
                p[0] = y;
                e[0] = y - wave;
                out[i] = (signed char)code;
            }
            if (good) { memcpy(past, p, sizeof p); memcpy(wrong, e, sizeof e); heads[b * (TAPS + 1) + TAPS] = (short)shift; break; }
        }
    }
}
