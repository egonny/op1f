// blackout's loop: what was played, kept on a grid, played round and round. Nothing of the unit is named here, so that
// the same code runs in the tests on a computer.
//
// Who does what. Keys and knobs come on any thread, the audio thread among them: they only sound the key and put a line
// into a queue. The clock's tick takes the queue and is the only one that changes a loop. The page only reads.
//
// Undo. Nothing is thrown away when it is erased: every note says with which edit it came (`born`) and with which it went
// (`gone`), and the loop says which edit it is at (`now`). Undo and redo move `now`, no more. An edit is a whole pass of
// recording, one sweep of erasing or of setting on the grid, a sound cleared, a blackout or a doubling.
//
// Time is in pulses, 96 a quarter note. Nothing is divided: the unit has no division to call.
#pragma once

namespace blackout {

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

// What the loop asks of whoever holds it (blackout.cpp, or a test).
static void sound_begin(u32 note, u32 velocity);
static void sound_end(u32 note);
static void clock_restart();
static int tape_beat();                                    // TAPE_STILL, or whether the tape that plays is on a beat now
static u32 mask();
static void unmask(u32 was);
static u32 clock_ms();

enum { HOSTS = 2, DRUMS = 1, NOTES = 1024, QUEUE = 128, SOUNDING = 32, PLACES = 128, PLACE_OF_KEY = 53 };
enum { BEAT = 96, BAR = 384, SIXTEENTH = 24, BARS_MOST = 8, GRIDS = 9, GRID_FIRST = 4, STRAIGHT_SWING = 50, SWING_LEAST = 20 /* the off sixteenth early */, SWING_MOST = 80, SHORTEST = 6 };
enum { STOPPED, ARMED, COUNTIN, PLAYING };
enum { TAPE_STILL, TAPE_BETWEEN, TAPE_ON_BEAT };
enum { TAP_MS = 250, HOLD_MS = 1500, EDITS_KEPT = 200 };
enum { USED = 1, STRAIGHT = 2 /* never swung */, FRESH = 4 /* just played by hand: not again until the loop is round */, REPLACED = 8 /* gone because the same was played there again */, MOVED = 16 /* set down on the grid from elsewhere */ };
enum { HOLD_NONE, HOLD_SOUND, HOLD_ALL };

static const u8 GRID[GRIDS] = { 96, 64, 48, 32, 24, 16, 12, 8, 1 };
static const u32 GRID_OVER[GRIDS] = { 10923, 16385, 21846, 32769, 43691, 65537, 87382, 131073, 0 };        // 2^20 over it

struct Note { u16 at, eff, len, born, gone; u8 note, velocity, flags; signed char early; };                // 14 bytes; eff: where it sounds, swung

struct Loop {
    Note notes[NOTES];
    volatile int top;                                      // no note lies at or above this
    volatile int bars, grid, swing, hold;
    volatile int state, recording, pos, countin;           // pos -1: the next tick is the first
    volatile u32 now, floor, last;
    volatile u32 changes, cleared, blackouts;              // counted for the page and for the file
    volatile int chosen;                                   // the note last played or erased
    volatile int base;                                     // the note of the keyboard's first key
    u8 before[256];                                        // the bars before an edit that doubled them
    volatile int from;                                     // where the first tick plays, while pos is -1
    bool open, by_key, placed /* the play line was moved by hand */, begun /* the clock's jump is our own */, waits /* counting in or playing, for the tape's next beat */;
    int triggers;
};

struct Hold { volatile int kind, note; volatile u32 count; };                                               // a hold under way, for the page

static Loop loops[HOSTS];
static Hold holding;
static volatile int on_page, lifted, lifted_all, snapping, enabled[HOSTS];
static volatile int chord_pulses = 6;                      // keys struck within so many pulses of the first are one chord; 30 ms at the tempo of now
static volatile u32 click_count, click_loud, lost_notes, lost_events;

static inline int limited(int v, int low, int high) { return v < low ? low : v > high ? high : v; }
static inline int length_of(const Loop* b) { return b->bars * BAR; }
static inline int place_of(const Loop* b) { return b->pos < 0 ? b->from : b->pos; }
static inline int step_of(const Loop* b) { return b->grid == GRIDS - 1 ? SIXTEENTH : GRID[b->grid]; }
static inline bool alive(const Loop* b, const Note* n) { u32 now = b->now; return (n->flags & USED) && n->born <= now && (n->gone == 0 || n->gone > now); }

static int snapped(int at, int grid, bool nearest) {       // onto the grid
    int g = GRID[grid];
    return g == 1 ? at : (int)(((u32)(at + (nearest ? g >> 1 : 0)) * GRID_OVER[grid]) >> 20) * g;
}

static int swung(int at, int swing) {                      // the off sixteenth of each eighth later or earlier, those between in proportion
    int n = (int)(((u32)at * 87382u) >> 20);               // thirty-seconds from the start
    if (n * 12 != at || !(n & 3)) return at;
    int off = 24 + (((swing - 50) * 123 + 128) >> 8), from = at - (n & 3) * 12;
    return from + ((n & 3) == 1 ? off >> 1 : (n & 3) == 2 ? off : (off + 48) >> 1);
}

static int line_near(int pos, int grid, int swing) {       // the line of the grid that sounds nearest to it; may be the loop's end
    int g = GRID[grid], low = snapped(pos, grid, false), best = low, far = BAR;
    if (g == 1 || grid & 1) return snapped(pos, grid, true);
    for (int at = low >= g ? low - g : low; at <= low + 2 * g; at += g) {
        int off = swung(at, swing) - pos;
        off = off < 0 ? -off : off;
        if (off <= far) { far = off; best = at; }
    }
    return best;
}

static inline int around(int off, int size) { return off > size >> 1 ? off - size : off < -(size >> 1) ? off + size : off; }             // the short way round the loop

static void place(const Loop* b, Note* n) { n->eff = (u16)(n->flags & STRAIGHT ? n->at : swung(n->at, b->swing)); }

static void start_loop(Loop* b);
static void run(int host);
static void start_loops() { for (int h = 0; h < HOSTS; ++h) { start_loop(&loops[h]); run(h); } }

static void start_loop(Loop* b) {
    b->bars = 2; b->grid = GRID_FIRST; b->swing = STRAIGHT_SWING; b->hold = 1;
    b->pos = 0; b->now = b->floor = b->last = 1; b->chosen = -1; b->base = PLACE_OF_KEY;
}

// ---------------------------------------------------------------- edits

static void end_edit(Loop* b) { b->open = false; }

static void lower_top(Loop* b) { int top = b->top; while (top > 0 && !(b->notes[top - 1].flags & USED)) --top; b->top = top; }

static void forget(Loop* b, u32 to) {                      // undo no longer goes back before edit `to`: what went by then is free
    if (to <= b->floor) return;
    b->floor = to;
    for (int i = 0; i < b->top; ++i) if (b->notes[i].gone && b->notes[i].gone <= to) b->notes[i].flags = 0;
    lower_top(b);
}

static void begin_edit(Loop* b) {
    b->changes = b->changes + 1;
    if (b->open) return;
    b->open = true;
    if (b->now >= 60000u) {                                // the count starts over, with nothing to undo
        for (int i = 0; i < b->top; ++i) {
            Note* n = &b->notes[i];
            if (alive(b, n)) { n->born = 1; n->gone = 0; } else n->flags = 0;
        }
        b->now = b->floor = b->last = 1;
    } else for (int i = 0; i < b->top; ++i) {              // what was undone can no longer come back
        Note* n = &b->notes[i];
        if (n->born > b->now) n->flags = 0;
        else if (n->gone > b->now) n->gone = 0;
    }
    b->before[(b->now + 1u) & 255u] = 0;
    b->last = b->now = b->now + 1u;
    if (b->now > b->floor + (u32)EDITS_KEPT) forget(b, b->now - (u32)EDITS_KEPT);
}

static void take_away(Loop* b, Note* n) { begin_edit(b); n->gone = (u16)b->now; n->flags = (u8)(n->flags & ~REPLACED); }

static Note* add_note(Loop* b, int at, int note, int velocity, int len, int flags, int from = 0) {        // from: where to look for a place first, when many are added
    begin_edit(b);
    int i = from;
    while (i < NOTES && (b->notes[i].flags & USED)) ++i;
    if (i == NOTES && from) for (i = 0; i < NOTES && (b->notes[i].flags & USED); ++i) {}
    if (i == NOTES) {                                      // no room: the oldest edits are given up for it
        forget(b, b->now - 1u);
        for (i = 0; i < b->top; ++i) if (b->notes[i].gone && b->notes[i].gone == b->notes[i].born) b->notes[i].flags = 0;       // came and went in one edit
        for (i = 0; i < NOTES && (b->notes[i].flags & USED); ++i) {}
        if (i == NOTES) { lost_notes = lost_notes + 1; return 0; }
    }
    Note* n = &b->notes[i];
    n->at = (u16)at; n->len = (u16)len; n->note = (u8)note; n->velocity = (u8)velocity;
    n->born = (u16)b->now; n->gone = 0; n->early = 0;
    n->flags = (u8)(flags & ~USED);
    place(b, n);
    n->flags = (u8)(flags | USED);
    if (i >= b->top) b->top = i + 1;
    return n;
}

static bool any_note(const Loop* b) {
    for (int i = 0; i < b->top; ++i) if (alive(b, &b->notes[i])) return true;
    return false;
}

static void undo(Loop* b) {
    end_edit(b);
    if (b->now <= b->floor) return;
    int bars = b->before[b->now & 255u];
    if (bars) b->bars = bars;
    b->now = b->now - 1u;
    b->changes = b->changes + 1;
}

static void redo(Loop* b) {
    end_edit(b);
    if (b->now >= b->last) return;
    b->now = b->now + 1u;
    int bars = b->before[b->now & 255u];
    if (bars) b->bars = bars * 2;
    b->changes = b->changes + 1;
}

static void double_it(Loop* b) {
    int size = length_of(b), count = 0, room = 0;
    if (b->bars * 2 > BARS_MOST) return;
    for (int i = 0; i < NOTES; ++i) {
        const Note* n = &b->notes[i];
        if (!(n->flags & USED) || (n->gone && n->gone < b->now)) ++room;
        if (alive(b, n) && n->at < size) ++count;
    }
    if (count > room) { lost_notes = lost_notes + 1; return; }
    end_edit(b);
    begin_edit(b);
    b->before[b->now & 255u] = (u8)b->bars;
    for (int i = 0; i < b->top; ++i) if (alive(b, &b->notes[i]) && b->notes[i].at >= size) b->notes[i].gone = (u16)b->now;
    for (int i = 0, top = b->top, from = 0; i < top; ++i) {
        const Note* n = &b->notes[i];
        if (!alive(b, n) || n->at >= size) continue;
        const Note* put = add_note(b, n->at + size, n->note, n->velocity, n->len, n->flags & STRAIGHT, from);
        if (put) from = (int)(put - b->notes) + 1;
    }
    b->bars = b->bars * 2;
    end_edit(b);
}

// ---------------------------------------------------------------- what sounds

static struct { u8 note; u16 left; } sounding[SOUNDING];   // begun by the loop; left 0: a free place
static u8 live[128];                                       // how many keys hold each note down
static volatile u8 strikes[128], struck_with[128];         // how often each was played by hand, and how hard last: for the page

static bool loop_gives_up(u32 note) {                      // within a mask: the loop no longer sounds it; whether it did
    bool did = false;
    for (int i = 0; i < SOUNDING; ++i) if (sounding[i].left && sounding[i].note == note) { sounding[i].left = 0; did = true; }
    return did;
}

static void play(int host, const Note* n) {
    u32 was = mask();
    if (live[n->note]) {                                   // a key holds it: never cut a key off, but strike a drum again
        unmask(was);
        if (host == DRUMS) { sound_end(n->note); sound_begin(n->note, n->velocity); }
        return;
    }
    bool again = loop_gives_up(n->note);
    int i = 0;
    while (i < SOUNDING - 1 && sounding[i].left) ++i;
    u32 cut = sounding[i].left ? sounding[i].note + 1u : 0u;
    sounding[i].note = n->note;
    sounding[i].left = n->len < 1 ? 1 : n->len;
    unmask(was);
    if (cut) sound_end(cut - 1u);
    if (again) sound_end(n->note);
    sound_begin(n->note, n->velocity);
}

static void end_due(bool all) {
    for (int i = 0; i < SOUNDING; ++i) {
        u32 was = mask(), ended = 0;
        if (sounding[i].left && (all || --sounding[i].left == 0)) { sounding[i].left = 0; ended = sounding[i].note + 1u; }
        unmask(was);
        if (ended) sound_end(ended - 1u);
    }
}

// ---------------------------------------------------------------- from the keys to the clock

enum { E_DOWN, E_UP, E_TRIGGER, E_LET_GO, E_ERASE, E_ERASED, E_SET, E_SET_DONE, E_LIFT, E_LIFTED, E_SNAP, E_SNAPPED, E_UNDO, E_REDO, E_REC, E_PLAY, E_STOP, E_TURN };
struct Event { u8 what, a, b, c; };
static Event queue[QUEUE];
static volatile u32 put_at, take_at;

static void tell(int what, int a = 0, int b = 0, int c = 0) {
    u32 was = mask();
    if (put_at - take_at >= (u32)QUEUE) lost_events = lost_events + 1;
    else {
        Event* e = &queue[put_at & (QUEUE - 1)];
        e->what = (u8)what; e->a = (u8)a; e->b = (u8)b; e->c = (u8)c;
        put_at = put_at + 1;
    }
    unmask(was);
}

enum { NOT_HELD, LIVE, ERASING, SETTING, TRIGGERING };
static struct { u8 how, note; } held[2][PLACES];           // from the keys and from MIDI

static void let_go(int source, int at) {
    u32 was = mask();
    int how = held[source][at].how, note = held[source][at].note;
    held[source][at].how = NOT_HELD;
    bool ended = how == LIVE && live[note] && --live[note] == 0;
    unmask(was);
    if (ended) sound_end((u32)note);
    if (how == LIVE) tell(E_UP, source, at);
    else if (how == ERASING) tell(E_ERASED, note);
    else if (how == SETTING) tell(E_SET_DONE, note);
    else if (how == TRIGGERING) tell(E_LET_GO);
}

static bool key_event(int host, bool down, int key, int note, int velocity, bool midi) {                   // whether it was taken
    int at = key + PLACE_OF_KEY, source = midi ? 1 : 0;
    if (at < 0 || at >= PLACES || note < 0 || note > 127) return false;
    Loop* b = &loops[host];
    if (held[source][at].how != NOT_HELD) let_go(source, at);
    if (!down) return true;
    if (!midi) b->base = note - key;
    int how = lifted && on_page ? ERASING : snapping && on_page ? SETTING : !on_page && !b->hold && (b->state == STOPPED || b->by_key) && any_note(b) ? TRIGGERING : LIVE;
    u32 was = mask();
    held[source][at].how = (u8)how;
    held[source][at].note = (u8)note;
    bool again = false;
    if (how == LIVE) { again = loop_gives_up((u32)note) || live[note]; ++live[note]; }
    unmask(was);
    if (how == LIVE) {
        if (again) sound_end((u32)note);
        sound_begin((u32)note, (u32)velocity);
        struck_with[note] = (u8)velocity;
        strikes[note] = (u8)(strikes[note] + 1);
        tell(E_DOWN, note, velocity, (source << 7) | at);
    } else tell(how == ERASING ? E_ERASE : how == SETTING ? E_SET : E_TRIGGER, note);
    return true;
}

// ---------------------------------------------------------------- another pattern

// A pattern as it is kept in a file. The page's side fills `coming` and says READY; the tick alone puts it into the loop,
// when that starts over or at once where nothing plays, and says IN; the page's side then takes note of it. The loop that
// goes must be safe on the disk first: `safe` is the count of changes that is, and a tick does not swap while it is not,
// nor while the page's side copies a loop for a file. So no file ever gets another pattern's notes.
struct Kept { u16 at, len; u8 note, velocity, straight, none; };
struct Pattern { u32 magic, version; int bars, grid, swing, count; Kept notes[NOTES]; };
enum { PATTERN_HEAD = 24 };
enum { COMING_NONE, COMING_READY, COMING_TAKEN, COMING_IN };
static Pattern coming;
static struct { volatile int state, host, at_once, dropped /* the loop that goes is not wanted any more */; volatile u32 changes; } incoming;
static volatile u32 safe[HOSTS];
static volatile int copying;

static void fill_loop(Loop* b, const Pattern* p) {
    for (int i = 0; i < b->top; ++i) b->notes[i].flags = 0;
    b->top = 0;
    b->now = b->floor = b->last = 1;
    b->open = false;
    b->chosen = -1;
    b->bars = limited(p->bars, 1, BARS_MOST);
    b->grid = limited(p->grid, 0, GRIDS - 1);
    b->swing = limited(p->swing, SWING_LEAST, SWING_MOST);
    const Kept* k = p->notes;
    for (int i = 0; i < p->count; ++i, ++k)
        if (k->at < BARS_MOST * BAR && k->note < 128 && k->velocity && k->velocity < 128) add_note(b, k->at, k->note, k->velocity, k->len, k->straight ? STRAIGHT : 0, i);
    end_edit(b);
    b->floor = b->now;                                     // undo does not go back before it
    b->changes = b->changes + 1;
}

// ---------------------------------------------------------------- the clock

static struct { Note* note; u32 since; u16 born; } writing[2][PLACES];                                     // the notes being recorded, by the key that holds them
static struct { bool down, all, done; u32 since; } lift;
static struct { int note; bool done; u32 since; } eraser;  // the key held with lift last; note -1 for none
static u8 erasing[128], setting[128];                      // keys held with lift, and with blue pressed
static int set_note = -1;                                  // the key held with blue last
static int was_on_page;

static void measure(Loop* b, u32 count, int source, int at) {                                               // as long as its key has been held
    Note* n = writing[source][at].note;
    if (!n || !(n->flags & USED) || n->born != writing[source][at].born) return;
    n->len = (u16)limited((int)(count - writing[source][at].since), SHORTEST, length_of(b) - SHORTEST);
}

static void stop_writing(Loop* b, u32 count, int source, int at) { measure(b, count, source, at); writing[source][at].note = 0; }

static void stop_recording(Loop* b, u32 count) {
    b->recording = 0;
    for (int s = 0; s < 2; ++s) for (int i = 0; i < PLACES; ++i) if (writing[s][i].note) stop_writing(b, count, s, i);
    end_edit(b);
}

static void stop(Loop* b, u32 count) {
    if (b->recording) stop_recording(b, count);
    if (b->state == PLAYING) {
        int step = step_of(b), at = 0, pos = place_of(b);
        while (at + step <= pos) at += step;
        b->pos = at;
        end_due(true);
    }
    b->state = STOPPED;
    b->by_key = b->waits = false;
}

static void refresh(Loop* b) { for (int i = 0; i < b->top; ++i) b->notes[i].flags = (u8)(b->notes[i].flags & ~FRESH); }

static void go(Loop* b, bool recording, int from, bool waits = false) {                                   // the unit's clock starts with it, or it waits for the beat of the clock that runs with the tape
    end_edit(b);
    refresh(b);
    b->from = from;
    b->pos = -1;
    b->placed = false;
    b->begun = !waits;
    b->waits = waits;
    b->recording = recording;
    b->state = PLAYING;
    if (!waits) clock_restart();
}

static int start_of(const Loop* b) { return b->placed ? b->pos : 0; }                                       // where play and rec begin

static void freshen(Loop* b, Note* n, int pos) {           // heard just now: not again when the loop gets there
    int ahead = n->eff - pos;
    if (ahead < 0) ahead += length_of(b);
    n->flags = (u8)(ahead < BEAT ? n->flags | FRESH : n->flags & ~FRESH);
}

static struct { Note* note; u32 count; u16 born; } latest[128];                                             // the last hit recorded of each sound

// Two hits of one sound on one line, too far apart for one hit: one was early or late by more than half a step. The one
// that stands nearer to a line beside it goes there: the earlier one back, if that line is free, or this one on to the
// next. Answers the line for this one. One that joins a chord stays on the chord's line.
static int make_room(Loop* b, u32 count, int note, int on, int pos, bool joins) {
    int g = GRID[b->grid], size = length_of(b), here = on >= size ? on - size : on, swing = b->grid & 1 ? STRAIGHT_SWING : b->swing;
    Note* n = latest[note].note;
    u32 gap = count - latest[note].count;
    if (g == 1 || n < b->notes || n >= b->notes + NOTES || n->born != latest[note].born || !alive(b, n)) return on;
    if (n->note != note || n->at != here || gap * 4u < (u32)g || gap > (u32)(2 * g)) return on;
    int before = here >= g ? here - g : here - g + size;
    int back = swung(on, swing) - n->early - (swung(before, swing) + on - g - before), next = swung(on + g, swing) - pos;
    back = back < 0 ? -back : back;
    next = next < 0 ? -next : next;
    bool can_back = back * 3 <= g * (joins ? 3 : 2), can_next = !joins && next * 3 <= g * 2;
    for (int i = 0; can_back && i < b->top; ++i) if (b->notes[i].note == note && b->notes[i].at == before && alive(b, &b->notes[i])) can_back = false;
    if (can_back && (!can_next || back < next)) {
        begin_edit(b);
        n->early = (signed char)limited(n->early - (swung(on, swing) - (swung(before, swing) + on - g - before)), -100, 100);
        n->at = (u16)before;
        place(b, n);
        freshen(b, n, pos);
        return on;
    }
    return can_next ? on + g : on;
}

// A chord is never struck all at once. On the synth the first of its keys chooses the line, and those that come within
// 30 ms of it, or half a step where that is less, go to the same one.
static struct { int on, grid; u32 count; } chord;
static inline int chord_reach(const Loop* b) { int half = GRID[b->grid] >> 1, reach = chord_pulses; return b == &loops[DRUMS] ? 0 : reach < half ? reach : half; }

static bool joins_chord(const Loop* b, u32 count, int note) {
    u32 ago = count - chord.count, reach = (u32)chord_reach(b);
    return reach && ago <= reach && chord.grid == b->grid && !(latest[note].note && count - latest[note].count <= ago);         // a key of it struck again is a new hit
}

static void record(Loop* b, u32 count, int note, int velocity, int source, int at) {
    const bool joins = joins_chord(b, count, note);
    int size = length_of(b), pos = place_of(b), on = make_room(b, count, note, joins ? chord.on : line_near(pos, b->grid, b->swing), pos, joins);
    if (!joins) { chord.on = on; chord.grid = b->grid; chord.count = count; }
    int early = around((b->grid & 1 || b->grid == GRIDS - 1 ? on : swung(on, b->swing)) - pos, size);
    while (on >= size) on -= size;
    for (int i = 0; i < b->top; ++i) {                     // one note of a kind in one place: the new one
        Note* n = &b->notes[i];
        if (alive(b, n) && n->at == on && n->note == note) { take_away(b, n); n->flags = (u8)(n->flags | REPLACED); }
    }
    bool straight = b->grid & 1 || b->grid == GRIDS - 1;   // triplets, and what is off the grid
    Note* n = add_note(b, on, note, velocity, SHORTEST, straight ? STRAIGHT : 0);
    if (!n) return;
    n->early = (signed char)limited(early, -100, 100);
    freshen(b, n, pos);
    latest[note].note = n; latest[note].count = count; latest[note].born = n->born;
    for (int s = 0; s < 2; ++s) for (int i = 0; i < PLACES; ++i) if (writing[s][i].note == n) writing[s][i].note = 0;         // its place was another's
    writing[source][at].note = n;
    writing[source][at].since = count;
    writing[source][at].born = n->born;
}

static int chord_start(const Loop* b, const Note* n) {     // where the chord it was played in begins; those of it that were set down already count from where they were
    int size = length_of(b), reach = chord_reach(b), most = 0;
    for (int i = 0; reach && i < b->top; ++i) {
        const Note* m = &b->notes[i];
        if (m->note == n->note || !alive(b, m) || m->at >= size) continue;
        int ago = around(n->eff - (m->eff - (m->flags & MOVED ? m->early : 0)), size);
        if (ago > most && ago <= reach) most = ago;
    }
    return n->eff >= most ? n->eff - most : n->eff - most + size;
}

// One note onto the grid as it is set now, from where it sounds. Where one of its kind stands already, the nearer stays.
// pos: where the loop is, for a note just heard; -1 when nothing plays.
static void set_down(Loop* b, Note* n, int pos) {
    if (GRID[b->grid] == 1) return;
    const int size = length_of(b), flags = b->grid & 1 ? STRAIGHT : 0;
    int on = line_near(n->eff, b->grid, b->swing), early = (flags ? on : swung(on, b->swing)) - n->eff;
    if (early == 0 && (on >= size ? on - size : on) == n->at) return;
    if (early) {                                           // a chord stays together
        on = line_near(chord_start(b, n), b->grid, b->swing);
        early = around((flags ? on : swung(on, b->swing)) - n->eff, size);
    }
    const int far = early < 0 ? -early : early;
    while (on >= size) on -= size;
    Note* there = 0;
    for (int i = 0; i < b->top; ++i) if (&b->notes[i] != n && b->notes[i].note == n->note && b->notes[i].at == on && alive(b, &b->notes[i])) there = &b->notes[i];
    if (there) {
        int its = b->open && there->flags & MOVED && there->born == b->now ? there->early : 0;
        if ((its < 0 ? -its : its) <= far) { take_away(b, n); n->flags = (u8)(n->flags | REPLACED); return; }
    }
    Note* put = add_note(b, on, n->note, n->velocity, n->len, flags | MOVED);
    if (!put) return;
    put->early = (signed char)limited(early, -100, 100);
    if (there) { take_away(b, there); there->flags = (u8)(there->flags | REPLACED); }
    take_away(b, n);
    n->flags = (u8)(n->flags | REPLACED);
    if (pos >= 0) freshen(b, put, pos);
}

static void set_sound(Loop* b, int note) {                 // all of a sound at once
    int size = length_of(b), count = 0, room = 0;
    for (int i = 0; i < NOTES; ++i) {
        const Note* n = &b->notes[i];
        if (!(n->flags & USED) || (n->gone && n->gone < b->now)) ++room;
        if (alive(b, n) && n->note == note && n->at < size) ++count;
    }
    if (count > room) { lost_notes = lost_notes + 1; return; }
    end_edit(b);
    for (int i = 0, top = b->top; i < top; ++i) if (alive(b, &b->notes[i]) && b->notes[i].note == note && b->notes[i].at < size) set_down(b, &b->notes[i], -1);
    end_edit(b);
}

static void clear_sound(Loop* b, int note) {
    end_edit(b);
    for (int i = 0; i < b->top; ++i) if (alive(b, &b->notes[i]) && b->notes[i].note == note) take_away(b, &b->notes[i]);
    end_edit(b);
    b->cleared = b->cleared + 1;
}

static void black_out(Loop* b, u32 count) {
    stop(b, count);
    end_edit(b);
    for (int i = 0; i < b->top; ++i) if (alive(b, &b->notes[i])) take_away(b, &b->notes[i]);
    end_edit(b);
    b->pos = 0;
    b->placed = false;
    b->blackouts = b->blackouts + 1;
}

static void clear_step(Loop* b, int note) {                // the one note under the playhead
    int size = length_of(b), half = step_of(b) >> 1, far = half + 1;
    Note* best = 0;
    for (int i = 0; i < b->top; ++i) {
        Note* n = &b->notes[i];
        if (!alive(b, n) || n->note != note || n->at >= size) continue;
        int off = n->at - b->pos;
        off = off < 0 ? -off : off;
        if (off > size >> 1) off = size - off;
        if (off < far) { far = off; best = n; }
    }
    end_edit(b);
    if (best) take_away(b, best);
    end_edit(b);
}

static void end_hold() { if (holding.kind != HOLD_NONE) holding.kind = HOLD_NONE; }
static void begin_hold(int kind, int note) { holding.note = note; holding.count = holding.count + 1; holding.kind = kind; }

static void end_lift(Loop* b) {
    lift.down = false;
    eraser.note = -1;
    for (int i = 0; i < 128; ++i) erasing[i] = 0;
    end_hold();
    end_edit(b);
}

static void end_snap(Loop* b) {
    set_note = -1;
    for (int i = 0; i < 128; ++i) setting[i] = 0;
    end_edit(b);
}

static void move_line(Loop* b, int by) {                   // the play line by steps of the grid, round the loop
    if (b->state != STOPPED && b->state != ARMED) return;
    int step = step_of(b), size = length_of(b), at = 0, pos = b->pos;
    while (at + step <= pos) at += step;
    if (by < 0 && at < pos) ++by;                          // from between two lines: first onto the one before
    for (; by > 0; --by) at = at + step >= size ? 0 : at + step;
    for (; by < 0; ++by) at = at == 0 ? size - step : at - step;
    b->pos = at;
    b->placed = true;
}

static void turn(Loop* b, int knob, int by, bool shift) {
    if (knob == 0 && !shift) { move_line(b, by); return; }
    if (knob == 0) b->grid = limited(b->grid + by, 0, GRIDS - 1);
    else if (knob == 1) {
        b->swing = limited(b->swing + by, SWING_LEAST, SWING_MOST);
        for (int i = 0; i < b->top; ++i) place(b, &b->notes[i]);
    } else if (knob == 2 && shift) { if (by > 0) double_it(b); }
    else if (knob == 2) b->bars = limited(b->bars + by, 1, BARS_MOST);
    else if (knob == 3) b->hold = by > 0;
    b->changes = b->changes + 1;
}

static void take(Loop* b, const Event* e, u32 count, u32 ms) {
    switch (e->what) {
    case E_DOWN:
        b->chosen = e->a;
        if (b->state == ARMED) { go(b, true, start_of(b)); record(b, count, e->a, e->b, e->c >> 7, e->c & 127); }
        else if (b->state == PLAYING && b->recording) record(b, count, e->a, e->b, e->c >> 7, e->c & 127);
        else if (b->state == COUNTIN && b->countin >= BAR - BEAT / 2) {      // a little early for the one
            record(b, count, e->a, e->b, e->c >> 7, e->c & 127);
        }
        break;
    case E_UP: stop_writing(b, count, e->a, e->b); break;
    case E_TRIGGER:
        if (b->triggers++ == 0 && b->state == STOPPED) { go(b, false, 0); b->by_key = true; }
        break;
    case E_LET_GO:
        if (b->triggers > 0 && --b->triggers == 0 && b->by_key) { stop(b, count); b->pos = 0; }
        break;
    case E_ERASE:
        if (!lift.down || lift.all) break;
        b->chosen = e->a;
        ++erasing[e->a];
        eraser.note = e->a; eraser.since = ms; eraser.done = false;
        if (b->state != PLAYING) begin_hold(HOLD_SOUND, e->a);
        else for (int i = 0; i < b->top; ++i) {            // pressed a little late: the one just heard goes too
            Note* n = &b->notes[i];
            int ago = b->pos - n->eff;
            if (alive(b, n) && n->note == e->a && ago >= 0 && ago <= 12) take_away(b, n);
        }
        break;
    case E_ERASED:
        if (erasing[e->a]) --erasing[e->a];
        if (eraser.note != e->a) break;
        if (lift.down && b->state != PLAYING && !eraser.done && ms - eraser.since < (u32)TAP_MS) clear_step(b, e->a);
        eraser.note = -1;
        if (holding.kind == HOLD_SOUND) end_hold();
        break;
    case E_SET:
        b->chosen = set_note = e->a;
        ++setting[e->a];
        if (b->state != PLAYING) set_sound(b, e->a);
        else for (int i = 0, top = b->top; i < top; ++i) { // pressed a little late: the one just heard too
            Note* n = &b->notes[i];
            int ago = b->pos - n->eff;
            if (alive(b, n) && n->note == e->a && ago >= 0 && ago <= 12) set_down(b, n, b->pos);
        }
        break;
    case E_SET_DONE:
        if (setting[e->a]) --setting[e->a];
        if (set_note == e->a) set_note = -1;
        break;
    case E_LIFT:
        end_edit(b);
        lift.down = true; lift.all = e->a != 0; lift.done = false; lift.since = ms;
        if (lift.all) begin_hold(HOLD_ALL, -1);
        break;
    case E_LIFTED: end_lift(b); break;
    case E_SNAP: end_edit(b); break;
    case E_SNAPPED: end_snap(b); break;
    case E_UNDO: undo(b); break;
    case E_REDO: redo(b); break;
    case E_REC:
        if (b->state == STOPPED) b->state = ARMED;
        else if (b->state != PLAYING) { b->state = STOPPED; end_edit(b); }
        else if (b->recording) stop_recording(b, count);
        else { end_edit(b); b->recording = 1; }
        break;
    case E_PLAY:
        if (b->state == STOPPED) go(b, false, start_of(b), tape_beat() != TAPE_STILL);
        else if (b->state == ARMED) { end_edit(b); refresh(b); b->state = COUNTIN; b->countin = -1; b->pos = start_of(b); b->waits = tape_beat() != TAPE_STILL; if (!b->waits) clock_restart(); }      // the clock that runs with the tape is left alone
        else stop(b, count);
        break;
    case E_STOP:
        if (b->state == STOPPED) { b->pos = 0; b->placed = false; } else stop(b, count);
        break;
    case E_TURN: turn(b, e->a, (int)e->b - 128, e->c != 0); break;
    }
}

static void left_page(Loop* b, u32 count) {
    end_lift(b);
    end_snap(b);
    if (b->recording) stop_recording(b, count);
    if (b->state == ARMED || b->state == COUNTIN || (b->state == PLAYING && !b->hold && !b->by_key)) stop(b, count);
}

static void take_in(Loop* b, int host, u32 count, bool round) {                                            // the pattern that waits, if its moment has come
    if (incoming.state != COMING_READY || incoming.host != host) return;
    if (b->recording) { stop_recording(b, count); b->changes = b->changes + 1; }                          // what was played so far is kept, in the old one
    const bool goes_on = b->state == PLAYING && !incoming.at_once;
    if (goes_on && !b->waits && !round) return;
    if (!incoming.dropped && b->changes != safe[host]) return;
    u32 was = mask();
    const bool ours = incoming.state == COMING_READY && !copying;
    if (ours) incoming.state = COMING_TAKEN;
    unmask(was);
    if (!ours) return;
    if (!goes_on) { stop(b, count); b->pos = 0; b->placed = false; }
    fill_loop(b, &coming);
    for (int i = 0; i < 128; ++i) latest[i].note = 0;
    if (goes_on && b->pos < 0 && b->from >= length_of(b)) b->from = 0;
    incoming.changes = b->changes;
    incoming.state = COMING_IN;
}

static void click(bool loud) { click_loud = loud; click_count = click_count + 1; }

// One pulse of the clock. `pulse` is the unit's own count, 0 to 47; `jumped`, whether it was set back since the last.
static void tick(int host, u32 count, int pulse, bool jumped) {
    Loop* b = &loops[host];
    u32 ms = clock_ms();
    enabled[host] = 1;
    end_due(false);
    if (was_on_page && !on_page) left_page(b, count);
    was_on_page = on_page;
    int size = length_of(b);
    bool round = false;
    if (b->waits && tape_beat() != TAPE_BETWEEN) b->waits = false;
    if (b->state == COUNTIN && !b->waits) {
        int at = b->countin + 1;
        b->countin = at;
        if (at == 0 || at == BEAT || at == 2 * BEAT || at == 3 * BEAT) click(at == 0);
        if (at >= BAR) {                                   // what came early stays: the edit goes on
            b->state = PLAYING;
            b->recording = 1;
            b->from = b->pos;
            b->pos = -1;
            b->placed = b->begun = false;
        }
    }
    if (b->state == PLAYING && !b->waits) {
        int pos = b->pos < 0 ? b->from : b->pos + 1;
        if (b->begun && (pos < b->from || pos > b->from + 12)) b->begun = false;
        if (jumped && !b->begun) {                         // the tape started, say: onto its beat. The jump that comes of our own start is let be: the unit may go on from 1, or a tick late, and following it would skip the first notes or play them twice
            int near = 0;
            while (near + 24 <= pos) near += 48;
            pos = near + pulse;
        }
        if (jumped) b->begun = false;
        if (pos >= size) {
            while (pos >= size) pos -= size;
            round = true;
            if (b->recording) end_edit(b);                 // the next time round can be undone by itself
        }
        b->pos = pos;
    } else if (b->pos >= size) b->pos = 0;
    take_in(b, host, count, round);
    size = length_of(b);
    for (;;) {
        u32 was = mask();
        bool some = take_at != put_at;
        Event e = { 0, 0, 0, 0 };
        if (some) {
            const Event* from = &queue[take_at & (QUEUE - 1)];
            e.what = from->what; e.a = from->a; e.b = from->b; e.c = from->c;
            take_at = take_at + 1;
        }
        unmask(was);
        if (!some) break;
        take(b, &e, count, ms);
    }
    if (lift.down && lift.all && !lift.done && ms - lift.since >= (u32)HOLD_MS) { lift.done = true; black_out(b, count); end_hold(); }
    if (lift.down && !lift.all && eraser.note >= 0 && !eraser.done && b->state != PLAYING && holding.kind == HOLD_SOUND && ms - eraser.since >= (u32)HOLD_MS) {
        eraser.done = true;
        clear_sound(b, eraser.note);
        end_hold();
    }
    if (b->state != PLAYING || b->pos < 0) return;
    if (b->recording) for (int at = 0, n = 0; at <= b->pos; at += BEAT, ++n) if (at == b->pos) click(!(n & 3));              // the metronome, always while recording
    if (b->recording && host != DRUMS) for (int s = 0; s < 2; ++s) for (int i = 0; i < PLACES; ++i) if (writing[s][i].note) measure(b, count, s, i);         // the page shows it growing
    for (int i = 0, top = b->top, pos = b->pos; i < top; ++i) {
        Note* n = &b->notes[i];
        if (n->eff != pos || !alive(b, n)) continue;
        if (erasing[n->note]) take_away(b, n);
        else {
            if (n->flags & FRESH) n->flags = (u8)(n->flags & ~FRESH);
            else play(host, n);
            if (setting[n->note] && n->at < size) set_down(b, n, pos);
        }
    }
}

// Switched on, or to be silent: another sequencer, another instrument. The base ends what still sounds.
static void run(int host) {
    u32 was = mask();
    Loop* b = &loops[host];
    b->state = STOPPED;
    b->recording = 0;
    b->by_key = b->open = b->placed = b->begun = b->waits = false;
    b->triggers = 0;
    b->pos = place_of(b);
    take_at = put_at;
    chord.grid = -1;                                       // the unit counts from 0 again
    lift.down = false;
    lifted = lifted_all = snapping = 0;
    set_note = -1;
    eraser.note = -1;
    holding.kind = HOLD_NONE;
    for (int i = 0; i < SOUNDING; ++i) sounding[i].left = 0;
    for (int i = 0; i < 128; ++i) live[i] = erasing[i] = setting[i] = 0;
    for (int s = 0; s < 2; ++s) for (int i = 0; i < PLACES; ++i) { held[s][i].how = NOT_HELD; writing[s][i].note = 0; }
    unmask(was);
}

}  // namespace blackout
