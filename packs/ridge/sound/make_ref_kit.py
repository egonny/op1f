#!/usr/bin/env python3
"""Generate an extensive, physics-grade 4-breed Rhodes reference kit (ref_kit.mid + ref_kit.json).

Designed for offline VST3/AU rendering (see render_vst.py) or DAW bounce @ 120 BPM, 44.1 kHz, dry:
  - Section A (60 isolated notes): 12 anchor keys spanning the full 73-key Rhodes (E1..E6)
    x 5 velocities (ppp=26, mp=52, mf=78, f=102, ff=124), held 3.0 s (bass/mid) or 2.2 s (treble)
    + 0.7 s post-release tail. Captures every graduated hammer-tip zone, 5-point velocity-to-bark
    knee, attack transient (0-60 ms), early bark (60-250 ms), late sustain (1.5-3.0 s), and
    damper release physics.
  - Section B (3 musical phrases):
      1. chords_warm: sustained neo-soul/jazz voicings (mf)
      2. groove_dynamic: funky bass octaves + snappy bark stabs (mp..ff)
      3. treble_ballad_restrike: crystalline upper-register bell melody + same-key re-strikes
"""
import json, pathlib, struct

TPQ = 480       # ticks per quarter note
BPM = 120       # 1 quarter note = 0.500 s exact
SEC_PER_TICK = 60.0 / (BPM * TPQ)

ANCHOR_KEYS = [
    (28, 'E1'), (33, 'A1'), (38, 'D2'), (43, 'G2'),
    (48, 'C3'), (53, 'F3'), (59, 'B3'), (64, 'E4'),
    (69, 'A4'), (74, 'D5'), (81, 'A5'), (88, 'E6'),
]
VELOCITIES = [
    ('ppp', 26),
    ('mp',  52),
    ('mf',  78),
    ('f',  102),
    ('ff', 124),
]

def vlq(n):
    out = [n & 0x7f]
    n >>= 7
    while n:
        out.append((n & 0x7f) | 0x80)
        n >>= 7
    return bytes(reversed(out))

def sec_to_tick(t):
    return int(round(t / SEC_PER_TICK))

def build_kit():
    events = []   # (tick, priority, bytes)
    manifest = {
        'bpm': BPM,
        'tpq': TPQ,
        'notes': [],
        'phrases': [],
    }

    def add_note(t0, dur, pitch, vel, phrase_events=None):
        tk0 = sec_to_tick(t0)
        tk1 = sec_to_tick(t0 + dur)
        events.append((tk0, 1, bytes([0x90, pitch, vel])))
        events.append((tk1, 0, bytes([0x80, pitch, 0])))
        if phrase_events is not None:
            phrase_events.append((round(t0, 4), round(dur, 4), pitch, vel))

    # Section A: 12 anchor keys x 5 velocities = 60 notes
    t = 0.5
    for k, kname in ANCHOR_KEYS:
        hold = 3.0 if k <= 64 else 2.2
        gap = 0.7
        for vname, vel in VELOCITIES:
            add_note(t, hold, k, vel)
            manifest['notes'].append({
                'name': f'{kname}_{vname}',
                'midi': k,
                'vel_label': vname,
                'vel': vel,
                'start_sec': round(t, 4),
                'dur_sec': hold,
                'release_sec': gap,
                'end_sec': round(t + hold + gap, 4),
            })
            t += hold + gap

    # Section B1: Warm neo-soul / jazz chord progression (8.5 s)
    p1_start = round(t + 0.5, 4)
    p1_ev = []
    chords = [
        # Dm9 -> G13 -> Cmaj9 -> A7#9
        (0.0,  1.85, [(50, 74), (57, 70), (60, 72), (64, 76), (69, 74)]),
        (2.0,  1.85, [(43, 76), (53, 72), (59, 74), (64, 78), (69, 75)]),
        (4.0,  1.85, [(48, 74), (55, 70), (59, 73), (62, 76), (67, 74)]),
        (6.0,  1.95, [(45, 78), (55, 74), (61, 76), (64, 80), (72, 82)]),
    ]
    for off, dur, notes in chords:
        for idx, (m, v) in enumerate(notes):
            add_note(p1_start + off + idx * 0.012, dur - idx * 0.012, m, v, p1_ev)
    manifest['phrases'].append({
        'name': 'chords_warm',
        'start_sec': p1_start,
        'end_sec': round(p1_start + 8.5, 4),
        'events': [[round(e[0] - p1_start, 4), e[1], e[2], e[3]] for e in p1_ev],
    })

    # Section B2: Dynamic funk / gospel groove (8.5 s)
    p2_start = round(p1_start + 9.0, 4)
    p2_ev = []
    groove = [
        (0.00, 0.35, 36, 118), (0.00, 0.35, 48, 110),
        (0.00, 0.30, 58, 108), (0.00, 0.30, 62, 114), (0.00, 0.30, 67, 116),
        (0.50, 0.22, 60, 64),  (0.50, 0.22, 64, 66),
        (0.75, 0.40, 36, 122), (0.75, 0.35, 58, 116), (0.75, 0.35, 63, 120), (0.75, 0.35, 67, 122),
        (1.50, 0.30, 41, 106), (1.50, 0.28, 60, 96),  (1.50, 0.28, 65, 102), (1.50, 0.28, 69, 104),
        (2.00, 0.45, 43, 120), (2.00, 0.40, 59, 112), (2.00, 0.40, 65, 118), (2.00, 0.40, 71, 124),
        (2.75, 0.25, 41, 88),  (2.75, 0.25, 62, 82),  (2.75, 0.25, 67, 86),
        (3.25, 0.65, 36, 124), (3.25, 0.65, 48, 118),
        (3.25, 0.60, 58, 118), (3.25, 0.60, 64, 122), (3.25, 0.60, 69, 124), (3.25, 0.60, 74, 122),
        (4.25, 0.50, 45, 62),  (4.25, 0.50, 55, 58),  (4.25, 0.50, 60, 62),  (4.25, 0.50, 64, 65),
        (5.00, 0.50, 43, 74),  (5.00, 0.50, 53, 70),  (5.00, 0.50, 59, 74),  (5.00, 0.50, 64, 78),
        (5.75, 0.40, 41, 96),  (5.75, 0.40, 57, 94),  (5.75, 0.40, 62, 98),  (5.75, 0.40, 67, 100),
        (6.25, 1.50, 36, 124), (6.25, 1.50, 48, 120),
        (6.25, 1.50, 55, 116), (6.25, 1.50, 59, 120), (6.25, 1.50, 64, 124), (6.25, 1.50, 69, 124),
    ]
    for off, dur, m, v in groove:
        add_note(p2_start + off, dur, m, v, p2_ev)
    manifest['phrases'].append({
        'name': 'groove_dynamic',
        'start_sec': p2_start,
        'end_sec': round(p2_start + 8.5, 4),
        'events': [[round(e[0] - p2_start, 4), e[1], e[2], e[3]] for e in p2_ev],
    })

    # Section B3: Crystalline upper-register bell melody + same-key re-strikes + crescendo chord (8.5 s)
    p3_start = round(p2_start + 9.0, 4)
    p3_ev = []
    treble = [
        # High singing bell arpeggio (tests Mark V / Mark II sparkle & bell decay vs '65 wooliness)
        (0.00, 1.40, 60, 68), (0.00, 1.40, 67, 65),
        (0.05, 1.10, 74, 76), (0.40, 0.90, 79, 86), (0.75, 1.20, 83, 94), (1.15, 1.40, 86, 88),
        # Rapid same-key re-strikes on E4 (64) and A4 (69) building velocity
        (2.60, 0.22, 64, 58), (2.85, 0.22, 64, 78), (3.10, 0.22, 64, 98), (3.35, 0.55, 64, 118),
        (4.00, 0.22, 69, 64), (4.25, 0.22, 69, 88), (4.50, 0.65, 69, 112),
        # Soft-to-loud paired chords (same voicing pp -> ff to expose velocity knee!)
        (5.30, 1.10, 48, 38), (5.30, 1.10, 55, 36), (5.30, 1.10, 62, 38), (5.30, 1.10, 67, 40), (5.30, 1.10, 71, 42),
        (6.60, 1.60, 48, 120), (6.60, 1.60, 55, 116), (6.60, 1.60, 62, 118), (6.60, 1.60, 67, 122), (6.60, 1.60, 71, 124),
    ]
    for off, dur, m, v in treble:
        add_note(p3_start + off, dur, m, v, p3_ev)
    manifest['phrases'].append({
        'name': 'treble_ballad_restrike',
        'start_sec': p3_start,
        'end_sec': round(p3_start + 8.5, 4),
        'events': [[round(e[0] - p3_start, 4), e[1], e[2], e[3]] for e in p3_ev],
    })

    total_sec = round(p3_start + 9.5, 4)
    manifest['total_sec'] = total_sec

    # Standard SMF Type 0 MIDI
    events.sort(key=lambda e: (e[0], e[1]))
    track = bytearray()
    track += vlq(0) + bytes([0xff, 0x51, 0x03, 0x07, 0xa1, 0x20])     # 120 BPM
    track += vlq(0) + bytes([0xff, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08])  # 4/4
    last_tk = 0
    for tk, _, msg in events:
        track += vlq(tk - last_tk) + msg
        last_tk = tk
    end_tk = sec_to_tick(total_sec)
    track += vlq(max(0, end_tk - last_tk)) + bytes([0xff, 0x2f, 0x00])

    header = b'MThd' + struct.pack('>IHHH', 6, 0, 1, TPQ)
    body = b'MTrk' + struct.pack('>I', len(track)) + bytes(track)

    here = pathlib.Path(__file__).resolve().parent
    (here / 'ref_kit.mid').write_bytes(header + body)
    (here / 'ref_kit.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(f"Wrote {here / 'ref_kit.mid'} ({len(header + body)} bytes) and ref_kit.json "
          f"({len(manifest['notes'])} notes, {len(manifest['phrases'])} phrases, {total_sec:.1f} s @ 120 BPM)")

if __name__ == '__main__':
    build_kit()
