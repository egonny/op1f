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
    WagLfo lfo = { 0u, 32767, 32767, 32767, 32767 };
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
// Render a polyphonic MIDI event list through a 6-voice engine (exact block-accurate note-on, note-off & in-place re-strike).
// ev_blk[i]: start block (44.1kHz / 64), ev_off[i]: release block, ev_step[i]: phase step, ev_vel[i]: MIDI vel 1..127.
void render_poly(int n_ev, const int* ev_blk, const int* ev_off, const u32* ev_step, const int* ev_vel,
                 int total_blocks, int breed, int fuzz, int bell, int wag, int bark, int human,
                 int* outL, int* outR) {
    enum { NV = 6 };
    Voice v[NV];
    int v_key[NV];
    int v_off[NV];
    int v_age[NV];
    u32 v_step[NV];
    int v_vel[NV];
    bool v_beg[NV], v_end[NV];
    std::memset(v, 0, sizeof v);
    for (int i = 0; i < NV; ++i) { v_key[i] = -1; v_off[i] = -1; v_age[i] = 0; v_step[i] = 0; v_vel[i] = 0; v_beg[i] = v_end[i] = false; }
    WagLfo lfo = { 0u, 32767, 32767, 32767, 32767 };
    Params p = { fuzz, bell, wag, bark, breed, human };
    int tmpL[ROD_FRAMES], tmpR[ROD_FRAMES];
    std::memset(outL, 0, (size_t)total_blocks * ROD_FRAMES * sizeof(int));
    if (outR) std::memset(outR, 0, (size_t)total_blocks * ROD_FRAMES * sizeof(int));

    for (int b = 0; b < total_blocks; ++b) {
        if (wag > 0) step_wag(&lfo, wag, breed);
        for (int i = 0; i < NV; ++i) {
            v_beg[i] = false;
            v_end[i] = (v_off[i] == b);
            if (v_end[i]) v_off[i] = -1;
        }
        // Trigger all events starting on block `b`
        for (int e = 0; e < n_ev; ++e) {
            if (ev_blk[e] != b) continue;
            // Prefer same-pitch voice (true in-place re-strike!), else free voice, else oldest released, else oldest active
            int pick = -1;
            for (int i = 0; i < NV; ++i) if ((v[i].sounding || v_beg[i]) && v_step[i] == ev_step[e]) { pick = i; break; }
            if (pick < 0) for (int i = 0; i < NV; ++i) if (!v[i].sounding && !v_beg[i]) { pick = i; break; }
            if (pick < 0) {
                int best_age = -1;
                for (int i = 0; i < NV; ++i) {
                    if (v_beg[i]) continue;  // never steal a voice just triggered on this exact block
                    int score = (v[i].let ? 1000000 : 0) + (b - v_age[i]);
                    if (score > best_age) { best_age = score; pick = i; }
                }
                if (pick < 0) pick = 0;
            }
            v_step[pick] = ev_step[e];
            v_vel[pick] = ev_vel[e];
            v_off[pick] = ev_off[e];
            v_age[pick] = b;
            v_beg[pick] = true;
            v_end[pick] = false;
        }
        int* dstL = outL + b * ROD_FRAMES;
        int* dstR = outR ? outR + b * ROD_FRAMES : 0;
        for (int i = 0; i < NV; ++i) {
            if (!v[i].sounding && !v_beg[i]) continue;
            render(&v[i], v_step[i], v_vel[i] << 24, v_beg[i], v_end[i], p, wag > 0 ? &lfo : 0, tmpL, dstR ? tmpR : 0);
            // Apply OP-1 Field host voice velocity gain VG(v) = 0.15 + 0.85 * (vel / 127) (matched by bake.py's / VG(v))
            long long vg_q15 = 4915LL + ((long long)v_vel[i] * 27853LL) / 127LL;
            for (int s = 0; s < ROD_FRAMES; ++s) {
                long long sL = ((long long)tmpL[s] * vg_q15) >> 15;
                long long sumL = (long long)dstL[s] + sL;
                dstL[s] = sumL > 2147483520LL ? 2147483520 : sumL < -2147483520LL ? -2147483520 : (int)sumL;
                if (dstR) {
                    long long sR = ((long long)tmpR[s] * vg_q15) >> 15;
                    long long sumR = (long long)dstR[s] + sR;
                    dstR[s] = sumR > 2147483520LL ? 2147483520 : sumR < -2147483520LL ? -2147483520 : (int)sumR;
                }
            }
        }
    }
}
int voice_bytes() { return (int)sizeof(Voice); }
#ifdef RIDGE_MUTABLE
void set_breed_runtime(int bi, const short* spec, const int* eq16) {
    if (bi < 0 || bi >= BREED_COUNT) return;
    std::memcpy(&BREED_SPEC[bi], spec, sizeof(BreedSpec));
    std::memcpy(&EQ[bi][0][0], eq16, sizeof(EQ[bi]));
}
void set_rod_runtime(int bi, int zi, const Rod* rod) {
    if (bi < 0 || bi >= BREED_COUNT || zi < 0 || zi >= RODS) return;
    std::memcpy(&ROD[bi][zi], rod, sizeof(Rod));
}
#endif
}
