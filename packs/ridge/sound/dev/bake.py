import sys, os, json, ctypes, subprocess; sys.path.insert(0, os.getcwd()); sys.argv = ['x']
from demo6 import *
from v6 import EQ6, FR3, FD3
from v7 import tc_of
from v8 import voice8
from fit_breeds import EQ_FREQS, NEUTRAL_SPEC, render_key_breed
from scipy.optimize import least_squares
from scipy.signal import lfilter

P8 = {int(k): q for k, q in json.load(open('v8.json')).items()}
for k, q in P8.items():
    have = [v for l, v in zip((5, 4, 3, 2, 1), VS) if f'{k}_{l}' in D]
    a = [np.log(q[AN[VS.index(v)]]) for v in have]
    for n, v in zip(AN, VS):
        if v not in have:
            q[n] = float(np.exp(np.interp(v, have, a) if have[0] < v < have[-1] else (a[-1] + 1.4 * np.log(v / have[-1]) if v > have[-1] else a[0] + 1.4 * np.log(v / have[0]))))

BREEDS_JSON = json.load(open('breeds_v8.json'))
BREED_NAMES = ['65', '73', '79', '84']

S2 = 88200; H = 64 / SR / 8.686
VI = [int(round(v * 127)) * 256 for v in VS]
VG = lambda v: 0.15 + 0.85 * v
LEVEL = 0.75

# Smooth playable soft-velocity floor on k=29, 35 so soft playing has no 6.8 dB bass register cliff
# (raw jRhodes3d 35_L5 was recorded 6.8 dB quieter than 40_L5 and 9.6 dB quieter than 29_L5)
def LV_PLAY(k, v):
    base = LV(k, v)
    if k == 29 and abs(v - VS[0]) < 1e-3: return float(10 ** (-27.8 / 20))
    if k == 29 and abs(v - VS[1]) < 1e-3: return float(10 ** (-21.0 / 20))
    if k == 35 and abs(v - VS[0]) < 1e-3: return float(10 ** (-28.8 / 20))
    return base

def bell(f, Q, g, T=SR):
    A = 10 ** (g / 40); t = np.tan(np.pi * f / T); k = 1 / (Q * A); a1 = 1 / (1 + t * (t + k))
    return [a1, t * a1, t * t * a1, 1, k * (A * A - 1), 0]
def low(f, Q, T=SR):
    t = np.tan(np.pi * f / T); k = 1 / Q; a1 = 1 / (1 + t * (t + k))
    return [a1, t * a1, t * t * a1, 0, 0, 1]
def resp(c, f):
    a1, a2, a3, m0, m1, m2 = c; t = a2 / a1; k = (1 / a1 - 1 - t * t) / t
    s = 1j * np.tan(np.pi * f / SR) / t; D = s * s + k * s + 1
    return m0 + m1 * s / D + m2 / D

F = np.geomspace(32, 15000, 240)
N_BELLS = 3
def secs(p):
    return [bell(np.exp(p[1 + 3 * i]), np.exp(p[2 + 3 * i]), p[3 + 3 * i]) for i in range(N_BELLS)] + [low(np.exp(p[1 + 3 * N_BELLS]), np.exp(p[2 + 3 * N_BELLS]))]
def rest(p):
    c = 1 - np.exp(-2 * np.pi * np.exp(p[0]) / SR)
    z = np.exp(-2j * np.pi * F / SR); w_ = 2 * np.pi * F / S2
    return (1 - c / (1 - (1 - c) * z)) * (16 + 18 * np.cos(w_) - 2 * np.cos(3 * w_)) / 32 * np.cos(np.pi * F / S2) ** 2
def fit_eq(E_target, label):
    want = np.interp(np.log2(F), KN, E_target) - np.maximum(0, np.log2(F / 8000)) * 24
    db = lambda p: 20 * np.log10(abs(np.prod([resp(c, F) for c in secs(p)], 0) * rest(p))) + p[3 + 3 * N_BELLS]
    lo_ = np.r_[np.log(12), np.ravel([[np.log(a), np.log(0.25), -14] for a in (35, 180, 1000)]), np.log(5000), np.log(0.4), -20]
    hi_ = np.r_[np.log(45), np.ravel([[np.log(a), np.log(2.5), 18] for a in (350, 2200, 10800)]), np.log(16000), np.log(1.6), 20]
    best = None
    for f_init in ((90, 450, 2800), (110, 750, 3800), (70, 320, 1800), (140, 950, 4500), (85, 600, 3200)):
        p0 = np.r_[np.log(20), np.ravel([[np.log(f), np.log(0.7), 0.0] for f in f_init]), np.log(9500), np.log(0.8), 0]
        fit = least_squares(lambda p: (db(p) - want) * np.where(F > 9000, 0.4, 1), p0, bounds=(lo_, hi_))
        if best is None or fit.cost < best.cost:
            best = fit
    P = best.x
    print(f"EQ[{label}] error dB rms {np.sqrt(((db(P) - want) ** 2).mean()):.2f} max {abs(db(P) - want).max():.2f}, up to 8k {abs(db(P) - want)[F < 8000].max():.2f}")
    return secs(P), int(round((1 - np.exp(-2 * np.pi * np.exp(P[0]) / SR)) * 32768)), 10 ** (P[3 + 3 * N_BELLS] / 20) / 4

EQ_ALL, HP_ALL, G0_ALL = [], [], []
for bn in BREED_NAMES:
    sp = BREEDS_JSON[bn]
    E_b = EQ6 + np.interp(KN, EQ_FREQS, sp['eq_d'])
    C_b, hp_b, g0_b = fit_eq(E_b, bn)
    EQ_ALL.append(C_b); HP_ALL.append(hp_b); G0_ALL.append(g0_b)

g0_73 = G0_ALL[1]

def late8(q, v):
    A = swing(Aat(q, v), q['d0'], q['c'], int(1.2 * SR))[int(0.8 * SR)]
    return float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])))

def tune8(k):
    q = P8[k]
    return q['pull'] * np.mean([late8(q, v) for v in VS]) if k < 59 else 0.0

q15 = lambda x: int(np.clip(round(x * 32768), -32768, 32767))
q12 = lambda x: int(np.clip(round(x * 4096), 0, 32767))
arr = lambda a: '{' + ','.join(str(int(round(x))) for x in a) + '}'

o = []
o.append('#pragma once\nnamespace ridge {')
o.append('struct Rod { unsigned ratio[10]; int turn[10][2]; int push[10][5], lose[10], rod[5], swing[5], pace[5], tick[5], gain[5], m7f[5]; int gain_down, tick_lose, side, lose_still, lose_loud, c2, c3, nf_a, tilt, d7f; short bend[18]; };')
o.append('struct BreedSpec { short drv_lo, drv_mid, drv_hi, pw_mul, y0_mul, c2_mul, tc_mul, m7_lo, m7_hi, m7f_mul, m20_mul, body_mul, d0_mul, nz_mul, nf_mul, kn_mul, eq_gain, still, fuzz_asym, wag_wave, wag_inc, stretch, rel_buzz; };')
o.append(f'enum {{ RODS = 15, EQS = {len(EQ_ALL[0])}, BREED_COUNT = 4, DAMPED = {int(170 * 2 / 8.686 / 44100 * 2 ** 20)}, DAMPED_ROD = {int(170 * H * 2 ** 20)} }};')
TILT_A = int(round((2 * np.pi * 900.0 / SR) * 32768))
REL_LOSE = int(round(220.0 * 2 / 8.686 / 44100 * 2 ** 20))           # ~45 ms mechanical damper thump decay
REL_BUZZ_LOSE = q15(1 - np.exp(-1 / (14.0 * 44.1)))                  # ~14 ms felt-on-tine release buzz decay
REL_BUZZ_NFA = q15(min(0.92, 2.0 * np.pi * 680.0 / SR))              # ~680 Hz felt contact buzz filter
o.append(f'enum {{ TILT_A = {TILT_A}, NZ_HP = 328, REL_LOSE = {REL_LOSE}, REL_BUZZ_LOSE = {REL_BUZZ_LOSE}, REL_BUZZ_NFA = {REL_BUZZ_NFA}, FUZZ_LP = {q15(1 - np.exp(-2 * np.pi * 4500 / SR))} }};')

eq_rows = []
for C_b in EQ_ALL:
    # Store {a1, a2, t_coeff, m1/8}: bells use t = a2/a1 (<1.0 in Q15); final LP uses t/4 in Q15 (safe up to 16 kHz!)
    sec_strs = []
    for si, c in enumerate(C_b):
        t_val = c[1] / c[0]
        t_q = q15(t_val / 4.0) if si == len(C_b) - 1 else q15(t_val)
        sec_strs.append('{' + ','.join(str(x) for x in (q15(c[0]), q15(c[1]), t_q, q15(c[4] / 8))) + '}')
    eq_rows.append('{' + ','.join(sec_strs) + '}')
o.append('static const int EQ[BREED_COUNT][EQS][4] = {\n  ' + ',\n  '.join(eq_rows) + '\n};')

# Era metadata: (fuzz_asym, wag_wave, wag_hz, stretch_c_per_oct_q7, rel_buzz_q12)
# stretch: Stage-73 V2 measured ~1.35 cents/octave (-4.6c @ A1 to +4.8c @ E7); Q7 cents/semitone: 15 -> 0.117 c/st (~4.5c over 38 st)
WAG_META = {
    '65': (1800, 0, 3.6, 12, 4600),  # warm tube glow, gentle optical trem, mild stretch, woody felt buzz
    '73': (2200, 1, 4.0, 10, 4096),  # classic Twin/Suitcase warmth, smooth optical trem, subtle stretch
    '79': (1400, 2, 4.5,  8, 3500),  # crisp solid-state bite, snappy trem, tight Mark II action
    '84': ( 900, 3, 3.8,  6, 2600),  # clean studio hi-fi sat, silky slow trem, precision tuning & damper
}
breed_rows = []
for bi, bn in enumerate(BREED_NAMES):
    sp = BREEDS_JSON[bn]
    asym, wwave, whz, stretch_q, rbuzz = WAG_META[bn]
    ratios = []
    for k_t in (35, 45, 55, 65, 76):
        r73 = rms(render_key_breed(k_t, 0.66, NEUTRAL_SPEC, int(0.45 * SR)))
        rb  = rms(render_key_breed(k_t, 0.66, sp, int(0.45 * SR)))
        ratios.append(r73 / max(rb, 1e-9))
    headroom = {'65': 1.04, '73': 1.00, '79': 0.50, '84': 0.66}[bn]
    eq_g = float(np.median(ratios)) * (G0_ALL[bi] / g0_73) * headroom
    winc = int(round(whz * 64.0 / SR * 65536.0))
    breed_rows.append('{' + ','.join(str(x) for x in [
        q12(sp['drv_lo']), q12(sp['drv_mid']), q12(sp['drv_hi']),
        q12(sp.get('pw_mul', 1.0)),
        q12(sp['y0_mul']), q12(sp['c2_mul']), q12(1.0 / sp['tc_mul']),
        q12(sp['m7_lo']), q12(sp['m7_hi']), q12(sp['m7f_mul']), q12(sp['m20_mul']),
        q12(sp['body_mul']), q12(sp['d0_mul']),
        q12(sp['nz_mul']), q12(sp['nf_mul']), q12(sp['kn_mul']),
        q12(eq_g), HP_ALL[bi], asym, wwave, winc, stretch_q, rbuzz,
    ]) + '}')
o.append('static const BreedSpec BREED_SPEC[BREED_COUNT] = {\n  ' + ',\n  '.join(breed_rows) + '\n};')

sat_x = (np.arange(257) - 128.0) / 32.0
o.append('static const short SAT[257] = ' + arr(32767 * np.tanh(sat_x)) + ';')
# Precomputed unity-RMS fuzz makeup gain LUT for fuzz=0..100 (eliminates integer division & volume jump on Blackfin!)
fpost = [int(round(16384.0 / ((1.0 + (fz * 140 + ((fz * fz) >> 2) * 5) / 4096.0) ** 0.55))) for fz in range(101)]
o.append('static const short FUZZ_POST[101] = ' + arr(fpost) + ';')
o.append('static const short SIN64[65] = ' + arr(32767 * np.sin(np.linspace(0, np.pi / 2, 65))) + ';')

u = (np.arange(256) + 0.5) / 256
o.append('static const short PUSH[256] = ' + arr(32767 * np.sin(np.pi * u) ** 1.5) + ';')
# Even-symmetric pickup field LUT for |y| in [0, 16] at exact 1/32 spacing (half RAM & L1 cache vs [-16, 16], bit-exact!)
yy = np.arange(513) / 32
D1 = (field(yy + 1e-4) - field(yy - 1e-4)) / 2e-4 / 32 * 2 ** 28
F0 = np.r_[0, np.cumsum((D1[1:] + D1[:-1]) / 2)]
o.append('static const int FIELD[1026] = ' + arr(np.c_[F0, D1].ravel()) + ';')
o.append('static const int STRENGTH[5] = ' + arr(VI) + ', PER_STRENGTH[4] = ' + arr([2 ** 23 / (b - a) for a, b in zip(VI, VI[1:])]) + ';')
o.append('static const int ROD_KEY[RODS] = ' + arr(KEYS) + ';')
o.append('static const unsigned KEY_ABOVE[12] = {' + ','.join(str(int(2 ** 32 * 440 * 2 ** ((i + 0.5 - 69) / 12) / 88200)) + 'u' for i in range(12)) + '};')
o.append('static const int SHIFT[25] = ' + arr([min(32767, round(16384 * 2 ** (-i / 12))) for i in range(-12, 13)]) + ';')
# Anchor interval reciprocal table (32768 / (ROD_KEY[z+1] - ROD_KEY[z])) for division-free 88-key interpolation!
inv_span = [int(round(32768.0 / (KEYS[i + 1] - KEYS[i]))) for i in range(len(KEYS) - 1)]
o.append('static const short INV_SPAN[RODS - 1] = ' + arr(inv_span) + ';')
# Per-key voicing/EQ compensation table for MIDI 12..120 (Q12, 4096 = 1.0, exact 4096 on anchors)
key_gain_line_idx = len(o)
o.append('static const short KEY_GAIN[109] = ' + arr([4096] * 109) + ';')

r_uni = np.random.default_rng(1).uniform(-1.0, 1.0, 120000)

rows = []
for k in KEYS:
    q = P8[k]; f0 = 440 * 2 ** ((k - 69) / 12)
    pw = q.get('pw', 1.0)
    f_cp = max(15.0, f0 + q['df'])
    fr = [
        (q['tr'] * f0, q['td'], 1),
        (q['br'] * f0, q['bd'], 1),
        (f_cp, q['cd'], 1),
    ] + [(FR3[i], FD3[i], 0) for i in range(3)] + [
        (R7[k] * f0, q['d7'], 1),
        (R20[k] * f0, q['d20'], 1),
        (R39[k] * f0, q['d39'], 1),
    ]

    al_nf = min(0.92, 2.0 * np.pi * q['nf'] / SR)
    nf_a_q15 = q15(al_nf)
    wn_lp = lfilter([nf_a_q15 / 32768.0], [1.0, -(1.0 - nf_a_q15 / 32768.0)], r_uni)
    wn_bp = lfilter([1.0, -1.0], [1.0, -(1.0 - 328.0 / 32768.0)], wn_lp)
    TN_k = float(wn_bp.std()) + 1e-9

    push = np.zeros((10, 5)); rod = []; pace = []; sw = []; tick = []; G = []; m7f_arr = []
    for j, v in enumerate(VS):
        A0 = Aat(q, v); hv = v ** (q['mx'] - 1); fv = v ** (q['fx'] - 1); tv = v ** (q.get('tx', 1.0) - 1)
        amp = [q['th'] * tv, q['bar'] * fv, q['cp']] + [q[f'f{i}'] * fv for i in range(3)] + [q['m7'] * hv, q['m20'] * hv, q['m39'] * hv]
        T = tc_of(q, v) / 1000.0

        def gain(f, S, d=0, floor=0.20):
            c = max(4, T * S); m = np.arange(int(np.ceil(c)))
            p = np.sin(np.pi * np.minimum(m / c + 0.5 / 256, 1)) ** 1.5; p[m / c >= 1] = 0
            Z = abs((p * np.exp(-2j * np.pi * f / S * m + (d / 8.686) * m / S)).sum())
            return np.cos(np.pi * f / S) / max(Z, floor * p.sum())

        # pw decouples magnetic pickup excursion (rod/push) from physical tine amplitude (swing)!
        rod.append(pw * A0 * gain(f0, S2, 0, 0.12) * 2 ** 26)
        sw.append(A0 * 2 ** 26)
        pace.append(65536 * 256 / max(4, T * S2))
        m7f_arr.append(q12(q.get('m7f', 0.0) * (v ** 0.5)))
        for i, (f, d, _) in enumerate(fr):
            S_p = SR / 4 if 3 <= i < 6 else SR
            val = amp[i] * pw * A0 * gain(f, S_p, d, 0.20) * 2 ** 26 if f < SR * 0.45 and abs(amp[i]) > 2e-5 else 0.0
            push[i, j] = val if abs(val) >= 500 else 0.0

        x = voice8(f0, int(0.4 * SR), q, v, (R7[k], R20[k], R39[k]), -q['pull'] if k < 59 else 0, tune8(k), os=2, E=EQ6)
        norm = LV_PLAY(k, v) / rms(x) / VG(v) * LEVEL * g0_73
        kv = v ** q['kx']
        kn_val = q['sg'] * q['kn'] * kv * norm * 2 ** 26 * np.cos(np.pi * q['kf'] / SR)
        push[9, j] = kn_val if abs(kn_val) >= 400 else 0.0
        tick.append(q['nz'] * kv * norm * 2 ** 26 / TN_k)
        G.append(S2 / 6 / f0 * norm / 4)

    dn = 0
    while max(G) * 512 * 2 ** (dn + 1) <= 32767:
        dn += 1
    if max(G) * 512 > 32767:
        print('gain too big', k, max(G))

    ce = lambda A: (np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0'])) * -q['pull'] + tune8(k)) if k < 59 else 0
    ratio = [f / f0 * 65536 if z else 0 for f, _, z in fr] + [0]
    turn = []
    for f in [0 if z else f * 4 for f, _, z in fr] + [q['kf']]:
        e = 2 * np.sin(np.pi * f / SR); d = 0
        while 0 < e < 1 and d < 14:
            e *= 2; d += 1
        turn.append([min(32767, round(e * 2 ** 14)), d])
    lose = [min(31000, d * 2 / 8.686 / 44100 * 2 ** 20 * (4 if 3 <= i < 6 else 1)) for i, (_, d, _) in enumerate(fr)] + [min(31000, q['kd'] * 2 / 8.686 / 44100 * 2 ** 20)]
    d7f_q20 = min(31000, int(round(q.get('d7f', 1400.0) / 8.686 / 44100 * 2 ** 20)))
    un = lambda a: '{' + ','.join(str(int(round(x))) + 'u' for x in a) + '}'

    c2_q15 = q15(2.0 * q['c2'])
    c3_q15 = q15(2.0 * q['c3'])
    tilt_q14 = int(np.clip(round(q['tilt'] * 16384), -32768, 32767))

    rows.append('{' + ','.join([
        un(ratio),
        '{' + ','.join(arr(x) for x in turn) + '}',
        '{' + ','.join(arr(p) for p in push) + '}',
        arr(lose),
        arr(rod),
        arr(sw),
        arr(pace),
        arr(tick),
        arr(np.array(G) * 512 * 2 ** dn),
        arr(m7f_arr),
        str(dn),
        str(q15(1 - np.exp(-1 / (q['nd'] * 44.1)))),
        str(int(q['y0'] * 2 ** 26)),
        str(int(round(q['d0'] * H * 2 ** 20))),
        str(int(min(32767, round(q['c'] * H * 2 ** 22)))),
        str(c2_q15),
        str(c3_q15),
        str(nf_a_q15),
        str(tilt_q14),
        str(d7f_q20),
        arr([(2 ** (ce(2.0 ** (c - 11)) / 1200) - 1) * 2 ** 20 for c in range(18)]),
    ]) + '}')

o.append('static const Rod ROD[RODS] = {\n' + ',\n'.join(rows) + '};\n}')
open('dev/ridge_rods.h', 'w').write('\n'.join(o))

# Pass 2: measure exact compiled Blackfin RMS across MIDI 28..96 to bake exact KEY_GAIN[109] (zero-cost voicing/EQ compensation!)
subprocess.run(['c++', '-O2', '-std=gnu++11', '-shared', '-fPIC', '-o', 'dev/host.so', 'dev/host.cpp'], check=True)
lib = ctypes.CDLL('./dev/host.so')
lib.note_ex.argtypes = [
    ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
    ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
]
def bf_rms(k, v):
    step = int(round(440.0 * 2.0 ** ((k - 69) / 12.0) * 2.0 ** 32 / S2))
    vel = max(1, min(127, int(round(v * 127))))
    n = int(0.40 * SR)
    bl = (n * 2 + 127) // 128 + 3
    oL = (ctypes.c_int * (bl * 128))()
    lib.note_ex(step, vel, bl, bl + 10, 1, 0, 55, 0, 60, 0, oL, None)
    y = np.frombuffer(oL, dtype=np.int32).astype(np.float64)[::2][:n] / 2147483648.0 * VG(v) / LEVEL
    return float(rms(y))

kg_q12 = [4096] * 109
for k in range(28, 97):
    if k in KEYS:
        kg_q12[k - 12] = 4096
        continue
    # Geometric mean across musical medium-soft, medium, and loud velocities
    ratios = [LV(k, v) / (bf_rms(k, v) + 1e-12) for v in (0.45, 0.66, 0.86)]
    g = float(np.clip(np.exp(np.mean(np.log(ratios))), 0.65, 1.45))
    kg_q12[k - 12] = int(round(g * 4096))

o[key_gain_line_idx] = 'static const short KEY_GAIN[109] = ' + arr(kg_q12) + ';'
open('dev/ridge_rods.h', 'w').write('\n'.join(o))
subprocess.run(['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-o', 'dev/host.so', 'dev/host.cpp'], check=True)
print(f'baked v8 (4 breeds + exact KEY_GAIN[109], range {min(kg_q12)/4096:.3f}..{max(kg_q12)/4096:.3f}x) into dev/ridge_rods.h')
