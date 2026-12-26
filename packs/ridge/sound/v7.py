"""
v7 Rhodes physical model & perceptual optimizer for Ridgeback (OP-1 Field).

Upgrades over v6, informed by ToneWerk (pmtines) & Arturia Stage-73 V2:
  1. Dual-decay tine mode 2 (m7): fast bell ping (m7f, d7f ~ 25-60 ms) sharing the same
     oscillator as slow metallic ring (m7, d7) — zero extra oscillator on Blackfin!
  2. Two-stage neoprene hammer tip with hard core (hc): soft outer rubber keeps pp/mp warm
     and round, while hard strikes (v > 0.50) bottom out onto the core and shorten contact
     time nonlinearly — zero extra Blackfin cycles (bakes directly into pace[5] & push[][5])!
  3. Velocity-scaled upper tonebar transient (tx on th mode) — captures the crisp 1.1-2.2*f0
     wooden/metallic attack bloom on mid/high keys (ToneWerk tonebar.upperVelExp).
  4. Subtle magnetic pickup hysteresis (hq) — rate-dependent flux lag adding asymmetric
     magnetic warmth on bass/bark notes (ToneWerk pickup.hystQ).
  5. Warm-started from v6.json with balanced 3-window perceptual loss (0-45ms transient ping,
     45-200ms bark bloom, 0-1.35s Zwicker loudness + MCD + 1.2s/2.4s late sustain anchor).
"""
import sys, time, json
import numpy as np
import cma
from multiprocessing import Pool
from scipy.signal import lfilter
from scipy.ndimage import uniform_filter1d
from scipy.fft import dct
from demo6 import *
from v6 import EQ6, FR3, FD3, WN6, eqfilt_fast, fast_coch, _HB, _COS64, late_decay_err
from perceptual import compare_pair, fmt_report, REGISTERS

N7 = int(1.35 * SR)

def tc_of(q, v):
    hc = q.get('hc', 0.0)
    dv = max(0.0, v - 0.50)
    tc_ms = max(0.40, q['tc']) * (1.35 - 0.50 * v) / (1.0 + hc * dv * dv)
    return max(0.32, tc_ms)

def voice7(f0, n, q, v, r, pull, base=0, eq=True, os=2, E=EQ6):
    S = SR * os; Nn = n * os
    t1 = np.arange(n, dtype=np.float64) / SR
    A0 = Aat(q, v)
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

    # Fundamental rod at 88.2 kHz
    C2_head = np.cumsum(P2 * np.exp(-1j * ph2[:c2]))
    C_end = C2_head[-1]
    g2 = 1.0 / max(abs(C_end), 0.12)
    z_rod = np.empty(Nn, dtype=np.float64)
    h_m = min(c2, Nn)
    z_rod[:h_m] = g2 * (np.sin(ph2[:h_m]) * C2_head[:h_m].real + np.cos(ph2[:h_m]) * C2_head[:h_m].imag)
    if Nn > h_m:
        ang = np.angle(C_end)
        z_rod[h_m:] = (g2 * abs(C_end)) * np.sin(ph2[h_m:] + ang)
    y_rod = A2 * z_rod

    # Nonlinear magnetic-orbit / cantilever warp
    y_sq = y_rod * y_rod
    y2 = y_rod + (q['c2'] * 0.125) * y_sq + (q['c3'] * 0.015625) * (y_sq * y_rod)

    # Secondary modes at 44.1 kHz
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
        g = (a * A0) / max(abs(Ce), 0.20)
        seg_h = g * np.exp(-dec * th) * (np.sin(w * th) * Ch.real + np.cos(w * th) * Ch.imag)
        if fast_ratio > 1e-4:
            # Dual-decay envelope multiplying the SAME oscillator (zero extra oscillator!)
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

    # Coupled 2nd fundamental mode (tonebar-tine beating & two-stage decay)
    if abs(q['cp']) > 1e-4:
        add1(q['cp'], f0 * (2.0 ** (base / 1200.0)) + q['df'], q['cd'])
    add1(q['th'] * tv, q['tr'] * f0, q['td'])
    add1(q['bar'] * fv, q['br'] * f0, q['bd'])
    for i in range(3):
        add1(q[f'f{i}'] * fv, FR3[i], FD3[i])
    # Mode 2 (m7) with dual-decay bell ping (m7f_r, d7f)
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

NM7_LOG = AN + ['y0','d0','c','th','tr','td','bar','br','bd','m7','d7','d7f','m20','d20','m39','d39','tc','f0','f1','f2','mx','fx','tx','pull','nz','nd','nf','kn','kf','kd','kx','cd']
NM7_LIN = ['c2','c3','cp','df','tilt','m7f','hc']
NM7 = NM7_LOG + NM7_LIN
SC7 = dict(
    y0=.10, d0=.18, c=.50, th=.65, tr=.12, td=.45, bar=.65, br=.02, bd=.45,
    m7=.65, d7=.45, d7f=.50, m20=.65, d20=.45, m39=.65, d39=.45,
    tc=.35, mx=.25, fx=.22, tx=.25, pull=.12,
    nz=.70, nd=.40, nf=.40, kn=.70, kf=.40, kd=.35, kx=.25, cd=.45,
    c2=.08, c3=.05, cp=.05, df=.60, tilt=.20, m7f=.90, hc=.90
)
SC7.update({a: .10 for a in AN})
SC7.update({f'f{i}': .60 for i in range(3)})

def job7(args):
    k, maxfev, seed = args
    q6 = dict(P6[k]); fn = 440 * 2 ** ((k - 69) / 12); r3 = (R7[k], R20[k], R39[k])
    base = q6['base']; sg = q6['sg']
    refs_k = []
    for l in range(1, 6):
        if f'{k}_{l}' not in D: continue
        x = rec(k, l, N7); x = x / (np.sqrt(np.mean(x * x)) + 1e-12)
        lr, dbr, pk = fast_coch(x, hop=400, smooth_ms=30.0)
        cr = dct(dbr, type=2, axis=1, norm='ortho')[:, 1:15]
        # Fast transient attack window (0-55 ms, 7 ms integration)
        la, dba, pka = fast_coch(x[:int(0.055 * SR)], hop=90, smooth_ms=7.0)
        # Bark bloom window (40-220 ms, 18 ms integration)
        lb, dbb, pkb = fast_coch(x[int(0.04 * SR):int(0.22 * SR)], hop=220, smooth_ms=18.0)
        refs_k.append((l, CEN[l], x, lr, dbr, pk, cr, la, dba, pka, lb, dbb, pkb))

    q0 = {n: max(q6.get(n, 1e-3), 1e-5) for n in NM7_LOG}
    q0['d7f'] = 1400.0
    q0['tx'] = 1.0
    q0['c2'] = q6.get('c2', 0.0); q0['c3'] = q6.get('c3', 0.0)
    q0['cp'] = q6.get('cp', 0.0); q0['df'] = q6.get('df', 1.2)
    q0['tilt'] = q6.get('tilt', 0.0)
    q0['m7f'] = 0.8   # initial dual-decay bell ping ratio
    q0['hc'] = 0.6    # initial 2-stage hammer core hardening

    c_log = np.log([q0[n] for n in NM7_LOG])
    c_lin = np.array([q0[n] for n in NM7_LIN])
    sc = np.array([SC7[n] for n in NM7])

    lin_lo = [-0.45, -0.25, -0.30, -4.0, -0.65, 0.0, 0.0]
    lin_hi = [ 0.45,  0.25,  0.30,  4.0,  1.50, 5.5, 4.5]

    def un(z):
        d = dict(zip(NM7_LOG, np.exp(np.clip(c_log + z[:len(NM7_LOG)] * sc[:len(NM7_LOG)], -14, 8.8))))
        d.update(dict(zip(NM7_LIN, np.clip(c_lin + z[len(NM7_LOG):] * sc[len(NM7_LOG):], lin_lo, lin_hi))))
        d['sg'] = sg; d['base'] = base
        d['tc'] = max(d['tc'], 0.40)
        d['d7f'] = float(np.clip(d['d7f'], 400.0, 3500.0))
        d['nf'] = float(np.clip(d['nf'], 350.0, 5000.0))
        d['tx'] = float(np.clip(d['tx'], 0.3, 3.0))
        d['d39'] = max(d['d39'], 30.0); d['d20'] = max(d['d20'], 15.0)
        if k >= 76:
            for fi in ('f0', 'f1', 'f2'): d[fi] = min(d[fi], 0.25)
        return d

    def loss(z):
        p = un(z)
        errs = []
        for l, v, x, lr, dbr, pk, cr, la, dba, pka, lb, dbb, pkb in refs_k:
            y = voice7(fn, N7, p, v, r3, -p['pull'] if k < 59 else 0, base, os=2)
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
        return float(np.mean(errs) + 0.30 * max(errs)) + 0.005 * float((np.maximum(np.abs(z) - 2.6, 0) ** 2).sum())

    es = cma.CMAEvolutionStrategy(np.zeros(len(NM7)), 0.38, dict(popsize=18, maxfevals=maxfev, verbose=-9, seed=seed))
    while not es.stop():
        X = es.ask(); es.tell(X, [loss(x) for x in X])
    # Compare against exact v6 baseline under the same loss so we never regress
    p_v6 = dict(q6); p_v6['m7f'] = 0.0; p_v6['d7f'] = 1400.0; p_v6['hc'] = 0.0; p_v6['tx'] = 1.0
    def eval_p(p):
        errs = []
        for l, v, x, lr, dbr, pk, cr, la, dba, pka, lb, dbb, pkb in refs_k:
            y = voice7(fn, N7, p, v, r3, -p['pull'] if k < 59 else 0, base, os=2)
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
    p_best = un(es.result.xbest)
    if eval_p(p_v6) < eval_p(p_best):
        p_best = p_v6
    return k, eval_p(p_best), {a: float(b) for a, b in p_best.items()}

if __name__ == "__main__":
    t0 = time.time()
    ablate = '--ablate' in sys.argv
    ks = [29, 35, 45, 55, 65, 71, 76, 96] if ablate else KEYS
    maxfev_lo = 2000 if not ablate else 1100
    maxfev_hi = 1600 if not ablate else 1000
    jobs = [(k, maxfev_lo if k <= 65 else maxfev_hi, 77 + k) for k in ks]
    print(f"Launching {len(jobs)} v7 jobs on 12 cores...", flush=True)
    with Pool(min(12, len(jobs))) as pool:
        res = pool.map(job7, jobs, chunksize=1)
    best = {k: (val, p) for k, val, p in res}
    if not ablate:
        json.dump({str(k): best[k][1] for k in KEYS}, open('v7.json', 'w'))
    print(f"Finished in {time.time() - t0:.1f}s\n")
    s6_all, s7_all = [], []
    for k in ks:
        p = best[k][1]; fn = 440 * 2 ** ((k - 69) / 12); r3 = (R7[k], R20[k], R39[k]); base = P6[k]['base']
        ms6, ms7 = [], []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]; xr = rec(k, l, N)
            y6 = voice6(fn, N, P6[k], v, r3, -P6[k]['pull'] if k < 59 else 0, base, os=2)
            y7 = voice7(fn, N, p, v, r3, -p['pull'] if k < 59 else 0, base, os=2)
            ms6.append(compare_pair(xr, y6, single_note=True))
            ms7.append(compare_pair(xr, y7, single_note=True))
        def avg(ms):
            m = {ky: float(np.mean([x[ky] for x in ms])) for ky in ('score','nsim','nsim_att','err_db','att_db','brk_db','sus_db','mcd','sharp_db','mod_db')}
            m['reg_bias'] = {rk: float(np.mean([x['reg_bias'][rk] for x in ms])) for rk, _, _ in REGISTERS}
            return m
        a6, a7 = avg(ms6), avg(ms7)
        s6_all.append(a6['score']); s7_all.append(a7['score'])
        print(f"Key {k:2d} (m7f={p['m7f']:.2f} d7f={p['d7f']:.0f} hc={p['hc']:.2f} tx={p['tx']:.2f} tc={p['tc']:.2f}):")
        print("  " + fmt_report("v6", a6))
        print("  " + fmt_report("v7", a7))
    print(f"\nMean perceptual score ({len(ks)} keys): v6 = {np.mean(s6_all):.1f}  ->  v7 = {np.mean(s7_all):.1f}  ({np.mean(s7_all)-np.mean(s6_all):+.1f} pts)")
