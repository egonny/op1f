// The look of the unit's own tape browser, asked of the unit while it runs: its palette, and where and how large its texts are.
// Nothing of it is kept here. What cannot be read is answered with a no, and the page keeps what make_book.py gave it.
//
// The addresses are those of OS 1.7.3, the only one the pack is built for. All of it on the display's thread, in a frame.
#pragma once
#include "blackout_scene.h"

namespace blackout {

enum { INK_BLACK = 0, INK_LIGHT_BLUE = 1, INK_BLUE = 2, INK_DARK_BLUE = 3, INK_OFF_BLUE = 4, INK_BROWN = 6, INK_OFF_BROWN = 7, INK_LIGHT_GREY = 8, INK_GREY = 9, INK_DARK_GREY = 10, INK_DARKER_GREY = 11,
       INK_OFF_GREY = 12, INK_RED = 14, INK_OFF_RED = 16 };
enum { LIKE_ROW = 0 /* and the six after it */, LIKE_TITLE = 7, LIKE_ASK_TITLE, LIKE_ASK_FIRST, LIKE_ASK_SECOND, LIKES };
struct Like { int y, high, scale; };                       // a text's top and height in pixels, and the font's scale: 0 to be worked out

#ifndef UNIT_LOOKS
#define UNIT_LOOKS
enum : u32 { PALETTE = 0x84c96ac8u, BAR_BOX = 0x84ca0168u, TITLE_LABEL = 0x84ca0118u, BROWSER = 0x84ca004cu, LABEL_KIND = 0x848d4854u };
enum { TAPE_BROWSER = 50, L_Y = 0x64 / 4, L_HIGH = 0x6c / 4, L_SCALE = 0x70 / 4, L_COLOUR = 0x74 / 4, L_STARTS = 0x90 / 4, L_STARTS_END = 0x94 / 4, L_TOP = 0xa4 / 4, L_FOOT = 0xa8 / 4 };
typedef void* (*FindFn)(void* screen, const char* id, int optional);
typedef word* (*ColourFn)(void* screen, void* node);
typedef u32 (*AskFn)(void* node);
typedef void (*BoundsFn)(void* node, int* box);
#define STOCK_FIND ((FindFn)0x8fc25cc0u)
#define STOCK_LINE ((ColourFn)0x8fc25df4u)
#define STOCK_FILL ((ColourFn)0x8fc25ee4u)

static u32 at_word(u32 at) { return *(const volatile word*)at; }
static bool sound(u32 at) { return at >= 0x80000000u && at < 0x90000000u && !(at & 3u); }                  // an object in the unit's memory
static u32 asks(void* node, int which) { return ((AskFn)((*(u32**)node)[which]))(node); }

static u32 stock_ink(int which) { return at_word(PALETTE + (u32)which * 4u); }
// These two of the firmware's stop the unit for a part without a fill or a line, so the part is asked first.
static void ink_fill(void* document, void* node, u32 ink) { word held[4] = { 0, (u32)document, 0, 0 }; if (node && ink && (asks(node, 7) & 0xffffu)) *STOCK_FILL(held, node) = ink; }
static void ink_line(void* document, void* node, u32 ink) { word held[4] = { 0, (u32)document, 0, 0 }; if (!node || !ink) return; if (asks(node, 5)) *STOCK_LINE(held, node) = ink; else ink_fill(document, node, ink); }                    // as the unit does: the line, or without one the fill
static void ink_text(void* label, u32 ink) { if (label && ink) ((word*)label)[L_COLOUR] = ink; }

static bool of_label(u32 at, Like* like) {
    if (!sound(at) || at_word(at) != LABEL_KIND) return false;
    const int* label = (const int*)at;
    like->y = label[L_Y]; like->high = label[L_HIGH]; like->scale = label[L_SCALE];
    return true;
}
static bool stock_like(int which, Like* like) {            // as the label the unit made, or, before it made one, as the place it will make it in
    static const char* const ID[LIKES] = { "preset1", "preset2", "preset3", "preset4", "preset5", "preset6", "preset7", "devicetitle", "erasetitle", "erasetext1", "erasetext2" };
    void* document = op1f_screen(TAPE_BROWSER);
    if (!document) return false;
    bool found = false;
    if (which == LIKE_TITLE) found = of_label(at_word(TITLE_LABEL), like);
    else if (which > LIKE_TITLE) found = of_label(at_word(BROWSER + 0x14u + (u32)(which - LIKE_ASK_TITLE) * 4u), like);
    if (!found) {
        word held[4] = { 0, (u32)document, 0, 0 };
        void* node = STOCK_FIND(held, ID[which], 1);
        if (!node) {
            if (which >= LIKE_TITLE) return false;
            const u32 screen = at_word(0x84c96580u + TAPE_BROWSER * 4u);
            if (!sound(screen) || at_word(screen + 4u) != (u32)document) return false;
            const u32 rows = at_word(screen + 0x18u), end = at_word(screen + 0x1cu);
            if (!sound(rows) || end < rows + (u32)(which + 1) * 4u || end > rows + 64u) return false;
            const u32 row = at_word(rows + (u32)which * 4u);
            if (!sound(row) || !of_label(at_word(row + 0x14u), like)) return false;
        } else {
            int box[4] = { 0x7fffffff, (int)0x80000000u, 0x7fffffff, (int)0x80000000u };
            ((BoundsFn)((*(u32**)node)[3]))(node, box);
            if (box[3] <= box[2]) return false;
            like->y = (box[2] >> 10) - ((int)at_word(0x84c9786cu) >> 10); like->high = (box[3] - box[2] + 512) >> 10; like->scale = 0;
        }
    }
    return like->high > 4 && like->high < 40 && like->y > -8 && like->y < 224;
}
static void make_like(void* label, const Like* like, bool place) {                                         // holds from the next text on
    int* to = (int*)label;
    if (!to || to[L_HIGH] <= 0) return;
    to[L_SCALE] = like->scale > 0 ? like->scale : (int)over((u32)(to[L_SCALE] * like->high), (u32)to[L_HIGH]);
    to[L_HIGH] = like->high;
    if (place) to[L_Y] = like->y;
}
static int label_high(void* label) { return label ? ((int*)label)[L_HIGH] : 0; }
static bool stock_bar(int* top, int* foot) {               // the bar behind the first row, in pixels
    *top = (int)at_word(BAR_BOX + 8u) >> 10; *foot = (int)at_word(BAR_BOX + 12u) >> 10;
    return *top > 20 && *foot > *top + 8 && *foot < *top + 40 && *foot < 100;
}
static bool letter_box(void* label, int i, int* box) {     // left, right, top and foot of a letter's place, in 1024ths, as the unit's own cursor asks it
    const u32* l = (const u32*)label;
    if (!l || !sound(l[L_STARTS]) || l[L_STARTS_END] < l[L_STARTS] + (u32)(i + 2) * 4u) return false;
    const int* starts = (const int*)l[L_STARTS];
    box[0] = starts[i]; box[1] = starts[i + 1]; box[2] = (int)l[L_TOP]; box[3] = (int)l[L_FOOT];
    return box[1] > box[0];
}
#endif

}  // namespace blackout
