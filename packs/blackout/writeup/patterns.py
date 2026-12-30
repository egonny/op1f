#!/usr/bin/env python3
"""Draws the proposal for blackout's pattern browser into still/04-patterns.svg. A drawing only, no pack code.

    python3 patterns.py

It is laid out as the unit's tape browser: a blue half with what is chosen, an ochre half with the list, and what T1 to
T4 do along the bottom. Where the tape browser shows the tape machine, this shows the pattern's wires and birds.
"""

import draw as d

DRUMS = {0: d.BEAT[3], 2: d.BEAT[2], 6: d.BEAT[1], 8: d.BEAT[0]}
OTHER = {0: [(0, 1), (6, .8), (16, 1), (22, .8), (26, .6)], 4: [(8, 1), (24, 1)], 9: [(s, .4 + .3 * (s % 8 == 4)) for s in range(2, 32, 4)]}
SPLIT = 280                                                  # between the halves
LEFT, RIGHT, TOP, LOW = 14, 264, 44, 156
LIST = ("NAME", "LOAD", "NEW", "DELETE")
SHIFTED = ("NAME", "LOAD", "COPY", "DELETE")
NAMING = ("OK", "NEXT", "CANCEL", "DELETE")


def pills(words, lit=None):
    out = ""
    for i, (word, colour) in enumerate(zip(words, (d.BLUE, d.OCHRE, d.LIGHT, d.RED))):
        x, wide = 4 + i * 131, 79
        edge = f' stroke="{d.LIGHT}" stroke-width="2"' if i == lit else ""
        out += f'<rect x="{x}" y="197" width="{wide}" height="21" rx="7" fill="{colour}"{edge}/>'
        out += d.text(x + wide / 2, 201.5, word, "#000" if i == 2 else d.LIGHT, 2.0, 1.7, "centre")
    return out


def heads(left, right="PATTERNS"):
    out = f'<rect x="4" y="4" width="{SPLIT - 6}" height="25" rx="3" fill="{d.BLUE}"/>' + d.text(SPLIT / 2, 9, left, "#000", 2.5, 1.6, "centre")
    return out + f'<rect x="{SPLIT + 2}" y="4" width="{474 - SPLIT}" height="25" rx="3" fill="{d.OCHRE}"/>' + d.text((SPLIT + 478) / 2, 9, right, "#000", 2.5, 1.6, "centre")


def rows(names, at, cursor=None):
    """The list. `cursor`: the letter being chosen, while the pattern is named."""
    out = d.line(SPLIT, 38, SPLIT, 186, d.DIM, 3) + d.line(SPLIT, 38, SPLIT, 100, d.BLUE, 3)
    size, step = 2.4, 5.6 * 2.4
    for i, name in enumerate(names):
        x, y = SPLIT + 14, 42 + i * 24
        if i == at and cursor is None:
            out += f'<rect x="{x - 5}" y="{y - 4}" width="188" height="22" fill="{d.DIM}"/><rect x="{x - 5}" y="{y - 4}" width="4" height="22" fill="{d.RED}"/>'
        elif i == at:
            out += f'<rect x="{x + cursor * step - 2.5:.1f}" y="{y - 4}" width="{step + 1:.1f}" height="22" fill="{d.RED}"/>'
        out += d.text(x, y, name, d.LIGHT if i == at else d.OCHRE, size, 1.6)
    return out


def small(loop, said):
    """The chosen pattern: its wires and birds, small, and its length, grid and swing."""
    out, order = "", sorted(loop, reverse=True)
    for i in range(9):
        x = LEFT + i * (RIGHT - LEFT) / 8
        out += d.line(x, TOP if i % 4 == 0 else TOP + 12, x, LOW, d.WIRE if i % 4 == 0 else d.DIM, 2 if i % 4 == 0 else 1)
    gap, w = (LOW - TOP - 24) / max(1, len(order) - 1), (RIGHT - LEFT) / 8
    for k, key in enumerate(order):
        y = TOP + 17 + k * gap
        for i in range(8):
            out += f'<path d="M{LEFT + i * w:.1f} {y:.1f} q{w / 2:.1f} 5 {w:.1f} 0" fill="none" stroke="{d.WIRE}"/>'
        for step, strength in loop[key]:
            out += d.bird(LEFT + (step + .5) * (RIGHT - LEFT) / 32, y + 2, d.LIGHT, .5 + .22 * strength)
    for x, word in zip((LEFT, 112, 208), said):
        out += d.text(x, 169, word, d.GREY, 1.9, 1.4)
    return out


if __name__ == "__main__":
    names, facts = ["DRUM 01", "DRUM 02", "TRY 2"], ("2 BARS", "1/16", "54%")
    d.sheet("04-patterns.svg", [
        (heads("DRUM") + rows(names, 1) + small(DRUMS, facts) + pills(LIST), "THE BROWSER   OCHRE CHOOSES"),
        (heads("DRUM") + rows(names, 1) + small(DRUMS, facts) + pills(SHIFTED), "SHIFT HELD   NEW IS COPY"),
        (heads("DRUM") + rows(names, 2, 4) + small(OTHER, ("2 BARS", "1/16", "50%")) + pills(NAMING), "NAME   BLUE PLACE  OCHRE LETTER"),
        (heads("DRUM") + rows(names, 1) + small(DRUMS, facts) + pills(LIST, 1), "LOAD   WAITS FOR THE LOOP"),
    ], 2)
