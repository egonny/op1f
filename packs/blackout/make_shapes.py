#!/usr/bin/env python3
"""Write blackout_shapes.h: the birds, letters and curves of blackout's page, as covers (0 to 255 a pixel) and tables.

    python3 make_shapes.py > blackout_shapes.h

The drawing itself is writeup/draw.py's and writeup/animate.py's; here it is laid out for the unit, which only blends.
"""

import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "writeup"))
sys.dont_write_bytecode = True
import draw as d  # noqa: E402

FINE = 6                                                   # samples a pixel, each way


def cover(wide, high, inside):
    out = []
    for y in range(high):
        for x in range(wide):
            n = sum(inside(x + (i + 0.5) / FINE, y + (j + 0.5) / FINE) for i in range(FINE) for j in range(FINE))
            out.append(round(255 * n / FINE ** 2))
    return out


def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1


def polygon(*p):
    def inside(x, y):
        odd = False
        for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1]):
            if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
                odd = not odd
        return odd
    return inside


def stroke(x0, y0, x1, y1, width):
    dx, dy = x1 - x0, y1 - y0
    size = dx * dx + dy * dy

    def inside(x, y):
        t = max(0, min(1, ((x - x0) * dx + (y - y0) * dy) / size)) if size else 0
        return (x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2 <= width * width / 4
    return inside


def rounded(x0, y0, x1, y1, r):
    def inside(x, y):
        if not (x0 <= x <= x1 and y0 <= y <= y1):
            return False
        ex, ey = max(x0 + r - x, x - x1 + r, 0), max(y0 + r - y, y - y1 + r, 0)
        return ex * ex + ey * ey <= r * r
    return inside


def anyof(shapes):
    return lambda x, y: any(s(x, y) for s in shapes)


# ---- the birds: animate.bird, in the poses it passes through

BIRD_W, BIRD_H, BIRD_X, BIRD_Y = 24, 22, 12, 20            # the feet are at 12, 20
SIZES = (0.62, 0.74, 0.86, 0.98, 1.10)
POSES = [(0, 0, 0), (0, 0, 0.5), (0, 0, 1), (0.4, 0, 0.6), (0.75, -0.5, 0.2), (0.75, 0.5, 0.2)] + [(1, b, 0) for b in (-1, -0.5, 0, 0.5, 1)]


def bird(size, spread, beat, crouch):
    def mid(a, b):
        return a + (b - a) * spread
    leg, sink, turn = 3 * (1 - 0.75 * spread), 1.7 * crouch, math.radians(9 * crouch - 7 * spread)
    body = [ellipse(0, -6, 4.4, 3.5), ellipse(3.4, -10, 2.5, 2.5), polygon((5.4, -11), (8.4, -9.8), (5.4, -9)),
            polygon((-3, -7.4), (mid(-8.2, -9), mid(-2.2, -5.5)), (mid(-2.2, -3), -4.2))]
    if spread:
        body.append(polygon((-2.6, -7), (mid(-3, -4.8), mid(-6, -7.5 - 8.5 * beat)), (2.6, -7)))
    legs = anyof([stroke(-0.6, -3, -0.6, leg - 3, 0.8), stroke(1.4, -3, 1.4, leg - 3, 0.8)])
    body, c, s = anyof(body), math.cos(-turn), math.sin(-turn)

    def inside(x, y):
        x, y = (x - BIRD_X) / size, (y - BIRD_Y) / size
        bx, by = x, y - sink + 5
        return legs(x, y) or body(bx * c - by * s, bx * s + by * c - 5)
    return cover(BIRD_W, BIRD_H, inside)


# ---- the letters: draw.FONT, a face for each size in use

FACES = {"HEAD": (3.0, 1.5, "0123456789/%TFREBAS"), "TAG": (2.2, 1.7, "HOLDUBERASPFN"), "COUNT": (2.5, 1.5, "0123456789."),
         "WORD": (2.6, 1.4, "SWITCHEDOF"), "LABEL": (1.5, 1.2, "ABCDEFG#0123456789"), "BAR": (1.3, 1.1, "12345678"), "BIG": (8.0, 3.0, "1234")}
EDGE = 2


def letter(size, width, strokes):
    lines = []
    for s in strokes:
        p = [(EDGE + int(q[0]) * size, EDGE + int(q[1]) * size) for q in s.split()]
        lines += [stroke(*a, *b, width) for a, b in zip(p, p[1:])]
    w, h = math.ceil(4 * size + 2 * EDGE), math.ceil(6 * size + 2 * EDGE)
    return w, h, cover(w, h, anyof(lines))


def table(kind, name, values, note):
    print(f"\n// {note}\nstatic const {kind} {name}[{len(values)}] = {{")
    for i in range(0, len(values), 24):
        print("    " + ", ".join(str(v) for v in values[i:i + 24]) + ",")
    print("};")


def main():
    shapes, data, names = [], [], []

    def add(w, h, ax, ay, pixels):                         # without the empty rows and columns around it
        rows = [y for y in range(h) if any(pixels[y * w:y * w + w])]
        columns = [x for x in range(w) if any(pixels[x::w])]
        x0, y0, x1, y1 = columns[0], rows[0], columns[-1] + 1, rows[-1] + 1
        pixels = [pixels[y * w + x] for y in range(y0, y1) for x in range(x0, x1)]
        w, h, ax, ay = x1 - x0, y1 - y0, ax - x0, ay - y0
        shapes.append((len(data), w, h, ax, ay))
        data.extend(pixels)
        return len(shapes) - 1

    for size in SIZES:
        for pose in POSES:
            add(BIRD_W, BIRD_H, BIRD_X, BIRD_Y, bird(size, *pose))
    faces = []
    for name, (size, width, letters) in FACES.items():
        at = [255] * 64
        for c in letters:
            at[ord(c) - 32] = add(*(lambda g: (g[0], g[1], EDGE, EDGE, g[2]))(letter(size, width, d.FONT[c])))
        faces.append((name, round(5.6 * size * 256), round((4 * size + 0) * 256), at))

    def named(name, *shape):
        names.append((name, add(*shape)))
    named("MARKER", 10, 7, 5, 0, cover(10, 7, polygon((0.5, 0), (9.5, 0), (5, 6))))
    named("SIGN_REC", 12, 12, 6, 6, cover(12, 12, ellipse(6, 6, 5, 5)))
    named("SIGN_PLAY", 11, 13, 0, 0, cover(11, 13, polygon((1, 0.5), (1, 11.5), (10, 6))))
    for i, r in enumerate((1.7, 2.1, 2.5, 2.9, 3.4)):
        named(f"DOT_{i}", 8, 8, 4, 4, cover(8, 8, ellipse(4, 4, r, r)))
    u, caps, holes, pills = 8, [], [], []
    for start, wide, at in ((0, 1.5, 1), (1.5, 1, 2), (2.5, 1.5, 3), (4, 1.5, 5), (5.5, 1.5, 6)):
        caps.append(rounded(start * u + 0.4, 0.4, (start + wide) * u - 0.4, u - 0.4, 1.2))
        holes.append(ellipse(at * u, u / 2, 2.7, 2.7))
    for i in range(7):
        caps.append(rounded(i * u + 0.4, u + 0.4, (i + 1) * u - 0.4, 3 * u - 0.4, 1.2))
        outer, inner = rounded(i * u + 1.1, u + 1.1, (i + 1) * u - 1.1, 3 * u - 1.1, 2.9), rounded(i * u + 1.6, u + 1.6, (i + 1) * u - 1.6, 3 * u - 1.6, 2.4)
        pills.append(lambda x, y, o=outer, n=inner: o(x, y) and not n(x, y))
    named("KEY_CAPS", 7 * u, 3 * u, 0, 0, cover(7 * u, 3 * u, anyof(caps)))
    named("KEY_HOLES", 7 * u, u, 0, 0, cover(7 * u, u, anyof(holes)))
    named("KEY_PILLS", 7 * u, 3 * u, 0, 0, cover(7 * u, 3 * u, anyof(pills)))
    named("KEY_ROUND", u, u, 4, 0, cover(u, u, ellipse(4, 4, 2.7, 2.7)))
    named("KEY_LONG", u, 2 * u, 0, 0, cover(u, 2 * u, rounded(1.35, 1.35, 6.65, 14.65, 2.65)))
    outer, inner = rounded(0.3, 0.3, 59.5, 20.7, 3.4), rounded(1.7, 1.7, 58.1, 19.3, 2.3)
    # the top of a power pole, seen from near: an arm, and an insulator near either end
    top = [rounded(1.5, 9, 29.5, 11.4, 0.8)]
    for x in (5.5, 25.5):                                  # a cap on a neck, wider than it is high
        top += [rounded(x - 3, 3.6, x + 3, 6.2, 1.3), rounded(x - 1.1, 5, x + 1.1, 9.5, 0.2)]
    named("POLE_TOP", 31, 12, 15, 0, cover(31, 12, anyof(top)))
    named("HOLD_OFF", 60, 21, 0, 0, cover(60, 21, lambda x, y: outer(x, y) and not inner(x, y)))

    print("// Generated by make_shapes.py; do not edit by hand.\n#pragma once\n\nnamespace blackout {\n")
    print("struct Shape { unsigned at; unsigned char w, h; signed char ax, ay; };                     // ax, ay: which of its pixels is put at the place asked for")
    print("struct Face { int step, wide; unsigned char glyph[64]; };        // Q8: from a letter to the next, a letter; its shapes from ' ' on, 255 none")
    print(f"enum {{ POSES = {len(POSES)}, SIZES = {len(SIZES)}, SHAPES = {len(shapes)} }};")
    print("enum { " + ", ".join(f"{n} = {i}" for n, i in names) + " };")
    table("unsigned char", "COVER", data, "Every shape's cover, row by row.")
    print("\nstatic const Shape SHAPE[SHAPES] = {")
    for s in shapes:
        print("    { %d, %d, %d, %d, %d }," % s)
    print("};")
    for name, step, wide, at in faces:
        print(f"\nstatic const Face {name}_FACE = {{ {step}, {wide}, {{ {', '.join(map(str, at))} }} }};")
    table("short", "HANG", [round(256 * 4 * t * (1 - t)) for t in ((i + 0.5) / 104 for i in range(104))], "How far a wire hangs between two poles, Q8.")
    table("short", "SHAKE", [round(256 * 16 * 2.6 * math.exp(-6 * s) * math.sin(26 * s)) for s in (i * 0.016 for i in range(44))],
          "How a wire gives after a hop on it, 16 ms a step, Q8 of a sixteenth of a pixel.")
    table("short", "WAVE", [round(256 * math.sin(2 * math.pi * i / 64)) for i in range(64)], "A circle in 64 steps, Q8.")
    table("short", "HOP", [round(16 * 5 * math.sin(math.pi * i * 16 / 240)) for i in range(16)], "A bird's hop when its note plays, 16 ms a step, Q4.")
    table("short", "CLOSE", [0] + [round(16 * (min(27, 126 / n) if n <= 8 else 102 / (n - 1))) for n in range(1, 25)], "From a wire to the next for so many wires, Q4.")
    table("unsigned char", "CORNER", cover(3, 3, rounded(0, 0, 40, 40, 3)), "The top left corner of a tag.")
    print("\n}  // namespace blackout")


if __name__ == "__main__":
    main()
