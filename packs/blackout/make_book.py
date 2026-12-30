#!/usr/bin/env python3
"""Write blackoutbook.svg.make: the page of blackout's pattern browser, which the unit draws itself, in its own letters.

    python3 make_book.py

The four buttons are the unit's own: the page is its picture tbuttons.svg, taken from its disk when it starts, with the
shapes below put in behind them (open-field/docs/base.md, "Level 1: pictures"). The colours here only stand in: the pack
gives every part the one of the unit's palette (blackout_stock.h), and the texts the size of the tape browser's.
A text's placeholder is an upright stroke: where it begins and how high its letters are. The unit knows no arcs, no number
with more than four digits behind the point, and no name with `_x` in it.
"""

import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
BLUE, LIGHT_BLUE, OFF_BLUE, GREY, LIGHT, RED, DIM, BLACK = "#3C6087", "#4C7DA8", "#2F3B48", "#A2A4A6", "#CDD0C2", "#E52817", "#373D42", "#000000"
ROWS, TOP, PITCH, HIGH = 7, 39, 22, 15                     # the list's; how high its letters are
out = []


def number(v):
    return f"{v:.2f}".rstrip("0").rstrip(".")


def box(x, y, w, h, r, fill=None, stroke=None, wide=2):
    """A box with round corners."""
    k = r * 0.4477                                         # where a quarter circle's handles are, from the corner
    n = [number(v) for v in (x, y, x + w, y + h, x + r, y + r, x + w - r, y + h - r, x + k, y + k, x + w - k, y + h - k)]
    l, t, right, foot, lr, tr, rr, fr, lk, tk, rk, fk = n
    d = f"M{lr},{t}H{rr}C{rk},{t},{right},{tk},{right},{tr}V{fr}C{right},{fk},{rk},{foot},{rr},{foot}H{lr}C{lk},{foot},{l},{fk},{l},{fr}V{tr}C{l},{tk},{lk},{t},{lr},{t}z"
    look = f'fill="{fill}"' if fill else f'fill="none" stroke="{stroke}" stroke-width="{wide}"'
    out.append(f'<path {look} d="{d}"/>')


def plain(x, y, w, h, fill):
    out.append(f'<path fill="{fill}" d="M{number(x)},{number(y)}H{number(x + w)}V{number(y + h)}H{number(x)}z"/>')


def text(name, x, y, colour, high=HIGH):
    """A place for a text, its top at y. The unit makes the letters as high as the stroke is, always with the same thin
    pen, so small ones look bold; a scale on a group round it does not count."""
    out.append(f'<g id="{name}"><path fill="none" stroke="{colour}" stroke-width="1.3" stroke-linecap="square" d="M{number(x)},{number(y + high)}V{number(y)}"/></g>')


def group(name):
    out.append(f'<g id="{name}">')


def end():
    out.append("</g>")


def shape(name, draw, *arguments):
    """A shape in a group of its own: the group is moved and hidden, the shape in it, `name`_f, is given its colour."""
    group(name)
    draw(*arguments)
    out[-1] = out[-1].replace("<path ", f'<path id="{name}_f" ', 1)
    end()


def main():
    shape("book_blue", box, 0, 0, 238.5, 27.5, 5, BLUE)
    text("book_whose", 119.25, 6.5, BLACK)
    shape("book_red", box, 241.5, 0, 238.5, 27.5, 5, RED)
    text("book_head", 360.75, 6.5, LIGHT)
    group("book_bar")
    shape("book_track", plain, 235, 38, 2, 157, OFF_BLUE)
    shape("book_thumb", plain, 0, 0, 16, 16, BLUE)         # these three are given their place and size by the pack
    end()
    shape("book_here", plain, 0, 0, 16, 16, OFF_BLUE)     # the dimmed one of the knob that chooses
    shape("book_cursor", plain, 0, 0, 16, 16, BLUE)
    for row in range(ROWS):
        text(f"book_row{row + 1}", 9, TOP + 3.5 + row * PITCH, LIGHT_BLUE)
    for name, at in (("book_length", 257), ("book_grid", 361), ("book_swing", 465)):
        text(name, at, 169, GREY, 10)
    group("book_ask")
    shape("book_sheet", box, 108, 36, 265, 146, 10, LIGHT)
    shape("book_strip", box, 113, 41, 255, 30, 6, RED)
    text("book_ask1", 240.5, 48.5, LIGHT)
    text("book_ask2", 240.5, 79, BLACK, 10)
    text("book_ask3", 240.5, 97, BLACK, 10)
    for i in range(4):
        shape(f"book_up{i + 1}", box, 113 + i * 65, 117, 60, 60, 6, GREY)
        text(f"book_digit{i + 1}", 143 + i * 65, 137.5, BLACK, 19)
        group(f"book_down{i + 1}")
        shape(f"book_lit{i + 1}", box, 113 + i * 65, 117, 60, 60, 6, RED)
        text(f"book_hit{i + 1}", 143 + i * 65, 137.5, LIGHT, 19)
        end()
    end()
    ours = "\n".join(out) + "\n"
    assert not re.search(r"\.\d{5}|_x", ours) and not re.search(r' d="[^"]*[^MLHVCSz0-9.,\-"]', ours)
    with open(os.path.join(HERE, "blackoutbook.svg.make"), "w", encoding="ascii", newline="\n") as f:
        f.write(f"op1f picture 1\nsize {9734 + len(ours)}\nfrom tbuttons.svg 9734 162160ac\nadd end {len(ours)}\n{ours}\n")          # the block, and the newline that must stand behind it


if __name__ == "__main__":
    main()
