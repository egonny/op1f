#!/usr/bin/env python3
"""The manual's pictures: blackout's real page as SVG, into ../pictures.

    OPEN_FIELD=... python3 screens.py [folder for the same moments as the unit's pixels]

test/still.cpp runs the pack on the pretend unit and lists what is on the page at each moment. The same things are drawn
here from what the unit's shapes were made of (draw.py, make_shapes.py), so the pictures are the page, only sharper.
"""

import math
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.dirname(HERE)
sys.path.insert(0, PACK)
sys.dont_write_bytecode = True
import draw as d  # noqa: E402
import make_shapes as m  # noqa: E402

BOX, SHAPED, SPAN, TAG, CURRENT = range(1, 6)
LEFT, RIGHT, CELLS = 34, 450, 24
W, H = 480, 224


def n(v):
    return f"{v:.2f}".rstrip("0").rstrip(".") if "." in f"{v:.2f}" else f"{v:.2f}"


def rect(x0, y0, x1, y1, r=0):
    return f'<rect x="{n(x0)}" y="{n(y0)}" width="{n(x1 - x0)}" height="{n(y1 - y0)}"' + (f' rx="{n(r)}"/>' if r else "/>")


def ring(x0, y0, x1, y1, r, width):                        # an outline whose outer edge is the box
    h = width / 2
    return rect(x0 + h, y0 + h, x1 - h, y1 - h, r - h).replace("/>", f' fill="none" stroke-width="{n(width)}"/>')


def ellipse(cx, cy, rx, ry):
    return f'<ellipse cx="{n(cx)}" cy="{n(cy)}" rx="{n(rx)}" ry="{n(ry)}"/>'


def polygon(*p):
    return '<path d="M' + " L".join(f"{n(x)} {n(y)}" for x, y in p) + ' Z"/>'


def bird(size, spread, beat, crouch):                      # make_shapes.bird, its feet at 0, 0
    def mid(a, b):
        return a + (b - a) * spread
    leg, sink, turn = 3 * (1 - 0.75 * spread), 1.7 * crouch, 9 * crouch - 7 * spread
    body = [ellipse(0, -6, 4.4, 3.5), ellipse(3.4, -10, 2.5, 2.5), polygon((5.4, -11), (8.4, -9.8), (5.4, -9)),
            polygon((-3, -7.4), (mid(-8.2, -9), mid(-2.2, -5.5)), (mid(-2.2, -3), -4.2))]
    if spread:
        body.append(polygon((-2.6, -7), (mid(-3, -4.8), mid(-6, -7.5 - 8.5 * beat)), (2.6, -7)))
    legs = f'<path d="M-0.6 -3 V{n(leg - 3)} M1.4 -3 V{n(leg - 3)}" stroke-width="0.8" stroke-linecap="round"/>'
    return f'<g transform="scale({size})">{legs}<g stroke="none" transform="translate(0 {n(sink - 5)}) rotate({n(turn)}) translate(0 5)">{"".join(body)}</g></g>'


def letter(size, width, strokes):
    lines = "".join("M" + " L".join(f"{n(int(q[0]) * size)} {n(int(q[1]) * size)}" for q in s.split()) for s in strokes)
    return f'<path d="{lines}" fill="none" stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round"/>'


def shapes():
    """Every shape in the order make_shapes.py numbers them, each around the spot it is put at."""
    solid = lambda *parts: f'<g stroke="none">{"".join(parts)}</g>'
    out = [bird(size, *pose) for size in m.SIZES for pose in m.POSES]
    for size, width, letters in m.FACES.values():
        out += [letter(size, width, m.d.FONT[c]) for c in letters]
    out += [solid(polygon((-4.5, 0), (4.5, 0), (0, 6))), solid(ellipse(0, 0, 5, 5)), solid(polygon((1, 0.5), (1, 11.5), (10, 6)))]
    out += [solid(ellipse(0, 0, r, r)) for r in (1.7, 2.1, 2.5, 2.9, 3.4)]
    u, upper = 8, ((0, 1.5, 1), (1.5, 1, 2), (2.5, 1.5, 3), (4, 1.5, 5), (5.5, 1.5, 6))
    out.append(solid(*[rect(s * u + 0.4, 0.4, (s + w) * u - 0.4, u - 0.4, 1.2) for s, w, _ in upper],
                     *[rect(i * u + 0.4, u + 0.4, (i + 1) * u - 0.4, 3 * u - 0.4, 1.2) for i in range(7)]))
    out.append(solid(*[ellipse(at * u, u / 2, 2.7, 2.7) for _, _, at in upper]))
    out.append("".join(ring(i * u + 1.1, u + 1.1, (i + 1) * u - 1.1, 3 * u - 1.1, 2.9, 0.5) for i in range(7)))
    out += [solid(ellipse(0, 4, 2.7, 2.7)), solid(rect(1.35, 1.35, 6.65, 14.65, 2.65))]
    top = [rect(-13.5, 9, 14.5, 11.4, 0.8)]
    for x in (-9.5, 10.5):
        top += [rect(x - 3, 3.6, x + 3, 6.2, 1.3), rect(x - 1.1, 5, x + 1.1, 9.5, 0.2)]
    out += [solid(*top), ring(0.3, 0.3, 59.5, 20.7, 3.4, 1.4)]
    return out


def colours():
    """The unit has 16 bits for a colour. Back from those to the colours they were meant to be."""
    with open(os.path.join(PACK, "blackout_scene.h"), encoding="utf-8") as f:
        found = re.findall(r"(\w+) = \{ 0x(\w\w), 0x(\w\w), 0x(\w\w) \}", f.read())
    named = {k: tuple(int(v, 16) for v in rgb) for k, *rgb in found}
    return named, {(r >> 3) << 11 | (g >> 2) << 5 | b >> 3: f"#{r:02x}{g:02x}{b:02x}" for r, g, b in named.values()}


NAMED, MEANT = colours()
SHAPES = shapes()


def colour(c):
    return MEANT.get(c) or f"#{(c >> 11) * 255 // 31:02x}{(c >> 5 & 63) * 255 // 63:02x}{(c & 31) * 255 // 31:02x}"


def stretch(x, y, wide, hang, a, b):
    """A wire between two poles, or the part of it from a to b (0 to 1): a parabola, `hang` deep."""
    at = lambda p, q: y + 4 * hang * ((p + q) / 2 - p * q)
    return f"M{n(x + a * wide)} {n(at(a, a))} Q{n(x + (a + b) / 2 * wide)} {n(at(a, b))} {n(x + b * wide)} {n(at(b, b))}"


def draw(items):
    used, out = [], []
    for kind, key, flags, strength, x, y, w, h, c, more in items:
        ink, seen = colour(c), f' opacity="{n(strength / 16)}"' if strength < 16 and kind != CURRENT else ""
        if kind == BOX:
            out.append(rect(x / 16, y / 16, (x + w) / 16, (y + h) / 16).replace("/>", f' fill="{ink}"{seen}/>'))
        elif kind == SHAPED:
            if key not in used:
                used.append(key)
            flip = " scale(-1 1)" if flags & 1 else ""
            out.append(f'<use href="#s{key}" transform="translate({n(x / 16)} {n(y / 16)}){flip}" fill="{ink}" stroke="{ink}"{seen}/>')
        elif kind == SPAN:
            a, b = max(0, (LEFT - x / 16) / w), min(1, (RIGHT - x / 16) / w)
            if b > a:
                out.append(f'<path d="{stretch(x / 16, y / 16, w, h / 16, a, b)}" fill="none" stroke="{ink}" stroke-width="{n(more / 16)}"{seen}/>')
        elif kind == TAG:
            out.append(rect(x, y, x + w, y + h, 3).replace("/>", f' fill="{ink}"/>'))
            if more > 0:
                full = min(more / 16, w)
                out.append(f'<path d="M{n(x + full)} {y} H{x + 3} a3 3 0 0 0 -3 3 V{y + h - 3} a3 3 0 0 0 3 3 H{n(x + full)} Z" fill="{"#%02x%02x%02x" % NAMED["LIT_BLUE"]}"/>')
        elif kind == CURRENT:
            bits, hot, amber = w & 0xffff | key << 16, more & 0xffff | flags << 16, "#%02x%02x%02x" % NAMED["AMBER"]
            look = [None if not bits >> i & 1 else amber if hot >> i & 1 else ink for i in range(CELLS)] + [None]
            start = 0
            for i in range(1, CELLS + 1):
                if look[i] != look[start]:
                    if look[start]:
                        out.append(f'<path d="{stretch(x / 16, y / 16, strength, h / 16, start / CELLS, i / CELLS)}" fill="none" stroke="{look[start]}" stroke-width="2"/>')
                    start = i
    defs = "".join(f'<g id="s{k}">{SHAPES[k]}</g>' for k in sorted(used))
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{2 * W}" height="{2 * H}" viewBox="0 0 {W} {H}"><defs>{defs}<clipPath id="page"><rect width="{W}" height="{H}" rx="6"/></clipPath></defs>'
            f'<g clip-path="url(#page)"><rect width="{W}" height="{H}"/>\n' + "\n".join(out) + "\n</g></svg>\n")


# The browser's page the unit draws itself. Its letters and buttons are not ours to copy: here they are drawn in the letters
# of the mock-ups and as plain round bars, in about the same place, size and colour.
INK = {1: "#000000", 2: "#4d7ea9", 3: "#3d6087", 4: "#2c4362", 5: "#2f3b48", 7: "#8b663c", 8: "#51493f", 9: "#cdd0c2", 10: "#a1a3a5", 11: "#5b6770", 13: "#4a4c4e", 15: "#ef3e24", 17: "#5e3530"}


def leaf(rows, painted):
    with open(os.path.join(PACK, "blackoutbook.svg.make"), encoding="ascii") as f:
        page = f.read().split("\n", 4)[4]
    for i in range(4):
        x = i * 135 + 12
        page += (f'<g id="t{i + 1}"><path id="t{i + 1}bg" fill="none" stroke="#fff" stroke-width="20" stroke-linecap="round" d="M{x},212H{x + 51}"/>'
                 f'<g id="t{i + 1}text"><path fill="none" stroke="#fff" d="M{x + 25.5},217V207"/></g></g>\n')
    parts = {r[0]: (r[1] == "1", int(r[2]), int(r[3]), [int(v) / 1024 for v in r[5].split()], r[6]) for r in rows}
    for name, (on, align, ink, at, words) in parts.items():
        seat = re.search(rf'<g id="{name}"><path fill="none" stroke="#\w+"[^>]*d="M([\d.]+),([\d.]+)V([\d.]+)"/></g>', page)
        if seat:
            x, foot, top = map(float, seat.groups())
            drawn = d.text(x, top, words.upper().rstrip(), INK[ink], (foot - top) / 6, 1.5, ("left", "centre", "right")[align]) if on and words.strip() else ""
            page = page.replace(seat[0], drawn)
        elif ink:
            page = re.sub(rf'(<path id="{name}" (?:fill="none" stroke|fill))="#\w+"', rf'\1="{INK.get(ink)}"', page)
        else:
            if name == "book_cursor" and on:               # under the letter as it is drawn here
                letter = round((at[6] - 11) / 14.7)
                at[0], at[6] = 14 / 16, 9 + letter * 14 - 2
            moved = f' transform="matrix({" ".join(n(at[i]) for i in (0, 1, 3, 4, 6, 7))})"' if at != [1, 0, 0, 0, 1, 0, 0, 0, 1] else ""
            page = page.replace(f'<g id="{name}">', f'<g{moved}>' if on else '<g display="none">')
    asks = parts["book_ask"][0]
    seen = '<rect x="244" width="236" height="36"/><rect x="374" y="36" width="106" height="124"/>' if asks else '<rect x="244" width="236" height="160"/>'
    page = re.sub(r' id="\w+"', "", page)
    defs = re.search(r"<defs>(.*?)<clipPath", painted, re.S)[1]
    ours = re.search(r'<rect width="480" height="224"/>\n(.*)\n</g></svg>', painted, re.S)[1]
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{2 * W}" height="{2 * H}" viewBox="0 0 {W} {H}"><defs>{defs}<clipPath id="page"><rect width="{W}" height="{H}" rx="6"/></clipPath><clipPath id="seen">{seen}</clipPath></defs>'
            f'<g clip-path="url(#page)"><rect width="{W}" height="{H}"/>\n{page.strip()}\n<g clip-path="url(#seen)">\n{ours}\n</g></g></svg>\n')


def main():
    global LEFT, RIGHT
    module = os.path.join(os.environ.get("OPEN_FIELD", os.path.join(PACK, "../../open-field")), "module")
    with open(os.path.join(PACK, "blackout_shapes.h"), encoding="utf-8") as f:
        assert int(re.search(r"SHAPES = (\d+)", f.read())[1]) == len(SHAPES), "make_shapes.py has other shapes"
    with tempfile.TemporaryDirectory() as t:
        subprocess.run(["c++", "-std=gnu++14", "-O1", "-w", "-DOP1F_HOST", "-Dstatic_assert(...)=", "-I" + module, "-o", t + "/still", os.path.join(PACK, "test/still.cpp")], check=True)
        said = subprocess.run([t + "/still", *sys.argv[1:2]], check=True, capture_output=True, text=True, cwd=os.path.join(PACK, "test")).stdout
    to = os.path.join(PACK, "pictures")
    os.makedirs(to, exist_ok=True)
    for part in said.split("picture ")[1:]:
        listed, _, told = part.partition("leaf\n")
        name, *rows = listed.strip().split("\n")
        LEFT, RIGHT = (244, 480) if told else (34, 450)
        with open(os.path.join(to, name + ".svg"), "w", encoding="utf-8") as f:
            page = draw([tuple(map(int, r.split())) for r in rows])
            f.write(leaf([r.split("\t") for r in told.strip("\n").split("\n")], page) if told else page)


if __name__ == "__main__":
    main()
