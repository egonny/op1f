#!/usr/bin/env python3
"""Bake v21.json + v21_attacks.npz (pack_eras.py) into dev/ridge_rods.h: per era a pickup curve, a tone curve, 15 keys and their attacks.
Loudness is then set through the compiled engine itself, note by note, against the recordings' levels (kept in v21.json)."""
import ctypes, json, os, pathlib, subprocess
import numpy as np

SR = 44100
S2 = 88200
H = 64.0 / SR / 8.686
ROOT = pathlib.Path(__file__).resolve().parent.parent
os.chdir(ROOT)

V10 = json.loads((ROOT / 'v21.json').read_text())
RES_NPZ = np.load(ROOT / 'v21_attacks.npz')
BREED_NAMES = ['65', '73', '79', '84']
MEASURED = V10['meta']['vels']
KEYS = list(range(29, 97))                                 # a row for each, blended between the measured keys around it
VELS_MIDI = [12, 30, 45, 60, 72, 84, 103, 119, 127]        # and in each row these strengths
VS_PLAY = [v / 127.0 for v in VELS_MIDI]
VI = [int(v) * 256 for v in VELS_MIDI]
VG = lambda v: 0.15 + 0.85 * v
LEVEL = 0.012                          # room for the largest gain; the eras' own gains (eq_gain) bring it up


YY = (np.arange(513) - 256.0) / 16.0
FINE = np.linspace(-16.0, 16.0, 4097)
FLUX = {}
for bn in BREED_NAMES:
    s_ = np.interp(FINE, YY, V10['breeds'][bn]['config']['slope'])
    p_ = np.r_[0.0, np.cumsum((s_[1:] + s_[:-1]) / 2.0)] * (FINE[1] - FINE[0])
    FLUX[bn] = p_ - p_[2048]

def field_of(bn, y):
    return np.interp(y, FINE, FLUX[bn])

def over(x, y, at):
    """Smooth through the points, straight on past the ends."""
    from scipy.interpolate import PchipInterpolator
    x, y = np.asarray(x, float), np.asarray(y, float); p = PchipInterpolator(x, y)
    if at < x[0]: return float(y[0] + (y[1] - y[0]) / (x[1] - x[0]) * (at - x[0]))
    if at > x[-1]: return float(y[-1] + (y[-1] - y[-2]) / (x[-1] - x[-2]) * (at - x[-1]))
    return float(p(at))

ROWS = {}
for bn in BREED_NAMES:
    A = {int(k): q for k, q in V10['breeds'][bn]['keys'].items()}; ks = sorted(A)
    strengths = {}
    for k in ks:                                           # first over the strengths, with swing and loudness as logarithms
        q = A[k]; vs = q.get('vels', MEASURED); lx = np.log(vs)
        strengths[k] = {n: np.array([over(lx, y, np.log(v)) for v in VELS_MIDI]) for n, y in (('a', np.log(q['a'])), ('lv', np.log(q['lv'])), ('res', np.log(np.maximum(q['res_level'], 1e-7))))}
        strengths[k]['a'] = np.clip(strengths[k]['a'], np.log(0.06), np.log(4.8))     # under .06 all is linear anyway, and only the gain would grow
    for k in KEYS:                                         # then over the keys
        hi = next((i for i, x in enumerate(ks) if x >= k), len(ks) - 1); a, c = ks[max(0, hi - 1)], ks[hi]
        w = 1.0 if a == c else min(1.0, max(0.0, (k - a) / (c - a)))
        mix = lambda n: (1 - w) * A[a][n] + w * A[c][n]
        lmix = lambda n: float(np.exp((1 - w) * np.log(A[a][n] + 1e-6) + w * np.log(A[c][n] + 1e-6)))
        q = {n: mix(n) for n in ('y0', 'c2', 'c3', 'tilt', 'bend', 'cents', 'damp_db_s')} | {n: lmix(n) for n in ('d0', 'c')}
        for n in ('a', 'lv', 'res'): q[n] = np.exp((1 - w) * strengths[a][n] + w * strengths[c][n])
        ROWS[bn, k] = q

def field_of(bn, y):
    return np.interp(y, FINE, FLUX[bn])

def rms(x):
    return float(np.sqrt(np.mean(x * x)) + 1e-12)

# The hammer's contact, ms. Never as long as one cycle of the note: at 1.75 cycles the pulse has no strength at all at the note's
# own pitch, and soft notes from key 64 up used to come out 40 to 60 dB too quiet there.
def tc_of(k, v):
    return min(CONTACT_MS * (v / 0.66) ** -0.3, 900.0 / (440.0 * 2.0 ** ((k - 69) / 12.0)))
CONTACT_MS = float(os.environ.get('RIDGE_CONTACT', 3.0))

def svf_bell(f, Q, g, T=SR):
    A = 10.0 ** (g / 40.0); t = np.tan(np.pi * f / T); k = 1.0 / (Q * A); a1 = 1.0 / (1.0 + t * (t + k))
    return [a1, t * a1, t * t * a1, 1.0, k * (A * A - 1.0), 0.0]

def svf_low(f, Q, T=SR):
    t = np.tan(np.pi * f / T); k = 1.0 / Q; a1 = 1.0 / (1.0 + t * (t + k))
    return [a1, t * a1, t * t * a1, 0.0, 0.0, 1.0]

def svf_resp(c, f):
    a1, a2, a3, m0, m1, m2 = c; t = a2 / a1; k = (1.0 / a1 - 1.0 - t * t) / t
    s = 1j * np.tan(np.pi * f / SR) / t; D = s * s + k * s + 1.0
    return m0 + m1 * s / D + m2 / D

def breed_eq_mag(sv, freqs):
    f = np.asarray(freqs, dtype=np.float64)
    secs = [svf_bell(*sv['b1']), svf_bell(*sv['b2']), svf_bell(*sv['b3']), svf_low(*sv['lp'])]
    H_r = np.ones_like(f, dtype=np.complex128)
    for c in secs:
        H_r *= svf_resp(c, f)
    al = 1.0 - np.exp(-2.0 * np.pi * sv.get('hp', 20.0) / SR)
    z = np.exp(-2j * np.pi * f / SR)
    H_r *= (1.0 - al / (1.0 - (1.0 - al) * z))
    H_r *= np.cos(np.pi * f / S2) ** 2
    return np.abs(H_r)

def evolve_A(A0, d0, c, t_sec):
    a = max(1e-4, d0 / 8.686)
    b = max(0.0, 4.0 * c / 8.686)
    e = np.exp(-a * t_sec)
    return (a * A0 * e) / (a + b * A0 * (1.0 - e))

HA = np.geomspace(0.02, 5.0, 40)
def Hc(y0):
    return -0.5 / (1.0 + (HA / max(0.25, y0)) ** 2)

q15 = lambda x: int(np.clip(round(x * 32768.0), -32768, 32767))
q12 = lambda x: int(np.clip(round(x * 4096.0), 0, 32767))
arr = lambda a: '{' + ','.join(str(int(round(x))) for x in a) + '}'

EQ_ALL, HP_ALL = [], []
for bn in BREED_NAMES:
    sv = V10['breeds'][bn]['config']['eq_svf']
    C_b = [svf_bell(*sv['b1']), svf_bell(*sv['b2']), svf_bell(*sv['b3']), svf_low(*sv['lp'])]
    hp_b = int(round((1.0 - np.exp(-2.0 * np.pi * sv.get('hp', 20.0) / SR)) * 32768.0))
    EQ_ALL.append(C_b); HP_ALL.append(hp_b)
    print(f"EQ[{bn}] SVF: b1=({sv['b1'][0]:.0f}Hz,{sv['b1'][2]:+.1f}dB) b2=({sv['b2'][0]:.0f}Hz,{sv['b2'][2]:+.1f}dB) b3=({sv['b3'][0]:.0f}Hz,{sv['b3'][2]:+.1f}dB) lp={sv['lp'][0]:.0f}Hz")

res_blob, res_zones, res_of = bytearray(), [], []
for bn in BREED_NAMES:
    aks = sorted({int(n.split('_')[2]) for n in RES_NPZ.files if n.startswith(f'res_{bn}_')}); rows_z = []
    for ak in aks:
        pair = []
        for li in (0, 1):
            dat = RES_NPZ[f'res_{bn}_{ak}_{li}'].astype(np.uint8); mag = (256.0 ** ((dat & 127) / 127.0) - 1.0) / 255.0
            pair.append((len(res_blob), len(dat), int(round(65536.0 / int(RES_NPZ[f'meta_{bn}_{ak}'][0]))), ak, int(np.clip(round(4096.0 * 0.25 / rms(mag)), 0, 32767))))
            res_blob.extend(dat.tobytes()); res_blob.append(0)     # a guard, so that the interpolation stays in bounds
        rows_z.append(pair)
    res_zones.append(rows_z); res_of.append([min(range(len(aks)), key=lambda i: abs(aks[i] - k)) for k in KEYS])
ZONES = max(len(z) for z in res_zones)
for z in res_zones: z.extend([z[-1]] * (ZONES - len(z)))
print(f"attacks: {len(res_blob) / 1024.0:.1f} KiB")

o = []
o.append('#pragma once\nnamespace ridge {')
o.append('#ifdef RIDGE_MUTABLE\n#define RIDGE_RODATA static\n#else\n#define RIDGE_RODATA static const\n#endif')
o.append(f'enum {{ STRENGTHS = {len(VELS_MIDI)}, ROD_FIRST = {KEYS[0]}, ZONES = {ZONES} }};')
o.append('struct Rod { int rod[STRENGTHS], swing[STRENGTHS], pace[STRENGTHS], gain[STRENGTHS], res_gain[STRENGTHS]; int side, lose_still, lose_loud, c2, c3; short tilt, cents, gain_down, damp_rod, damp_part, bend[18]; };')
o.append('struct BreedSpec { short drv_mul, y0_mul, bell_mul, kn_mul, d0_mul, eq_gain, still, fuzz_asym, wag_wave, wag_inc, rel_buzz; };')
o.append('struct ResZone { unsigned off; unsigned short len, rate_q16, key; short level; };')
ATTACK_FROM = 82                                           # the strength from which the hard strike's attack is played
o.append(f'enum {{ ATTACK_FROM = {ATTACK_FROM}, RODS = {len(KEYS)}, EQS = {len(EQ_ALL[0])}, BREED_COUNT = 4 }};')
TILT_A = int(round((2.0 * np.pi * 900.0 / SR) * 32768.0))
REL_LOSE = int(round(320.0 * 2.0 / 8.686 / 44100.0 * 2 ** 20))
REL_BUZZ_LOSE = q15(1.0 - np.exp(-1.0 / (14.0 * 44.1)))
REL_BUZZ_NFA = q15(min(0.92, 2.0 * np.pi * 680.0 / SR))
o.append(f'enum {{ TILT_A = {TILT_A}, NZ_HP = 328, REL_LOSE = {REL_LOSE}, REL_BUZZ_LOSE = {REL_BUZZ_LOSE}, REL_BUZZ_NFA = {REL_BUZZ_NFA}, FUZZ_LP = {q15(1.0 - np.exp(-2.0 * np.pi * 4500.0 / SR))} }};')

eq_rows = []
for C_b in EQ_ALL:
    sec_strs = []
    for si, c in enumerate(C_b):
        t_val = c[1] / c[0]
        t_q = q15(t_val / 4.0) if si == len(C_b) - 1 else q15(t_val)
        sec_strs.append('{' + ','.join(str(x) for x in (q15(c[0]), q15(c[1]), t_q, q15(c[4] / 8.0))) + '}')
    eq_rows.append('{' + ','.join(sec_strs) + '}')
o.append('RIDGE_RODATA int EQ[BREED_COUNT][EQS][4] = {\n  ' + ',\n  '.join(eq_rows) + '\n};')

def fmt_breed_rows(eq_gains):
    rows_b = []
    for bi, bn in enumerate(BREED_NAMES):
        cfg = V10['breeds'][bn]['config']
        winc = int(round(cfg['wag_hz'] * 64.0 / SR * 65536.0))
        rows_b.append('{' + ','.join(str(x) for x in [
            q12(cfg.get('drv_mul', 1.0)),
            q12(cfg.get('y0_mul', 1.0)),
            q12(cfg.get('bell_mul', 1.0)),
            q12(cfg.get('kn_mul', 1.0)),
            q12(cfg.get('d0_mul', 1.0)),
            q12(eq_gains[bi]),
            HP_ALL[bi],
            int(cfg['fuzz_asym']),
            int(cfg['wag_wave']),
            winc,
            int(cfg['rel_buzz']),
        ]) + '}')
    return 'RIDGE_RODATA BreedSpec BREED_SPEC[BREED_COUNT] = {\n  ' + ',\n  '.join(rows_b) + '\n};'

init_eq_gains = [1.0, 1.0, 1.0, 1.0]
breed_spec_line_idx = len(o)
o.append(fmt_breed_rows(init_eq_gains))

sat_x = (np.arange(257) - 128.0) / 32.0
SAT_TAB = np.round(32767.0 * np.tanh(sat_x)).astype(np.int32)
o.append('static const short SAT[257] = ' + arr(SAT_TAB) + ';')

def sat_lut_py(u):
    idx = np.clip((u >> 8) + 128, 0, 255)
    frac = u & 255
    a = SAT_TAB[idx]; b = SAT_TAB[idx + 1]
    res = a + (((b - a) * frac) >> 8)
    res = np.where((u >> 8) + 128 < 0, -32767, res)
    res = np.where((u >> 8) + 128 >= 256, 32767, res)
    return res

x_test = np.round(0.14 * (2 ** 24) * np.sin(np.linspace(0, 2 * np.pi, 512, endpoint=False))).astype(np.int64)
rx_test = rms(x_test.astype(np.float64))
fpost = [32767]
for fz in range(1, 101):
    pre = min(32000, 2048 + fz * 180 + ((fz * fz) >> 2) * 7)
    asym_eff = (1600 * fz * 327) >> 15
    u = ((x_test >> 5) * pre) >> 15
    u = u + asym_eff
    off = int(sat_lut_py(np.array([asym_eff]))[0])
    y0 = (sat_lut_py(u) - off) << 7
    ry0 = rms(y0.astype(np.float64))
    p = int(np.clip(round((rx_test / (ry0 + 1e-12)) * 32768.0), 400, 32767))
    fpost.append(p)
o.append('static const short FUZZ_POST[101] = ' + arr(fpost) + ';')
o.append('static const short SIN64[65] = ' + arr(32767.0 * np.sin(np.linspace(0, np.pi / 2, 65))) + ';')

# 256-entry 8-bit u-law decode LUT (mu=255 -> Q15 signed short in L1 cache)
ulaw_lut = []
for b in range(256):
    sign = -1.0 if (b & 128) else 1.0
    mag = (b & 127) / 127.0
    val = sign * ((1.0 + 255.0) ** mag - 1.0) / 255.0
    ulaw_lut.append(int(np.clip(round(val * 32767.0), -32767, 32767)))
o.append('static const short ULAW[256] = ' + arr(ulaw_lut) + ';')
# 65% pitch-tracking ratio LUT for dsemi in -6..+6 (Q12: 4096 = 1.0x)
o.append('static const short RES_PITCH[13] = ' + arr([round(4096.0 * (2.0 ** (0.65 * i / 12.0))) for i in range(-6, 7)]) + ';')

u_p = (np.arange(256) + 0.5) / 256.0
o.append('static const short PUSH[256] = ' + arr(32767.0 * np.sin(np.pi * u_p) ** 1.5) + ';')

# Per-breed signed dipole flux LUT FIELD[4][1026]: y in [-16, +16] at step 1/16 (513 points, zero extra CPU!)
yy = (np.arange(513) - 256.0) / 16.0
field_rows = []
for bn in BREED_NAMES:
    D1 = (field_of(bn, yy + 1e-4) - field_of(bn, yy - 1e-4)) / 2e-4 / 16.0 * (2 ** 28)
    F0 = np.r_[0.0, np.cumsum((D1[1:] + D1[:-1]) / 2.0)]
    F0 -= F0[256]  # Center F0(0) = 0 cleanly for maximum dynamic headroom
    field_rows.append(arr(np.c_[F0, D1].ravel()))
o.append('static const int FIELD[BREED_COUNT][1026] = {\n  ' + ',\n  '.join(field_rows) + '\n};')

o.append('static const int STRENGTH[STRENGTHS] = ' + arr(VI) + ', PER_STRENGTH[STRENGTHS - 1] = ' + arr([2 ** 23 / (b - a) for a, b in zip(VI, VI[1:])]) + ';')
o.append('static const unsigned KEY_ABOVE[12] = {' + ','.join(str(int(2 ** 32 * 440.0 * 2.0 ** ((i + 0.5 - 69) / 12.0) / 88200.0)) + 'u' for i in range(12)) + '};')
o.append('static const int SHIFT[25] = ' + arr([min(32767, round(16384.0 * 2.0 ** (-i / 12.0))) for i in range(-12, 13)]) + ';')
o.append('static const ResZone RES_ZONE[BREED_COUNT][ZONES][2] = {\n  ' + ',\n  '.join('{' + ','.join('{' + ','.join('{%du,%du,%du,%du,%d}' % p for p in z) + '}' for z in zs) + '}' for zs in res_zones) + '\n};')
o.append('static const unsigned char RES_OF[BREED_COUNT][RODS] = {' + ',\n  '.join(arr(x) for x in res_of) + '};')

res_lines = []
for i in range(0, len(res_blob), 32):
    res_lines.append(','.join(str(b) for b in res_blob[i:i + 32]))
o.append(f'static const unsigned char RES_DATA[{len(res_blob)}] = {{\n' + ',\n'.join(res_lines) + '\n};')

ADJ = {(bn, k): [1.0] * len(VELS_MIDI) for bn in BREED_NAMES for k in KEYS}
def pulse_gain(f, T):
    """What a push of this length must be to leave the tine swinging by 1."""
    c_s = max(4.0, T * S2); m = np.arange(int(np.ceil(c_s)))
    p = np.sin(np.pi * np.minimum(m / c_s + 0.5 / 256.0, 1.0)) ** 1.5; p[m / c_s >= 1.0] = 0.0
    return np.cos(np.pi * f / S2) / abs((p * np.exp(-2j * np.pi * f / S2 * m)).sum())

SIN = np.sin(np.linspace(0.0, 2.0 * np.pi, 256, endpoint=False))
def bake_rod_row(bn, k):
    q = ROWS[bn, k]; f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
    h = np.arange(1, min(32, int(16000.0 // f0)) + 1)
    w = 2.0 * np.sin(np.pi * np.minimum(h * f0, SR * 0.48) / SR) * breed_eq_mag(V10['breeds'][bn]['config']['eq_svf'], h * f0)
    rod, sw, pace, G, res = [], [], [], [], []
    for j, v in enumerate(VS_PLAY):
        A0, T = float(q['a'][j]), tc_of(k, v) / 1000.0
        rod.append(A0 * pulse_gain(f0, T) * (2 ** 26)); sw.append(A0 * (2 ** 26)); pace.append(65536.0 * 256.0 / max(4.0, T * S2))
        y = evolve_A(A0, q['d0'], q['c'], 0.20) * SIN; y = y + q['c2'] / 8.0 * y ** 2 + q['c3'] / 64.0 * y ** 3
        P = np.abs(np.fft.rfft(field_of(bn, y + q['y0'])))[1:len(h) + 1] / 128.0
        full = q['lv'][j] / VG(v) * LEVEL
        G.append(full / float(np.sqrt(0.5 * np.sum((P * w) ** 2)) + 1e-12) * 64.0 * ADJ[bn, k][j])
        res.append(full * (2 ** 24) * q['res'][j] / 0.25)
    assert max(G) <= 16383, (bn, k, max(G))                # the engine wants one doubling in hand
    dn = 0
    while max(G) * 2 ** (dn + 1) <= 32767.0 and dn < 14: dn += 1
    ce = lambda A: q['bend'] * A * A / (1.0 + A * A)        # cents sharp while it swings far
    damp = lambda n, lo: min(30000, max(lo, int(round(q['damp_db_s'] * n / 8.686 / 44100.0 * 2 ** 20))))
    return '{' + ','.join([arr(rod), arr(sw), arr(pace), arr(np.array(G) * 2 ** dn), arr(res)] + [str(int(round(x))) for x in (
        q['y0'] * 2 ** 26, min(30000, q['d0'] * H * 2 ** 20), min(32767, q['c'] * H * 2 ** 22), q15(2.0 * q['c2']), q15(2.0 * q['c3']),
        np.clip(q['tilt'] * 16384.0, -32768, 32767), q['cents'] * 128, dn, damp(4.0, 2500), damp(2.0, 1500))] + [arr([(2.0 ** (ce(2.0 ** (c - 11)) / 1200.0) - 1.0) * 2 ** 20 for c in range(18)])]) + '}'

rod_line_idx = len(o)
o.append('')
def write_header():
    blocks = ['{\n  ' + ',\n  '.join(bake_rod_row(bn, k) for k in KEYS) + '\n}' for bn in BREED_NAMES]
    o[rod_line_idx] = 'RIDGE_RODATA Rod ROD[BREED_COUNT][RODS] = {\n' + ',\n'.join(blocks) + '\n};\n}'
    (ROOT / 'dev/ridge_rods.h').write_text('\n'.join(o))
write_header()

# ==============================================================================
# Pass 2: Compiled Blackfin C++ Calibration (KEY_GAIN[4][109], 4-breed parity, zero-clip cap)
# ==============================================================================
def load_fresh_lib(tag_id):
    so_path = f'/tmp/ridge_bake_{os.getpid()}_{tag_id}.so'
    subprocess.run(
        ['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-o', so_path, 'dev/host.cpp'],
        check=True
    )
    lb = ctypes.CDLL(so_path)
    lb.note_ex.argtypes = [
        ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
    ]
    lb.render_poly.argtypes = [
        ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_uint), ctypes.POINTER(ctypes.c_int),
        ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
        ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)
    ]
    return lb, so_path

tmp_sos = []
lb0, sp0 = load_fresh_lib('pass0')
tmp_sos.append(sp0)

def bf_rms(lb, k, vel_midi, bi):
    step = int(round(440.0 * 2.0 ** ((k - 69) / 12.0) * (2.0 ** 32) / S2))
    n = int(0.45 * SR)
    bl = (n * 2 + 127) // 128 + 3
    oL = (ctypes.c_int * (bl * 128))()
    lb.note_ex(step, int(vel_midi), bl, bl + 10, bi, 0, 55, 0, 60, 0, oL, None)
    y = np.frombuffer(oL, dtype=np.int32).astype(np.float64)[::2][:n] / 2147483648.0 * VG(vel_midi / 127.0)
    return float(rms(y[int(0.05 * SR):]))

# Every key at every strength as loud as the recordings around it: what the compiled engine misses is put into that note's gain, three times over.
for _lv in range(3):
    lb, sp = load_fresh_lib(f'lv{_lv}'); tmp_sos.append(sp); worst = 0.0
    for bi, bn in enumerate(BREED_NAMES):
        for k in KEYS:
            for j, v in enumerate(VELS_MIDI):
                want = ROWS[bn, k]['lv'][j] * LEVEL
                g = want / bf_rms(lb, k, v, bi); worst = max(worst, abs(20.0 * np.log10(g)))
                ADJ[bn, k][j] = float(np.clip(ADJ[bn, k][j] * g, 0.05, 20.0))
    write_header()
    print(f'loudness pass {_lv}: worst note was {worst:.1f} dB off')

def bf_phrase_rms(lb, ph, bi):
    lead = 0.05
    dur_s = (ph['end_sec'] - ph['start_sec']) + 0.5 + lead
    nb = int(np.ceil(dur_s * SR / 64.0))
    evs = ph['events']; n_ev = len(evs)
    ev_blk = (ctypes.c_int * n_ev)(*[int(round((lead + e[0]) * SR / 64.0)) for e in evs])
    ev_off = (ctypes.c_int * n_ev)(*[int(round((lead + e[0] + e[1]) * SR / 64.0)) for e in evs])
    ev_step = (ctypes.c_uint * n_ev)(*[int(round(440.0 * 2.0 ** ((e[2] - 69) / 12.0) * (2.0 ** 32) / S2)) for e in evs])
    ev_vel = (ctypes.c_int * n_ev)(*[int(e[3]) for e in evs])
    oL = (ctypes.c_int * (nb * 128))()
    lb.render_poly(n_ev, ev_blk, ev_off, ev_step, ev_vel, nb, bi, 0, 55, 0, 60, 1, oL, None)
    y = np.frombuffer(oL, dtype=np.int32)[::2][:int(round(dur_s * SR))].astype(np.float64) / 2147483648.0
    return float(rms(y)), float(np.max(np.abs(y)))

manifest_p = json.loads((ROOT / 'ref_kit.json').read_text())['phrases']
eq_gains_exact = [1.0, 1.0, 1.0, 1.0]

for _pass in range(3):
    lb, sp_p = load_fresh_lib(f'par{_pass}')
    tmp_sos.append(sp_p)
    ph_rms = [float(np.mean([bf_phrase_rms(lb, ph, bi)[0] for ph in manifest_p])) for bi in range(4)]
    ref_r = ph_rms[1]
    for bi in (0, 2, 3):
        sc = ref_r / (ph_rms[bi] + 1e-12)
        eq_gains_exact[bi] = float(np.clip(eq_gains_exact[bi] * (sc ** 0.95), 0.12, 6.0))
    o[breed_spec_line_idx] = fmt_breed_rows(eq_gains_exact)
    write_header()

max_pk = 0.0
for _cap in range(6):
    lb_cap, sp_cap = load_fresh_lib(f'cap{_cap}')
    tmp_sos.append(sp_cap)
    max_pk = 0.0
    for bi in range(4):
        _, pk = bf_phrase_rms(lb_cap, manifest_p[1], bi)
        if pk > max_pk: max_pk = pk
    if 0.56 <= max_pk <= 0.72:
        break
    head_sc = 0.64 / (max_pk + 1e-9) if max_pk < 0.96 else 0.58
    eq_gains_exact = [float(np.clip(g * head_sc, 0.12, 6.0)) for g in eq_gains_exact]
    o[breed_spec_line_idx] = fmt_breed_rows(eq_gains_exact)
    (ROOT / 'dev/ridge_rods.h').write_text('\n'.join(o))

subprocess.run(['c++', '-O2', '-std=gnu++11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC', '-o', 'dev/host.so', 'dev/host.cpp'], check=True)
for sp_p in tmp_sos:
    try: os.remove(sp_p)
    except OSError: pass
print(f"baked v21 (attacks {len(res_blob)/1024.0:.1f} KiB, eras' gains {[round(g,3) for g in eq_gains_exact]}, loudest in a phrase {max_pk:.2f})")
