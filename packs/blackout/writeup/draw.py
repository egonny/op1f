#!/usr/bin/env python3
"""Draws the proposals for blackout's screen (480 x 224, as the unit's) into still/ as SVG. Drawings only, no pack code.

    python3 draw.py
"""

import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
STILL = os.path.join(HERE, "still")
# The colours of the unit's own sequencer screens, as Teenage Engineering's OP-1 field guide draws them. A colour says
# whose a thing is: blue, ochre, grey and red are the four knobs'. Besides: light is what is there and what plays, red
# is also recording, slate and dark are the scenery.
BLUE, OCHRE, GREY, RED = "#3d6087", "#8b663c", "#a1a3a5", "#ef3e24"
LIGHT, WIRE, DIM = "#cdd0c2", "#5b6770", "#383e43"
TAG_BLUE, LIT_BLUE = "#2c4362", "#4d7ea9"                  # blue behind words; blue that has to stand out
STOP, PLAY, REC, ERASE, SHIFT = range(5)
W, H = 480, 224

# Thin letters on a 4 x 6 grid: strokes of points.
FONT = {
    "0": ["10 30 41 45 36 16 05 01 10"], "1": ["11 20 26"], "2": ["01 10 30 41 42 06 46"],
    "3": ["00 40 22 32 43 45 36 16 05"], "4": ["36 30 04 44"], "5": ["40 00 02 32 43 45 36 06"],
    "6": ["30 03 05 16 36 45 43 32 12 03"], "7": ["00 40 16"],
    "8": ["10 30 41 42 33 13 02 01 10", "13 04 05 16 36 45 44 33"], "9": ["16 43 41 30 10 01 02 13 33 42"],
    "/": ["06 40"], "%": ["06 40", "00 10 11 01 00", "35 45 46 36 35"],
    "A": ["06 02 20 42 46", "04 44"], "B": ["00 30 41 42 33 03", "33 44 45 36 06 00"],
    "C": ["41 30 10 01 05 16 36 45"], "D": ["00 30 41 45 36 06 00"], "E": ["40 00 06 46", "03 33"],
    "F": ["40 00 06", "03 33"], "I": ["20 26"], "K": ["00 06", "40 03 46"], "L": ["00 06 46"],
    "N": ["06 00 46 40"], "O": ["10 30 41 45 36 16 05 01 10"], "P": ["06 00 30 41 42 33 03"],
    "R": ["06 00 30 41 42 33 03", "23 46"], "S": ["41 30 10 01 02 13 33 44 45 36 16 05"],
    "T": ["00 40", "20 26"], "U": ["00 05 16 36 45 40"], "V": ["00 26 40"], "Y": ["00 23 40", "23 26"],
    "X": ["00 46", "40 06"], "G": ["41 30 10 01 05 16 36 45 43 23"], "H": ["00 06", "40 46", "03 43"],
    "M": ["06 00 23 40 46"], "W": ["00 16 23 36 40"], "Z": ["00 40 06 46"], " ": [], ".": ["25 26"],
    "-": ["13 33"], "?": ["01 10 30 41 42 23 24", "26 26"],
    "#": ["11 15", "31 35", "02 42", "04 44"],
}


def text(x, y, words, colour, size=3.0, width=1.5, anchor="left"):
    step = 5.6 * size
    whole = len(words) * step - 1.6 * size
    x -= {"left": 0, "centre": whole / 2, "right": whole}[anchor]
    out = []
    for letter in words:
        for stroke in FONT[letter]:
            at = " ".join(f"{x + int(p[0]) * size:.1f},{y + int(p[1]) * size:.1f}" for p in stroke.split())
            out.append(f'<polyline points="{at}" fill="none" stroke="{colour}" stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round"/>')
        x += step
    return "".join(out)


def tag(right, y, words, back, ink="#000"):
    wide = len(words) * 12.3 + 10
    return f'<rect x="{right - wide:.1f}" y="{y}" width="{wide:.1f}" height="21" rx="3" fill="{back}"/>' + text(right - wide / 2, y + 4, words, ink, 2.2, 1.7, "centre")


def line(x0, y0, x1, y1, colour, width=1.0):
    return f'<line x1="{x0:.1f}" y1="{y0:.1f}" x2="{x1:.1f}" y2="{y1:.1f}" stroke="{colour}" stroke-width="{width}"/>'


def dot(x, y, r, colour):
    return f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{r}" fill="{colour}"/>'


def bird(x, y, colour, size=1.0, flying=False, tilt=0):
    """A bird whose feet are at x, y. Its size is how hard the key was struck."""
    parts = ['<ellipse cx="0" cy="-6" rx="4.4" ry="3.5"/>', '<circle cx="3.4" cy="-10" r="2.5"/>', '<path d="M5.4 -11 L8.4 -9.8 L5.4 -9 Z"/>']
    if flying:
        parts.append('<path d="M-1.5 -8 L-7 -15.5 L2.4 -8.4 Z"/><path d="M-3.4 -6.5 L-9 -4.6 L-3.6 -4 Z"/>')
    else:
        parts.append('<path d="M-3 -7.4 L-8.2 -2.2 L-2.2 -4 Z"/>')
        parts.append(f'<path d="M-0.6 -3 V0 M1.4 -3 V0" stroke="{colour}" stroke-width="0.8"/>')
    return f'<g transform="translate({x:.1f} {y:.1f}) rotate({tilt}) scale({size})" fill="{colour}">{"".join(parts)}</g>'


LEFT, RIGHT, TOP, GAP = 34, 450, 72, 23
STEPS = 32
#        wire: (step, strength 0 to 1)
BEAT = {
    0: [(s, 0.55 if s % 4 else 0.85) for s in range(0, 32, 2)],                  # hat
    1: [(7, 0.6), (22, 0.6), (30, 0.8)],                                         # rim
    2: [(4, 1), (12, 1), (20, 1), (28, 1)],                                      # snare
    3: [(0, 1), (6, 0.8), (10, 1), (16, 1), (23, 0.7), (26, 1)],                 # kick
}


def across(step):
    return LEFT + (step + 0.5) * (RIGHT - LEFT) / STEPS


SPAN = (RIGHT - LEFT) / 8                                    # a beat


def hang(x, sag):
    """How far a wire hangs down at x: it is held up at every beat."""
    t = ((x - LEFT) % SPAN) / SPAN
    return sag * 4 * t * (1 - t)


def wire(y, sag, colour, width):
    path = f"M{LEFT} {y:.1f}" + "".join(f" q{SPAN / 2} {2 * sag:.1f} {SPAN} 0" for _ in range(8))
    return f'<path d="{path}" fill="none" stroke="{colour}" stroke-width="{width}"/>'


def posts(top, foot):
    """A tall pole at each bar, with its number, and a small one at each beat."""
    out = ""
    for beat in range(9):
        x = LEFT + beat * SPAN
        if beat % 4:
            out += line(x, top + 6, x, foot, DIM, 1.4)
        else:
            out += line(x, top - 10, x, foot, WIRE, 2.4) + line(x - 6, top - 5, x + 6, top - 5, WIRE, 1.8)
            if beat < 8:
                out += text(x + 9, top - 13, str(beat // 4 + 1), GREY, 1.3, 1.1)
    return out


COUNT = 370


def counter(head, mode=PLAY, still=False):
    """What the loop does and where it is: bar, beat, step. At the bottom right."""
    head, colour = int(head), RED if mode == REC else GREY if still or mode in (STOP, SHIFT) else LIGHT
    if mode == REC:
        sign = dot(COUNT + 5, 210, 5, RED)
    elif still or mode in (STOP, SHIFT):
        sign = f'<rect x="{COUNT + 1}" y="206" width="8.5" height="8.5" fill="{GREY}"/>'
    else:
        sign = f'<path d="M{COUNT + 1} 204.5 v11 l9 -5.5 z" fill="{LIGHT}"/>'
    return sign + text(COUNT + 20, 202, f"{head // 16 + 1}.{head % 16 // 4 + 1}.{head % 4 + 1}", colour, 2.5, 1.5)


def lifting(held=0.0, words="ERASE"):
    """At the bottom left while the lift key is held: what it does. `held`, 0 to 1: how far a hold that clears more
    than a note has come; the tag fills up."""
    wide = 8.5 + len(words) * 12.32
    full = f'<rect x="24" y="199" width="{wide * held:.1f}" height="21" rx="3" fill="{LIT_BLUE}"/>' if held > 0.03 else ""
    return f'<rect x="24" y="199" width="{wide:.1f}" height="21" rx="3" fill="{TAG_BLUE}"/>' + full + text(30, 203, words, LIGHT, 2.2, 1.7)


def header(mode=PLAY, hold=True, blue="1/16", swing="54%", bars="2 BARS"):
    """The four knobs' values over the picture, left to right as the knobs are, each in its knob's colour."""
    out = text(24, 14, blue, BLUE) + text(152, 14, swing, OCHRE)
    out += tag(262 + 6 * 12.3 + 10, 13, "DOUBLE", GREY) if mode == SHIFT else text(262, 14, bars, GREY)
    if hold:
        return out + tag(456, 13, "HOLD", RED)
    return out + f'<rect x="397.5" y="13.7" width="57.8" height="19.6" rx="3" fill="none" stroke="{DIM}" stroke-width="1.4"/>' + text(426.4, 17, "HOLD", DIM, 2.2, 1.7, "centre")


def playhead(step, colour):
    x = across(step)
    return line(x, 46, x, 194, colour, 2) + f'<path d="M{x - 4.5} 42 h9 l-4.5 6 z" fill="{colour}"/>'


def concept_grid():
    out = header()
    for s in range(STEPS + 1):
        x = LEFT + s * (RIGHT - LEFT) / STEPS
        out += line(x, 52, x, 190, GREY if s % 16 == 0 else WIRE if s % 4 == 0 else DIM, 1.4 if s % 4 == 0 else 1)
    for r in range(7):
        out += line(LEFT, 52 + r * 23, RIGHT, 52 + r * 23, WIRE)
    for row, notes in BEAT.items():
        for step, strength in notes:
            out += dot(LEFT + step * (RIGHT - LEFT) / STEPS, 75 + row * 23, 2.4 + 1.6 * strength, OCHRE)
    x = LEFT + 10 * (RIGHT - LEFT) / STEPS
    return out + line(x, 50, x, 192, LIGHT, 2.4)


def concept_tape():
    out, cx, cy, wide = header(), 240, 122, 112

    def around(turn, away):                                # a place on the loop, 0 to 1 from the top left, clockwise
        r, run = 52 + away, 2 * wide
        whole = 2 * run + 2 * math.pi * 52
        d = turn * whole
        if d < run:
            return cx - wide + d, cy - r
        d -= run
        if d < math.pi * 52:
            a = d / 52 - math.pi / 2
            return cx + wide + r * math.cos(a), cy + r * math.sin(a)
        d -= math.pi * 52
        if d < run:
            return cx + wide - d, cy + r
        a = (d - run) / 52 + math.pi / 2
        return cx - wide + r * math.cos(a), cy + r * math.sin(a)

    for lane in range(4):
        r = 52 + 7 - lane * 8
        out += f'<rect x="{cx - wide - r}" y="{cy - r}" width="{2 * (wide + r)}" height="{2 * r}" rx="{r}" fill="none" stroke="{WIRE}"/>'
    for x in (cx - wide, cx + wide):
        out += f'<circle cx="{x}" cy="{cy}" r="20" fill="none" stroke="{GREY}" stroke-width="1.5"/>'
        for a in range(3):
            out += line(x, cy, x + 20 * math.cos(a * 2.1), cy + 20 * math.sin(a * 2.1), GREY, 1.5)
    for row, notes in BEAT.items():
        for step, strength in notes:
            x, y = around(step / STEPS, 7 - row * 8)
            out += dot(x, y, 2.0 + 1.4 * strength, LIGHT)
    (x0, y0), (x1, y1) = around(10 / STEPS, 14), around(10 / STEPS, -24)
    return out + line(x0, y0, x1, y1, LIGHT, 2.4)


NAMES = ("F", "F#", "G", "G#", "A", "A#", "B", "C", "C#", "D", "D#", "E")      # the unit's 24 keys start at F
FLOOR, CEILING = 190, 58


def full_keys(used, sounding=(), held=None, mark=LIT_BLUE):
    """The unit's own 24 keys, as the unit's Finger sequencer draws them (there one octave, from F as here): caps with
    a round key in the upper row and a long one in the lower. Its measures, a lower cap being 8 wide: 16 high, the
    upper row 8. The caps are slate, as unlit keys are in Hold: on Finger's grey, light hardly shows this small. A key in the loop is filled light, one sounding ochre, the one held in `mark`."""
    def colour(k):
        return mark if k == held else OCHRE if k in sounding else LIGHT if k in used else None

    def cap(x, y, wide, high):
        return f'<rect x="{x + 0.4:.1f}" y="{y + 0.4:.1f}" width="{wide - 0.8:.1f}" height="{high - 0.8:.1f}" rx="1.2" fill="{WIRE}"/>'
    out, unit, top = "", 8, 197
    for octave in range(2):
        x = 184 + octave * 7 * unit
        for k, start, wide, at in ((1, 0, 1.5, 1), (3, 1.5, 1, 2), (5, 2.5, 1.5, 3), (8, 4, 1.5, 5), (10, 5.5, 1.5, 6)):
            out += cap(x + start * unit, top, wide * unit, unit) + dot(x + at * unit, top + unit / 2, 2.7, colour(k + 12 * octave) or "#000")
        for i, k in enumerate((0, 2, 4, 6, 7, 9, 11)):
            shade = colour(k + 12 * octave)
            look = f'fill="{shade}"' if shade else f'fill="none" stroke="{GREY}" stroke-width="0.5"'
            out += cap(x + i * unit, top + unit, unit, 2 * unit) + f'<rect x="{x + i * unit + 1.35:.2f}" y="{top + unit + 1.35:.2f}" width="5.3" height="13.3" rx="2.65" {look}/>'
    return out


HEAD = {STOP: GREY, PLAY: LIGHT, REC: RED, ERASE: LIT_BLUE, SHIFT: GREY}


def crowd(loop, chosen, head, mode=PLAY, gone=(), landing=None, hold=True, still=False):
    """Any number of sounds: `loop` is key: notes. A wire only for a key in the loop, low keys at the bottom. Up to 8
    all are birds; above that the wire of the key last played keeps its birds and the others close up into dots.
    `gone`: the chosen wire's steps being erased; `landing`: the step on it being recorded."""
    order, many = sorted(loop, reverse=True), len(loop) > 8
    room = FLOOR - CEILING - 6
    close = (room - 24) / (len(order) - 1) if many else min(27, room / max(1, len(order)))
    y, sounding, flock = FLOOR - 7 - (close * (len(order) - 1) + 24 if many else close * len(order)), set(), ""
    out = header(mode, hold) + posts(CEILING, FLOOR + 4) + playhead(head, HEAD[mode])
    for key in order:
        mine = key == chosen
        y += 24 if many and mine else close
        sag = 4 if not many or mine else 1.5
        shade = LIT_BLUE if mine and mode == ERASE else GREY if mine else WIRE
        out += wire(y, sag, shade, 1.5 if mine else 0.9)
        if mine or not many:
            out += text(27, y - 5, NAMES[key % 12], LIGHT if mine else GREY, 1.5, 1.2, "right")
        for step, strength in loop[key]:
            x = across(step)
            at, now = y + hang(x, sag), step == head and mode in (PLAY, REC)
            size = (0.72 + 0.38 * strength) * min(1, close / 17 if not many else 1)
            if mine and step in gone:
                late = max(gone) - step
                if late < 6:
                    flock += bird(x + 5 + late, at - 11 - late * 5, LIT_BLUE, size, True, -14)
                continue
            if mine and step == landing:
                flock += bird(x + 3, at - 7, RED, size, True, -8)
                continue
            if now:
                sounding.add(key)
            if many and not mine:
                out += dot(x, at, 1.5 + strength, OCHRE if now else LIGHT)
            else:
                flock += bird(x, at - (3 if now else 0), OCHRE if now else LIGHT, size)
    if not loop:
        out += text(240, 118, "PLAY A KEY", GREY, 2.6, 1.4, "centre")
    held = chosen if landing is not None or mode == ERASE else None
    return out + flock + full_keys(loop, sounding, held, RED if mode == REC else LIT_BLUE) + counter(head, mode, still) + (lifting() if mode == ERASE else "")


FOUR = {0: BEAT[3], 2: BEAT[2], 6: BEAT[1], 8: BEAT[0]}
EIGHT = {0: BEAT[3], 2: BEAT[2], 4: [(12, 0.6), (28, 0.9)], 6: BEAT[1], 8: BEAT[0], 10: [(14, 0.8), (30, 0.6)],
         13: [(10, 0.7), (11, 0.4), (27, 0.8)], 16: [(0, 1)]}
SIXTEEN = dict(EIGHT | {1: [(3, 0.4), (19, 0.5)], 5: [(9, 0.5), (25, 0.5)], 7: [(s, 0.3) for s in range(1, 32, 4)],
                         11: [(20, 0.8), (21, 0.6), (22, 0.9)], 15: [(5, 0.5), (13, 0.5), (29, 0.5)], 18: [(16, 1)],
                         20: [(2, 0.4), (18, 0.4)], 23: [(24, 0.7), (26, 0.7)]})


def sheet(name, cells, columns):
    """Several screens on one picture, a caption under each."""
    pad, below = 20, 34
    rows = -(-len(cells) // columns)
    wide, high = columns * (W + pad) + pad, rows * (H + below + pad) + pad
    out = f'<svg xmlns="http://www.w3.org/2000/svg" width="{wide}" height="{high}" viewBox="0 0 {wide} {high}"><rect width="{wide}" height="{high}" fill="#e6e6e2"/>'
    for i, (drawn, caption) in enumerate(cells):
        x, y = pad + i % columns * (W + pad), pad + i // columns * (H + below + pad)
        out += f'<g transform="translate({x} {y})"><rect width="{W}" height="{H}" rx="7" fill="#000"/>{drawn}{text(4, H + 11, caption, "#222", 2.0, 1.3)}</g>'
    with open(os.path.join(STILL, name), "w", encoding="utf-8") as f:
        f.write(out + "</svg>\n")


if __name__ == "__main__":
    os.makedirs(STILL, exist_ok=True)
    sheet("01-concepts.svg", [(crowd(FOUR, 0, 10), "A  WIRES"), (concept_tape(), "B  TAPE LOOP"), (concept_grid(), "C  GRID")], 1)
    sheet("02-wires.svg", [(crowd({}, None, 0, REC), "REC PRESSED"), (crowd(FOUR, 6, 22, REC, landing=22), "RECORDING"),
                           (crowd(FOUR, 0, 10), "PLAYING"), (crowd(FOUR, 8, 15, ERASE, gone=range(8, 16)), "LIFT AND A KEY HELD"),
                           (crowd(FOUR, 0, 6, ERASE, gone=(6,), still=True), "STOPPED  LIFT AND A KEY TAPPED"), (crowd(FOUR, 0, 0, STOP, hold=False), "STOPPED  HOLD OFF")], 2)
    sheet("03-many-sounds.svg", [(crowd(EIGHT, 2, 10), "8 SOUNDS"), (crowd(SIXTEEN, 2, 10), "16 SOUNDS  THE SNARE LAST PLAYED"),
                                 (crowd(SIXTEEN, 8, 10), "16 SOUNDS  THE HAT LAST PLAYED")], 1)
