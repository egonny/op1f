#!/usr/bin/env python3
"""Animates the proposal for the sequencer's screen into animated/ as GIFs (macOS: sips draws the frames).

    python3 animate.py
"""

import glob
import math
import os
import shutil
import struct
import subprocess
import tempfile
from multiprocessing import Pool

import draw as d

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "animated")
STEP, FRAME, SCALE = 0.125, 0.08, 2                        # seconds a sixteenth (120 BPM), seconds a frame, dots a pixel
LOOP = 32 * STEP
LAND, FLY = 0.24, 1.1
AIR, BEAT = 9.0, 21.0                                     # how high birds hover during a hold; how fast wings beat


class Note:
    def __init__(self, key, step, strength, born=-9.0, gone=1e9, early=0.0, way=46.0):
        self.way = way                                     # how far to the right it flies off
        self.key, self.step, self.strength, self.born, self.gone, self.early = key, step, strength, born, gone, early


def smooth(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3 - 2 * u)


def blend(a, b, u):
    """A colour u of the way from a to b, in sixteenths (the GIF's palette has those)."""
    u = round(min(1.0, max(0.0, u)) * 16) / 16
    return "#" + "".join(f"{round(int(a[i:i + 2], 16) * (1 - u) + int(b[i:i + 2], 16) * u):02x}" for i in (1, 3, 5))


def bird(x, y, colour, size, spread=0.0, beat=0.0, crouch=0.0, facing=1.0, seen=1.0):
    """As draw.bird, but in between too. spread 0 to 1: wings folded to open, legs tucked in; beat -1 to 1: the open
    wing down or up; crouch 0 to 1: how deep it sinks on its legs; facing 1 right to -1 left."""
    def mid(a, b):
        return a + (b - a) * spread
    sink, leg = 1.7 * crouch, 3 * (1 - 0.75 * spread)
    tail = f'<path d="M-3 -7.4 L{mid(-8.2, -9):.1f} {mid(-2.2, -5.5):.1f} L{mid(-2.2, -3):.1f} -4.2 Z"/>'
    wing = f'<path d="M-2.6 -7 L{mid(-3, -4.8):.1f} {mid(-6, -7.5 - 8.5 * beat):.1f} L2.6 -7 Z"/>' if spread > 0.02 else ""
    legs = f'<path d="M-0.6 -3 V{leg - 3:.1f} M1.4 -3 V{leg - 3:.1f}" stroke="{colour}" stroke-width="0.8"/>'
    body = '<ellipse cx="0" cy="-6" rx="4.4" ry="3.5"/><circle cx="3.4" cy="-10" r="2.5"/><path d="M5.4 -11 L8.4 -9.8 L5.4 -9 Z"/>'
    return (f'<g transform="translate({x:.1f} {y:.1f}) scale({size * facing:.2f} {size:.2f})" fill="{colour}" opacity="{seen:.2f}">{legs}'
            f'<g transform="translate(0 {sink:.1f}) rotate({9 * crouch - 7 * spread:.1f} 0 -5)">{body}{tail}{wing}</g></g>')


class Film:
    """notes; state(t): d.PLAY, d.REC or d.ERASE; held(t): the key held; chosen(t): the key last played."""

    def __init__(self, notes, state, held, chosen, seconds, blank=()):
        self.notes, self.state, self.held, self.chosen, self.seconds, self.blank = notes, state, held, chosen, seconds, blank
        self.y, self.open, self.falling = {}, {}, {}

    # what the films of the loop at rest and of the blackout set for themselves
    def head(self, t):
        return (t % LOOP) / STEP

    still = False                                          # the loop stands
    pace = FRAME                                           # seconds a frame
    words = "ERASE"
    quiet = False                                          # no looking about, so that a hold stands out

    def hovered(self, n):                                  # whether a hold came before it left
        return False

    def nerves(self, t, key):                              # 0 to 1: how far a hold that clears this wire has come
        return 0.0

    def lifted(self, t, n):
        """0 to 1: how far this bird is from sitting to hovering. Those by the playhead go first, the farthest last."""
        away = abs(n.step - self.origin(t)) / 32
        return min(1.0, max(0.0, (self.nerves(t, n.key) - 0.55 * min(1, away * 1.3)) / 0.45))

    def origin(self, t):
        return self.head(t)

    def light(self, t):                                    # 0 to 1: the power
        return 1.0

    def filled(self, t):
        return 0.0

    def places(self, t):
        keys = sorted({n.key for n in self.notes if n.born - 0.05 <= t < n.gone + 0.3})
        many, room = len(keys) > 8, d.FLOOR - d.CEILING - 6
        close = (room - 24) / max(1, len(keys) - 1) if many else min(27, room / max(1, len(keys)))
        for key in set(self.y) - set(keys):                # its last bird gone, a wire comes down
            self.falling[key] = (t, self.y.pop(key))
            self.open.pop(key)
        y, ease = d.FLOOR - 7, 1 - 0.6 ** (self.pace / 0.08)
        for key in keys:
            wanted = 1.0 if not many or key == self.chosen(t) else 0.0
            self.open[key] = self.open.get(key, wanted) + (wanted - self.open.get(key, wanted)) * ease
            self.y[key] = self.y.get(key, y) + (y - self.y.get(key, y)) * ease
            y -= close + (max(0, 24 - close) * self.open[key] if many else 0)
        return keys, many, close

    def frame(self, t):
        keys, many, close = self.places(t)
        mode = self.state(t)
        erasing = mode == d.ERASE
        head, power = self.head(t), self.light(t)
        out = d.header(mode)
        out += d.posts(d.CEILING, d.FLOOR + 4)
        hx, held, sounding, flock = d.LEFT + head * (d.RIGHT - d.LEFT) / 32, self.held(t), set(), ""
        hc = d.HEAD[mode]
        out += d.line(hx, 46, hx, 194, hc, 2) + f'<path d="M{hx - 4.5:.1f} 42 h9 l-4.5 6 z" fill="{hc}"/>'
        for key, (since, y) in self.falling.items():
            u = (t - since) / 0.5
            if u < 1 and power == 1:
                out += f'<g opacity="{1 - u:.2f}">' + d.wire(y + 60 * u * u, 4 + 12 * u, d.LIT_BLUE, 1.2) + "</g>"
        for key in keys:
            nerve = self.nerves(t, key)
            mine, wide, y = key == self.chosen(t), self.open[key], self.y[key]
            here = [n for n in self.notes if n.key == key and n.born <= t < n.gone + FLY]
            swing = 0.0                                    # the wire gives when a bird hops or lands on it
            for n in here:
                since = t - n.born if t - n.born < 1 else 9 if self.still else ((head - n.step) % 32) * STEP
                if t < n.gone and since < 0.7:
                    swing += 2.6 * n.strength * math.exp(-6 * since) * math.sin(26 * since)
            light = sum(smooth(self.lifted(t, n)) for n in here) / max(1, len(here)) if nerve else 0
            sag = (1.5 + 2.5 * wide) * (1 - 0.6 * light) + swing * (0.4 + 0.6 * wide)      # relieved of its birds, it rises
            shade = d.LIT_BLUE if erasing and (mine or self.words != "ERASE") else d.GREY if mine else d.WIRE
            out += d.wire(y, sag, shade, 1.5 if mine else 0.9)
            if wide > 0.6:
                out += d.text(27, y - 5, d.NAMES[key % 12], d.LIGHT if mine else d.GREY, 1.5, 1.2, "right")
            for n in here:
                x = d.across(n.step)
                at, size = y + d.hang(x, sag), (0.72 + 0.38 * n.strength) * (min(1, close / 17) if not many else max(0.4, wide))
                since, age = 9 if self.still else ((head - n.step) % 32) * STEP, t - n.born
                own = n.step * 0.9 + key * 1.7
                beat = math.sin(t * BEAT + own)
                if t >= n.gone:                            # off it goes, from where it sat or hovered
                    u, up = (t - n.gone) / FLY, AIR * size if self.hovered(n) else 0
                    high = (120 if power == 1 else 230) * (0.35 * u + 0.65 * u * u)
                    fy = at - up - high
                    seen = min(1.0, (fy - 48) / 16) if power == 1 else 1.0
                    if seen > 0 and fy > -5:
                        turned = 1 - 2 * smooth((t - n.gone) / 0.2) if n.way < 0 else 1
                        turned = math.copysign(max(0.45, abs(turned)), turned)      # never edge on
                        flock += bird(x + n.way * u * (0.4 + 0.6 * u), fy, d.LIT_BLUE, size, 1, beat, 0, turned, seen)
                elif age < LAND:                           # comes down where it was played, and settles on the grid
                    u = age / LAND
                    flock += bird(x + n.early * 13 * (1 - u), at - 17 * (1 - u) ** 2, d.RED, size, 1 - smooth(u * 1.5 - 0.5), math.cos(age * 40))
                else:
                    now = since < 0.17
                    if now:
                        sounding.add(key)
                    e = self.lifted(t, n) if nerve else 0.0
                    shade = d.OCHRE if now else blend(d.LIGHT, d.LIT_BLUE, smooth(e))
                    up = AIR * size * smooth((e - 0.3) / 0.7)
                    if wide < 0.5:
                        flock += d.dot(x, at - up, 1.5 + n.strength + (0.8 if now else 0), shade)
                    elif e > 0:                            # it crouches, opens its wings, rises off the wire and hovers
                        flock += bird(x, at - up + 0.8 * smooth(e) * math.sin(t * 6 + own), shade, size, smooth((e - 0.15) / 0.4), beat,
                                      math.sin(math.pi * min(1, e / 0.45)))
                    else:
                        hop = 5 * math.sin(math.pi * since / 0.24) if since < 0.24 else 0
                        looks = (int(t / 0.9) * 7 + n.step * 5 + key * 3) % 11 == 0      # now and then one looks back
                        flock += bird(x, at - hop, d.OCHRE if now else d.LIGHT, size, facing=-1 if looks and not self.quiet else 1)
        if t < self.blank[1] if self.blank else False:
            out += d.text(240, 110, self.blank[0], d.GREY, 2.6, 1.4, "centre")
        used = {n.key for n in self.notes if n.born <= t < n.gone}
        board = d.full_keys(used, sounding, held, d.LIT_BLUE if erasing else d.RED if mode == d.REC else d.OCHRE)
        scene = out + board + d.counter(head, mode, self.still)
        if power < 1:
            scene = f'<g opacity="{power:.2f}">{scene}</g>'
        tag = d.lifting(self.filled(t), self.words) if erasing else ""
        return f'<svg xmlns="http://www.w3.org/2000/svg" width="{d.W * SCALE}" height="{d.H * SCALE}" viewBox="0 0 {d.W} {d.H}"><rect width="{d.W}" height="{d.H}" fill="#000"/>{scene}{flock}{tag}</svg>'


# ---- the films

def session():
    """Kick and snare played in, hat and rim over them, the loop alone, the hat erased from part of it, the loop again."""
    kick, snare, rim, hat = 0, 2, 6, 8
    off = (0.35, -0.3, 0.2, -0.4, 0.3, 0.0)                # how far from the grid each was played, in steps
    notes, presses = [], []

    def play(key, row, turn):
        for i, (step, strength) in enumerate(d.BEAT[row]):
            early = off[(i + key) % 6] if turn or step else 0.0
            at = max(0.0, turn * LOOP + (step + 0.5 + early) * STEP)
            notes.append(Note(key, step, strength, at, early=early))
            presses.append((at, key))
    play(kick, 3, 0), play(snare, 2, 0), play(hat, 0, 1), play(rim, 1, 2)
    presses.sort()
    lift = (3 * LOOP + 8 * STEP, 3 * LOOP + 24 * STEP)     # lift and the hat held for one bar's worth
    for n in notes:
        if n.key == hat and 8 <= n.step < 24:
            n.gone = 3 * LOOP + (n.step + 0.5) * STEP

    def state(t):
        if lift[0] <= t < lift[1]:
            return d.ERASE
        return d.REC if t < 3 * LOOP - 0.1 else d.PLAY

    def held(t):
        if lift[0] <= t < lift[1]:
            return hat
        return next((k for at, k in reversed(presses) if at <= t < at + 0.12), None)

    def chosen(t):
        return hat if t >= lift[0] else next((k for at, k in reversed(presses) if at <= t), kick)
    return Film(notes, state, held, chosen, 5 * LOOP)


def crowded():
    """Sixteen sounds: another key is played, and its wire opens."""
    notes = [Note(k, s, v) for k, row in d.SIXTEEN.items() for s, v in row]
    turns = [(0.0, 2), (2.0, 8), (4.0, 13), (6.0, 7)]

    def chosen(t):
        return [k for at, k in turns if at <= t][-1]

    def held(t):
        return next((k for at, k in turns if at and at <= t < at + 0.3), None)
    return Film(notes, lambda t: d.PLAY, held, chosen, 2 * LOOP)


HOLD, CALM, BACK = 2.0, 0.25, 0.5                                     # seconds a hold takes; a press shorter than CALM is a tap


def unrest(t, presses):
    """How far the hold has come at t, of presses (from, to): it shows after a tap's time, and runs back when let go."""
    for down, up in presses:
        if down + CALM <= t < up:
            return min(1.0, (t - down - CALM) / (HOLD - CALM))
        if up <= t < up + 1 and up - down >= HOLD:         # done: those still to leave hover on
            return 1.0
        if up <= t < up + BACK and up - down < HOLD:
            return max(0.0, (up - down - CALM) / (HOLD - CALM) * (1 - (t - up) / BACK))
    return 0.0


class Cleared(Film):
    """The loop stands. A kick is tapped away, the hat held but let go in time, then held to the end."""
    still = True
    pace, quiet = 0.04, True
    TAP, HATS = (2.4, 2.55), ((4.0, 5.3), (6.8, 8.95))

    def __init__(self):
        notes = [Note(k, s, v) for k, row in d.FOUR.items() for s, v in row]
        end = self.HATS[1][0] + HOLD
        for n in notes:
            if n.key == 0 and n.step == 6:
                n.gone = self.TAP[0] + 0.1
            if n.key == 8:                                 # off in a wave, from the playhead outward
                away = n.step - 6
                n.gone = end + abs(away) * 0.022
        super().__init__(notes, self.what, self.down, lambda t: 0 if t < self.HATS[0][0] else 8 if t < end + 0.9 else 0, 11.3)

    def down(self, t):
        return 0 if self.TAP[0] <= t < self.TAP[1] else 8 if any(a <= t < b for a, b in self.HATS) else None

    def what(self, t):                                     # lift goes down a little before the key, and up after it
        return d.ERASE if any(a - 0.3 <= t < b + 0.2 for a, b in (self.TAP, *self.HATS)) else d.STOP

    def head(self, t):
        return min(6, max(0, int((t - 0.6) / 0.2)))

    def nerves(self, t, key):
        return unrest(t, self.HATS) if key == 8 else 0.0

    def hovered(self, n):
        return n.key == 8

    def filled(self, t):
        return unrest(t, self.HATS) if self.down(t) == 8 else 0.0


class Blackout(Film):
    """Shift and lift held while eight sounds play: let go in time once, then to the end. The power goes, and comes back."""
    words = "ERASE ALL"
    pace, quiet = 0.04, True
    HOLDS = ((1.2, 2.5), (4.2, 6.35))
    CUT = 4.2 + HOLD

    def __init__(self):
        notes = [Note(k, s, v) for k, row in d.EIGHT.items() for s, v in row]
        for n in notes:
            mix = (n.step * 7 + n.key * 5) % 11 / 11
            n.gone, n.way = self.CUT + 0.35 * mix, (n.step - 15.5) * 9 + (mix - 0.5) * 60
        super().__init__(notes, self.what, lambda t: None, lambda t: 2, 10.6)

    @property
    def still(self):
        return self.now >= self.CUT

    def frame(self, t):
        self.now = t
        if t >= self.CUT:
            self.falling.clear()
        return super().frame(t)

    def what(self, t):
        if t >= self.CUT:
            return d.STOP
        return d.ERASE if any(a <= t < b for a, b in self.HOLDS) else d.PLAY

    def head(self, t):
        return 0 if t >= self.CUT else (t % LOOP) / STEP

    def nerves(self, t, key):
        return unrest(t, self.HOLDS)

    def hovered(self, n):
        return True

    def origin(self, t):                                   # where the playhead was when the hold began
        return self.head(max((a for a, _ in self.HOLDS if a <= t), default=0))

    def filled(self, t):
        return unrest(t, self.HOLDS)

    def light(self, t):
        u = t - self.CUT
        if u < 0:                                          # the lights sink as the hold goes on, no strobe
            return 1 - 0.45 * unrest(t, self.HOLDS)
        if u < 1.6:
            return 0.0
        for until, power in ((1.76, 0.5), (2.0, 0.12), (2.3, 0.65), (2.5, 0.4)):
            if u < until:
                return power
        return 1.0


# ---- frames to a GIF

BASE = [d.BLUE, d.OCHRE, d.LIGHT, d.RED, d.GREY, d.WIRE, d.DIM, d.TAG_BLUE, d.LIT_BLUE]
PALETTE = [(0, 0, 0)] + [tuple(int(int(c[i:i + 2], 16) * s / 16) for i in (1, 3, 5)) for c in BASE for s in range(1, 17)]
PALETTE += [tuple(int(blend(d.LIGHT, d.LIT_BLUE, s / 16)[i:i + 2], 16) for i in (1, 3, 5)) for s in range(1, 16)]
SHADES = len(PALETTE)
PALETTE += [(0, 0, 0)] * (256 - len(PALETTE))


def pixels(path):
    """A BMP's pixels as palette numbers, a row a bytes."""
    with open(path, "rb") as f:
        data = f.read()
    at, (w, h), deep = struct.unpack_from("<I", data, 10)[0], struct.unpack_from("<ii", data, 18), struct.unpack_from("<H", data, 28)[0] // 8
    line, known, rows = (w * deep + 3) // 4 * 4, {}, []
    for r in range(abs(h)):
        row = data[at + r * line:at + r * line + w * deep]
        out = bytearray(w)
        for x in range(w):
            c = row[x * deep:x * deep + 3]
            if c not in known:
                known[c] = min(range(SHADES), key=lambda i: (PALETTE[i][0] - c[2]) ** 2 + (PALETTE[i][1] - c[1]) ** 2 + (PALETTE[i][2] - c[0]) ** 2)
            out[x] = known[c]
        rows.append(bytes(out))
    return rows if h < 0 else rows[::-1]


def packed(data):
    """GIF's LZW, 8 bits a pixel to begin with."""
    out, acc, bits, wide, table, following = bytearray(), 256, 9, 9, {}, 258
    last = data[0]
    for value in data[1:]:
        pair = last << 8 | value
        if pair in table:
            last = table[pair]
            continue
        acc |= last << bits
        bits += wide
        while bits >= 8:
            out.append(acc & 255)
            acc >>= 8
            bits -= 8
        if following < 4096:
            table[pair] = following
            if following == 1 << wide:
                wide += 1
            following += 1
        else:
            acc |= 256 << bits
            bits += wide
            table, following, wide = {}, 258, 9
        last = value
    acc |= last << bits
    bits += wide
    acc |= 257 << bits
    bits += wide
    while bits > 0:
        out.append(acc & 255)
        acc >>= 8
        bits -= 8
    return b"\x08" + b"".join(bytes([len(out[i:i + 255])]) + out[i:i + 255] for i in range(0, len(out), 255)) + b"\0"


def block(job):
    """What changed between two frames, as a GIF image."""
    before, now, pace = job
    rows = [r for r in range(len(now)) if before is None or before[r] != now[r]] or [0]
    top, bottom = rows[0], rows[-1] + 1
    part = b"".join(now[top:bottom])
    return b"\x21\xf9\x04\x04" + struct.pack("<H", round(pace * 100)) + b"\0\0\x2c" + struct.pack("<HHHHB", 0, top, len(now[0]), bottom - top, 0) + packed(part)


def make(film, name):
    work = tempfile.mkdtemp()
    count = round(film.seconds / film.pace)
    for i in range(-24, count):                            # a few first, unseen, for what eases into place
        drawn = film.frame(max(0, i) * film.pace)
        if i >= 0:
            with open(f"{work}/{i:04d}.svg", "w", encoding="utf-8") as f:
                f.write(drawn)
    os.makedirs(f"{work}/bmp")
    subprocess.run(["sips", "-s", "format", "bmp", *sorted(glob.glob(f"{work}/*.svg")), "--out", f"{work}/bmp"], check=True, stdout=subprocess.DEVNULL)
    with Pool() as pool:
        frames = pool.map(pixels, sorted(glob.glob(f"{work}/bmp/*.bmp")))
        blocks = pool.map(block, list(zip([None] + frames[:-1], frames, [film.pace] * count)), 4)
    assert len(frames) == count, f"{len(frames)} frames of {count}"
    path = os.path.join(OUT, name)
    with open(path, "wb") as f:
        f.write(b"GIF89a" + struct.pack("<HHBBB", len(frames[0][0]), len(frames[0]), 0xF7, 0, 0) + b"".join(map(bytes, PALETTE)))
        f.write(b"\x21\xff\x0bNETSCAPE2.0\x03\x01\0\0\0" + b"".join(blocks) + b"\x3b")
    shutil.rmtree(work)
    print(name, count, "frames", os.path.getsize(path), "bytes")


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    make(session(), "01-session.gif")
    make(crowded(), "02-many-sounds.gif")
    make(Cleared(), "03-clear-a-sound.gif")
    make(Blackout(), "04-blackout.gif")
