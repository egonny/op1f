// blackout's patterns on the unit's disk, and their browser, which is laid out and used as the unit's tape browser is.
//
// As with tapes, one is always in one pattern, and what changes in the loop is written to its file by itself, a few seconds
// later. The synth's patterns and the drums' lie in one folder, told apart by how their names end; the computer sees it.
// Which pattern each of the two is in, HOLD, and the keyboard's octave are kept apart, in a folder that is not shown.
//
// All of this runs on the display's thread, within the pack's frame, but for `ask`, which the keys call. The loops are the
// tick's: a pattern gets into one by way of `coming` (blackout_loop.h).
#pragma once
#include "build_r6e_card.h"
#include "blackout_scene.h"
#include "blackout_stock.h"

extern "C" const Op1fCard op1f_card_blackout OP1F_NAMED("op1f_card_blackout");

namespace blackout {

static const char LOG_FILE[] = "op1f/blackout.cpp", STATE_FILE[] = "state.bin", OLD_FILE[] = "blackout.bin";
enum { FOLDER = 0, BOOK = 1, SETTLE_MS = 3000, NOTICE_MS = 1500 };
enum { FILES_MOST = 64 /* the computer is shown no more */, NAME_MOST = 12, NAME_ROOM = OP1F_FILE_NAME, ROWS = 7 };
enum : u32 { PATTERN_MAGIC = 0x54504c42u /* "BLPT" */, STATE_MAGIC = 0x54534c42u /* "BLST" */, OLD_MAGIC = 0x4b434c42u /* "BLCK" */ };
static const char* const ENDING[HOSTS] = { ".synth", ".drum" };
static const char* const OF_HOST[HOSTS] = { "SYNTH", "DRUM" };
static const char LETTERS[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-#";
enum { LETTERS_MANY = sizeof LETTERS - 1 };

struct State { u32 magic, version; struct { int base, hold; char name[NAME_ROOM]; } set[HOSTS]; };

// Files are put together at the top of the page's own picture, which is then painted there again: it needs no memory more.
static Scene scene;
enum { BORROWED = WIDE * TILE * 2 * 2 };
static void* borrowed() { scene.dirty[0] = scene.dirty[1] = (1u << ACROSS) - 1u; return (void*)scene.picture; }

static struct { char name[HOSTS][NAME_ROOM]; u32 changes[HOSTS], changed_at[HOSTS]; bool unsaved[HOSTS], gone[HOSTS] /* its file was deleted, another comes */, state_unsaved; int base[HOSTS], hold[HOSTS]; } kept;

enum { SHUT, LIST, NAMING, ASKING };
static volatile int browsing;
static struct {
    char names[FILES_MOST][NAME_ROOM];
    int count, total, at, first;                           // total: files in the folder, whosever
    u32 host;
    bool stale, good;                                      // the chosen one is still to be read; it could be
    char next[NAME_ROOM];                                  // the name of the pattern that is coming
    int lit;                                               // which of the four waits for the loop to start over; -1 none
    char edit[NAME_MOST + 1];
    int cursor;
    u32 pressed;                                           // the track keys held now, while it asks whether to delete
    const char* notice;
    u32 notice_from, ms, turn;                             // turn: counted when the list or the chosen one is read
} book;
static Pattern chosen;                                     // the one the list is at, for its picture and to load it

// ---------------------------------------------------------------- names

static int length(const char* a) { int n = 0; while (a[n]) ++n; return n; }
static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
static int compared(const char* a, const char* b) { while (*a && upper(*a) == upper(*b)) { ++a; ++b; } return (int)(u8)upper(*a) - (int)(u8)upper(*b); }
static bool same(const char* a, const char* b) { return compared(a, b) == 0; }
static void copy_name(char* to, const char* from) { int n = 0; for (; from[n] && n < NAME_ROOM - 1; ++n) to[n] = from[n]; to[n] = 0; }
static const char* file_of(u32 host, const char* name) {
    static char file[NAME_ROOM + 8];
    int n = 0;
    for (; name[n]; ++n) file[n] = name[n];
    for (const char* e = ENDING[host]; *e; ++e) file[n++] = *e;
    file[n] = 0;
    return file;
}

static int place_in_list(const char* name) { for (int i = 0; i < book.count; ++i) if (same(book.names[i], name)) return i; return -1; }

static void list_files(u32 host, const char* at) {         // and the list is at that name, or where it was
    const char* raw = (const char*)borrowed();
    int all = op1f_list(&op1f_card_blackout, BOOK, (char*)borrowed(), BORROWED);
    book.host = host;
    book.total = all < 0 ? 0 : all;
    book.count = 0;
    const int tail = length(ENDING[host]);
    for (int i = 0; i < all; ++i) {
        const int n = length(raw), stem = n - tail;
        bool ours = stem > 0 && book.count < FILES_MOST;
        for (int k = 0; ours && k < tail; ++k) ours = raw[stem + k] == ENDING[host][k];
        if (ours) {
            char name[NAME_ROOM];
            for (int k = 0; k < stem; ++k) name[k] = raw[k];
            name[stem] = 0;
            int to = book.count++;
            for (; to > 0 && compared(book.names[to - 1], name) > 0; --to) copy_name(book.names[to], book.names[to - 1]);
            copy_name(book.names[to], name);
        }
        raw += n + 1;
    }
    int found = at ? place_in_list(at) : -1;
    book.at = found >= 0 ? found : limited(book.at, 0, book.count ? book.count - 1 : 0);
    book.stale = true;
    book.turn = book.turn + 1;
}

// A name that is free in the list: DRUM 01 and on; or for a copy, the name it is of with the next number.
static void free_name(u32 host, const char* like, char* out) {
    char stem[NAME_ROOM];
    int number = 0, digits = 2, n;
    if (!like) { copy_name(stem, OF_HOST[host]); n = length(stem); stem[n++] = ' '; }
    else {
        copy_name(stem, like);
        n = length(stem);
        int from = n;
        while (from > 0 && n - from < 3 && stem[from - 1] >= '0' && stem[from - 1] <= '9') --from;
        digits = n - from;
        for (int i = from; i < n; ++i) number = number * 10 + (stem[i] - '0');
        n = from;
        if (!digits) { digits = 1; number = 1; n = limited(n, 0, NAME_MOST - 4); stem[n++] = ' '; }
    }
    n = limited(n, 0, NAME_MOST - 3);
    for (int tries = 0; tries <= FILES_MOST; ++tries) {
        if (++number > 999) number = 1;
        int hundreds = 0, tens = 0, ones = number, at = n;
        while (ones >= 100) { ones -= 100; ++hundreds; }
        while (ones >= 10) { ones -= 10; ++tens; }
        for (int i = 0; i < n; ++i) out[i] = stem[i];
        if (hundreds || digits > 2) out[at++] = (char)('0' + hundreds);
        if (hundreds || tens || digits > 1) out[at++] = (char)('0' + tens);
        out[at++] = (char)('0' + ones);
        out[at] = 0;
        if (place_in_list(out) < 0) return;
    }
}

// ---------------------------------------------------------------- files

static void say(const char* what) { book.notice = what; book.notice_from = book.ms; }

static bool write_file(u32 folder, const char* name, const void* data, int bytes) {
    int answer = op1f_write(&op1f_card_blackout, folder, name, data, (u32)bytes);
    if (answer != bytes) op1f_log(2, LOG_FILE, 2, "blackout: %s could not be written (answer %d)", name, answer);
    return answer == bytes;
}
static bool write_pattern(u32 host, const char* name, const Pattern* p) { return write_file(BOOK, file_of(host, name), p, (int)PATTERN_HEAD + p->count * (int)sizeof(Kept)); }

static int read_pattern(u32 host, const char* name, Pattern* p) {                                         // 1 read, 0 there is none, -1 not to be read
    int got = op1f_read(&op1f_card_blackout, BOOK, file_of(host, name), p, sizeof *p);
    if (got == (int)OP1F_NO_FILE) return 0;
    if (got < (int)PATTERN_HEAD || p->magic != PATTERN_MAGIC || p->version != 1u || p->count < 0 || p->count > NOTES || got != (int)PATTERN_HEAD + p->count * (int)sizeof(Kept)) return -1;
    p->bars = limited(p->bars, 1, BARS_MOST);
    p->grid = limited(p->grid, 0, GRIDS - 1);
    p->swing = limited(p->swing, SWING_LEAST, SWING_MOST);
    return 1;
}

static void empty_pattern(Pattern* p) { p->magic = PATTERN_MAGIC; p->version = 1; p->bars = 2; p->grid = GRID_FIRST; p->swing = STRAIGHT_SWING; p->count = 0; }

static void save_state() {
    State& file = *(State*)borrowed();
    file.magic = STATE_MAGIC;
    file.version = 1;
    for (int h = 0; h < HOSTS; ++h) {
        file.set[h].base = kept.base[h] = loops[h].base;
        file.set[h].hold = kept.hold[h] = loops[h].hold;
        for (int i = 0; i < NAME_ROOM; ++i) file.set[h].name[i] = 0;
        copy_name(file.set[h].name, kept.name[h]);
    }
    kept.state_unsaved = false;
    write_file(FOLDER, STATE_FILE, &file, sizeof file);
}

static bool save_loop(u32 host) {                          // the loop into its pattern's file; whether it is safe there
    if (kept.gone[host]) return true;
    if (!kept.name[host][0]) {
        list_files(host, 0);
        free_name(host, 0, kept.name[host]);
        kept.state_unsaved = true;
    }
    u32 was = mask();
    const bool clear = !(incoming.host == (int)host && (incoming.state == COMING_TAKEN || incoming.state == COMING_IN));
    if (clear) copying = 1;
    unmask(was);
    if (!clear) return false;                              // it is another pattern by now: the next frame knows its name
    const Loop* b = &loops[host];
    const u32 at = b->changes;
    Pattern& file = *(Pattern*)borrowed();
    empty_pattern(&file);
    file.bars = b->bars; file.grid = b->grid; file.swing = b->swing;
    Kept* k = file.notes;
    for (int i = 0; i < b->top; ++i) {
        const Note* from = &b->notes[i];
        if (!alive(b, from)) continue;
        k->at = from->at; k->len = from->len; k->note = from->note; k->velocity = from->velocity; k->straight = (from->flags & STRAIGHT) != 0; k->none = 0;
        ++k;
    }
    file.count = (int)(k - file.notes);
    copying = 0;
    kept.unsaved[host] = false;
    kept.changes[host] = at;
    if (!write_pattern(host, kept.name[host], &file)) return false;
    safe[host] = at;
    if (browsing && book.host == host && same(book.names[book.at], kept.name[host])) book.stale = true;
    return true;
}

static bool saved(u32 host) { return (kept.name[host][0] && loops[host].changes == safe[host]) || save_loop(host); }

// As versions before the patterns kept it: both loops in one file. They become the first patterns; the file is left.
static void load_old() {
    struct Old { u32 magic, version; struct { int bars, grid, swing, hold; } set[HOSTS]; int count[HOSTS]; Kept notes[HOSTS * NOTES]; };
    enum { OLD_HEAD = 8 + HOSTS * 20 };
    static_assert(sizeof(Old) <= BORROWED, "the file fits into two rows of tiles");
    const Old& file = *(const Old*)borrowed();
    int got = op1f_read(&op1f_card_blackout, FOLDER, OLD_FILE, borrowed(), sizeof(Old)), all = 0;
    if (got < (int)OLD_HEAD || file.magic != OLD_MAGIC || file.version != 1u) return;
    for (int h = 0; h < HOSTS; ++h) { if (file.count[h] < 0 || file.count[h] > NOTES) return; all += file.count[h]; }
    if (got != (int)OLD_HEAD + all * (int)sizeof(Kept)) return;
    const Kept* k = file.notes;
    for (int h = 0; h < HOSTS; ++h) {
        empty_pattern(&chosen);
        chosen.bars = file.set[h].bars; chosen.grid = file.set[h].grid; chosen.swing = file.set[h].swing; chosen.count = file.count[h];
        for (int i = 0; i < file.count[h]; ++i) chosen.notes[i] = *k++;
        fill_loop(&loops[h], &chosen);
        loops[h].hold = (file.set[h].hold & 255) != 0;
        int base = (file.set[h].hold >> 8) - 64;           // above the lowest 8 bits the keyboard's first note and 64, or 0
        if (base >= PLACE_OF_KEY - 60 && base <= PLACE_OF_KEY + 60) loops[h].base = base;
        kept.unsaved[h] = true;
    }
    kept.state_unsaved = true;
}

static void load() {                                       // at the start, before anything ticks
    wires_end = RIGHT;
    book.lit = -1;
    State file;
    int got = op1f_read(&op1f_card_blackout, FOLDER, STATE_FILE, &file, sizeof file);
    const bool known = got == (int)sizeof file && file.magic == STATE_MAGIC && file.version == 1u;
    for (int h = 0; h < HOSTS; ++h) { kept.name[h][0] = 0; kept.unsaved[h] = kept.gone[h] = false; }
    kept.state_unsaved = false;
    if (!known) load_old();
    else for (int h = 0; h < HOSTS; ++h) {
        file.set[h].name[NAME_ROOM - 1] = 0;
        if (file.set[h].base >= PLACE_OF_KEY - 60 && file.set[h].base <= PLACE_OF_KEY + 60) loops[h].base = file.set[h].base;        // the unit tells its octave only with a key
        loops[h].hold = file.set[h].hold != 0;
        if (!file.set[h].name[0]) continue;
        int answer = read_pattern((u32)h, file.set[h].name, &chosen);
        if (answer > 0) fill_loop(&loops[h], &chosen);
        if (answer >= 0) copy_name(kept.name[h], file.set[h].name);                                       // one that cannot be read is left as it is, and the loop gets a new name
    }
    for (int h = 0; h < HOSTS; ++h) { kept.changes[h] = safe[h] = loops[h].changes; kept.base[h] = loops[h].base; kept.hold[h] = loops[h].hold; }
}

// ---------------------------------------------------------------- another pattern into the loop

static void call_off() {                                   // the one that waits, if it still does
    u32 was = mask();
    const bool waits = incoming.state == COMING_READY;
    if (waits) incoming.state = COMING_NONE;
    unmask(was);
    book.lit = -1;
    if (waits && kept.gone[incoming.host]) { kept.gone[incoming.host] = false; kept.unsaved[incoming.host] = true; }
}

static void bring(u32 host, const char* name, bool at_once, int lit) {                                    // the chosen one, under that name
    const bool gone = kept.gone[host];
    call_off();
    if (incoming.state != COMING_NONE) return;             // one is being put in this moment
    kept.gone[host] = gone;
    const word* from = (const word*)(const void*)&chosen;
    word* to = (word*)(void*)&coming;
    for (int i = 0, n = (PATTERN_HEAD + chosen.count * (int)sizeof(Kept)) >> 2; i < n; ++i) to[i] = from[i];
    copy_name(book.next, name);
    book.lit = lit;
    incoming.host = (int)host;
    incoming.at_once = at_once;
    incoming.dropped = gone;
    incoming.state = COMING_READY;
}

static void shut() { browsing = SHUT; wires_end = RIGHT; start_scene(&scene); }                                              // the page is simply there again: no bird flies in

// Every frame: notes which pattern came in, and writes what has changed, some time after it did.
static void keep(u32 ms, bool disk) {
    book.ms = ms;
    if (incoming.state == COMING_IN) {
        const int h = incoming.host;
        copy_name(kept.name[h], book.next);
        kept.gone[h] = kept.unsaved[h] = false;
        kept.changes[h] = safe[h] = incoming.changes;
        kept.state_unsaved = true;
        incoming.state = COMING_NONE;
        if (browsing == LIST && book.lit == 0) shut();
        book.lit = -1;
    }
    const bool still = !loops[0].recording && !loops[1].recording;                                        // a write takes a while: not while recording, nor at once when it ends
    for (int h = 0; h < HOSTS; ++h) {
        if (loops[h].changes != kept.changes[h]) { kept.changes[h] = loops[h].changes; kept.changed_at[h] = ms; kept.unsaved[h] = true; }
        if (loops[h].base != kept.base[h] || loops[h].hold != kept.hold[h]) { kept.base[h] = loops[h].base; kept.hold[h] = loops[h].hold; kept.changed_at[h] = ms; kept.unsaved[h] = kept.unsaved[h] || !kept.name[h][0]; kept.state_unsaved = true; }
        if (!still) kept.changed_at[h] = ms;
    }
    if (disk) return;
    const bool waited = incoming.state == COMING_READY;
    for (int h = 0; h < HOSTS; ++h) {
        if (waited && incoming.host == h && !kept.gone[h] && loops[h].changes != safe[h]) {              // changed once more before it goes
            if (!save_loop((u32)h) && incoming.state == COMING_READY) { call_off(); say("NOT SAVED"); }
        } else if (kept.unsaved[h] && ms - kept.changed_at[h] >= (u32)SETTLE_MS) save_loop((u32)h);
    }
    if (kept.state_unsaved && still && ms - kept.changed_at[0] >= (u32)SETTLE_MS && ms - kept.changed_at[1] >= (u32)SETTLE_MS) save_state();
}

// ---------------------------------------------------------------- the browser

enum { ASK_OPEN, ASK_BLUE, ASK_OCHRE, ASK_KEY, ASK_KEY_UP, ASKS = 32 };
static struct { u8 what; signed char by; u8 shift; } asked[ASKS];
static volatile u32 asked_put, asked_take;
static void ask(int what, int by = 0, bool shift = false) {
    u32 was = mask();
    if (asked_put - asked_take < (u32)ASKS) {
        asked[asked_put & (ASKS - 1)].what = (u8)what; asked[asked_put & (ASKS - 1)].by = (signed char)by; asked[asked_put & (ASKS - 1)].shift = shift;
        asked_put = asked_put + 1;
    }
    unmask(was);
}

static void look() {
    if (!book.stale) return;
    book.stale = false;
    book.turn = book.turn + 1;
    book.good = book.count && read_pattern(book.host, book.names[book.at], &chosen) > 0;
}

static bool is_current(u32 host) { return book.count && same(book.names[book.at], kept.name[host]); }
static bool is_next(u32 host) { return book.count && incoming.state == COMING_READY && incoming.host == (int)host && same(book.names[book.at], book.next); }

static void open_book(u32 host) {
    if (!saved(host)) say("NOT SAVED");
    if (kept.state_unsaved) save_state();
    book.first = book.at = 0;
    list_files(host, kept.name[host]);
    browsing = LIST;
}

static bool begin_new(u32 host, bool at_once, int lit) {   // an empty one, or with `at_once` in place of one deleted
    if (book.total >= FILES_MOST) { say("NO ROOM"); return false; }
    char name[NAME_ROOM];
    free_name(host, 0, name);
    empty_pattern(&chosen);
    book.stale = true;
    if (!write_pattern(host, name, &chosen)) { say("NOT SAVED"); return false; }
    bring(host, name, at_once, lit);
    list_files(host, name);
    return true;
}

static void copy_chosen(u32 host) {                        // and goes on in the copy
    if (!book.count) return;
    if (book.total >= FILES_MOST) { say("NO ROOM"); return; }
    if (!saved(host)) { say("NOT SAVED"); return; }
    look();
    if (!book.good) { say("NOT READ"); return; }
    char name[NAME_ROOM];
    const bool current = is_current(host);
    free_name(host, book.names[book.at], name);
    if (!write_pattern(host, name, &chosen)) { say("NOT SAVED"); return; }
    if (current) {                                         // the loop is the copy already: it only changes its name, and undo stays
        call_off();
        if (incoming.state == COMING_NONE) { copy_name(kept.name[host], name); save_state(); }
    } else bring(host, name, false, 2);
    list_files(host, name);
}

static void load_chosen(u32 host) {
    if (!book.count || is_next(host)) return;
    if (is_current(host)) { call_off(); shut(); return; }
    look();
    if (!book.good) { say("NOT READ"); return; }
    if (!saved(host)) { say("NOT SAVED"); return; }
    bring(host, book.names[book.at], false, 0);
}

static void delete_chosen(u32 host) {
    const bool current = is_current(host);
    if (is_next(host)) call_off();
    int answer = op1f_remove(&op1f_card_blackout, BOOK, file_of(host, book.names[book.at]));
    browsing = LIST;
    if (answer != 0 && answer != (int)OP1F_NO_FILE) { say("NOT DELETED"); return; }
    list_files(host, 0);
    if (!current) return;
    kept.gone[host] = true;                                // nothing is written of it any more; its neighbour comes, or an empty one
    kept.name[host][0] = 0;
    look();
    if (book.good) bring(host, book.names[book.at], true, -1);
    else if (!begin_new(host, true, -1)) kept.gone[host] = false;
    save_state();
}

static int letter_at(int i) { for (int k = 0; k < LETTERS_MANY; ++k) if (LETTERS[k] == book.edit[i]) return k; return 0; }
static int edit_length() { int n = NAME_MOST; while (n > 0 && book.edit[n - 1] == ' ') --n; return n; }

static void begin_name() {
    if (!book.count) return;
    const char* name = book.names[book.at];
    for (int i = 0, n = length(name); i < NAME_MOST; ++i) { book.edit[i] = i < n ? upper(name[i]) : ' '; book.edit[i] = LETTERS[letter_at(i)]; }
    book.edit[NAME_MOST] = 0;
    book.cursor = 0;
    browsing = NAMING;
}

static void end_name(u32 host) {
    char name[NAME_ROOM], old[NAME_ROOM];
    int from = 0, to = edit_length(), n = 0;
    while (from < to && (book.edit[from] == ' ' || book.edit[from] == '-')) ++from;
    while (from < to) name[n++] = book.edit[from++];
    name[n] = 0;
    copy_name(old, book.names[book.at]);
    if (!n || same(name, old)) { browsing = LIST; return; }
    if (place_in_list(name) >= 0) { say("NAME IN USE"); return; }
    const bool current = is_current(host), next = is_next(host);
    if (current && !saved(host)) { say("NOT SAVED"); return; }
    look();
    browsing = LIST;
    if (!book.good) { say("NOT READ"); return; }
    if (!write_pattern(host, name, &chosen)) { say("NOT SAVED"); return; }
    if (current) { copy_name(kept.name[host], name); save_state(); }
    if (next) copy_name(book.next, name);
    op1f_remove(&op1f_card_blackout, BOOK, file_of(host, old));                                           // last: there is always one of the two
    list_files(host, name);
}

static void name_key(u32 host, int key) {
    if (key == 0) end_name(host);
    else if (key == 1) book.cursor = limited(book.cursor + 1, 0, limited(edit_length(), 0, NAME_MOST - 1));
    else if (key == 2) browsing = LIST;
    else {
        if (book.cursor > 0 && book.cursor >= edit_length()) --book.cursor;                               // behind the last letter: that one
        for (int i = book.cursor; i < NAME_MOST - 1; ++i) book.edit[i] = book.edit[i + 1];
        book.edit[NAME_MOST - 1] = ' ';
    }
}

static void use_book(u32 host, u32 ms, bool on, bool disk) {
    if (browsing && (!on || disk || book.host != host)) shut();
    while (asked_take != asked_put) {
        const int what = asked[asked_take & (ASKS - 1)].what, by = asked[asked_take & (ASKS - 1)].by;
        const bool shift = asked[asked_take & (ASKS - 1)].shift != 0;
        asked_take = asked_take + 1;
        if (!on || disk) continue;
        if (what == ASK_OPEN) { if (browsing) shut(); else if (!lifted && !snapping) open_book(host); continue; }
        if (browsing == LIST) {
            if (what == ASK_BLUE && book.count) {
                int to = limited(book.at + by, 0, book.count - 1);
                if (to != book.at) { book.at = to; book.stale = true; }
            } else if (what == ASK_KEY && by == 0) load_chosen(host);         // the blue one, as the knob that chooses
            else if (what == ASK_KEY && by == 1) begin_name();
            else if (what == ASK_KEY && by == 2 && shift) copy_chosen(host);
            else if (what == ASK_KEY && by == 2) { if (saved(host)) begin_new(host, false, 2); else say("NOT SAVED"); }
            else if (what == ASK_KEY && by == 3 && book.count) { book.pressed = 0; browsing = ASKING; }
        } else if (browsing == NAMING) {
            if (what == ASK_BLUE) book.cursor = limited(book.cursor + by, 0, limited(edit_length(), 0, NAME_MOST - 1));
            else if (what == ASK_OCHRE) {
                int k = letter_at(book.cursor) + by;
                while (k < 0) k += LETTERS_MANY;
                while (k >= LETTERS_MANY) k -= LETTERS_MANY;
                book.edit[book.cursor] = LETTERS[k];
            } else if (what == ASK_KEY) name_key(host, by);
        } else if (browsing == ASKING) {
            if (what == ASK_KEY_UP) book.pressed &= ~(1u << by);                                          // as on the unit: red while it is held, and all four at once
            else if (what != ASK_KEY) browsing = LIST;     // a knob turned: no
            else if ((book.pressed |= 1u << by) == 15u) delete_chosen(host);
        }
    }
    if (browsing) look();
    (void)ms;
}

// ---------------------------------------------------------------- its page

// The page is a picture the unit draws itself, with its own letters (make_book.py); only the chosen pattern's wires and
// birds are painted here, in the birds' picture, of which that part is put on the unit's. Nothing is drawn again unless
// something changed: then the unit draws the page whole a few times, and it is held after that.
enum { SMALL_LEFT = 257, SMALL_TOP = 6, SMALL_FOOT = 156, SEEN_LEFT = 244, SEEN_RIGHT = 480, SEEN_FOOT = 160, NOTICE_FOOT = 28, ASK_TOP = 36, ASK_RIGHT = 374, BLINK_MS = 500 };
enum { BAR_LEFT = 4608, BAR_WIDE = 227328, TRACK_TOP = 38, TRACK_HIGH = 157, THUMB_LEFT = 234, THUMB_WIDE = 4 };                    // the first two in 1024ths
enum { P_RED, P_BAR, P_THUMB, P_HERE, P_CURSOR, P_ASK, P_DOWN, P_KEY = P_DOWN + 4, P_ICON = P_KEY + 4, PARTS = P_ICON + 8 };
static const char* const PART[PARTS] = { "book_red", "book_bar", "book_thumb", "book_here", "book_cursor", "book_ask", "book_down1", "book_down2", "book_down3", "book_down4",
    "t1", "t2", "t3", "t4", "icon_ble", "icon_play", "icon_stop", "icon_rec", "icon_i", "icon_ii", "icon_left", "icon_right" };     // these twelve are the unit's own buttons, and what else it puts on them
static const char* const KEY_WORD[4] = { "t1text", "t2text", "t3text", "t4text" };
static const char* const KEY_BACK[4] = { "t1bg", "t2bg", "t3bg", "t4bg" };
static const u8 KEY_INK[2][4] = { { INK_OFF_BLUE, INK_OFF_BROWN, INK_OFF_GREY, INK_OFF_RED }, { INK_DARK_BLUE, INK_BROWN, INK_GREY, INK_RED } };                 // off and on
static const u8 KEY_WORD_INK[2][4] = { { INK_DARK_GREY, INK_DARK_GREY, INK_DARK_GREY, INK_DARK_GREY }, { INK_LIGHT_GREY, INK_LIGHT_GREY, INK_BLACK, INK_LIGHT_GREY } };
static const char* const ROW[ROWS] = { "book_row1", "book_row2", "book_row3", "book_row4", "book_row5", "book_row6", "book_row7" };
static const char* const DIGIT[4] = { "book_digit1", "book_digit2", "book_digit3", "book_digit4" };
static const char* const HIT[4] = { "book_hit1", "book_hit2", "book_hit3", "book_hit4" };
static const struct { const char* part; u8 ink; } PAINTED[] = { { "book_blue_f", INK_BLUE }, { "book_red_f", INK_RED }, { "book_track_f", INK_OFF_BLUE }, { "book_thumb_f", INK_BLUE }, { "book_here_f", INK_OFF_BLUE }, { "book_cursor_f", INK_BLUE },
    { "book_sheet_f", INK_LIGHT_GREY }, { "book_strip_f", INK_RED }, { "book_up1_f", INK_GREY }, { "book_up2_f", INK_GREY }, { "book_up3_f", INK_GREY }, { "book_up4_f", INK_GREY },
    { "book_lit1_f", INK_RED }, { "book_lit2_f", INK_RED }, { "book_lit3_f", INK_RED }, { "book_lit4_f", INK_RED } };
static const struct { const char* part; u8 ink, align; signed char like; } WORDING[] = {                                                        // like: the tape browser's text whose size it takes; -1 the buttons', -2 its own
    { "book_whose", INK_BLACK, OP1F_CENTRE, LIKE_TITLE }, { "book_head", INK_LIGHT_GREY, OP1F_CENTRE, LIKE_TITLE },
    { "book_length", INK_GREY, OP1F_LEFT, -1 }, { "book_grid", INK_GREY, OP1F_CENTRE, -1 }, { "book_swing", INK_GREY, OP1F_RIGHT, -1 },
    { "book_ask1", INK_LIGHT_GREY, OP1F_CENTRE, LIKE_ASK_TITLE }, { "book_ask2", INK_BLACK, OP1F_CENTRE, LIKE_ASK_FIRST }, { "book_ask3", INK_BLACK, OP1F_CENTRE, LIKE_ASK_SECOND },
    { "book_digit1", INK_BLACK, OP1F_CENTRE, -2 }, { "book_digit2", INK_BLACK, OP1F_CENTRE, -2 }, { "book_digit3", INK_BLACK, OP1F_CENTRE, -2 }, { "book_digit4", INK_BLACK, OP1F_CENTRE, -2 },
    { "book_hit1", INK_LIGHT_GREY, OP1F_CENTRE, -2 }, { "book_hit2", INK_LIGHT_GREY, OP1F_CENTRE, -2 }, { "book_hit3", INK_LIGHT_GREY, OP1F_CENTRE, -2 }, { "book_hit4", INK_LIGHT_GREY, OP1F_CENTRE, -2 } };
static struct { void* document; void* part[PARTS]; void* back[4]; u32 shown, typed, typed_ms; bool stands, dressed; int bar_top, bar_foot, pitch; } leaf;      // the bar: behind the first row, in pixels; pitch: from a row to the next

static void make_leaf() {                                  // once, at the start
    leaf.shown = 0;
    leaf.stands = leaf.dressed = false;
    leaf.bar_top = 39; leaf.bar_foot = 61; leaf.pitch = 22;
    leaf.document = op1f_picture(&op1f_card_blackout, "blackoutbook.svg");
    const char* lacks = leaf.document ? 0 : "the picture itself";
    for (int i = 0; !lacks && i < PARTS; ++i) if (!(leaf.part[i] = op1f_node(leaf.document, PART[i])) && i < P_ICON) lacks = PART[i];      // an icon that is not there need not be hidden
    for (int i = 0; !lacks && i < 4; ++i) if (!(leaf.back[i] = op1f_node(leaf.document, KEY_BACK[i]))) lacks = KEY_BACK[i];
    if (lacks) leaf.document = 0;
    if (!leaf.document) op1f_log(1, LOG_FILE, 3, "blackout: the browser's page could not be made; shift and drop do nothing (missing: %s)", lacks);
}

static void write(const char* part, const char* words, unsigned align = OP1F_LEFT) { op1f_text_set(leaf.document, part, words, 0, align); }
static void* text_of(const char* part) { return op1f_text_node(leaf.document, part); }
static bool within(int a, int b, int by) { return a - b <= by && b - a <= by; }

// The page in the tape browser's colours and sizes. A text takes its size when it is laid out, so each is first another one.
static void dress_leaf() {
    int learned = 0;
    Like like;
    for (const auto& s : PAINTED) ink_fill(leaf.document, op1f_node(leaf.document, s.part), stock_ink(s.ink));
    for (int i = 0; i < 8; ++i) op1f_show(leaf.part[P_ICON + i], 0);
    for (int i = 0; i < 4; ++i) write(KEY_WORD[i], "-", OP1F_CENTRE);
    for (const auto& w : WORDING) {
        write(w.part, "-", w.align);
        void* label = text_of(w.part);
        ink_text(label, stock_ink(w.ink));
        if (w.like == -1) { like.high = label_high(text_of(KEY_WORD[0])); like.scale = like.y = 0; if (like.high > 4 && like.high < 20) make_like(label, &like, false); }
        else if (w.like >= 0 && stock_like(w.like, &like)) { ++learned; make_like(label, &like, w.like == LIKE_TITLE ? within(like.y, 6, 8) : false); }
    }
    int first = 0;
    for (int i = 0; i < ROWS; ++i) {
        write(ROW[i], "-");
        if (!stock_like(LIKE_ROW + i, &like)) continue;
        ++learned;
        make_like(text_of(ROW[i]), &like, within(like.y, 42 + i * 22, 12));
        if (i == 0) first = like.y;
        if (i == 1 && first && within(like.y - first, 22, 6)) leaf.pitch = like.y - first;
    }
    int top, foot;
    if (stock_bar(&top, &foot)) { ++learned; leaf.bar_top = top; leaf.bar_foot = foot; }
    if (!leaf.dressed) op1f_log(3, LOG_FILE, 4, "blackout: %d measures are the tape browser's; rows %d apart, the bar from %d to %d", learned, leaf.pitch, leaf.bar_top, leaf.bar_foot);
    leaf.dressed = true;
}

static void put_box(void* node, int x, int y, int w, int h) {      // a shape drawn 16 by 16 at the top left; all in 1024ths
    const int m[9] = { w >> 4, 0, 0, 0, h >> 4, 0, x, y, 1024 };
    op1f_move(node, m);
}

static void draw_small(Item* list, const Pattern* p) {     // the chosen one's wires and birds, eight beats' room wide
    static const u16 PER[BARS_MOST + 1] = { 0, 35499, 17749, 8875, 8875, 4437, 4437, 4437, 4437 };       // Q16 pixels a pulse
    static const u8 BEAT_WIDE[BARS_MOST + 1] = { 0, 52, 26, 13, 13, 13, 13, 13, 13 };                    // from a pole to the next: a beat, in long ones two
    const int bars = p->bars, spans = bars > 4 ? bars * 2 : bars * 4, wide = BEAT_WIDE[bars], size = bars * BAR, bar = bars > 4 ? 1 : 3;
    for (int i = 0; i <= spans; ++i) {
        const bool tall = !(i & bar);
        put(list + AT_POLES + i, BOX, (SMALL_LEFT + i * wide) * 16 - (tall ? 16 : 8), (SMALL_TOP + (tall ? 0 : 12)) * 16, tall ? 32 : 16, (SMALL_FOOT - SMALL_TOP - (tall ? 0 : 12)) * 16, packed(tall ? SLATE : DIM));
    }
    u32 used[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < p->count; ++i) if (p->notes[i].at < size) used[(p->notes[i].note >> 5) & 3] |= 1u << (p->notes[i].note & 31);
    static u8 row_of[128];
    int rows = 0;
    for (int n = 127; n >= 0; --n) row_of[n] = (used[n >> 5] >> (n & 31)) & 1u && rows < WIRES ? (u8)rows++ : 255;
    const int top = (SMALL_TOP + 17) * 16, room = (SMALL_FOOT - SMALL_TOP - 24) * 16, gap = rows > 1 ? over((u32)room, (u32)(rows - 1)) : 0, first = rows > 1 ? top : top + (room >> 1);
    for (int k = 0; k < rows; ++k) for (int i = 0; i < spans; ++i)
        put(list + AT_WIRES + k * BEATS + i, SPAN, (SMALL_LEFT + i * wide) * 16, first + k * gap, wide, 36, packed(WIRE), THIN_WIRE);
    const bool dots = rows > 9 || bars > 2;
    for (int i = 0; i < p->count; ++i) {
        const Kept* n = &p->notes[i];
        const int row = n->at < size ? row_of[n->note & 127] : 255;
        if (row == 255) continue;
        const int x = SMALL_LEFT * 16 + ((n->at * PER[bars]) >> 12) + (bars == 1 ? 80 : 48), y = first + row * gap + 32;
        if (dots) put_shape(list + AT_BIRDS + i, DOT_0 + (n->velocity > 90 ? 1 : 0), x, y, packed(LIGHT));
        else put_shape(list + AT_BIRDS + i, (n->velocity > 90 ? 1 : 0) * POSES, x, y, packed(LIGHT));
    }
}

static bool can(u32 host, int key, bool shift) {                       // whether that key does something now; as on the unit, what is loaded cannot be loaded
    if (browsing == NAMING) return true;
    if (key == 2 && book.total >= FILES_MOST) return false;
    if (key == 2 && !shift) return true;
    return book.count && !(key == 0 && is_current(host) && incoming.state != COMING_READY);
}

static u32 stamp(u32 host, bool shift, bool dark) {                // of all that is on the page
    u32 h = 2166136261u;
    const u32 in[] = { (u32)browsing, (u32)book.at, (u32)book.first, (u32)book.count, book.turn, (u32)book.cursor, book.pressed, (u32)book.lit, (u32)(book.notice ? book.notice_from | 1u : 0u), host, (u32)shift, (u32)book.good, (u32)dark, (u32)can(host, 0, shift), (u32)can(host, 2, shift) };
    for (u32 v : in) h = (h ^ v) * 16777619u;
    for (int i = 0; browsing == NAMING && i < NAME_MOST; ++i) h = (h ^ (u8)book.edit[i]) * 16777619u;
    return h | 1u;
}

static void fill_leaf(u32 host, bool shift, bool dark) {
    static const char* const WORDS[3][4] = { { "LOAD", "NAME", "NEW", "DELETE" }, { "LOAD", "NAME", "COPY", "DELETE" }, { "OK", "NEXT", "CANCEL", "DELETE" } };
    const bool naming = browsing == NAMING, asking = browsing == ASKING;
    write("book_whose", host ? "DRUM PATTERNS" : "SYNTH PATTERNS", OP1F_CENTRE);
    write("book_head", book.notice ? book.notice : "", OP1F_CENTRE);
    op1f_show(leaf.part[P_RED], book.notice != 0);

    op1f_show(leaf.part[P_BAR], book.count > ROWS);        // as on the unit, only when there is something to scroll to
    if (book.count > ROWS)
        put_box(leaf.part[P_THUMB], THUMB_LEFT * 1024, TRACK_TOP * 1024 + over((u32)(TRACK_HIGH * 1024 * book.first), (u32)book.count), THUMB_WIDE * 1024, over((u32)(TRACK_HIGH * 1024 * ROWS), (u32)book.count));

    const int row = book.at - book.first, top = leaf.bar_top + row * leaf.pitch;
    for (int i = 0; i < ROWS; ++i) {
        const int k = book.first + i;
        write(ROW[i], k >= book.count ? "" : naming && i == row ? book.edit : book.names[k]);
        ink_text(text_of(ROW[i]), stock_ink(i == row ? INK_LIGHT_GREY : INK_LIGHT_BLUE));
    }
    op1f_show(leaf.part[P_HERE], book.count && !naming);
    put_box(leaf.part[P_HERE], BAR_LEFT, top * 1024, BAR_WIDE, (leaf.bar_foot - leaf.bar_top) * 1024);
    int box[4];
    const bool boxed = naming && letter_box(text_of(ROW[row]), book.cursor, box);                          // two pixels on, and two more above and below, as the unit's
    op1f_show(leaf.part[P_CURSOR], boxed && !dark);
    if (boxed) {
        const bool tall = box[3] > box[2] && box[3] - box[2] < 40 * 1024;                                  // not when there is nothing but spaces
        const int from = tall ? (box[2] >> 10) - 2 : top, to = tall ? (box[3] >> 10) + 2 : leaf.bar_foot + row * leaf.pitch;
        put_box(leaf.part[P_CURSOR], box[0] + 2048, from * 1024, box[1] - box[0], (to - from) * 1024);
    }

    char length_said[7] = { (char)('0' + chosen.bars), ' ', 'B', 'A', 'R', chosen.bars > 1 ? 'S' : (char)0, 0 };
    int tens = 0, ones = chosen.swing;
    while (book.good && ones >= 10) { ones -= 10; ++tens; }
    char swing[4] = { (char)('0' + tens), (char)('0' + ones), '%', 0 };
    write("book_length", book.good ? length_said : "");
    write("book_grid", book.good ? GRID_SAID[chosen.grid] : "", OP1F_CENTRE);
    write("book_swing", book.good ? swing : "", OP1F_RIGHT);

    for (int i = 0; i < 4; ++i) {
        const bool waits = browsing == LIST && book.lit == i && dark;                                      // the one that waits for the loop to start over goes on and off
        const int on = can(host, i, shift) && !waits;
        write(KEY_WORD[i], WORDS[naming ? 2 : shift ? 1 : 0][i], OP1F_CENTRE);
        ink_text(text_of(KEY_WORD[i]), stock_ink(KEY_WORD_INK[on][i]));
        ink_line(leaf.document, leaf.back[i], stock_ink(KEY_INK[on][i]));
        op1f_show(leaf.part[P_KEY + i], !asking);          // while it asks, the keys do not do these
    }

    write("book_ask1", "DELETE PATTERN?", OP1F_CENTRE);    // as the unit asks before it deletes a tape
    write("book_ask2", "PRESS ALL TRACK KEYS 1-4", OP1F_CENTRE);
    write("book_ask3", "TO DELETE", OP1F_CENTRE);
    for (int i = 0; i < 4; ++i) {
        const char digit[2] = { (char)('1' + i), 0 };
        write(DIGIT[i], digit, OP1F_CENTRE);
        write(HIT[i], digit, OP1F_CENTRE);
        op1f_show(leaf.part[P_DOWN + i], (book.pressed >> i) & 1u);
    }
    op1f_show(leaf.part[P_ASK], asking);
}

static void draw_book(Scene* s, const Op1fFrame* now, u32 host) {
    const bool shift = now->shift != 0;
    if (book.notice && now->ms - book.notice_from >= (u32)NOTICE_MS) book.notice = 0;
    if (book.at < book.first) book.first = book.at;
    if (book.at >= book.first + ROWS) book.first = book.at - ROWS + 1;
    if (book.first > 0 && book.first > book.count - ROWS) book.first = book.count > ROWS ? book.count - ROWS : 0;
    u32 typed = (u32)book.cursor + 1;                      // the cursor blinks, and stands while a letter is being chosen
    for (int i = 0; browsing == NAMING && i < NAME_MOST; ++i) typed = typed * 31 + (u8)book.edit[i];
    if ((browsing != NAMING && !(browsing == LIST && book.lit >= 0)) || typed != leaf.typed) leaf.typed_ms = now->ms;
    leaf.typed = typed;
    while (now->ms - leaf.typed_ms >= 2u * BLINK_MS) leaf.typed_ms += 2u * BLINK_MS;
    const bool dark = now->ms - leaf.typed_ms >= (u32)BLINK_MS;
    const u32 is = stamp(host, shift, dark);
    const bool changed = is != leaf.shown;
    if (changed && !leaf.shown) dress_leaf();
    if (changed) fill_leaf(host, shift, dark);
    leaf.shown = is;
    drawing = s;
    s->ms = now->ms;
    wires_end = WIDE;
    if (book.good) draw_small(s->items, &chosen);
    paint_changes(s);
    op1f_page_hold(&op1f_card_blackout, changed);
    if (!op1f_frame_held(now)) {
        const int top = book.notice ? NOTICE_FOOT : 0, side = browsing == ASKING ? ASK_TOP : top;        // under what is said; above and beside the question
        if (side > top) op1f_paint_block(now->canvas, SEEN_LEFT, top, SEEN_RIGHT - SEEN_LEFT, side - top, s->picture + top * WIDE + SEEN_LEFT, WIDE, -1);
        const int left = browsing == ASKING ? ASK_RIGHT : SEEN_LEFT;
        op1f_paint_block(now->canvas, left, side, SEEN_RIGHT - left, SEEN_FOOT - side, s->picture + side * WIDE + left, WIDE, -1);
    }
}

}  // namespace blackout
