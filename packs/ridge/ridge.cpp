// ridgeback: a physical-model Rhodes for the OP-1 Field, drawn as a dog that barks. An engine of open-field's levels 9 and 10.
//
// This file stands between the unit and the two halves: sound/dev/ridge_sound.h (the 4-era fixed-point Rhodes DSP) and
// ridge_scene.h (the picture). Five values are saved with the sound: fuzz (preamp warmth/crunch), bell (dual-decay metallic
// ping), wag (optical tremolo with gentle cabinet breadth), bark (dipole pickup proximity & alignment), and with shift+blue,
// breed ('65 Sparkletop, '73 Mark I, '79 Mark II, '84 Mark V).

#include "build_r6e_card.h"
#include "ridge_scene.h"
#include "sound/dev/ridge_sound.h"

using ridge::u32;

extern "C" const Op1fCard op1f_card_ridge OP1F_NAMED("op1f_card_ridge");

enum { ENGINE_ASK = 0, VOICE_BYTES = 1600, VOICES = 6, SLOTS = 8, FRAMES = 128, FRAME_LEVEL_4 = 40, BLOCK_LEVEL_9 = 52 };
enum { AGAIN_MS = 3000 };
static const char LOG_FILE[] = "../src/main/ridge.cpp";

static_assert(sizeof(ridge::Voice) <= (unsigned)VOICE_BYTES, "a voice fits the memory the card asks");

// ---------------------------------------------------------------- the sound

static struct { volatile u32 count, slot, step, velocity; } struck[VOICES];   // the last note of each voice, for the picture
static u32 settling[VOICES];                               // blocks until a new note's pitch is taken as its key's
static ridge::WagLfo wag_lfo[SLOTS];                       // shared per-slot optical tremolo LFO
static u32 wag_seen[SLOTS];                                // bitmask of voices rendered in the current block

static void zero_voice(void* state) {
    u32* words = (u32*)state;
    if (words) for (u32 i = 0; i < (u32)sizeof(ridge::Voice) / 4u; ++i) words[i] = 0;
}

extern "C" void ridge_reset(unsigned slot, unsigned voice, void* state) OP1F_NAMED("ridge_reset");
extern "C" void ridge_reset(unsigned slot, unsigned, void* state) {
    zero_voice(state);
    u32 s = slot & (u32)(SLOTS - 1);
    if (wag_lfo[s].gL == 0 && wag_lfo[s].gR == 0) { wag_lfo[s].gL = wag_lfo[s].gR = 32767; }
    wag_seen[s] = 0u;
}

static inline int clamp_val(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }

extern "C" void ridge_render(const Op1fVoiceBlock* now) OP1F_NAMED("ridge_render");
extern "C" void ridge_render(const Op1fVoiceBlock* now) {
    bool begins = (now->events & (u32)OP1F_VOICE_BEGINS) != 0;
    bool ends   = (now->events & (u32)OP1F_VOICE_ENDS) != 0;
    if (now->voice < (u32)VOICES) {
        u32* wait = &settling[now->voice];
        if (begins) *wait = 4u;
        if (*wait && (--*wait == 0 || ends)) {
            *wait = 0;
            struck[now->voice].slot = now->slot;
            struck[now->voice].step = now->step;
            struck[now->voice].velocity = (u32)now->velocity >> 19;                      // 0 to 4095
            struck[now->voice].count = struck[now->voice].count + 1u;
        }
    }
    if (now->bytes < (u32)BLOCK_LEVEL_9 || !now->state || now->voice >= (u32)VOICES) {
        for (u32 k = 0; k < (u32)(FRAMES * 2); ++k) now->out[k] = 0;
        return;
    }
    ridge::Voice* v = (ridge::Voice*)now->state;
    if (now->events & (u32)OP1F_VOICE_FRESH) zero_voice(v);

    ridge::Params par;
    if (now->values) {
        par.fuzz  = clamp_val(now->values[ridge::FUZZ],  0, 100);
        par.bell  = clamp_val(now->values[ridge::BELL],  0, 100);
        par.wag   = clamp_val(now->values[ridge::WAG],   0, 100);
        par.bark  = clamp_val(now->values[ridge::BARK],  0, 100);
        par.breed = clamp_val(now->values[ridge::BREED], 0, ridge::BREEDS - 1);
        par.human = 1;
    } else {
        par = ridge::default_params(1, 1);
    }

    // Advance the slot's shared optical tremolo LFO once per audio block across all active voices.
    u32 s = now->slot & (u32)(SLOTS - 1);
    u32 vbit = 1u << now->voice;
    if (wag_lfo[s].gL == 0 && wag_lfo[s].gR == 0) { wag_lfo[s].gL = wag_lfo[s].gR = 32767; }
    if (wag_seen[s] == 0u || (wag_seen[s] & vbit) != 0u) {
        ridge::step_wag(&wag_lfo[s], par.wag, par.breed);
        wag_seen[s] = 0u;
    }
    wag_seen[s] |= vbit;

    ridge::render_interleaved(v, now->step, now->velocity, begins, ends, par, &wag_lfo[s], now->out);
}

static int note_of(u32 step) {
    if (step == 0) return 0;
    int octave = 0, n = 0;
    while (step >= NOTE_ABOVE[11] && octave < 10) { step >>= 1; ++octave; }
    while (n < 11 && step >= NOTE_ABOVE[n]) ++n;
    return octave * 12 + n;
}

static int key_of(u32 step, int octave) {                  // the key that plays it, 0 to 23 from the left
    int key = note_of(step) - 53 - 12 * octave;
    while (key < 0) key += 12;                             // not one of the keys (MIDI, a sequence): the same note of theirs
    while (key > 23) key -= 12;
    return key;
}

// ---------------------------------------------------------------- shift and blue: the breed, so many steps of the knob from where it was

enum { INPUT_LEVEL_2 = 36, A_STEP = 1024, STEPS_A_BREED = 9 };
static volatile int turned;                                // all it was turned with shift, ever; only the key thread writes it

extern "C" int ridge_input(const Op1fInput* now) OP1F_NAMED("ridge_input");
extern "C" int ridge_input(const Op1fInput* now) {
    if (now->bytes < (u32)INPUT_LEVEL_2 || now->what != (u32)OP1F_TURN || now->key != 0 || !now->shift || !now->mine) return 0;
    turned = turned + now->turn;
    return 1;                                              // the unit would turn it slowly through its whole range
}

static int breed_from;                                     // what `turned` was when shift went down, or the breed last changed

static void turn_breed(u32 where, bool shift) {
    int all = turned, by_ = (int)((u32)all - (u32)breed_from), breed;
    if (!shift) { breed_from = all; return; }
    int way = by_ >= STEPS_A_BREED * A_STEP ? 1 : by_ <= -STEPS_A_BREED * A_STEP ? -1 : 0;
    if (!way || op1f_param_get(&op1f_card_ridge, ENGINE_ASK, where, ridge::BREED, &breed) != 0) return;
    breed_from = all;
    if (breed + way >= 0 && breed + way < ridge::BREEDS) op1f_param_set(&op1f_card_ridge, ENGINE_ASK, where, ridge::BREED, breed + way);
}

// ---------------------------------------------------------------- the page

static volatile u32 shown_where, shown_how;
static struct {
    ridge::Scene* scene;
    int ticket;
    u32 tried_ms, stood, said, seen_ms, drawn_ms, slot, up, was_off, counts[VOICES];
} page;

#define OCTAVES ((const volatile int*)0x0802be08u)         // the keyboard's octave for each synth sound (OS 1.7.3)

extern "C" void ridge_shown(unsigned where, unsigned how) OP1F_NAMED("ridge_shown");
extern "C" void ridge_shown(unsigned where, unsigned how) { shown_where = where; shown_how = how; }

static void keep_scene(u32 ms) {
    if (!op1f_riding(&op1f_card_ridge, ENGINE_ASK)) {
        page.scene = 0;
        if (page.ticket > 0) op1f_memory_release(&op1f_card_ridge, page.ticket);
        page.ticket = 0;
        return;
    }
    if (page.scene) return;
    if (page.ticket == 0 || (page.ticket < 0 && ms - page.tried_ms > (u32)AGAIN_MS)) {
        page.tried_ms = ms;
        page.ticket = op1f_memory_request(&op1f_card_ridge, sizeof(ridge::Scene), 32);
        if (page.ticket <= 0) { page.ticket = -1; op1f_log(2, LOG_FILE, 1, "ridge: no room for its picture"); }
    }
    if (page.ticket > 0 && (page.scene = (ridge::Scene*)op1f_memory_ready(&op1f_card_ridge, page.ticket)) != 0) ridge::start_scene(page.scene);
}

static void say(void* canvas, int y, const char* words) {
    int n = 0;
    while (words[n]) ++n;
    op1f_paint_text(canvas, 240 - n * 3, y, words, OP1F_COLOUR(0xa2, 0xa4, 0xa6), 1);
}

static void paint(const Op1fFrame* now, u32 where, u32 how) {
    ridge::Scene* s = page.scene;
    if (!s) { if (page.ticket < 0) say(now->canvas, 96, "no room for the dog"); return; }
    u32 ms = now->ms;
    bool back = !page.up || ms - page.seen_ms > 400u || page.slot != where;               // the page has just come up
    page.up = 1;
    page.seen_ms = ms;
    page.slot = where;
    int octave = OCTAVES[where & 7u];
    if (octave < -4 || octave > 4) octave = 0;
    if (back) s->ready = false;                            // the knobs are taken as they are, not glided to
    for (u32 v = 0; v < (u32)VOICES; ++v) {
        u32 count = struck[v].count;
        if (count == page.counts[v]) continue;
        page.counts[v] = count;
        if (!back && struck[v].slot == where) ridge::strike(s, key_of(struck[v].step, octave), 1200 + (int)((struck[v].velocity * 11u) >> 4));
    }
    u32 since = ms - page.drawn_ms;
    if (since > 100u) since = 100u;                        // real-time catch-up across 3-stage frames (no slow-motion!)
    if (back) s->stage = 0;
    if (s->stage == 0) {
        page.drawn_ms = ms;
        int values[ridge::VALUES];
        for (u32 v = 0; v < (u32)ridge::VALUES; ++v) {
            values[v] = ridge::START[v];
            op1f_param_get(&op1f_card_ridge, ENGINE_ASK, where, v, &values[v]);
            op1f_param_heard(&op1f_card_ridge, ENGINE_ASK, where, v, &values[v]);         // as an LFO moves it
        }
        ridge::move_scene(s, values, back ? 0u : since);
    }
    ridge::draw_some(s, now->shift != 0);                  // 2 balanced stages -> 30 fps at 60 Hz display refresh!

    // Retained framebuffer (base 33 op1f_page_hold): skips firmware clear + SVG draw AND our full-screen NIGHT fill!
    bool off = (how & (u32)OP1F_SHOWN_OFF) != 0;
    if (off) {
        page.was_off = 1;
    } else {
        op1f_page_hold(&op1f_card_ridge, page.was_off);   // redraw=1 for 2+ frames after exiting OP1F_SHOWN_OFF
        page.was_off = 0;
    }
    unsigned dp = op1f_frame_picture(now) & 1u;
    bool held = !off && op1f_frame_held(now) != 0;
    ridge::hash_shown_tiles(s);
    const ridge::u16* pic = ridge::shown(&s->canvas);
    int sb = ridge::shown_index(&s->canvas);
    if (!held) {
        op1f_paint_box(now->canvas, 0, 0, ridge::WIDE, ridge::TALL, ridge::NIGHT);
        for (int b = 0; b < ridge::BANDS; ++b) {
            u32 cur = s->canvas.tiles[sb][b];
            s->disp_tiles[dp][b] = cur;
            for (int tx = 0; tx < ridge::TILES_X; ++tx)
                s->disp_sig[dp][b][tx] = (cur & (1u << tx)) ? s->pic_sig[b][tx] : 0u;
            int y = b * ridge::BAND_H;
            u32 m = cur;
            while (m) {
                int t0 = ridge::ctz32(m);
                int len = ridge::ctz32(~(m >> t0));
                m &= ~(((1u << len) - 1u) << t0);
                int x = t0 << 4;
                op1f_paint_block(now->canvas, x, y, len << 4, ridge::BAND_H, pic + y * ridge::WIDE + x, ridge::WIDE, (int)ridge::NIGHT);
            }
        }
    } else {
        // Diff 16x16 tiles against what this display buffer showed 2 frames ago: skips static labels & unchanged tiles!
        for (int b = 0; b < ridge::BANDS; ++b) {
            u32 cur = s->canvas.tiles[sb][b];
            u32 prev = s->disp_tiles[dp][b];
            u32 check = cur | prev;
            if (!check) continue;
            s->disp_tiles[dp][b] = cur;
            u32 blit = 0u, erase = 0u;
            while (check) {
                int tx = ridge::ctz32(check);
                check &= check - 1u;
                u32 bit = 1u << tx;
                u32 sig = (cur & bit) ? s->pic_sig[b][tx] : 0u;
                if (sig != s->disp_sig[dp][b][tx]) {
                    s->disp_sig[dp][b][tx] = sig;
                    if (sig) blit |= bit;
                    else erase |= bit;
                }
            }
            int y = b * ridge::BAND_H;
            while (erase) {
                int t0 = ridge::ctz32(erase);
                int len = ridge::ctz32(~(erase >> t0));
                erase &= ~(((1u << len) - 1u) << t0);
                op1f_paint_box(now->canvas, t0 << 4, y, len << 4, ridge::BAND_H, ridge::NIGHT);
            }
            while (blit) {
                int t0 = ridge::ctz32(blit);
                int len = ridge::ctz32(~(blit >> t0));
                blit &= ~(((1u << len) - 1u) << t0);
                int x = t0 << 4;
                op1f_paint_block(now->canvas, x, y, len << 4, ridge::BAND_H, pic + y * ridge::WIDE + x, ridge::WIDE, -1);
            }
        }
    }
    // Direct 2-pixel BARK vertical bar (kept out of Scene tiles so column 28 never stays dirty across bands 1..6!)
    int bar_y = 104 - ((83 * s->part[ridge::BARK] + 2048) >> 12);
    if (bar_y > 21) op1f_paint_box(now->canvas, 452, 21, 2, bar_y - 21, ridge::MAUVE_LOW);
    if (bar_y < 104) op1f_paint_box(now->canvas, 452, bar_y, 2, 104 - bar_y, ridge::RED);
    if (off) say(now->canvas, 210, "switched off");
}

extern "C" void ridge_frame(const Op1fFrame* now) OP1F_NAMED("ridge_frame");
extern "C" void ridge_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!page.stood) {
        if (op1f_hold_1 && op1f_page_stand_in(&op1f_card_ridge, ENGINE_ASK, 0)) page.stood = 1;
        else if (!page.said) { page.said = 1; op1f_log(2, LOG_FILE, 1, "ridge: the base did not take its page"); }
    }
    keep_scene(now->ms);
    u32 how = shown_how, where = shown_where;
    turn_breed(where, now->shift != 0 && now->page == &op1f_card_ridge && (how & (u32)OP1F_SHOWN_UP));
    if (now->page == &op1f_card_ridge && now->canvas != 0 && (how & (u32)OP1F_SHOWN_UP)) paint(now, where, how);
}
