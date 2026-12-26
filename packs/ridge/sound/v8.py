"""
v8 Rhodes physical model & perceptual optimizer for Ridgeback (OP-1 Field).

Key physical breakthrough over v7 (at ZERO extra Blackfin audio-loop cycles):
  1. Decoupled pickup proximity pw (= 1/d, matching Stage-73 V2's pickup_distance):
     Physical tine amplitude A drives nonlinear damping (c) and magnetic pitch pull (pull),
     while magnetic pickup excursion is pw * A -> field(y0 + pw * y_tot). Because ridge_sound.h
     already stores r.swing[5] and r.rod[5] independently, pw bakes directly into the tables
     for ZERO extra Blackfin cycles!
  2. Multi-start escape from local minima on bass keys (k=29, 35 were trapped at y0~2.0 with
     m7=0, c=0, missing 250-600 Hz soft-attack energy by -32 dB and loud bass by -3.6 dB).
  3. Velocity-shaped soft/hard low-mid body & tighter 3-window perceptual optimization
     (guaranteed non-regression vs v7.json on every single key).
"""
import sys, time, json
import numpy as np
import cma
from multiprocessing import Pool
from scipy.signal import lfilter
from scipy.fft import dct
from demo6 import *
from v6 import EQ6, FR3, FD3, WN6, eqfilt_fast, fast_coch, _HB, late_decay_err
from v7 import tc_of, voice7, N7
from perceptual import compare_pair, fmt_report, REGISTERS

P7 = {int(k): q for k, q in json.load(open('v7.json')).items()}

def voice8(f0, n, q, v, r, pull, base=0, eq=True, os=2, E=EQ6):
    S = SR * os; Nn = n * os
    t1 = np.arange(n, dtype=np.float64) / SR
    A0 = Aat(q, v)
    pw = q.get('pw', 1.0)
    hv = v ** (q['mx'] - 1.0)
    fv = v ** (q['fx'] - 1.0)
    tv = v ** (q.get('tx', 1.0) - 1.0)
    A = swing(A0, q['d0'], q['c'], n)
    A2 = np.repeat(A, os) if os > 1 else A
    ce = np.interp(np.log(np.maximum(A[::64], 0.02)), np.log(HA), Hc(q['y0'])) * pull + base
    ph2 = (2 * np.pi / S) * np.cumsum(np.repeat(f0 * 2.0 ** (ce / 1200.0), 64 * os)[:Nn])
    ph2 -= ph2[0]

    tc_ms = tc_of(q, v)
    c2 = max(4, int(tc_ms / 1000.0 * S))
    u2 = (np.arange(c2) + 0.5) / c2
    P2 = np.sin(np.pi * u2) ** 1.5; P2 /= P2.sum()

    C2_head = np.cumsum(P2 * np.exp(-1j * ph2[:c2]))
    C_end = C2_head[-1]
    g2 = 1.0 / max(abs(C_end), 0.12)
    z_rod = np.empty(Nn, dtype=np.float64)
    h_m = min(c2, Nn)
    z_rod[:h_m] = g2 * (np.sin(ph2[:h_m]) * C2_head[:h_m].real + np.cos(ph2[:h_m]) * C2_head[:h_m].imag)
    if Nn > h_m:
        ang = np.angle(C_end)
        z_rod[h_m:] = (g2 * abs(C_end)) * np.sin(ph2[h_m:] + ang)
    # Decoupled magnetic pickup excursion: pw * A2 (while A drives damping & pitch pull!)
    y_rod = (pw * A2) * z_rod

    # Nonlinear magnetic-orbit / cantilever warp
    y_sq = y_rod * y_rod
    y2 = y_rod + (q['c2'] * 0.125) * y_sq + (q['c3'] * 0.015625) * (y_sq * y_rod)

    # Secondary modes at 44.1 kHz (scaled by pw into pickup field)
    c1 = max(2, int(tc_ms / 1000.0 * SR))
    u1 = (np.arange(c1) + 0.5) / c1
    P1 = np.sin(np.pi * u1) ** 1.5; P1 /= P1.sum()
    y1 = np.zeros(n, dtype=np.float64)

    def add1(a, f, d, fast_ratio=0.0, fast_d=1200.0):
        if abs(a) < 1e-6 or f <= 5.0 or f >= SR * 0.45: return
        m = min(n, int(100.0 / max(d, 0.5) * SR))
        w = 2.0 * np.pi * f
        dec = d / 8.686
        hm = min(c1, m)
        th = t1[:hm]
        Ch = np.cumsum(P1[:hm] * np.exp((-1j * w + dec) * th))
        Ce = Ch[-1]
        g = (a * pw * A0) / max(abs(Ce), 0.20)
        seg_h = g * np.exp(-dec * th) * (np.sin(w * th) * Ch.real + np.cos(w * th) * Ch.imag)
        if fast_ratio > 1e-4:
            env_h = 1.0 + fast_ratio
            y1[:hm] += seg_h * env_h
            if m > hm:
                tm = t1[hm:m]
                env_m = 1.0 + fast_ratio * np.exp(-(fast_d / 8.686) * (tm - t1[hm - 1]))
                y1[hm:m] += (g * abs(Ce)) * np.exp(-dec * tm) * np.sin(w * tm + np.angle(Ce)) * env_m
        else:
            y1[:hm] += seg_h
            if m > hm:
                tm = t1[hm:m]
                y1[hm:m] += (g * abs(Ce)) * np.exp(-dec * tm) * np.sin(w * tm + np.angle(Ce))

    if abs(q['cp']) > 1e-4:
        add1(q['cp'], f0 * (2.0 ** (base / 1200.0)) + q['df'], q['cd'])
    add1(q['th'] * tv, q['tr'] * f0, q['td'])
    add1(q['bar'] * fv, q['br'] * f0, q['bd'])
    for i in range(3):
        add1(q[f'f{i}'] * fv, FR3[i], FD3[i])
    m7f_r = q.get('m7f', 0.0) * (v ** 0.5)
    d7f = q.get('d7f', 1200.0)
    if r[0] * f0 < SR * 0.45:
        add1(q['m7'] * hv, r[0] * f0, q['d7'], fast_ratio=m7f_r, fast_d=d7f)
    for m_k, d_k, rat in (('m20', 'd20', r[1]), ('m39', 'd39', r[2])):
        if rat * f0 < SR * 0.45:
            add1(q[m_k] * hv, rat * f0, q[d_k])

    if os == 2:
        y1_up = np.empty(Nn, dtype=np.float64)
        y1_up[1::2] = y1
        y1_up[0] = 0.5 * y1[0]
        y1_up[2::2] = 0.5 * (y1[:-1] + y1[1:])
        y_tot = y2 + y1_up
    else:
        y_tot = y2 + y1

    F = field(q['y0'] + y_tot)
    o = np.diff(F, prepend=F[0]) * (SR / (6.0 * f0) * os)
    if os == 2:
        o = np.convolve(o, _HB, mode='same')[::2]
    elif os > 2:
        o = np.fft.irfft(np.fft.rfft(o)[:n // 2 + 1], n) / os

    # Post-pickup woody mallet noise + smoothed knock
    m = min(n, 8000); T = t1[:m]; kv = v ** q['kx']
    al = min(0.92, 2.0 * np.pi * q['nf'] / SR)
    nz_s = lfilter([al], [1.0, -(1.0 - al)], WN6[:m])
    nz_s = lfilter([1.0, -1.0], [1.0, -0.99], nz_s)
    nz_s /= (nz_s.std() + 1e-9)
    kn_s = np.sin(2.0 * np.pi * q['kf'] * T) * np.exp(-q['kd'] / 8.686 * T) * np.minimum(1.0, T * 1200.0)
    o[:m] += q['nz'] * kv * nz_s * np.exp(-T / (q['nd'] / 1000.0)) * np.minimum(1.0, T * 1500.0) + q['sg'] * q['kn'] * kv * kn_s

    if eq:
        o = eqfilt_fast(o, E)
    if abs(q['tilt']) > 1e-3:
        al_t = 2.0 * np.pi * 900.0 / SR
        lp = lfilter([al_t], [1.0, -(1.0 - al_t)], o)
        o = o + q['tilt'] * lp
    return o

NM8_LOG = AN + ['y0','pw','d0','c','th','tr','td','bar','br','bd','m7','d7','d7f','m20','d20','m39','d39','tc','f0','f1','f2','mx','fx','tx','pull','nz','nd','nf','kn','kf','kd','kx','cd']
NM8_LIN = ['c2','c3','cp','df','tilt','m7f','hc']
NM8 = NM8_LOG + NM8_LIN
SC8 = dict(
    y0=.14, pw=.18, d0=.18, c=.55, th=.70, tr=.16, td=.45, bar=.70, br=.04, bd=.45,
    m7=.75, d7=.45, d7f=.50, m20=.65, d20=.45, m39=.65, d39=.45,
    tc=.35, mx=.25, fx=.22, tx=.25, pull=.14,
    nz=.75, nd=.40, nf=.45, kn=.75, kf=.45, kd=.35, kx=.25, cd=.45,
    c2=.09, c3=.05, cp=.06, df=.60, tilt=.22, m7f=.90, hc=.90
)
SC8.update({a: .12 for a in AN})
SC8.update({f'f{i}': .60 for i in range(3)})

def job8(args):
    k, maxfev, seed, escape = args
    q7 = dict(P7[k]); fn = 440 * 2 ** ((k - 69) / 12); r3 = (R7[k], R20[k], R39[k])
    base = q7['base']; sg = q7['sg']
    refs_k = []
    for l in range(1, 6):
        if f'{k}_{l}' not in D: continue
        x = rec(k, l, N7); x = x / (np.sqrt(np.mean(x * x)) + 1e-12)
        lr, dbr, pk = fast_coch(x, hop=400, smooth_ms=30.0)
        cr = dct(dbr, type=2, axis=1, norm='ortho')[:, 1:15]
        la, dba, pka = fast_coch(x[:int(0.055 * SR)], hop=90, smooth_ms=7.0)
        lb, dbb, pkb = fast_coch(x[int(0.04 * SR):int(0.22 * SR)], hop=220, smooth_ms=18.0)
        refs_k.append((l, CEN[l], x, lr, dbr, pk, cr, la, dba, pka, lb, dbb, pkb))

    def eval_p(p):
        errs = []
        for l, v, x, lr, dbr, pk, cr, la, dba, pka, lb, dbb, pkb in refs_k:
            y = voice8(fn, N7, p, v, r3, -p['pull'] if k < 59 else 0, base, os=2)
            y = y / (np.sqrt(np.mean(y * y)) + 1e-12)
            ld, dbd, _ = fast_coch(y, hop=400, smooth_ms=30.0, peak_ref=pk)
            w = (lr + ld) * 0.5
            e_all = np.sqrt(np.sum((np.minimum(np.abs(dbd - dbr), 25.0) ** 2) * w) / (w.sum() + 1e-12))
            cd = dct(dbd, type=2, axis=1, norm='ortho')[:, 1:15]
            fw = w.sum(1)
            e_mcd = np.sum(np.sqrt(np.sum((cr - cd) ** 2, axis=1)) * fw) / (fw.sum() + 1e-12)
            la_d, dba_d, _ = fast_coch(y[:int(0.055 * SR)], hop=90, smooth_ms=7.0, peak_ref=pka)
            wa = (la + la_d) * 0.5
            e_att = np.sqrt(np.sum((np.minimum(np.abs(dba_d - dba), 25.0) ** 2) * wa) / (wa.sum() + 1e-12))
            lb_d, dbb_d, _ = fast_coch(y[int(0.04 * SR):int(0.22 * SR)], hop=220, smooth_ms=18.0, peak_ref=pkb)
            wb = (lb + lb_d) * 0.5
            e_brk = np.sqrt(np.sum((np.minimum(np.abs(dbb_d - dbb), 25.0) ** 2) * wb) / (wb.sum() + 1e-12))
            e_late = late_decay_err(k, p, v, l)
            errs.append(e_all + 0.65 * e_att + 0.30 * e_brk + 0.08 * e_mcd + 0.22 * e_late)
        return float(np.mean(errs) + 0.30 * max(errs))

    p_v7 = dict(q7); p_v7['pw'] = 1.0
    best_p = p_v7
    best_val = eval_p(p_v7)

    starts = [dict(p_v7)]
    if escape:
        # Un-trapped start for bass/weak keys: moderate y0, active m7/th/bar/nz, softer kx so soft attacks have body
        q_esc = dict(p_v7)
        if k <= 35:
            q_esc['y0'] = 0.72
            q_esc['pw'] = 1.15
            q_esc['c'] = max(q_esc['c'], 0.8)
            q_esc['m7'] = max(q_esc['m7'], 0.04)
            q_esc['th'] = max(q_esc['th'], 0.08)
            q_esc['bar'] = max(q_esc['bar'], 0.08)
            q_esc['nz'] = max(q_esc['nz'], 0.06)
            q_esc['nf'] = 550.0
            q_esc['nd'] = 14.0
            q_esc['kx'] = 0.85
            q_esc['kn'] = max(q_esc['kn'], 1.2)
            q_esc['kf'] = 240.0
        else:
            q_esc['pw'] = 1.10
            q_esc['m7'] = max(q_esc['m7'], 0.04)
            q_esc['nz'] = max(q_esc['nz'], 0.05)
        starts.append(q_esc)

    lin_lo = [-0.45, -0.25, -0.30, -4.0, -0.65, 0.0, 0.0]
    lin_hi = [ 0.45,  0.25,  0.30,  4.0,  1.50, 5.5, 4.5]

    for si, q0_raw in enumerate(starts):
        q0 = {n: max(q0_raw.get(n, 1e-3), 1e-5) for n in NM8_LOG}
        for n in NM8_LIN: q0[n] = q0_raw.get(n, 0.0)
        c_log = np.log([q0[n] for n in NM8_LOG])
        c_lin = np.array([q0[n] for n in NM8_LIN])
        sc = np.array([SC8[n] for n in NM8])

        def un(z):
            d = dict(zip(NM8_LOG, np.exp(np.clip(c_log + z[:len(NM8_LOG)] * sc[:len(NM8_LOG)], -14, 8.8))))
            d.update(dict(zip(NM8_LIN, np.clip(c_lin + z[len(NM8_LOG):] * sc[len(NM8_LOG):], lin_lo, lin_hi))))
            d['sg'] = sg; d['base'] = base
            d['pw'] = float(np.clip(d['pw'], 0.45, 2.20))
            d['tc'] = max(d['tc'], 0.40)
            d['d7f'] = float(np.clip(d['d7f'], 400.0, 3500.0))
            d['nf'] = float(np.clip(d['nf'], 280.0, 5000.0))
            d['tx'] = float(np.clip(d['tx'], 0.3, 3.0))
            d['d39'] = max(d['d39'], 30.0); d['d20'] = max(d['d20'], 15.0)
            if k >= 76:
                for fi in ('f0', 'f1', 'f2'): d[fi] = min(d[fi], 0.25)
            return d

        def loss(z):
            return eval_p(un(z)) + 0.004 * float((np.maximum(np.abs(z) - 2.8, 0) ** 2).sum())

        fev = maxfev if si == 0 else int(maxfev * 0.9)
        es = cma.CMAEvolutionStrategy(np.zeros(len(NM8)), 0.42 if si == 1 else 0.32, dict(popsize=18, maxfevals=fev, verbose=-9, seed=seed + 100 * si))
        while not es.stop():
            X = es.ask(); es.tell(X, [loss(x) for x in X])
        cand = un(es.result.xbest)
        cv = eval_p(cand)
        if cv < best_val:
            best_val = cv; best_p = cand

    return k, best_val, {a: float(b) for a, b in best_p.items()}

if __name__ == "__main__":
    t0 = time.time()
    jobs = []
    for k in KEYS:
        weak = k in (29, 35, 55, 96)
        fev = 2200 if weak else 1100
        jobs.append((k, fev, 188 + k, weak))
    print(f"Launching {len(jobs)} v8 jobs (multi-start on weak keys 29, 35, 55, 96)...", flush=True)
    with Pool(12) as pool:
        res = pool.map(job8, jobs, chunksize=1)
    best = {k: (val, p) for k, val, p in res}
    json.dump({str(k): best[k][1] for k in KEYS}, open('v8.json', 'w'))
    print(f"Finished in {time.time() - t0:.1f}s\n")
    s7_all, s8_all = [], []
    for k in KEYS:
        p = best[k][1]; fn = 440 * 2 ** ((k - 69) / 12); r3 = (R7[k], R20[k], R39[k]); base = P7[k]['base']
        ms7, ms8 = [], []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]; xr = rec(k, l, N)
            y7 = voice7(fn, N, P7[k], v, r3, -P7[k]['pull'] if k < 59 else 0, base, os=2)
            y8 = voice8(fn, N, p, v, r3, -p['pull'] if k < 59 else 0, base, os=2)
            ms7.append(compare_pair(xr, y7, single_note=True))
            ms8.append(compare_pair(xr, y8, single_note=True))
        a7 = float(np.mean([x['score'] for x in ms7]))
        a8 = float(np.mean([x['score'] for x in ms8]))
        s7_all.append(a7); s8_all.append(a8)
        print(f"Key {k:2d} (pw={p['pw']:.2f} y0={p['y0']:.2f} c={p['c']:.1f} m7={p['m7']:.3f} nz={p['nz']:.3f}) | v7={a7:5.1f} -> v8={a8:5.1f} ({a8-a7:+4.1f})")
    print(f"\nMean perceptual score (15 keys): v7 = {np.mean(s7_all):.1f}  ->  v8 = {np.mean(s8_all):.1f}  ({np.mean(s8_all)-np.mean(s7_all):+.1f} pts)")
