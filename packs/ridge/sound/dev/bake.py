#!/usr/bin/env python3
"""Bake v10_v8pro.json + v20_residuals.npz (per-breed signed FIELD[4] + 8-bit u-law attack residuals)
into dev/ridge_rods.h for Ridgeback Hybrid v20."""
import ctypes, json, os, pathlib, subprocess
import numpy as np

SR = 44100
S2 = 88200
H = 64.0 / SR / 8.686
ROOT = pathlib.Path(__file__).resolve().parent.parent
os.chdir(ROOT)

V10 = json.loads((ROOT / 'v10_v8pro.json').read_text())
RES_NPZ = np.load(ROOT / 'v20_residuals.npz')
BREED_NAMES = ['65', '73', '79', '84']
KEYS = V10['meta']['keys']             # 12 anchors: 28, 33, 38, 43, 48, 53, 59, 64, 69, 74, 81, 88
VELS_MIDI = V10['meta']['vels']        # 5 velocities: 26, 52, 78, 102, 124
VS_PLAY = [v / 127.0 for v in VELS_MIDI]
VI = [int(v) * 256 for v in VELS_MIDI]
VG = lambda v: 0.15 + 0.85 * v
LEVEL = 0.024

FR3 = [92.0, 168.0, 260.0]
FD3 = [52.0, 62.0, 75.0]

def field_of(bn, y):
    fp = V10['breeds'][bn]['config']['field']
    p1, k_fs, w2, a2, s_asym = fp['p1'], fp['k_fs'], fp['w2'], fp['a2'], fp['s_asym']
    y2 = y * y
    z = 1.0 + k_fs * y2
    base = (1.0 - w2) / ((y2 + z * z) ** p1)
    if w2 > 0.0:
        base = base + w2 / (1.0 + (a2 * y) ** 2)
    if s_asym != 0.0:
        base = base + s_asym * y / ((1.0 + y2) ** 2)
    return base

def rms(x):
    return float(np.sqrt(np.mean(x * x)) + 1e-12)

def tc_of(q, v):
    return q['tc'] * ((v / 0.66) ** (-q['hc']))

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

# Pack all 8-bit u-law inharmonic attack residuals into a single flat byte blob + ResZone[4][12][2] index
res_blob = bytearray()
res_zones = [[[None, None] for _ in range(len(KEYS))] for _ in range(4)]
for bi, bn in enumerate(BREED_NAMES):
    # First pack k >= 38 (D2..E6), then map E1/A1 to D2 so zero duplicate ROM!
    d2_z = None
    for zi, k in enumerate(KEYS):
        if k < 38:
            continue
        meta = RES_NPZ[f'meta_{bn}_{k}']
        decim = int(meta[0])
        rate_q16 = int(round(65536.0 / decim))
        z_pair = []
        for li in (0, 1):
            dat = RES_NPZ[f'res_{bn}_{k}_{li}'].astype(np.uint8).tobytes()
            off = len(res_blob)
            res_blob.extend(dat)
            # Append 1 zero-padded guard sample so linear interp rp[idx+1] is always in-bounds
            res_blob.append(0)
            z_pair.append((off, len(dat), rate_q16))
        res_zones[bi][zi] = z_pair
        if k == 38:
            d2_z = z_pair
    for zi, k in enumerate(KEYS):
        if k < 38:
            res_zones[bi][zi] = d2_z

print(f"Packed u-law inharmonic residual bank: {len(res_blob)/1024.0:.1f} KiB ({len(res_blob)} bytes)")

o = []
o.append('#pragma once\nnamespace ridge {')
o.append('#ifdef RIDGE_MUTABLE\n#define RIDGE_RODATA static\n#else\n#define RIDGE_RODATA static const\n#endif')
o.append('struct Rod { unsigned ratio[7]; int turn[7][2]; int push[7][5], lose[7], rod[5], swing[5], pace[5], gain[5], res_gain[5]; int gain_down, side, lose_still, lose_loud, c2, c3, tilt; short damp_rod, damp_part; short bend[18]; };')
o.append('struct BreedSpec { short drv_mul, y0_mul, bell_mul, kn_mul, d0_mul, atk_punch, ff_comp, lin_h1, eq_gain, still, fuzz_asym, core_fuzz, wag_wave, wag_inc, stretch, rel_buzz; };')
o.append('struct ResZone { unsigned off; unsigned short len; unsigned short rate_q16; };')
o.append(f'enum {{ RODS = {len(KEYS)}, EQS = {len(EQ_ALL[0])}, BREED_COUNT = 4 }};')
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
            q12(cfg.get('atk_punch', 0.25)),
            q12(cfg.get('ff_comp', 0.0)),
            q15(cfg.get('lin_h1', 0.05)),
            q12(eq_gains[bi]),
            HP_ALL[bi],
            int(cfg['fuzz_asym']),
            int(cfg.get('core_fuzz', 0)),
            int(cfg['wag_wave']),
            winc,
            int(cfg['stretch']),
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

o.append('static const int STRENGTH[5] = ' + arr(VI) + ', PER_STRENGTH[4] = ' + arr([2 ** 23 / (b - a) for a, b in zip(VI, VI[1:])]) + ';')
o.append('static const int ROD_KEY[RODS] = ' + arr(KEYS) + ';')
o.append('static const unsigned KEY_ABOVE[12] = {' + ','.join(str(int(2 ** 32 * 440.0 * 2.0 ** ((i + 0.5 - 69) / 12.0) / 88200.0)) + 'u' for i in range(12)) + '};')
o.append('static const int SHIFT[25] = ' + arr([min(32767, round(16384.0 * 2.0 ** (-i / 12.0))) for i in range(-12, 13)]) + ';')
inv_span = [int(round(32768.0 / (KEYS[i + 1] - KEYS[i]))) for i in range(len(KEYS) - 1)]
o.append('static const short INV_SPAN[RODS - 1] = ' + arr(inv_span) + ';')
key_gain_line_idx = len(o)
o.append('RIDGE_RODATA short KEY_GAIN[BREED_COUNT][109] = {\n  ' + ',\n  '.join(arr([4096] * 109) for _ in range(4)) + '\n};')

# Emit RES_ZONE[4][12][2] and RES_DATA[] compactly (24 bytes/line)
rz_breeds = []
for bi in range(4):
    rz_keys = []
    for zi in range(len(KEYS)):
        z0, z1 = res_zones[bi][zi]
        rz_keys.append(f'{{{{{z0[0]}u,{z0[1]}u,{z0[2]}u}},{{{z1[0]}u,{z1[1]}u,{z1[2]}u}}}}')
    rz_breeds.append('{' + ','.join(rz_keys) + '}')
o.append('static const ResZone RES_ZONE[BREED_COUNT][RODS][2] = {\n  ' + ',\n  '.join(rz_breeds) + '\n};')

res_lines = []
for i in range(0, len(res_blob), 32):
    res_lines.append(','.join(str(b) for b in res_blob[i:i + 32]))
o.append(f'static const unsigned char RES_DATA[{len(res_blob)}] = {{\n' + ',\n'.join(res_lines) + '\n};')

def bake_rod_row(bn, k, q):
    cfg = V10['breeds'][bn]['config']
    sv = cfg['eq_svf']
    lin_h1 = cfg['lin_h1']
    f0 = 440.0 * 2.0 ** ((k - 69) / 12.0)
    f_cp = max(15.0, f0 + q['df'])

    fr = [
        (q['tr'] * f0, q['td'], 1),
        (q['br'] * f0, q['bd'], 1),
        (f_cp, q['cd'], 1),
    ] + [(FR3[i], FD3[i], 0) for i in range(3)]

    max_h = min(32, int(16000.0 // f0))
    h_idx = np.arange(1, max_h + 1, dtype=np.float64)
    freqs_h = h_idx * f0
    diff_eq_w = 2.0 * np.sin(np.pi * np.minimum(freqs_h, SR * 0.48) / SR) * breed_eq_mag(sv, freqs_h)

    kf_k = float(np.interp(k, [28, 48, 64, 74, 81, 88], [95.0, 125.0, 165.0, 145.0, 138.0, 135.0]))
    push = np.zeros((7, 5))
    rod, pace, sw, G, res_g = [], [], [], [], []

    for j, v in enumerate(VS_PLAY):
        A0 = float(q['a'][j])
        lv_rel = float(q['lv'][j])
        fv = (v / 0.66) ** (q['fx'] - 1.0)
        tv = (v / 0.66) ** (q['tx'] - 1.0)
        amp_body = [q['th'] * tv, q['bar'] * fv, q['cp']] + [q[f'f{i}'] * fv for i in range(3)]
        T = tc_of(q, v) / 1000.0

        def imp_gain(f, S, d=0.0, floor=0.20):
            c_s = max(4.0, T * S); m = np.arange(int(np.ceil(c_s)))
            p = np.sin(np.pi * np.minimum(m / c_s + 0.5 / 256.0, 1.0)) ** 1.5; p[m / c_s >= 1.0] = 0.0
            Z = abs((p * np.exp(-2j * np.pi * f / S * m + (d / 8.686) * m / S)).sum())
            return np.cos(np.pi * f / S) / max(Z, floor * p.sum())

        rod.append(A0 * imp_gain(f0, S2, 0.0, 0.12) * (2 ** 26))
        sw.append(A0 * (2 ** 26))
        pace.append(65536.0 * 256.0 / max(4.0, T * S2))

        for i in range(6):
            f_i, d_i, _ = fr[i]
            S_p = SR / 4.0 if 3 <= i < 6 else SR
            val = amp_body[i] * A0 * imp_gain(f_i, S_p, d_i, 0.20) * (2 ** 26) if f_i < SR * 0.45 and abs(amp_body[i]) > 2e-5 else 0.0
            push[i, j] = val if abs(val) >= 500.0 else 0.0

        A_mid = evolve_A(A0, q['d0'], q['c'], 0.20)
        y_cyc = A_mid * np.sin(np.linspace(0.0, 2.0 * np.pi, 256, endpoint=False))
        yw = y_cyc + (q['c2'] / 8.0) * (y_cyc ** 2) + (q['c3'] / 64.0) * (y_cyc ** 3)
        phi = field_of(bn, yw + q['y0']) - lin_h1 * yw
        Phi = np.abs(np.fft.rfft(phi))[1:max_h + 1] / 128.0
        rms_df = float(np.sqrt(0.5 * np.sum((Phi * diff_eq_w) ** 2)) + 1e-12)

        target_fs = lv_rel / VG(v) * LEVEL
        G_want = (target_fs / rms_df) * 64.0
        G.append(G_want)

        # Post-EQ u-law inharmonic residual gain in Q24 output units (zero double-EQ!)
        ref_q24 = target_fs * (2 ** 24)
        res_g.append(ref_q24 * float(q['res_gain'][j]))
        # Slot 6 (KNOCK) is used strictly for release thud (zero on strike!)
        push[6, j] = 0.0

    dn = 0
    while max(G) * (2 ** (dn + 1)) <= 32767.0 and dn < 14:
        dn += 1
    while max(G) * (2 ** dn) > 32767.0 and dn > 0:
        dn -= 1

    if k < 59 and q['pull'] > 0:
        late_vals = [float(np.interp(np.log(max(evolve_A(a_v, q['d0'], q['c'], 0.8), 0.02)), np.log(HA), Hc(q['y0']))) for a_v in q['a']]
        t8 = q['pull'] * float(np.mean(late_vals))
        ce = lambda A: float(np.interp(np.log(max(A, 0.02)), np.log(HA), Hc(q['y0']))) * (-q['pull']) + t8
    else:
        ce = lambda A: 0.0

    ratio = [f / f0 * 65536.0 if z else 0.0 for f, _, z in fr] + [0.0]
    turn = []
    for f in [0.0 if z else f * 4.0 for f, _, z in fr] + [kf_k]:
        e = 2.0 * np.sin(np.pi * f / SR); d = 0
        while 0.0 < e < 1.0 and d < 14:
            e *= 2.0; d += 1
        turn.append([min(32767, round(e * (2 ** 14))), d])

    lose = [min(31000, d * 2.0 / 8.686 / 44100.0 * (2 ** 20) * (4.0 if 3 <= i < 6 else 1.0)) for i, (_, d, _) in enumerate(fr)] + [min(31000, 260.0 * 2.0 / 8.686 / 44100.0 * (2 ** 20))]
    un = lambda a: '{' + ','.join(str(int(round(x))) + 'u' for x in a) + '}'

    c2_q15 = q15(2.0 * q['c2'])
    c3_q15 = q15(2.0 * q['c3'])
    tilt_q14 = int(np.clip(round(q['tilt'] * 16384.0), -32768, 32767))
    damp_db_s = float(q['damp_db_s'])
    damp_rod = min(30000, max(2500, int(round(damp_db_s * 4.0 / 8.686 / 44100.0 * (2 ** 20)))))
    damp_part = min(30000, max(1500, int(round(damp_db_s * 2.0 / 8.686 / 44100.0 * (2 ** 20)))))

    return '{' + ','.join([
        un(ratio),
        '{' + ','.join(arr(x) for x in turn) + '}',
        '{' + ','.join(arr(p) for p in push) + '}',
        arr(lose),
        arr(rod),
        arr(sw),
        arr(pace),
        arr(np.array(G) * (2 ** dn)),
        arr(res_g),
        str(dn),
        str(int(round(q['y0'] * (2 ** 26)))),
        str(int(round(q['d0'] * H * (2 ** 20)))),
        str(int(min(32767, round(q['c'] * H * (2 ** 22))))),
        str(c2_q15),
        str(c3_q15),
        str(tilt_q14),
        str(damp_rod),
        str(damp_part),
        arr([(2.0 ** (ce(2.0 ** (c - 11)) / 1200.0) - 1.0) * (2 ** 20) for c in range(18)]),
    ]) + '}'

breed_rod_blocks = []
for bn in BREED_NAMES:
    b_keys = V10['breeds'][bn]['keys']
    rows = [bake_rod_row(bn, k, b_keys[str(k)]) for k in KEYS]
    breed_rod_blocks.append('{\n  ' + ',\n  '.join(rows) + '\n}')

o.append('RIDGE_RODATA Rod ROD[BREED_COUNT][RODS] = {\n' + ',\n'.join(breed_rod_blocks) + '\n};\n}')
(ROOT / 'dev/ridge_rods.h').write_text('\n'.join(o))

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

REFS_V8 = pathlib.Path(os.environ.get(
    'RIDGE_V8PRO_REFS',
    '/Users/egon/.gemini/antigravity/brain/e6ad640d-b863-4983-88a2-c860d4433d89/scratch/refs_v8pro'
))
REG_KEYS = [(33,'A1'),(38,'D2'),(43,'G2'),(48,'C3'),(53,'F3'),(59,'B3'),(64,'E4'),(69,'A4'),(74,'D5'),(81,'A5'),(88,'E6')]

kg_all = [[4096] * 109 for _ in range(4)]
for bi, bn in enumerate(BREED_NAMES):
    d_v8 = np.load(REFS_V8 / f'ref_{bn}.npz')
    rk_ks = np.array([k for k, _ in REG_KEYS], dtype=np.float64)
    rk_db = np.array([20.0 * np.log10(rms(d_v8[f'note_{kn}_mf'][int(0.06 * SR):int(0.45 * SR)])) for _, kn in REG_KEYS])
    rk_rel = np.clip(rk_db - float(np.mean(rk_db[3:7])), -5.0, 5.0)
    raw_mf = np.array([bf_rms(lb0, k, 78, bi) for k in range(28, 97)])
    ref_mid = float(np.mean(raw_mf[[48 - 28, 53 - 28, 59 - 28, 64 - 28]]))
    for idx_k, k in enumerate(range(28, 97)):
        want_rel_db = float(np.interp(k, rk_ks, rk_rel))
        want_rms = ref_mid * (10.0 ** (want_rel_db / 20.0))
        g = float(np.clip(want_rms / (raw_mf[idx_k] + 1e-12), 0.45, 2.20))
        kg_all[bi][k - 12] = int(round(g * 4096.0))
    for k in range(12, 28): kg_all[bi][k - 12] = kg_all[bi][28 - 12]
    for k in range(97, 121): kg_all[bi][k - 12] = kg_all[bi][96 - 12]

o[key_gain_line_idx] = 'RIDGE_RODATA short KEY_GAIN[BREED_COUNT][109] = {\n  ' + ',\n  '.join(arr(row) for row in kg_all) + '\n};'
(ROOT / 'dev/ridge_rods.h').write_text('\n'.join(o))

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
    (ROOT / 'dev/ridge_rods.h').write_text('\n'.join(o))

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
print(f"baked Hybrid v20 (FIELD[4] + {len(res_blob)/1024.0:.1f} KiB u-law residuals + parity eq_gains={[round(g,3) for g in eq_gains_exact]} + groove max_pk={max_pk:.2f})")
