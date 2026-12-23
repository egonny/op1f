// pond: a piano for the OP-1 Field, and a pond that moves as it plays. An engine of open-field's levels 9 and 10.
//
// This file is only what stands between the unit and the two halves: pond_sound.h (one voice) and pond_scene.h (the
// picture). What the unit or open-field's base already does is left to them: reading the file (the firmware's own file
// calls), memory (op1f_memory_request), voices, envelope, velocity, glide, LFOs and saving (the unit), and the blank page
// it paints on (op1f_page_stand_in).
//
// The recordings (PND7, ~14.6 MiB of 44.1 kHz 16-bit PCM in memory, ~3.85 MiB squeezed in the pack's own file) are read into
// one memory block when a synth sound uses pond and unpacked in place before playing, so there is no flash I/O or background
// unpacking while notes sound. Memory is given back ten seconds after the last synth sound stops using pond.

#include "build_r6e_card.h"
#include "pond_scene.h"
#include "pond_unpack.h"

using pond::u32;

extern "C" const Op1fCard op1f_card_pond OP1F_NAMED("op1f_card_pond");
extern "C" int op1f_extra_engine_twice(const Op1fCard* card, const char* name) OP1F_NAMED("op1f_extra_engine_twice") __attribute__((weak));

enum { ENGINE_ASK = 0, VOICE_BYTES = 2880, VOICES = 6, FRAME_LEVEL_4 = 40, BLOCK_LEVEL_9 = 52 };
enum { PIECE = 128 << 10, BLOCKS_A_FRAME = 200, KEEP_MS = 10000, AGAIN_MS = 3000, RISE_MS = 900 };
static const char LOG_FILE[] = "../src/main/pond.cpp";

// ---------------------------------------------------------------- what the frame function and `render` share: single words

static const u32* volatile bank;                           // the recordings, 0 while not loaded
static volatile u32 bank_turn;                             // increments each time the recordings load anew
static struct { volatile u32 count, slot, step, velocity; } struck[VOICES];   // the last note of each voice, for the picture
static u32 settling[VOICES];                               // blocks until a new note's pitch is taken as its key's

// ---------------------------------------------------------------- the sound

struct State { u32 turn; pond::Voice voice; };
static_assert(sizeof(State) <= (unsigned)VOICE_BYTES, "a voice fits the memory the card asks");

extern "C" void pond_reset(unsigned slot, unsigned voice, void* state) OP1F_NAMED("pond_reset");
extern "C" void pond_reset(unsigned, unsigned, void* state) {
    u32* words = (u32*)state;
    if (words) for (u32 i = 0; i < (u32)sizeof(State) / 4u; ++i) words[i] = 0;
}

extern "C" void pond_render(const Op1fVoiceBlock* now) OP1F_NAMED("pond_render");
extern "C" void pond_render(const Op1fVoiceBlock* now) {
    State* s = (State*)now->state;
    const pond::Bank recordings = {bank};
    bool begins = (now->events & (u32)OP1F_VOICE_BEGINS) != 0, ends = (now->events & (u32)OP1F_VOICE_ENDS) != 0;
    if (now->voice < (u32)VOICES) {
        u32* wait = &settling[now->voice];
        if (begins) *wait = 6u;
        if (*wait && (--*wait == 0 || ends)) {
            *wait = 0;
            struck[now->voice].slot = now->slot;
            struck[now->voice].step = now->step;
            struck[now->voice].velocity = (u32)now->velocity >> 23;
            struck[now->voice].count = struck[now->voice].count + 1u;
        }
    }
    if (now->bytes < (u32)BLOCK_LEVEL_9 || !s || !recordings.data) {
        for (u32 k = 0; k < 256u; ++k) now->out[k] = 0;
        return;
    }
    if ((now->events & (u32)OP1F_VOICE_FRESH) || s->turn != bank_turn) {
        pond::forget(&s->voice);
        s->voice.mark = now->voice & 7u;
        s->turn = bank_turn;
    }
    pond::render(&s->voice, recordings, now->values, now->step, now->velocity, begins, ends, now->out);
}

// ---------------------------------------------------------------- the pack's own file

struct Carried { char name[24]; u32 offset, bytes, crc; };
struct Directory { u32 magic, count, total, version; char pack[16]; char path[48]; Carried entries[8]; };
extern "C" const volatile Directory op1f_art_pond OP1F_NAMED("op1f_art_pond");
enum { RECORDINGS = 0, FILE_HEAD_WORDS = 24, MAGIC_LOW = 0x4631504f, MAGIC_HIGH = 0x4b434150 };   // "OP1FPACK"

#define FILE_OPEN ((int (*)(const char* path, const char* mode))0x8fc8a9d8u)
#define FILE_READ ((int (*)(void* buffer, int size, int count, int file))0x8fc8a9a8u)
#define FILE_SEEK ((int (*)(int file, u32 offset, u32 offset_high, int from))0x8c0a3630u)
#define FILE_CLOSE ((int (*)(int file))0x8fc8a994u)
#define READ_MODE ((const char*)0x848daec0u)

static bool read_own(u32 offset, void* buffer, u32 bytes) {
    int file = FILE_OPEN((const char*)op1f_art_pond.path, READ_MODE);
    if (file < 0) return false;
    bool good = (offset == 0 || (u32)FILE_SEEK(file, offset, 0, 0) == offset) && FILE_READ(buffer, 1, (int)bytes, file) == (int)bytes;
    FILE_CLOSE(file);
    return good;
}

static u32 recordings_at() {
    u32 head[FILE_HEAD_WORDS];
    if (!op1f_art_pond.path[0] || !read_own(0, head, sizeof head)) return 0;
    const volatile Directory* d = &op1f_art_pond;
    if (head[0] != (u32)MAGIC_LOW || head[1] != (u32)MAGIC_HIGH || head[17] != d->total || head[18] != d->version) return 0;
    for (u32 i = 0; i < 4u; ++i) if (head[10u + i] != ((const volatile u32*)d->pack)[i]) return 0;
    return head[3] + head[6] + head[16] + d->entries[RECORDINGS].offset;
}

static u32 recordings_bytes() {
    u32 sum = 0;
    for (u32 i = RECORDINGS; i < op1f_art_pond.count; ++i) sum += op1f_art_pond.entries[i].bytes;
    return sum;
}

// ---------------------------------------------------------------- the recordings, there while a sound uses them

enum Phase { AWAY = 0, ASKED, READING, UNPACKING, THERE, LEAVING, NO_FILE, NO_ROOM };
static struct {
    Phase phase, then;
    int ticket, scene_ticket;
    u32* memory;
    pond::Scene* scene;
    u32 from, bytes, got, used_ms, tried_ms, there_ms;
    u32 head[pond::SQUEEZED_HEAD_WORDS];
    pond::Unpacker unpacker;
} store;

static void lose(Phase why, u32 ms) {
    if (store.ticket > 0) op1f_memory_release(&op1f_card_pond, store.ticket);
    store.ticket = 0;
    store.memory = 0;
    store.tried_ms = ms;
    if (why != store.phase && (why == NO_FILE || why == NO_ROOM))
        op1f_log(2, LOG_FILE, 1, why == NO_FILE ? "pond: the recordings in its file could not be read" : "pond: no room for the recordings");
    store.phase = why;
}

static void leave(Phase why) {
    bank = 0;
    store.then = why;
    store.phase = LEAVING;
}

static void keep_store(u32 ms, bool disk) {
    bool used = op1f_riding(&op1f_card_pond, ENGINE_ASK) != 0;
    if (used) store.used_ms = ms;
    bool wanted = used || (bank && ms - store.used_ms < (u32)KEEP_MS);

    if (used && !store.scene) {
        if (store.scene_ticket <= 0 && (store.scene_ticket == 0 || ms - store.tried_ms > (u32)AGAIN_MS)) store.scene_ticket = op1f_memory_request(&op1f_card_pond, sizeof(pond::Scene), 32);
        if (store.scene_ticket > 0 && (store.scene = (pond::Scene*)op1f_memory_ready(&op1f_card_pond, store.scene_ticket)) != 0) pond::start_scene(store.scene);
    }
    switch (store.phase) {
    case NO_FILE:
    case NO_ROOM:
        if (ms - store.tried_ms < (u32)AGAIN_MS) return;
        store.phase = AWAY;
        // fall through
    case AWAY: {
        if (!used) {
            if (store.scene_ticket > 0) { store.scene = 0; op1f_memory_release(&op1f_card_pond, store.scene_ticket); }
            store.scene_ticket = 0;
            return;
        }
        if (disk) return;
        store.from = recordings_at();
        store.bytes = recordings_bytes();
        if (!store.from || !read_own(store.from, store.head, sizeof store.head)) { lose(NO_FILE, ms); return; }
        if (!pond::squeezed_good(store.head, store.bytes)) { lose(NO_FILE, ms); return; }
        store.got = 0;
        store.ticket = op1f_memory_request(&op1f_card_pond, pond::squeezed_room(store.head), 32);
        if (store.ticket <= 0) { lose(NO_ROOM, ms); return; }
        store.phase = ASKED;
        return;
    }
    case ASKED:
        if (!wanted) { lose(AWAY, ms); return; }
        store.memory = (u32*)op1f_memory_ready(&op1f_card_pond, store.ticket);
        if (store.memory) store.phase = READING;
        return;
    case READING: {
        if (!wanted || disk) { lose(AWAY, ms); return; }
        u32 whole = store.head[pond::SQ_BYTES], piece = whole - store.got;
        if (piece > (u32)PIECE) piece = (u32)PIECE;
        char* to = (char*)store.memory + pond::squeezed_room(store.head) - whole + store.got;
        if (!read_own(store.from + (u32)pond::SQUEEZED_HEAD + store.got, to, piece)) { lose(NO_FILE, ms); return; }
        store.got += piece;
        if (store.got < whole) return;
        store.got = 0;
        pond::begin_unpacking(&store.unpacker, store.memory, store.head);
        store.phase = UNPACKING;
        return;
    }
    case UNPACKING: {
        if (!wanted) { lose(AWAY, ms); return; }
        pond::Unpacked how = pond::unpack_some(&store.unpacker, (u32)BLOCKS_A_FRAME);
        if (how == pond::MORE) return;
        if (how == pond::BROKEN || !pond::bank_good(store.memory, store.head[pond::SQ_ALL])) { lose(NO_FILE, ms); return; }
        bank_turn = bank_turn + 1u;
        asm volatile("" : : : "memory");
        bank = store.memory;
        store.there_ms = ms;
        store.phase = THERE;
        op1f_log(3, LOG_FILE, 1, "pond: %u bytes of recordings, from %u in its file", store.head[pond::SQ_ALL], store.bytes);
        return;
    }
    case THERE:
        if (!wanted) leave(AWAY);
        return;
    case LEAVING:
        lose(store.then, ms);
        return;
    }
}

// ---------------------------------------------------------------- the page

static volatile u32 shown_where, shown_how;
static struct { u32 stood, twice, seen_ms, drawn_ms, slot; u32 counts[VOICES]; } page;

#define OCTAVES ((const volatile int*)0x0802be08u)

extern "C" void pond_shown(unsigned where, unsigned how) OP1F_NAMED("pond_shown");
extern "C" void pond_shown(unsigned where, unsigned how) { shown_where = where; shown_how = how; }

static void say(void* canvas, int y, const char* text) {
    int n = 0;
    while (text[n]) ++n;
    op1f_paint_text(canvas, 240 - n * 3, y, text, OP1F_COLOUR(0xa2, 0xa4, 0xa6), 1);
}

static void paint(void* canvas, u32 where, u32 how, u32 ms) {
    pond::Scene* s = store.scene;
    if (!s) return;
    bool back = ms - page.seen_ms > 400u;
    page.seen_ms = ms;
    int values[pond::VALUES] = {40, 70, 20, 55}, set[pond::VALUES] = {40, 70, 20, 55};
    for (u32 i = 0; i < (u32)pond::VALUES; ++i) {
        op1f_param_get(&op1f_card_pond, ENGINE_ASK, where, i, &set[i]);
        values[i] = set[i];
        op1f_param_heard(&op1f_card_pond, ENGINE_ASK, where, i, &values[i]);
    }
    if (back || page.slot != where) s->ready = 0;
    page.slot = where;
    int octave = OCTAVES[where & 7u];
    if (octave < -4 || octave > 4) octave = 0;
    for (u32 v = 0; v < (u32)VOICES; ++v) {
        u32 count = struck[v].count;
        if (count == page.counts[v]) continue;
        page.counts[v] = count;
        if (!back && struck[v].slot == where && bank) pond::strike(s, pond::string_of(struck[v].step, octave), 100 + (int)((struck[v].velocity * 5u) >> 3));
    }
    u32 since = ms - page.drawn_ms;
    if (since >= 30u || back) {
        page.drawn_ms = ms;
        int risen = 0;
        if (bank) {
            u32 up = ms - store.there_ms;
            risen = up >= (u32)RISE_MS ? 16384 : (int)((up * 1165u) >> 6);
            risen = 1 + ((risen * (32768 - risen)) >> 14);
        }
        pond::move_scene(s, values, set, since, risen);
        s->say_loading = store.phase == ASKED || store.phase == READING || store.phase == UNPACKING;
        pond::draw_scene(s, since);
    }
    op1f_paint_block(canvas, 0, 0, pond::WIDE, pond::TALL, s->picture, pond::WIDE, -1);
    if (how & (u32)OP1F_SHOWN_OFF) say(canvas, 96, "switched off");
    else if (store.phase == NO_FILE) say(canvas, 96, "the recordings could not be read");
    else if (store.phase == NO_ROOM) say(canvas, 96, "no room for the recordings");
}

static void stand_in() {
    page.stood = 1;
    if (!op1f_page_stand_in(&op1f_card_pond, ENGINE_ASK, 0)) op1f_log(2, LOG_FILE, 1, "pond: the base did not take its page");
}

extern "C" void pond_frame(const Op1fFrame* now) OP1F_NAMED("pond_frame");
extern "C" void pond_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!page.stood) stand_in();
    if (!page.twice && &op1f_extra_engine_twice != 0) page.twice = op1f_extra_engine_twice(&op1f_card_pond, "pond") ? 1u : 0u;
    keep_store(now->ms, now->disk != 0);
    u32 how = shown_how, where = shown_where;
    if (now->page == &op1f_card_pond && now->canvas != 0 && (how & (u32)OP1F_SHOWN_UP)) paint(now->canvas, where, how, now->ms);
}
