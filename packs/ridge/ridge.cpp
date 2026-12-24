// ridgeback: a Rhodes for the OP-1 Field, drawn as a dog that barks. An engine of open-field's levels 9 and 10.
//
// SO FAR ONLY ITS PICTURE: it makes no sound. `render` writes silence and notes which key was played, so that the dog
// barks at it. The five values are there and saved with the sound, but only the picture follows them.
//
// This file is what stands between the unit and ridge_scene.h (the picture). Memory for the picture is asked for while a
// synth sound uses the engine, and given back when none does.

#include "build_r6e_card.h"
#include "ridge_scene.h"

using ridge::u32;

extern "C" const Op1fCard op1f_card_ridge OP1F_NAMED("op1f_card_ridge");

enum { ENGINE_ASK = 0, VOICES = 6, FRAMES = 128, FRAME_LEVEL_4 = 40, BLOCK_LEVEL_9 = 52 };
enum { AGAIN_MS = 3000, SLOW_MS = 25 /* a frame that took longer: a whole picture at once, to keep up */ };
static const char LOG_FILE[] = "../src/main/ridge.cpp";

// ---------------------------------------------------------------- the sound: none yet

static struct { volatile u32 count, slot, step, velocity; } struck[VOICES];   // the last note of each voice, for the picture
static u32 settling[VOICES];                               // blocks until a new note's pitch is taken as its key's

extern "C" void ridge_render(const Op1fVoiceBlock* now) OP1F_NAMED("ridge_render");
extern "C" void ridge_render(const Op1fVoiceBlock* now) {
    for (u32 k = 0; k < (u32)FRAMES; ++k) now->out[k] = 0;
    if (now->bytes < (u32)BLOCK_LEVEL_9 || now->voice >= (u32)VOICES) return;
    u32* wait = &settling[now->voice];
    if (now->events & (u32)OP1F_VOICE_BEGINS) *wait = 4u;
    if (*wait && (--*wait == 0 || (now->events & (u32)OP1F_VOICE_ENDS))) {
        *wait = 0;
        struck[now->voice].slot = now->slot;
        struck[now->voice].step = now->step;
        struck[now->voice].velocity = (u32)now->velocity >> 19;                          // 0 to 4095
        struck[now->voice].count = struck[now->voice].count + 1u;
    }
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

enum { INPUT_LEVEL_2 = 36, A_STEP = 1024, STEPS_A_BREED = 15 };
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
    u32 tried_ms, stood, said, seen_ms, drawn_ms, slot, up, counts[VOICES];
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
    bool slow = ms - page.seen_ms > (u32)SLOW_MS;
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
    if (back) s->stage = 0;
    int parts = back || slow ? 3 : 1;                      // a picture in three frames: twenty a second
    for (int i = 0; i < parts; ++i) {
        if (s->stage == 0) {
            page.drawn_ms = ms;
            int values[ridge::VALUES];
            for (u32 v = 0; v < (u32)ridge::VALUES; ++v) {
                values[v] = ridge::START[v];
                op1f_param_get(&op1f_card_ridge, ENGINE_ASK, where, v, &values[v]);
                op1f_param_heard(&op1f_card_ridge, ENGINE_ASK, where, v, &values[v]);     // as an LFO moves it
            }
            ridge::move_scene(s, values, back ? 0u : since);
        }
        if (ridge::draw_some(s, now->shift != 0)) break;
    }
    op1f_paint_block(now->canvas, 0, 0, ridge::WIDE, ridge::TALL, ridge::shown(&s->canvas), ridge::WIDE, -1);
    if (how & (u32)OP1F_SHOWN_OFF) say(now->canvas, 210, "switched off");
}

extern "C" void ridge_frame(const Op1fFrame* now) OP1F_NAMED("ridge_frame");
extern "C" void ridge_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!page.stood) {
        if (op1f_page_stand_in(&op1f_card_ridge, ENGINE_ASK, 0)) page.stood = 1;
        else if (!page.said) { page.said = 1; op1f_log(2, LOG_FILE, 1, "ridge: the base did not take its page"); }
    }
    keep_scene(now->ms);
    u32 how = shown_how, where = shown_where;
    turn_breed(where, now->shift != 0 && now->page == &op1f_card_ridge && (how & (u32)OP1F_SHOWN_UP));
    if (now->page == &op1f_card_ridge && now->canvas != 0 && (how & (u32)OP1F_SHOWN_UP)) paint(now, where, how);
}
