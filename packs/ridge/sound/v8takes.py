"""The Rhodes V8 Pro recordings of the four eras (capture_v8.py), in the shape the fitter and the scores want them.

The folders v8_<era>/ come from ridge_v8_handoff.zip, v8_recapture/ from v8_recapture.zip; they are not in git. V8_TAKES points elsewhere if they are not here.
"""
import functools, json, os
import numpy as np
import soundfile as sf

SR = 44100
HERE = os.environ.get('V8_TAKES', os.path.dirname(os.path.abspath(__file__)))
FOLDER = {'65': 'v8_65_sparkletop', '73': 'v8_73_mk1', '79': 'v8_79_mk2', '84': 'v8_84_mkv'}
ERAS = list(FOLDER)
KEYS = [29, 35, 40, 45, 50, 55, 59, 62, 65, 71, 76, 81, 86, 91, 96]
VELS = [30, 60, 84, 103, 119]
CHECK_KEYS, CHECK_VELS = [33, 43, 48, 53, 57, 68, 74, 79, 88], [45, 72, 111]
ONSET, HOLD = .05, 5.0
hz = lambda k: 440 * 2 ** ((k - 69) / 12)
db = lambda x: 20 * np.log10(np.maximum(x, 1e-9))
rms = lambda x: float(np.sqrt(np.mean(np.square(x))) + 1e-12)


def _again():
    """The notes that lacked V8's main sample the first time, recorded again by recapture_v8.py: file -> what brings it to the first gain."""
    p = f'{HERE}/v8_recapture/notes.json'
    if not os.path.exists(p): raise SystemExit(f'{p} is missing: unpack v8_recapture.zip there, or bad takes would be fitted')
    return {n['file']: r['old_gain'] / r['gain'] for r in json.load(open(p))['eras'].values() for n in r['notes'] if n['kind'] != 'ref'}


AGAIN = _again()


@functools.lru_cache(None)
def raw(era, kind, k, vel, n=0):
    """Mono, as recorded: the key goes down at .05 s and up at 5.05 s. The mean of the sides also cancels the '65's autopan."""
    f = f'{FOLDER[era]}/{kind}_{k:03d}_{vel:03d}_{n}.flac'
    x = sf.read(f'{HERE}/v8_recapture/{f}' if f in AGAIN else f'{HERE}/{f}', always_2d=True)[0].mean(1)
    return x * AGAIN.get(f, 1.)


def start(x):
    a, b = int(.02 * SR), int(.13 * SR)
    w = abs(x[a:b])
    return a + int(np.argmax(w > .02 * w.max())) - 12


def take(era, kind, k, vel, n=0):
    x = raw(era, kind, k, vel, n)
    return x[start(x):]


def level(era, kind, k, vel, n=0):
    return float(db(rms(take(era, kind, k, vel, n)[int(.05 * SR):int(.45 * SR)])))


# Takes to leave out, as (key, strength or None for all). None since the bad ones were recorded again.
BAD = {'65': [], '73': [], '79': [], '84': []}


def good(era, k, vel):
    return not any(k == a and b in (None, vel) for a, b in BAD[era])
