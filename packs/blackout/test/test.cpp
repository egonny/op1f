// Plays blackout.cpp on a pretend unit and checks what it does.   sh test/run.sh
#include <cmath>
#include "unit.h"
using namespace unit;

static int wrong, checks;
static void check(bool good, const char* what) { ++checks; if (!good) { ++wrong; printf("WRONG: %s\n", what); } }

static Loop& L = loops[0];
static std::vector<int> birds(int note = -1) {             // where the notes stand, in order
    std::vector<int> v;
    for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && (note < 0 || L.notes[i].note == note)) v.push_back(L.notes[i].at);
    std::sort(v.begin(), v.end());
    return v;
}
typedef std::vector<int> V;
static std::vector<double> heard(int note, size_t from) { std::vector<double> v; for (size_t i = from; i < sounds.size(); ++i) if (sounds[i].on && sounds[i].note == note) v.push_back(sounds[i].ms); return v; }
static void to_pos(int pos) { for (int i = 0; i < 20000 && L.pos != pos; ++i) pass(1); }
static bool near(double a, double b, double by = 6) { return a - b < by && b - a < by; }
static bool silent() { for (int n : playing_now) if (n) return false; return true; }
static void fresh() {                                      // an empty two bars, stopped
    if (L.state != STOPPED) tap(34);
    while (L.state != STOPPED) tap(35);
    down(38); down(10); pass(2200); lift_up(10); lift_up(38); pass(2700);
    if (browsing) shut();
    L.bars = 2; L.grid = GRID_FIRST; L.hold = 1; L.swing = 50;
    show_page(true); pass(50);
}

static void back() { down(38); tap(36); lift_up(38); pass(10); }                                           // undo
static void again() { down(38); tap(37); lift_up(38); pass(10); }                                          // redo
static void grid(int by) { down(38); turn(0, by); lift_up(38); }

static void recording() {
    check(L.state == STOPPED && L.bars == 2 && L.grid == 4, "starts stopped, two bars, sixteenths");
    tap(33);
    check(L.state == ARMED, "rec arms");
    pass(700);
    check(L.state == ARMED, "and waits");
    size_t from = sounds.size();
    double t0 = now_us / 1000;
    hit(0);                                                // starts at once: 1.1.1
    check(L.state == PLAYING && L.recording, "the first key starts recording");
    pass(440); hit(4);                                     // 500 ms after: a beat, exactly
    pass(500 - 60 + 35); hit(0);                           // 35 ms late for beat 3
    check(birds(53) == V({ 0, 192 }) && birds(57) == V({ 96 }), "notes land on the grid");
    to_pos(700);
    check(heard(53, from).size() == 2 && heard(57, from).size() == 1, "nothing sounds twice in the pass it was played in");
    from = sounds.size();
    to_pos(10); to_pos(700);
    std::vector<double> a = heard(53, from), b = heard(57, from);
    check(a.size() == 2 && b.size() == 1 && near(a[1] - a[0], 1000) && near(b[0] - a[0], 500), "it goes round on the grid");
    check(near(std::fmod(a[0] - t0, 4000), 0, 12) || near(std::fmod(a[0] - t0, 4000), 4000, 12), "and the loop is four seconds from the first key");
    tap(33);
    check(L.state == PLAYING && !L.recording, "rec again ends recording, the loop goes on");
    hit(7);
    check(birds(60).empty(), "a key played then is only heard");
    tap(33);
    to_pos(280); hit(7);                                   // 8 pulses early for 288
    check(birds(60) == V({ 288 }), "overdub, a little early");
    from = sounds.size();
    to_pos(300);
    check(heard(60, from).empty(), "the one played early is not heard again at once");
    to_pos(760);
    hit(9);                                                // 8 pulses before the end: the one
    check(birds(62) == V({ 0 }), "just before the end belongs to 1.1.1");
    from = sounds.size();
    pass(300);
    check(heard(62, from).empty(), "and is not doubled there");
    to_pos(700); from = sounds.size(); to_pos(20);
    check(heard(62, from).size() == 1, "but is heard the next time round");
    tap(34);
    check(L.state == STOPPED && !L.recording && silent(), "play stops, and nothing sounds on");
    tap(35);
    check(L.pos == 0, "stop goes to the start");
}

static void undoing() {
    size_t all = birds().size();
    tap(34); tap(33);
    to_pos(100); hit(12); to_pos(200); hit(12);
    to_pos(50);
    to_pos(100); hit(14);
    tap(33);
    check(birds().size() == all + 3, "two passes recorded");
    back();
    check(birds().size() == all + 2 && birds(67).empty(), "shift and left take the last pass back");
    back();
    check(birds().size() == all, "and the one before");
    again(); again();
    check(birds().size() == all + 3, "shift and right put both back");
    back();
    tap(33); to_pos(300); hit(16); tap(33);
    size_t n = birds().size();
    again();
    check(birds().size() == n && birds(67).empty(), "after something new there is nothing to put back");
    tap(35);
    check(silent(), "stopped is silent");
}

static void erasing_() {
    fresh();
    tap(33); hit(0); for (int i = 1; i < 8; ++i) { to_pos(i * 96); hit(0); if (i == 3) hit(5); }
    tap(33);
    check(birds(53).size() == 8, "eight on one wire");
    to_pos(180); down(10); pass(20); note(true, 0); 
    to_pos(400);
    note(false, 0); lift_up(10); pass(20);
    check(birds(53) == V({ 0, 96, 480, 576, 672 }) , "lift and a key erase it while it passes");
    check(birds(58).size() == 1, "and no other sound");
    back();
    check(birds(53).size() == 8, "one lift brings the whole sweep back");
    size_t from = sounds.size();
    to_pos(180); down(10); pass(10); hit(0, 150); lift_up(10);
    check(heard(53, from).size() <= 8, "the key with lift makes no sound of its own");
    back();
    tap(35); tap(35);
    // stopped: a tap takes one
    check(input(OP1F_DOWN, 37) == 0 && input(OP1F_UP, 37) == 0, "the arrows alone are the unit's"); turn(0, 4);
    check(L.pos == 96, "four clicks of blue: a beat");
    down(10); pass(50); hit(0, 100); pass(20); lift_up(10); pass(20);
    check(birds(53).size() == 7 && birds(53)[1] == 192, "stopped, a tap takes the one under the playhead");
    down(10); pass(50); hit(0, 1420); pass(20); lift_up(10); pass(20);
    check(birds(53).size() == 7, "let go halfway, nothing changes");
    down(10); pass(50); hit(0, 1580); pass(20); lift_up(10); pass(20);
    check(birds(53).empty() && birds(58).size() == 1, "held a second and a half, the sound is gone from the loop");
    back();
    check(birds(53).size() == 7, "and lift brings it back");
    // everything
    tap(34); pass(500);
    down(38); down(10); pass(1420); lift_up(10); lift_up(38); pass(20);
    check(birds().size() == 8 && L.state == PLAYING, "let go early, it all stays and plays on");
    down(38); down(10); pass(1580);
    check(birds().empty() && L.state == STOPPED && L.pos == 0, "blackout: empty, stopped, at the start");
    int flying = 0;
    for (auto& f : scene.flights) flying += f.on;
    check(flying == 8, "and the birds fly off");
    pass(950);
    check(!scene.dark && blackout::power == 16, "the lights are back within a second");
    check(!scene.items[blackout::AT_TAG].kind, "and the erase tag does not come back with them, keys still held");
    lift_up(10); lift_up(38); pass(20);
    check(birds().empty(), "letting go of it undoes nothing");
    pass(2600); back();
    check(birds().size() == 8, "a lift brings it all back");
    check(silent(), "silent");
}

static void counting_in() {
    fresh();
    unsigned c = click_count;
    tap(33); tap(34);
    check(L.state == COUNTIN, "rec, play: counts in");
    pass(1950 - 40);                                       // a little before the one
    check(click_count - c == 4, "four clicks");
    hit(3);
    check(L.state == PLAYING && L.recording && birds(56) == V({ 0 }), "a key just before the one is on the one");
    size_t from = sounds.size();
    pass(300);
    check(heard(56, from).empty(), "and sounds once");
    to_pos(700); check(click_count - c == 12, "the metronome goes on while recording");
    to_pos(5); to_pos(700); check(click_count - c == 20, "in every pass, not only the first");
    tap(33); c = click_count; to_pos(5); to_pos(700); check(click_count == c, "and is silent when only playing");
    tap(33); to_pos(5); to_pos(700); check(click_count - c >= 8, "and there again for an overdub");
    tap(35); tap(35); c = click_count; tap(33); hit(0); to_pos(100); check(click_count - c == 2, "and when a key starts the recording, from its first beat");
    int l[64], r[64]; long most = 0;
    Op1fBlock k = {}; k.bytes = 36; k.frames = 64; k.left = l; k.right = r;
    click_count = click_count + 1;
    for (int i = 0; i < 40; ++i) { for (int j = 0; j < 64; ++j) l[j] = r[j] = 0; blackout_click(&k); for (int j = 0; j < 64; ++j) most = std::max(most, labs((long)l[j])); }
    check(most > 40000000 && most < 400000000, "the click is there and not loud");
    for (int j = 0; j < 64; ++j) l[j] = r[j] = 0;
    for (int i = 0; i < 400; ++i) blackout_click(&k);
    for (int j = 0; j < 64; ++j) l[j] = r[j] = 0;
    blackout_click(&k); long left = 0; for (int j = 0; j < 64; ++j) left = std::max(left, labs((long)l[j]));
    check(left == 0, "and ends");
}

static void lengths() {
    fresh();
    turn(2, -1); check(L.bars == 1, "grey: one bar");
    tap(33); hit(0); to_pos(191); hit(2); tap(33);
    check(birds() == V({ 0, 192 }), "a loop of one bar");
    down(38); turn(2, 2); check(L.bars == 1, "two clicks with shift do not double yet");
    turn(2, 1); check(L.bars == 2 && birds() == V({ 0, 192, 384, 576 }), "the third doubles, notes and all");
    turn(2, 4); check(L.bars == 2, "and only once until shift is let go");
    lift_up(38);
    back(); check(L.bars == 1 && birds() == V({ 0, 192 }), "lift undoes the doubling");
    again(); check(L.bars == 2 && birds().size() == 4, "drop does it again");
    turn(2, 6); check(L.bars == 8, "to eight bars");
    turn(2, 3); check(L.bars == 8, "and no more");
    down(38); turn(2, 5); lift_up(38); check(L.bars == 8, "eight cannot be doubled");
    turn(2, -7); check(L.bars == 1 && birds().size() == 4, "shorter: what lies behind is kept");
    turn(2, 1); check(L.bars == 2, "and there when it is longer again");
    tap(35);
}

static void grids() {
    struct { int grid, played, stands; } T[] = { { 0, 60, 96 }, { 1, 70, 64 }, { 2, 60, 48 }, { 3, 60, 64 }, { 4, 60, 72 }, { 5, 70, 64 }, { 6, 63, 60 }, { 7, 65, 64 }, { 8, 65, 65 } };
    for (auto& t : T) {
        fresh();
        grid(-8); grid(t.grid);
        check(L.grid == t.grid, "shift and blue set the grid");
        tap(33); hit(0, 20); to_pos(t.played); hit(1, 20);
        V v = birds(54);
        bool good = v.size() == 1 && abs(v[0] - t.stands) <= (t.grid == 8 ? 1 : 0);
        if (!good) printf("  grid %d: played at %d stands at %d, not %d\n", t.grid, t.played, v.empty() ? -1 : v[0], t.stands);
        check(good, "a note goes to the nearest line of its grid");
    }
    fresh();
    tap(33); hit(0); to_pos(24); hit(1); tap(33);
    turn(1, 25);
    check(L.swing == 75, "swing to 75");
    turn(1, 9); check(L.swing == 80, "and 80 at most, as in pattern"); turn(1, -5);
    int eff = -1; for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && L.notes[i].note == 54) eff = L.notes[i].eff;
    check(eff == 36, "the off sixteenth three quarters into its eighth");
    turn(1, -25);
    for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && L.notes[i].note == 54) eff = L.notes[i].eff;
    check(eff == 24, "and straight again");
    turn(1, -25);
    for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && L.notes[i].note == 54) eff = L.notes[i].eff;
    check(L.swing == 25 && eff == 12, "below 50 it comes early");
    turn(1, -9); check(L.swing == 20, "down to 20"); turn(1, 5);
    size_t from = sounds.size(); to_pos(700); to_pos(5); from = sounds.size(); to_pos(60);
    check(heard(54, from).size() == 1, "and is heard once a round there");
    turn(1, 25);
    tap(35);
}

static void lengths_of_notes() {
    fresh();
    tap(33); hit(0, 490); to_pos(300); tap(33);
    size_t from = sounds.size();
    to_pos(200);
    double on = -1, off = -1;
    for (size_t i = from; i < sounds.size(); ++i) if (sounds[i].note == 53) { if (sounds[i].on) on = sounds[i].ms; else off = sounds[i].ms; }
    check(near(off - on, 490, 12), "a note is as long as it was held");
    tap(35);
}

static void leaving() {
    fresh();
    tap(33); hit(0); to_pos(96); hit(1); tap(33);
    show_page(false); pass(300);
    check(L.state == PLAYING, "hold on: it plays on under another page");
    show_page(true); pass(100);
    turn(3, -2); check(L.hold, "turning orange does nothing"); tap(64); check(!L.hold, "a press of it: hold off");
    turn(3, 2); check(!L.hold, "nor does it turn it on");
    show_page(false); pass(100);
    check(L.state == STOPPED && silent(), "hold off: it stops when its page goes");
    size_t from = sounds.size();
    note(true, 12); pass(700);
    check(L.state == PLAYING && heard(53, from).size() == 1 && heard(65, from).empty(), "a key starts it from the top, and is not heard itself");
    note(true, 14); pass(100); note(false, 12); pass(100);
    check(L.state == PLAYING, "as long as one is held");
    note(false, 14); pass(50);
    check(L.state == STOPPED && silent(), "and it stops with the last");
    show_page(true); pass(100); tap(64); check(L.hold, "and another: on");
    tap(34); tap(33); show_page(false); pass(50);
    check(L.state == PLAYING && !L.recording, "recording ends with the page");
    show_page(true); pass(50); tap(35);
}

static bool says_full() { return scene.items[blackout::AT_TAG].kind && scene.items[blackout::AT_TAG].colour == blackout::packed(blackout::RED); }
static void many() {
    fresh();
    grid(8);                                            // free: every pulse is a place
    tap(33);
    srand(3);
    unsigned lost = lost_notes;
    int put = 0;
    bool early = false;
    while (put < 3000 && lost_notes == lost) { hit(rand() % 24, 4 + rand() % 12, 20 + rand() % 107); ++put; early |= lost_notes == lost && says_full(); pass(rand() % 20); }
    pass(40);
    printf("  %zu notes in the loop when it was full, after %d keys\n", birds().size(), put);
    check(birds().size() > 900 && birds().size() <= 1024 && lost_notes > lost, "the loop fills; what the last pass replaced keeps its place for undo");
    check(!early && says_full(), "LOOP FULL when a note finds no room, and not before");
    FILE* f = fopen("full.rgb", "wb"); to_wire(f, scene.picture); fclose(f);
    down(10); pass(40); check(!says_full(), "the erase tag goes before it"); lift_up(10);
    tap(33); pass(1700);
    check(!says_full(), "and it goes away");
    size_t had = birds().size();
    down(38); turn(2, 3); lift_up(38); pass(20);
    check(L.bars == 2 && birds().size() == had && says_full(), "a loop too full to double stays as it is, and says so");
    for (int i = 0; i < 24; ++i) note(false, i);
    tap(35); tap(35); pass(300);
    check(silent(), "silent after many");
    pass(4000);
    check(files["loops/SYNTH 01.synth"].size() == 24 + had * 8, "a full loop is saved");
    restart();
    check(birds().size() == had, "and comes back whole");
    turn(2, 6); tap(34); pass(5000);
    down(10); pass(20); note(true, 3); pass(4000); note(false, 3); lift_up(10);
    down(38); down(10); pass(2300); lift_up(10); lift_up(38); pass(4000);
    check(birds().empty(), "and all gone");
    fresh();
    for (int i = 0; i < 512; ++i) add_note(&L, (i * 3) % 768, 53 + i % 24, 100, 12, 0, i);
    end_edit(&L);
    lost = lost_notes;
    down(38); turn(2, 3); lift_up(38);
    check(L.bars == 4 && birds().size() == 1024 && lost_notes == lost, "512 notes double to 1024");
    back(); check(L.bars == 2 && birds().size() == 512, "and back");
    // the drums have as many of their own
    Loop* D = &loops[1];
    auto drums = [&] { int n = 0; for (int i = 0; i < D->top; ++i) n += alive(D, &D->notes[i]); return n; };
    redo(&L);
    for (int i = 0; i < 1024; ++i) add_note(D, i % 768, 40 + i / 768, 100, 12, 0, i);
    end_edit(D);
    check(drums() == 1024 && birds().size() == 1024 && lost_notes == lost, "1024 each, at the same time");
    add_note(D, 5, 70, 100, 12, 0); end_edit(D);
    check(lost_notes == lost + 1 && birds().size() == 1024, "one more finds no room");
    clear_sound(D, 40); check(drums() == 256 && birds().size() == 1024, "clearing the drums leaves the synth's alone");
    undo(D); check(drums() == 1024 && birds().size() == 1024, "and undo is each one's own");
    pass(3200);
    restart();
    check(drums() == 1024 && birds().size() == 1024, "both full loops are kept and come back");
    blackout_shown(1, OP1F_SHOWN_UP); pass(200); blackout_shown(0, OP1F_SHOWN_UP); pass(200);
    black_out(D, 0); check(drums() == 0 && birds().size() == 1024, "the drums emptied");
}

static void anything() {                                   // hands all over it, for a long time
    fresh();
    srand(11);
    const int keys[] = { 10, 11, 33, 34, 35, 36, 37, 38, 64, 61, 33, 34, 11, 38, 6, 7, 8, 9 };
    std::map<int, bool> is_down; bool n_down[24] = {};
    for (int i = 0; i < 9000; ++i) {
        int what = rand() % 10;
        if (what < 4) { int k = rand() % 24; n_down[k] = !n_down[k]; note(n_down[k], k, 1 + rand() % 127, 53 + 12 * (rand() % 3 - 1)); }
        else if (what < 7) { int k = keys[rand() % 18]; if (is_down[k]) lift_up(k); else down(k); is_down[k] = !is_down[k]; }
        else if (what < 9) turn(rand() % 4, rand() % 5 - 2);
        else if (rand() % 8 == 0) show_page(!up);
        if (rand() % 200 == 0) jumped = 1, pulse = 0;
        pass(rand() % 60 + (rand() % 40 == 0 ? 2500 : 0));
        if (L.pos < -1 || L.pos >= BARS_MOST * BAR || L.bars < 1 || L.bars > 8) { check(false, "the loop's numbers stay in bounds"); break; }
    }
    for (int k = 0; k < 24; ++k) if (n_down[k]) note(false, k);
    for (auto& k : is_down) if (k.second) lift_up(k.first);
    show_page(true); pass(100);
    while (L.state != STOPPED) tap(35);
    pass(3000);
    check(silent(), "nothing hangs after anything at all");
}

static void keeping() {
    fresh(); hit(0); pass(4000);                           // the octave and HOLD, which have a file of their own, are written
    grid(2); turn(1, 8); turn(2, 2);
    tap(33); hit(0, 200); to_pos(300); hit(4, 100, 45); to_pos(1000); hit(9);
    unsigned w = writes;
    pass(4000);
    check(writes == w, "never written while recording");
    tap(35);
    disk = 1; pass(5000); check(writes == w, "nor in the disk mode");
    disk = 0; pass(100); check(writes == w + 1, "written when it is over");
    pass(10000); check(writes == w + 1, "and once");
    std::vector<Note> before;
    for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i])) before.push_back(L.notes[i]);
    int bars = L.bars, grid = L.grid, swing = L.swing;
    restart();
    std::vector<Note> after;
    for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i])) after.push_back(L.notes[i]);
    bool same = before.size() == after.size() && before.size() == 3;
    for (size_t i = 0; same && i < before.size(); ++i) same = before[i].at == after[i].at && before[i].eff == after[i].eff && before[i].len == after[i].len && before[i].note == after[i].note && before[i].velocity == after[i].velocity;
    check(same && L.bars == bars && L.grid == grid && L.swing == swing, "the loop is there after switching off and on");
    back(); check(birds().size() == 3, "and lift does not take it away");
    const std::string file = "loops/" + std::string(kept.name[0]) + ".synth";
    files[file].resize(45); const std::string broken = files[file];
    restart(); check(birds().empty() && L.bars == 2, "a broken file is not taken");
    hit(0); tap(33); hit(0); tap(35); pass(4000); check(files[file] == broken && kept.name[0][0], "nor written over");
    files.clear(); restart();
}

static void restart_in_octave() {                          // the small keyboard after switching off and on, before any key
    auto lit_key = [](int k) { return scene.items[blackout::AT_KEYS + 6 + k].kind != 0; };
    auto off_and_on = [] { restart(); };
    for (int first : { 29, 53, 77, 101, 5 }) for (int hold = 0; hold < 2; ++hold) {
        fresh(); L.hold = hold;
        tap(33); note(true, 2, 100, first); pass(50); note(false, 2, 0, first); tap(35); pass(4000);
        off_and_on();
        check(L.base == first && lit_key(2) && !lit_key(3) && L.hold == hold && birds(first + 2).size() == 1, "after a restart its keys are lit, whatever the octave");
        tap(34); pass(60); check(lit_key(2), "and when it plays"); tap(35);
    }
    fresh(); note(true, 0, 100, 53); pass(30); note(false, 0, 0, 53); pass(4000);
    unsigned w = writes;
    blackout_octave(0, 1); pass(4000); check(writes == w + 1, "an octave key alone is kept too");
    off_and_on(); check(L.base == 65, "and there after a restart");
    fresh(); add_note(&L, 0, 70, 100, 24, 0); L.changes = L.changes + 1; end_edit(&L); pass(4000);
    files.clear();                                         // as the versions before the patterns wrote it
    int old[12] = { 0x4b434c42, 1, 2, 4, 50, 1, 3, 4, 50, 1, 1, 0 }; const Kept one = { 0, 24, 70, 100, 0, 0 };
    files["blackout.bin"] = std::string((const char*)old, sizeof old) + std::string((const char*)&one, sizeof one);
    off_and_on(); check(loops[1].bars == 3, "the drums' too");
    check(L.base == 53 && L.hold == 1 && birds(70).size() == 1, "a file from before is taken as it was");
    pass(4000); check(files.count("loops/SYNTH 01.synth") && files.count("loops/DRUM 01.drum") && files.count("blackout.bin"), "and becomes the first patterns, itself left alone");
    w = writes; note(true, 0, 100, 65); pass(30); note(false, 0, 0, 65); pass(4000);
    check(writes == w + 1, "and one key is enough for it to be kept from then on");
    off_and_on(); check(L.base == 65 && birds(70).size() == 1, "with the loop");
    note(true, 0, 100, 53); pass(30); note(false, 0, 0, 53); fresh();
}

// ---- the patterns and their browser

static void open_it() { down(38); tap(11); lift_up(38); pass(40); }                                       // shift + drop
static void copy_it() { down(38); tap(8); lift_up(38); pass(40); }                                        // shift + T3
static std::string name_at() { return book.count ? book.names[book.at] : ""; }
static size_t notes_in(const char* name) { auto at = files.find("loops/" + std::string(name) + ".synth"); return at == files.end() ? 9999 : (at->second.size() - 24) / 8; }
static void put_in(V at, int note = 60) { for (int p : at) add_note(&L, p, note, 100, 12, 0); end_edit(&L); }
static void clean() { while (L.state != STOPPED) tap(35); tap(35); files.clear(); restart(); L.changes = L.changes + 1; }

static void all_four() { for (int k : { 6, 7, 8, 9 }) { down(k); pass(20); } for (int k : { 6, 7, 8, 9 }) lift_up(k); pass(60); }

static void leaf_out(const char* name) { pass(40); dump_leaf(name); FILE* f = fopen((std::string(name) + ".rgb").c_str(), "wb"); to_wire(f, scene.picture); fclose(f); }
static std::string leaf_word(const char* part) { return leaf_parts[part].text; }
static std::string edited() { std::string s = book.edit; while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
static std::string leaf_name(int row) { char id[16]; snprintf(id, sizeof id, "book_row%d", row + 1); std::string s = leaf_parts[id].text; while (!s.empty() && s.back() == ' ') s.pop_back(); return s; }
static bool inks(const char* part, int which) { return leaf_parts[part].ink == (0xff000000u | (unsigned)(which + 1)); }

static void patterns() {
    clean(); put_in({ 0, 96 });
    open_it();
    check(browsing == LIST && name_at() == "SYNTH 01" && notes_in("SYNTH 01") == 2, "shift + drop opens the list, and the loop is in it");
    leaf_out("book");
    { int bare = 0;                                        // a placeholder nobody wrote to is drawn as the stroke it is
      for (size_t at = 0; (at = leaf_svg.find("<g id=\"", at)) != std::string::npos; ++at) {
          const size_t from = at + 7, to = leaf_svg.find('"', from);
          if (leaf_svg.compare(to, 26, "\"><path fill=\"none\" stroke") || leaf_svg.compare(leaf_svg.find("stroke-width", to), 18, "stroke-width=\"1.3\"")) continue;
          const std::string id = leaf_svg.substr(from, to - from);
          bare += !leaf_parts.count(id) || leaf_parts[id].align == 9;
      }
      check(!bare, "no text's placeholder is left standing"); }
    check(stands && leaf_name(0) == "SYNTH 01" && leaf_name(1) == "" && leaf_word("book_head") == "" && leaf_word("t1text") == "LOAD" && leaf_word("t2text") == "NAME" && leaf_word("book_whose") == "SYNTH PATTERNS" && leaf_word("t3text") == "NEW" && leaf_word("book_length") == "2 BARS" && !leaf_parts["book_red"].on, "the page says what is in the list");
    check(inks("t1bg", INK_OFF_BLUE) && inks("t2bg", INK_BROWN) && inks("t3bg", INK_GREY) && inks("t4bg", INK_RED) && inks("t1text", INK_DARK_GREY) && inks("t2text", INK_LIGHT_GREY) && inks("t3text", INK_BLACK), "the buttons in the unit's colours; what is loaded cannot be loaded");
    check(inks("book_row1", INK_LIGHT_GREY) && inks("book_row2", INK_LIGHT_BLUE) && inks("book_here_f", INK_OFF_BLUE) && inks("book_head", INK_LIGHT_GREY) && leaf_parts["t1"].on && !leaf_parts["icon_play"].on && !leaf_parts["icon_right"].on, "so the list, and nothing else of the unit's picture shows");
    check(!leaf_parts["book_bar"].on, "nothing to scroll to: no bar");
    down(38); pass(40); check(leaf_word("t3text") == "COPY", "with shift the third key copies"); lift_up(38); pass(40);
    pass(500); unsigned whole = 0; for (int i = 0; i < 20; ++i) { pass(17); whole += whole_left > 0; } check(!whole, "nothing is drawn again while nothing changes");
    open_it(); check(browsing == SHUT && !stands, "and closes it");
    tap(11); pass(40); check(browsing == SHUT, "drop alone does nothing");
    open_it(); show_page(false); pass(40); show_page(true); pass(40); check(browsing == SHUT, "another page closes it");

    open_it(); tap(8); pass(60);
    check(browsing == LIST && name_at() == "SYNTH 02" && birds().empty() && !strcmp(kept.name[0], "SYNTH 02") && notes_in("SYNTH 01") == 2, "T3: a new, empty one, the old one kept");
    put_in({ 0, 48, 96, 144 }); pass(4000);
    check(notes_in("SYNTH 02") == 4 && notes_in("SYNTH 01") == 2, "what is played now goes into the new one");
    turn(1, 1); turn(1, -1); pass(20); check(name_at() == "SYNTH 02", "ochre does nothing in the list"); turn(0, -1); pass(20); check(name_at() == "SYNTH 01" && chosen.count == 2, "blue chooses, and shows it");
    tap(6); pass(60);
    check(browsing == SHUT && birds() == V({ 0, 96 }) && !strcmp(kept.name[0], "SYNTH 01"), "T1 loads it and closes the list");
    back(); check(birds().size() == 2, "undo does not go back into the other one");
    put_in({ 200 }); open_it(); turn(0, 1); down(61); pass(60);
    check(birds().size() == 4 && notes_in("SYNTH 01") == 3, "blue pressed loads too, and what was just changed is saved first");
    { const V was = birds(); hit(3, 30); check(!blackout::snapping && birds() == was, "blue still held from loading does not snap to the grid"); lift_up(61); pass(20); }

    open_it(); copy_it();
    check(browsing == LIST && name_at() == "SYNTH 03" && !strcmp(kept.name[0], "SYNTH 03") && notes_in("SYNTH 03") == 4 && birds().size() == 4, "shift + T3 copies the loop and goes on in the copy");
    put_in({ 300 }); pass(4000); check(notes_in("SYNTH 03") == 5 && notes_in("SYNTH 02") == 4, "the original stays as it was");
    turn(0, -5); copy_it(); pass(60);
    check(name_at() == "SYNTH 04" && birds().size() == 3 && !strcmp(kept.name[0], "SYNTH 04") && notes_in("SYNTH 03") == 5, "a copy of another one is loaded");
    down(38); pass(40); leaf_out("copy"); lift_up(38);
    open_it(); restart();
    check(birds().size() == 3 && !strcmp(kept.name[0], "SYNTH 04"), "after switching off and on it is still in that one");

    // names
    open_it(); tap(7); check(browsing == NAMING, "T2: a name");
    turn(0, 3); turn(1, 1); pass(20); check(!strncmp(book.edit, "SYNUH 04", 8), "blue moves, ochre turns the letter");
    tap(9); check(!strncmp(book.edit, "SYNH 04 ", 8), "T4 takes a letter out");
    tap(7); check(book.cursor == 4, "T2 goes on"); leaf_out("name");
    check(leaf_name(3) == edited() && leaf_name(0) == "SYNTH 01" && leaf_parts["book_cursor"].m[6] == 11 * 1024 + 4 * 15053 && leaf_parts["book_cursor"].m[7] == (41 + 3 * 22) * 1024 && !leaf_parts["book_here"].on, "the name is changed in its row, and the box stands at the fifth letter");
    { int on = 0; for (int i = 0; i < 100; ++i) { pass(20); on += leaf_parts["book_cursor"].on; } check(on > 40 && on < 60, "the box blinks"); }
    tap(8); check(browsing == LIST && name_at() == "SYNTH 04" && files.count("loops/SYNTH 04.synth"), "T3: as it was");
    tap(62); check(browsing == NAMING, "ochre pressed too"); turn(0, 20); check(book.cursor == 8, "one past the last letter, no further"); turn(1, 2); tap(6); pass(40);
    check(browsing == LIST && name_at() == "SYNTH 04B" && notes_in("SYNTH 04B") == 3 && notes_in("SYNTH 04") == 9999 && !strcmp(kept.name[0], "SYNTH 04B"), "OK renames the file and the loop's");
    tap(7); turn(0, 20); tap(9); turn(0, -1); turn(1, -1); tap(6); pass(40);
    check(browsing == NAMING && notes_in("SYNTH 03") == 5 && notes_in("SYNTH 04B") == 3, "a name in use is not taken"); tap(8);
    tap(7); for (int i = 0; i < 12; ++i) tap(9); tap(6); pass(40); check(browsing == LIST && name_at() == "SYNTH 04B", "nor an empty one");
    tap(7); turn(0, 20); for (int i = 0; i < 12; ++i) { turn(1, 1); tap(7); } tap(6); pass(40); check(name_at().size() == 12, "twelve letters at most");

    // deleting
    turn(0, -9); tap(9); check(browsing == ASKING && files.count("loops/SYNTH 01.synth"), "T4 asks first");
    leaf_out("ask");
    down(7); pass(40); check(book.pressed == 2u && leaf_parts["book_down2"].on && !leaf_parts["book_down1"].on && leaf_parts["book_ask"].on && !leaf_parts["t1"].on && !leaf_parts["t4"].on, "the key that is held is lit"); leaf_out("ask-2");
    lift_up(7); pass(40); check(book.pressed == 0, "and no longer when it is let go");
    for (int k : { 6, 7, 8, 9 }) tap(k); check(browsing == ASKING && files.count("loops/SYNTH 01.synth"), "one after another is not enough");
    down(6); down(7); down(8); pass(40); check(files.count("loops/SYNTH 01.synth"), "nor are three"); lift_up(6); lift_up(7); lift_up(8); pass(20);
    turn(0, 1); pass(20); check(browsing == LIST && files.count("loops/SYNTH 01.synth"), "a knob turned: no");
    turn(0, -9); tap(9); all_four(); pass(40);
    check(browsing == LIST && !files.count("loops/SYNTH 01.synth") && birds().size() == 3, "all four delete it; the loop is another one and stays");
    open_it(); open_it(); tap(9); all_four();
    check(!strcmp(kept.name[0], name_at().c_str()) && files.size() == 3 && birds().size() == chosen.count, "the one the loop is in deleted: its neighbour comes");
    put_in({ 10 }); pass(4000); check(files.size() == 3, "and the deleted one is not written again");
    for (int i = 0; i < 2; ++i) { tap(9); all_four(); pass(100); }
    check(name_at() == "SYNTH 01" && birds().empty() && notes_in("SYNTH 01") == 0, "the last one deleted: an empty one");

    // while it plays
    clean(); put_in({ 0, 384 }, 60); open_it(); tap(8); pass(60); put_in({ 0, 192 }, 70); L.bars = 1; L.changes = L.changes + 1; pass(4000);
    turn(0, -1); tap(6); pass(60); check(L.bars == 2, "back in the first");
    tap(34); to_pos(100); open_it(); turn(0, 1); size_t from = sounds.size(); tap(6); pass(60);
    check(browsing == LIST && book.lit == 0 && birds(60).size() == 2, "while it plays, it waits");
    { int off = 0, other = 0; for (int i = 0; i < 60; ++i) { pass(20); off += inks("t1bg", INK_OFF_BLUE); other += !inks("t2bg", INK_BROWN); } check(off > 15 && off < 45 && !other, "and LOAD, the blue one, goes on and off"); }
    put_in({ 500 }, 60); to_pos(700); check(birds(60).size() == 3, "until the loop is round"); pass(500);
    check(browsing == SHUT && L.state == PLAYING && L.bars == 1 && birds(70).size() == 2 && birds(60).empty() && notes_in("SYNTH 01") == 3, "then it is there, plays on, and the last change of the other is kept");
    to_pos(300); std::vector<double> a = heard(60, from), b = heard(70, from);
    check(a.size() == 2 && b.size() == 2 && near(b[0] - a[0], (768 - 384) * 500.0 / 96, 8) && near(b[1] - b[0], 1000, 8), "in time, from its first note");
    open_it(); turn(0, -1); tap(6); pass(30); turn(0, 1); tap(6); pass(4000); check(birds(70).size() == 2 && incoming.state == COMING_NONE, "loading the one it is in calls it off");
    tap(33); to_pos(50); hit(3); open_it(); turn(0, -1); tap(6); pass(30); check(!L.recording, "recording ends"); pass(4500);
    check(birds(60).size() == 3 && notes_in("SYNTH 02") == 3 && birds(56).empty(), "with what was recorded in the one it was played in");
    open_it(); tap(9); all_four(); pass(60); check(L.state == STOPPED && birds(70).size() == 2 && silent(), "the one that plays deleted: it stops, and the other is there"); open_it();

    // what can go wrong
    open_it(); put_in({ 30 }, 71); full_disk = true; tap(8); pass(60);
    check(birds(71).size() == 1 && book.notice, "a disk that takes nothing: the loop stays, and it says so"); leaf_out("notice"); check(leaf_word("book_head") == "NOT SAVED" && leaf_parts["book_red"].on, "in the title's place");
    full_disk = false; L.changes = L.changes + 1; pass(4000);
    files["loops/BAD.synth"] = "nonsense"; files["loops/notes.txt"] = "x"; files["loops/other.drum"] = "x"; open_it(); open_it();
    check(book.count == 2 && book.total == 4, "only the synth's are listed"); turn(0, -5); tap(6); pass(60);
    check(browsing == LIST && birds(71).size() == 1 && files["loops/BAD.synth"] == "nonsense", "one that is no pattern is not loaded");
    for (int i = 0; i < 64; ++i) files["loops/X" + std::to_string(i) + ".synth"] = files["loops/SYNTH 02.synth"];
    open_it(); open_it(); size_t had = files.size(); tap(8); copy_it(); pass(60); check(files.size() == had && book.count == 64, "no more than the computer can be shown");
    turn(0, 80); check(book.at == 63 && book.first == 57, "a long list scrolls"); check(leaf_parts["book_bar"].on && inks("t3bg", INK_OFF_GREY), "with a bar, and a full one takes no new one"); leaf_out("long");
    open_it(); down(38); down(10); pass(100); check(lifted, "lift is the page's again"); lift_up(10); lift_up(38);
    open_it(); down(10); hit(18); lift_up(10); tap(33); check(birds(71).size() == 1 && L.state == STOPPED, "in the list nothing is erased or recorded"); open_it();
    clean(); L.bars = 8; for (int i = 0; i < 1024; ++i) add_note(&L, i * 3, 40 + i % 40, 100, 12, 0, i); end_edit(&L); open_it();
    leaf_out("big"); copy_it(); tap(8); pass(60); turn(0, -9); tap(6); pass(60); check(birds().size() == 1024, "a full loop comes back whole");
    clean(); fresh();
}

static void hits(std::vector<int> at, int key = 0) { for (int p : at) { to_pos(p); hit(key, 15); } }
static void imprecise() {
    struct { V played, stand; const char* what; } T[] = {
        { { 24, 35 }, { 24, 48 }, "the second too early: on to its own sixteenth" },
        { { 37, 47 }, { 24, 48 }, "the first too late: back to its own" },
        { { 100, 109, 141 }, { 96, 120, 144 }, "three uneven ones" },
        { { 756, 766 }, { 0, 744 }, "round the end of the loop" },
        { { 48, 51 }, { 48 }, "one hit that bounced stays one" },
    };
    for (auto& t : T) {
        fresh(); tap(33); hit(5, 15); hits(t.played); tap(33);
        V v = birds(53);
        if (v != t.stand) { printf("  stands at"); for (int x : v) printf(" %d", x); printf("\n"); }
        check(v == t.stand, t.what);
        size_t from; to_pos(700); to_pos(740); from = sounds.size(); to_pos(730);
        check(heard(53, from).size() == t.stand.size(), "and each is heard once a round");
    }
    // sixteenths by a hand that is up to 55 ms off
    srand(5);
    int kept = 0, all = 0, old = 0;
    for (int round = 0; round < 40; ++round) {
        fresh(); tap(33); hit(5, 15);
        V at; std::vector<bool> line(32);
        for (int i = 1; i < 30; ++i) at.push_back(i * 24 + rand() % 21 - 10 + (rand() % 5 == 0 ? rand() % 9 - 4 : 0));
        for (int p : at) line[(p + 12) / 24] = true;
        for (bool x : line) old += x;
        hits(at); tap(33);
        kept += (int)birds(53).size(); all += (int)at.size();
    }
    printf("  of %d uneven sixteenths %d are kept; one to a line without the change: %d\n", all, kept, old);
    check(kept >= old && kept * 1000 >= all * 985, "hardly a hit is lost");
    // on the line one hears
    fresh(); turn(1, 30); tap(33); hit(5, 15); hits({ 38, 86, 144 }); tap(33);
    check(birds(53) == V({ 24, 72, 144 }), "swung to 80, a hit on the swung sixteenth belongs to it");
    fresh(); turn(1, -30); tap(33); hit(5, 15); hits({ 10, 58, 144 }); tap(33);
    check(birds(53) == V({ 24, 72, 144 }), "and swung to 20");
    // the next pass replaces, and undo gives back
    fresh(); tap(33); hit(5, 15); hits({ 96, 192 }); to_pos(5); hits({ 98, 190 }); tap(33);
    check(birds(53) == V({ 96, 192 }), "the next time round it replaces what stands there");
    int off = 0; for (auto& f : scene.flights) off += f.on;
    check(off == 0, "and no bird flies off for it");
    back(); check(birds(53) == V({ 96, 192 }), "undo: the ones before stand there again");
    tap(35); tap(35); turn(0, 4); down(10); pass(50); hit(0, 100); pass(20); lift_up(10);
    off = 0; for (auto& f : scene.flights) off += f.on;
    check(birds(53) == V({ 192 }) && off == 1, "erased by hand it does fly off");
    // a key still held
    Loop* D = &loops[1];
    fresh(); blackout_run(1, OP1F_RUN_ON);
    add_note(D, 48, 60, 100, 12, 0); end_edit(D); blackout::live[60] = 1; unit::playing_now[60] = 1;
    size_t from = sounds.size(); play(1, &D->notes[0]);
    check(sounds.size() == from + 2 && !sounds[from].on && sounds[from + 1].on, "a drum is struck again under a held key");
    from = sounds.size(); play(0, &D->notes[0]);
    check(sounds.size() == from, "a synth's key is not cut off");
    blackout::live[60] = 0; op1f_note_off(0, 60, 0); black_out(D, 0);
    fresh();
}

// As on the EP-133: the grid is for what is played next. What stands in the loop is not moved by it, so there is nothing to restore.
static void other_grid() {
    struct Stand { int at, eff, len, note, velocity; bool operator==(const Stand& o) const { return at == o.at && eff == o.eff && len == o.len && note == o.note && velocity == o.velocity; } };
    auto all = [] { std::vector<Stand> v; for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i])) v.push_back({ L.notes[i].at, L.notes[i].eff, L.notes[i].len, L.notes[i].note, L.notes[i].velocity }); return v; };
    for (int swing : { 50, 66 }) {
        fresh(); turn(1, swing - 50);
        tap(33); hit(5, 15); hits({ 24, 72, 120, 168, 312 }); tap(33);
        std::vector<Stand> before = all();
        check(before.size() == 6, "sixteenths off the beat");
        auto round = [&] { to_pos(760); to_pos(2); size_t from = sounds.size(); double t0 = now_us / 1000; to_pos(740); std::vector<double> v = heard(53, from); for (double& t : v) t -= t0; return v; };
        std::vector<double> was = round();
        grid(-2); check(L.grid == 2 && GRID[L.grid] == 48 && all() == before, "to 1/8, playing: every note stays");
        grid(-2); check(L.grid == 0 && GRID[L.grid] == 96 && all() == before, "to 1/4: every note stays");
        std::vector<double> now = round();
        bool same = now.size() == was.size() && was.size() == 5;
        for (size_t i = 0; same && i < now.size(); ++i) same = near(now[i], was[i]);
        check(same, "and is heard where it was");
        tap(33); to_pos(200); hit(7, 15); tap(33);
        check(birds(60) == V({ 192 }) && birds(53) == V({ 24, 72, 120, 168, 312 }), "played over it at 1/4, only the new note goes to the 1/4");
        back();
        grid(4); check(L.grid == 4 && all() == before, "back to 1/16: all as it was");
        grid(1); grid(3); grid(-8); grid(4); check(all() == before, "and after every other grid too");
        tap(35); tap(35); grid(-4); grid(4); check(all() == before, "stopped just the same");
    }
    turn(1, -16);
}

static bool landing(int how) { for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && scene.landing[i] == how && now_us / 1000 - scene.since[i] < 200) return true; return false; }
static void snaps() {                                   // blue held in and a key: onto the grid, as the EP-133's timing correct
    auto play_in = [](std::vector<int> at, int by) { fresh(); grid(by); tap(33); hit(5, 15); hits(at); tap(33); grid(-by); };
    play_in({ 27, 70, 101, 200, 389 }, 4);                 // free: just as played
    to_pos(740); tap(35); tap(35);
    V loose = birds(53);
    check(loose == V({ 28, 71, 102, 201, 390 }), "free time keeps what was played, taken up at the pulse after");
    size_t from = sounds.size();
    down(61); pass(60);
    FILE* f = fopen("snap.rgb", "wb"); to_wire(f, scene.picture); fclose(f);
    note(true, 0); pass(60);
    check(birds(53) == V({ 24, 72, 96, 192, 384 }), "stopped, blue held and a key set all of a sound on the grid");
    check(landing(3), "they hop over");
    check(birds(58) == V({ 0 }), "no other sound");
    note(false, 0); lift_up(61); pass(20);
    check(sounds.size() == from, "in silence");
    int off = 0; for (auto& g : scene.flights) off += g.on; check(off == 0, "and none flies away");
    back(); check(birds(53) == loose, "one undo: as played");
    again(); check(birds(53) == V({ 24, 72, 96, 192, 384 }), "redo: on the grid");
    back();
    tap(10); tap(11); tap(61); check(birds(53) == loose, "lift, drop or blue alone does nothing");
    down(11); pass(20); size_t rang = sounds.size(); hit(0, 30); lift_up(11); check(birds(53) == loose && sounds.size() > rang, "drop and a key: only the key");
    int line = L.pos; down(61); turn(0, 3); check(L.pos == line, "turned while held in, the play line stays");
    down(38); turn(0, -1); check(L.grid == 3, "but shift and blue still choose the grid"); turn(0, 1); lift_up(38); lift_up(61); pass(20);
    check(input(OP1F_DOWN, 54) == 1, "the knob's tap does not reach the screen beneath");
    // to a wider grid, and two that come to one place
    grid(-4); down(61); pass(40); hit(0, 50); lift_up(61); pass(20);
    check(birds(53) == V({ 0, 96, 192, 384 }), "to 1/4: of two for one place one stays");
    back(); check(birds(53) == loose, "and undo parts them again");
    grid(1); down(61); pass(40); hit(0, 50); lift_up(61); pass(20);
    check(L.grid == 1 && birds(53) == V({ 0, 64, 128, 192, 384 }), "to 1/4 triplets");
    back(); grid(3 + 4); check(L.grid == 8, "free"); unsigned was = L.now;
    down(61); pass(40); hit(0, 50); lift_up(61); pass(20); check(birds(53) == loose && L.now == was, "free has no lines: nothing happens");
    grid(-4); check(L.grid == 4, "sixteenths again");
    // while it plays
    tap(34); to_pos(60); from = sounds.size(); down(61); pass(10); note(true, 0); to_pos(150); note(false, 0); lift_up(61);
    check(birds(53) == V({ 28, 72, 96, 201, 390 }), "playing, those that pass while it is held");
    check(heard(53, from).size() == 2, "each heard once as it is moved");
    from = sounds.size(); to_pos(740); from = sounds.size(); to_pos(735);
    check(heard(53, from).size() == 5, "and once a round afterwards");
    back(); check(birds(53) == loose, "one undo for the sweep");
    down(61); pass(10); note(true, 0); to_pos(750); to_pos(740); note(false, 0); lift_up(61);
    check(birds(53) == V({ 24, 72, 96, 192, 384 }), "held for a round: all of them");
    // swung
    back(); tap(35); tap(35); turn(1, 20); down(61); pass(30); hit(0, 50); lift_up(61);
    int eff = 0; for (int i = 0; i < L.top; ++i) if (alive(&L, &L.notes[i]) && L.notes[i].note == 53 && L.notes[i].at == 24) eff = L.notes[i].eff;
    check(eff > 24, "with swing, onto the swung lines"); turn(1, -20);
    // page left with blue held in
    down(61); pass(20); show_page(false); pass(50); check(input(OP1F_UP, 61) == 0, "the page gone, blue is the unit's again");
    show_page(true); pass(50); from = sounds.size(); hit(0); check(heard(53, from).size() == 1, "and keys sound");
    // a full loop
    fresh(); for (int i = 0; i < 1024; ++i) add_note(&L, (i * 5 + i / 768 + 1) % 768, 53 + i / 700, 100, 12, STRAIGHT, i); end_edit(&L);
    unsigned lost = lost_notes; V full = birds(53);
    down(61); pass(30); hit(0, 50); lift_up(61); pass(20);
    check(lost_notes == lost + 1 && birds(53) == full, "no room to move them: LOOP FULL, and all stays");
    fresh();
}

static int lit_cells(int note, bool hot = false) {         // parts of its wire that are lit, as the page has them
    int n = 0, row = 0;
    for (int k = 0; k < note; ++k) row += !birds(k).empty();
    for (int i = 0; i < blackout::IN_VIEW; ++i) { const blackout::Item* m = &scene.items[blackout::AT_LIVE + row * blackout::IN_VIEW + i]; if (m->kind == blackout::CURRENT) n += __builtin_popcount(hot ? blackout::hot_of(m) : blackout::lit_of(m)); }
    return n;
}
static void strum(int at, std::vector<int> keys, double apart, double held = 60) { to_pos(at); for (int k : keys) { note(true, k); pass(apart); } pass(held); for (int k : keys) note(false, k); }
static void chords() {
    auto together = [](std::vector<int> keys, int at) { for (int k : keys) if (birds(53 + k) != V({ at })) { printf("  key %d stands at %d\n", k, birds(53 + k).empty() ? -1 : birds(53 + k)[0]); return false; } return true; };
    bool good = true;
    for (int at = 26; at < 50; ++at) { fresh(); tap(33); hit(20, 15); strum(at, { 0, 4, 7 }, 12); tap(33); V v = birds(53); good &= v.size() == 1 && together({ 0, 4, 7 }, v[0]); }
    check(good, "a chord struck over 24 ms is on one line, wherever it is struck");
    fresh(); tap(33); hit(20, 15); strum(756, { 0, 4, 7 }, 12); pass(100); tap(33); check(together({ 0, 4, 7 }, 0) || together({ 0, 4, 7 }, 744), "also over the loop's end");
    size_t from; to_pos(400); from = sounds.size(); to_pos(390);
    check(heard(53, from).size() == 1 && heard(57, from).size() == 1 && heard(60, from).size() == 1, "each heard once a round");
    fresh(); tap(33); hit(20, 15); strum(33, { 0, 4, 7 }, 45); tap(33); check(birds(53) == V({ 24 }) && birds(60) == V({ 48 }), "keys further apart are no chord");
    fresh(); tap(33); hit(20, 15); strum(37, { 0, 4, 7 }, 8, 15); strum(47, { 0, 4, 7 }, 8, 15); tap(33);
    check(birds(53) == V({ 24, 48 }) && birds(57) == V({ 24, 48 }) && birds(60) == V({ 24, 48 }), "two chords on one line: the first goes back, whole");
    fresh(); grid(4); tap(33); hit(20, 15); strum(33, { 0, 4, 7 }, 12); tap(33); check(birds(53) != birds(60), "free time keeps it as it was struck");
    grid(-4); tap(35); tap(35); V a = birds(53), b = birds(57), c = birds(60);
    for (int order = 0; order < 3; ++order) {
        down(61); for (int k = 0; k < 3; ++k) { static const int KEYS[] = { 0, 4, 7 }; hit(KEYS[(k + order) % 3], 40); } lift_up(61); pass(20);
        check(birds(53).size() == 1 && birds(53)[0] % 24 == 0 && birds(53) == birds(57) && birds(57) == birds(60), "snapped key by key, in any order, it comes to one line");
        back(); back(); back(); check(birds(53) == a && birds(57) == b && birds(60) == c, "and undo gives it back");
    }
    Loop* D = &loops[1]; fresh();
    D->grid = 4; D->state = PLAYING; D->recording = 1; D->pos = 35; record(D, 900000, 60, 100, 0, 5); D->pos = 37; record(D, 900002, 61, 100, 0, 6);
    int at60 = -1, at61 = -1; for (int i = 0; i < D->top; ++i) if (alive(D, &D->notes[i])) (D->notes[i].note == 60 ? at60 : at61) = D->notes[i].at;
    check(at60 == 24 && at61 == 48, "drums each go to their own line, as before"); D->state = STOPPED; D->recording = 0; blackout::writing[0][5].note = blackout::writing[0][6].note = 0; black_out(D, 0);

    fresh(); tap(33); hit(20, 15); to_pos(96); note(true, 0); note(true, 4); to_pos(196); pass(40);
    int grown = lit_cells(53); check(grown > 15 && grown < 30 && lit_cells(53, true) == grown, "while a key is held the wire lights up behind it, amber");
    bool steady = true; while (L.pos < 286) { pass(1); steady &= lit_cells(53, true) == lit_cells(53) && lit_cells(57, true) == lit_cells(57); } check(steady, "and stays amber all the while");
    to_pos(288); note(false, 0); note(false, 4); pass(60);
    check(lit_cells(53) >= 44 && lit_cells(53) <= 46 && lit_cells(57) == lit_cells(53), "lit from the bird to where it was let go");
    check(lit_cells(73) == 0 && lit_cells(53, true) == 0, "a short note lights nothing, and the amber goes with the sound"); tap(33);
    to_pos(90); check(lit_cells(53, true) == 0, "light grey until it sounds"); to_pos(150); pass(20); check(lit_cells(53, true) == lit_cells(53), "amber while it sounds");
    to_pos(300); pass(20); check(lit_cells(53, true) == 0, "and light grey after");
    tap(33); to_pos(192); hit(0, 15); tap(33); pass(20); check(lit_cells(53) >= 20 && lit_cells(53) <= 22, "struck again, it ends there");
    back(); pass(20); check(lit_cells(53) >= 44, "and undo lights the rest again");
    tap(33); to_pos(700); note(true, 9); to_pos(60); note(false, 9); tap(33); pass(20); check(lit_cells(62) >= 28 && lit_cells(62) <= 32, "over the loop's end it goes on at the start");
    tap(35); tap(35); pass(20); check(lit_cells(53) && !lit_cells(53, true), "stopped, nothing is amber");
    turn(0, 4); down(10); pass(50); hit(0, 100); pass(20); lift_up(10); pass(1500); check(birds(53).empty() && birds(57).size() == 1 && lit_cells(57) >= 44, "lift takes one key's note, the rest of the chord stays");
    fresh(); for (int i = 0; i < 1024; ++i) add_note(&L, i % 32 * 24, 40 + i / 32, 100, 30 + i % 700, 0, i); end_edit(&L); turn(2, 6); tap(34); pass(4000); tap(35); fresh();
}

static void octaves() {
    fresh(); tap(33); hit(0, 15); note(true, 0, 100, 65); pass(20);
    check(L.base == 65, "a key says which octave the keyboard is in"); note(false, 0, 0, 65); tap(33); pass(300);
    auto lit_key = [](int k) { return scene.items[blackout::AT_KEYS + 6 + k].kind != 0; };
    check(lit_key(0) && !lit_key(12), "an octave up, the higher of two notes is on the first key");
    size_t from = sounds.size(); V a = birds(53), b = birds(65); tap(35); tap(35); from = sounds.size();
    blackout_octave(0, -1); pass(30); check(L.base == 53 && lit_key(0) && lit_key(12), "the octave key alone moves the small keyboard");
    blackout_octave(0, 1); pass(30); check(L.base == 65 && !lit_key(12), "and back");
    check(sounds.size() == from && birds(53) == a && birds(65) == b, "with no sound, and no note moved");
    int drums = loops[1].base; blackout_octave(1, 1); check(loops[1].base == drums, "the drum's keys stay");
    blackout_octave(0, -1); tap(35);
}

static void by_hand() {
    using blackout::packed; using blackout::AMBER; using blackout::RED;
    auto key = [](int k) { const blackout::Item& m = scene.items[blackout::AT_KEYS + 6 + k]; return m.kind ? (int)m.colour : -1; };
    auto name = [](int row) { return (int)scene.items[blackout::AT_LABELS + row * 3].colour; };
    auto hang = [](int row) { return (int)scene.items[blackout::AT_WIRES + row * blackout::BEATS + 3].h; };
    auto trembles = [&](int row) { int low = 999, high = -999; for (int i = 0; i < 20; ++i) { pass(17); low = std::min(low, hang(row)); high = std::max(high, hang(row)); } return high - low; };
    const int amber = packed(AMBER), red = packed(RED);
    fresh(); V none = birds();
    note(true, 3); note(true, 7); pass(30); check(key(3) == amber && key(7) == amber && key(5) == -1, "stopped and empty, the keys held are lit amber");
    note(false, 3); note(false, 7); pass(200); check(key(3) == -1 && key(7) == -1, "and go out when let go");
    hit(3, 3); pass(40); check(key(3) == amber, "a very short hit is seen too"); pass(200); check(key(3) == -1, "and is over soon");
    check(birds() == none, "nothing is kept of it");
    tap(33); hit(0); to_pos(96); hit(4); to_pos(200); note(true, 0); note(true, 4); note(true, 7); pass(40);
    check(key(0) == red && key(4) == red && key(7) == red, "recording, every key of a chord is red"); note(false, 0); note(false, 4); note(false, 7);
    tap(33); tap(35); tap(35); pass(1500); V kept = birds(); int other = name(1);
    check(trembles(0) == 0, "at rest the wires are still");
    note(true, 0); pass(30); check(name(0) == amber && name(1) == other, "the name of its wire is lit, no other"); check(trembles(0) > 8 && trembles(1) == 0, "its wire trembles, no other"); note(false, 0);
    pass(1500); check(name(0) != amber && trembles(0) == 0, "and all is still again");
    note(true, 12); pass(100); check(key(12) == amber && birds() == kept && scene.wires[65].on == false, "a sound that is not in the loop: its key, and nothing kept"); note(false, 12); pass(600);
    auto passing = [](int i) { const blackout::Item& m = scene.items[blackout::AT_PASSING + i * (blackout::IN_VIEW + 3)]; return m.kind ? (int)m.y : -1; };
    auto wire = [](int row) { return (int)scene.items[blackout::AT_WIRES + row * blackout::BEATS + 3].y; };
    int w0 = wire(0), w1 = wire(1), w2 = wire(2); check(passing(0) == -1, "nor a wire left behind");
    note(true, 2); pass(100); check(passing(0) < w0 && passing(0) > w1 && passing(1) == -1, "one between two wires hangs between them");
    note(true, 14); note(true, 17); pass(100); check(passing(1) < w2 && passing(2) < passing(1), "higher ones above, in order");
    check(wire(0) == w0 && wire(1) == w1 && wire(2) == w2, "and no other wire moves for it");
    note(false, 2); note(false, 14); note(false, 17); pass(150); check(passing(0) != -1, "let go, it fades"); pass(400); check(passing(0) == -1, "and is gone");
    note(true, 0, 100, 41); pass(60); check(passing(0) > w0, "lower than all: beneath"); note(false, 0, 0, 41); pass(600);
    note(true, 2); pass(60); tap(33); tap(35); pass(30); note(false, 2); pass(600);
    fresh(); int last = 9999; bool climbs = true; for (int k = 0; k < 24; ++k) { note(true, k); pass(40); int y = passing(0); climbs &= y > 0 && y < last; last = y; note(false, k); pass(600); }
    check(climbs && birds().empty(), "in an empty loop too, the higher the key the higher the wire");
    for (int k = 0; k < 24; ++k) note(true, k); pass(60); for (int k = 0; k < 24; ++k) note(false, k); pass(600);
    tap(33); hit(3, 200); pass(100); check(passing(0) == -1 && scene.wires[56].on, "recorded, it has its own wire"); tap(33); tap(35); tap(35);
    bool right = true; for (unsigned n = 0; n < 1000000; n += 377) for (unsigned d : { 1u, 3u, 7u, 24u, 127u }) right &= blackout::over(n, d) == (int)(n / d); check(right, "divided without dividing");
    fresh(); tap(33); hit(0); to_pos(96); hit(4); to_pos(200); hit(7); tap(33); tap(35); tap(35); pass(500);
    down(10); pass(20); note(true, 0); pass(40); check(key(0) == packed(blackout::LIT_BLUE), "with lift it is blue as before"); pass(300); note(false, 0); lift_up(10);
    down(61); pass(20); note(true, 0); pass(40); check(key(0) == packed(blackout::LIT_BLUE), "and with blue held in"); note(false, 0); lift_up(61);
    tap(33); tap(34); pass(300); note(true, 4); pass(40); check(L.state == COUNTIN && key(4) == amber, "counting in, not yet recorded: amber"); note(false, 4); tap(35);
}

static void crossing() {                                    // two wires come back beneath one, which has yet to slide up past them, and a passing one hangs between
    fresh(); add_note(&L, 96, 62, 100, 12, 0); add_note(&L, 192, 70, 100, 12, 0); end_edit(&L);
    add_note(&L, 0, 53, 100, 12, 0); add_note(&L, 48, 54, 100, 12, 0); end_edit(&L); pass(800);
    undo(&L); pass(1500); note(true, 5); pass(100);
    bool in = true; int seen = 0;
    for (int i = 0; i < 12; ++i) {
        if (i & 1) undo(&L); else redo(&L);
        for (int j = 0; j < 40; ++j) { pass(17); const blackout::Item& m = scene.items[blackout::AT_PASSING]; if (m.kind) { ++seen; in &= m.y > 60 * 16 && m.y < 192 * 16; } }
    }
    check(seen > 400 && in, "a passing wire stays between the poles while others come and go"); note(false, 5); fresh();
}

static void play_line() {
    fresh();
    turn(0, 3); check(L.pos == 72 && L.grid == 4, "blue moves the play line, not the grid");
    turn(0, -4); check(L.pos == 744, "and round the loop");
    turn(0, 5); check(L.pos == 96, "and on");
    tap(33); turn(0, 4); check(L.state == ARMED && L.pos == 192, "also with rec on");
    size_t from = sounds.size();
    hit(0); check(birds(53) == V({ 192 }) && L.pos > 192 && L.pos < 220, "recording starts from it");
    to_pos(288); hit(2); check(birds(55) == V({ 288 }), "and goes on from there");
    int grid_was = L.pos; turn(0, 3); check(L.pos >= grid_was && L.pos < grid_was + 30, "while it runs blue leaves it alone");
    to_pos(700); check(heard(53, from).size() == 1, "and nothing is heard twice");
    tap(35); tap(35); check(L.pos == 0, "stop twice: the start");
    turn(0, 8); from = sounds.size(); double t0 = now_us / 1000;
    tap(34); to_pos(300);
    check(heard(53, from).size() == 1 && near(heard(53, from)[0], t0, 12), "play starts from it, with the note on it");
    check(near(heard(55, from)[0] - heard(53, from)[0], 500), "and in time");
    to_pos(500); tap(34); from = sounds.size(); t0 = now_us / 1000; tap(34); to_pos(200);
    check(near(heard(53, from)[0] - t0, 1000, 12), "not moved, it starts from the top");
    tap(35); tap(35); turn(0, 4); tap(33); tap(34);
    check(L.state == COUNTIN && L.pos == 96, "counting in, the line waits where it was put");
    pass(1950 - 40); hit(4); check(birds(57) == V({ 96 }), "a key just before the one is on the line");
    from = sounds.size(); to_pos(150); check(heard(57, from).empty(), "and sounds once");
    tap(35);
    fresh(); turn(0, 1); tap(34); jumped = 1; pulse = 0; pass(300); jumped = 1; pulse = 0; pass(12); check(L.pos % 48 < 4, "the tape starting still brings it onto the beat"); tap(35); tap(35);
}

static void first_note() {                                 // whatever number the unit's clock goes on from when play sets it back
    for (int start : { 0, 96 }) for (int late = 0; late < 3; ++late) for (int first = 0; first < 4; ++first) {
        fresh();
        for (int at : { 0, 96, 192 }) add_note(&L, at, 53 + at / 96, 100, 24, 0);
        end_edit(&L);
        if (start) turn(0, 4);
        pass(300);
        size_t from = sounds.size();
        unsigned r = restarts, t = ticks;
        down(34); lift_up(34);
        while (restarts == r) pass(0.5);
        if (late) { jumped = 0; pulse = 20; t = ticks; while (ticks < t + late) pass(0.5); }
        pulse = first; jumped = 1;
        to_pos(200);
        std::vector<double> a = heard(53, from), b = heard(54, from), c = heard(55, from);
        check(a.size() == (start ? 0 : 1) && b.size() == 1 && c.size() == 1, "play: the first note is heard, once");
        check(b.size() && c.size() && near(c[0] - b[0], 500) && (start || (a.size() && near(b[0] - a[0], 500))), "and the next ones in time with it");
    }
    fresh();
}

static double off_beat(double ms, double beat_ms) {        // how far from a beat of the tape, ms
    double at = std::fmod(tape_from / 44.1 + ms - tape_since / 1000, beat_ms);
    return at > beat_ms / 2 ? at - beat_ms : at;
}
static void with_tape() {                                  // rec and play while the tape plays: in time with it
    const double was = pulse_length;
    double worst = 0, longest = 0;
    srand(11);
    for (int bpm : { 60, 97, 120, 173, 240 }) {
        const double beat = 60000.0 / bpm;
        pulse_length = beat * 1000 / 96; tape_period = (unsigned)(44100.0 * 60 / bpm / 96 * 262144 + 0.5);
        for (int i = 0; i < 12; ++i) {
            fresh();
            clock_kind = OP1F_CLOCK_TAPE; tape_does = 2;
            tape_from = i == 0 ? 0 : i == 1 ? 15000000 : rand() % 12000000; tape_since = now_us;
            jumped = 1; pulse = 0;                         // as the unit does when the tape starts, wherever that is
            pass(300 + rand() % 1500);
            tap(33); pass(rand() % 200);
            unsigned r = restarts, c = click_count;
            double asked = now_us / 1000;
            down(34); lift_up(34);
            check(restarts == r, "the clock the tape runs with is left alone");
            while (click_count == c && now_us / 1000 < asked + 3000) pass(0.5);
            double first = now_us / 1000;
            longest = std::max(longest, (first - asked) / beat); worst = std::max(worst, std::fabs(off_beat(first, beat)));
            for (int k = 0; k < 40000 && L.state != PLAYING; ++k) pass(0.5);
            worst = std::max(worst, std::fabs(off_beat(now_us / 1000, beat)));
            check(L.recording && near(now_us / 1000 - first, 4 * beat, 8), "four beats later it records");
            size_t from = sounds.size();
            pass(beat * 0.97); hit(0, beat / 4);           // a beat on, a little early: on the grid from then on
            to_pos(0); to_pos(120);
            std::vector<double> h = heard(53, from);
            check(h.size() == 2 && std::fabs(off_beat(h[1], beat)) < 9, "and what was played comes back on the tape's beat");
            clock_kind = OP1F_CLOCK_OWN; tape_does = 0;
        }
    }
    printf("  with the tape: off its beat by %.1f ms at most, waits %.2f beats at most\n", worst, longest);
    check(worst < 9 && longest < 1.05, "the count-in is with the tape, and never a beat late");
    pulse_length = was; tape_period = 60211200;

    fresh(); clock_kind = OP1F_CLOCK_TAPE; tape_from = 0; tape_since = now_us; tape_flags &= ~OP1F_TAPE_NORMAL; pulse = 10;
    unsigned c = click_count;
    tap(33); tap(34); check(click_count == c, "at another speed it waits too");
    while (click_count == c && pulse != 5) pass(1);
    check(click_count == c + 1 && pulse <= 2, "for the unit's own next eighth");
    tap(35); tap(35); tape_flags |= OP1F_TAPE_NORMAL;
    fresh(); tape_from = 0; tape_since = now_us; pass(100); c = click_count; tap(33); tap(34); pass(20);
    clock_kind = OP1F_CLOCK_OWN; pass(20);
    check(click_count == c + 1, "the tape stopped meanwhile: it counts at once");
    tap(34); check(L.state == STOPPED, "and play again calls it off");
    unsigned r = restarts; c = click_count; tap(33); tap(34); check(restarts == r + 1 && click_count == c + 1, "without the tape it starts at once, as ever");
    tap(35); tap(35);
}

static void play_with_tape() {                             // play alone waits for the beat too, but only while the tape plays
    double worst = 0, longest = 0;
    srand(12);
    for (int i = 0; i < 40; ++i) {
        fresh();
        for (int at : { 0, 96, 192 }) add_note(&L, at, 53 + at / 96, 100, 24, 0);
        end_edit(&L);
        const int start = i & 1 ? 96 : 0;
        if (start) turn(0, 4);
        clock_kind = OP1F_CLOCK_TAPE; tape_does = 2; tape_from = rand() % 12000000; tape_since = now_us; jumped = 1; pulse = 0;
        pass(200 + rand() % 900);
        unsigned r = restarts; size_t from = sounds.size(); double asked = now_us / 1000;
        down(34); lift_up(34); pass(6);
        check(L.state == PLAYING && restarts == r, "play: it is on, and the tape's clock left alone");
        to_pos(200);
        std::vector<double> a = heard(53, from), b = heard(54, from), c = heard(55, from);
        check(a.size() == (start ? 0 : 1) && b.size() == 1 && c.size() == 1 && near(c[0] - b[0], 500), "from the play line, every note once");
        double first = start ? b[0] : a[0];
        worst = std::max(worst, std::fabs(off_beat(first, 500))); longest = std::max(longest, first - asked);
        clock_kind = OP1F_CLOCK_OWN; tape_does = 0;
    }
    printf("  play with the tape: off its beat by %.1f ms at most, waits %.0f ms at most\n", worst, longest);
    check(worst < 9 && longest < 530, "with the tape's beat, the next one");

    fresh(); add_note(&L, 0, 53, 100, 24, 0); end_edit(&L); pass(300);
    size_t from = sounds.size(); double asked = now_us / 1000;
    tap(34); pass(40); check(heard(53, from).size() == 1 && near(heard(53, from)[0], asked, 12), "without the tape it plays at once");
    tap(35); tap(35);
    clock_kind = OP1F_CLOCK_TAPE; tape_from = 100; tape_since = now_us; pass(60);
    from = sounds.size(); tap(34); pass(100); check(heard(53, from).empty() && L.pos < 0, "it waits");
    tap(34); pass(700); check(L.state == STOPPED && heard(53, from).empty() && L.pos == 0, "play again calls it off");
    tape_from = 100; tape_since = now_us; pass(60); tap(34); pass(60); clock_kind = OP1F_CLOCK_OWN; pass(20);
    check(heard(53, from).size() == 1, "the tape stopped meanwhile: it plays at once");
    fresh();
}

static long steepest;
static double high;                                        // how much of it is at 2.2 kHz
static long clicked(double* length = 0, bool one = true) {                  // how loud, and for how long
    int l[64], r[64]; long most = 0, before = 0; int last = 0;
    steepest = 0;
    Op1fBlock k = {}; k.bytes = 36; k.frames = 64; k.left = l; k.right = r;
    click_loud = one; double c = 0, d = 0; click_count = click_count + 1;
    for (int i = 0; i < 400; ++i) { memset(l, 0, sizeof l); memset(r, 0, sizeof r); blackout_click(&k); for (int j = 0; j < 64; ++j) { most = std::max(most, labs((long)l[j])); c += l[j] * std::cos((i * 64 + j) * 0.31345); d += l[j] * std::sin((i * 64 + j) * 0.31345); steepest = std::max(steepest, labs((long)l[j] - before)); before = l[j]; if (labs((long)l[j]) > 1000000) last = i * 64 + j; } }
    high = std::sqrt(c * c + d * d);
    if (length) *length = last / 44.1;
    return most;
}
static void metronome() {
    double knock, beep;
    long half = clicked(&knock); clicked(0, false); long soft = steepest;
    for (int lv : { 1000, 4000, 16384, 32768 }) {
        tempo_level = lv; clicked(0, false); double beat = high; clicked(); check(high > beat * 50, "the one of a bar rings high, the other beats do not");
    }
    tempo_level = 32768; clicked(0, false); long bright = steepest;
    tempo_level = 0; long none = clicked();
    check(none == 0, "off on the tempo screen, off here");
    check(bright > soft * 3 / 2, "the knock is brighter when turned up there, as the unit's");
    tempo_type = 1; tempo_level = 32768; long most = clicked(); tempo_level = 16384; long less = clicked(&beep);
    check(most > less * 19 / 10 && most < less * 21 / 10, "the beep in proportion");
    check(beep > knock * 2, "and the other of the two sounds");
    tape_does = 2; check(clicked() == 0, "the tape playing, the unit's own is heard");
    tape_does = 0; tempo_type = 0; check(clicked() == half, "and afterwards this one again");
}

static void part(const char* name, void (*what)()) {
    int was = wrong;
    painted_most = sent_most = painted_frames = 0; painted_all = 0;
    what();
    printf("%-18s %s   painted a frame: %6.0f on average, %6u at most; sent %6u at most (whole: 107520)\n", name, wrong == was ? "good " : "WRONG", painted_all / (painted_frames ? painted_frames : 1), painted_most, sent_most);
}

int main() {
    begin();
    part("recording", recording);
    part("undo", undoing);
    part("erasing", erasing_);
    part("count-in", counting_in);
    part("length", lengths);
    part("grid and swing", grids);
    part("note lengths", lengths_of_notes);
    part("leaving", leaving);
    part("many notes", many);
    part("anything", anything);
    part("keeping", keeping);
    part("octave kept", restart_in_octave);
    part("patterns", patterns);
    part("imprecise", imprecise);
    part("other grid", other_grid);
    part("snapping", snaps);
    part("chords", chords);
    part("octaves", octaves);
    part("by hand", by_hand);
    part("crossing", crossing);
    part("play line", play_line);
    part("metronome", metronome);
    part("with the tape", with_tape);
    part("first note", first_note);
    part("play with it", play_with_tape);
    check(bad_frames == 0, "every frame is what drawing the page whole gives");
    check(bad_paints == 0, "the unit is only asked where it may be");
    check(wrong_ends == 0, "no note is ended that was not begun");
    printf("%u frames, %d of them wrong; %d wrong ends; %u events lost; last log line: %s\n", frames, bad_frames, wrong_ends, lost_events, said.c_str());
    printf(wrong ? "%d of %d checks WRONG\n" : "all good: %d wrong of %d checks\n", wrong, checks);
    return wrong != 0;
}
