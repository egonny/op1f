"""
v6 Rhodes physical model & perceptual optimizer for Ridgeback (OP-1 Field).

Key physical & perceptual upgrades over v5:
  1. Perceptual Zwicker/ERB optimization loss: phase-invariant 30ms loudness cochleagram +
     8ms attack cochleagram + ERB-Cepstral Distortion (MCD) + late-sustain (1.2s, 2.4s)
     harmonic decay anchor from meas.json (fixing the 0.8-3.0s soft/loud decay drift).
  2. Hybrid rate matching Blackfin DSP (88.2 kHz rod+pickup with exact Blackfin 7-tap halfband
     downsampler, 44.1 kHz secondary modes linearly upsampled) — zero train/inference mismatch.
  3. Nonlinear magnetic-orbit / cantilever pullback & saturation warp:
     y_rod + (c2/8)*y_rod^2 + (c3/64)*y_rod^3 (captures magnetic-pull anharmonicity & width).
  4. Coupled 2nd fundamental mode (tine-tonebar beating & two-stage decay) replacing 4 of the
     7 redundant low-frame oscillators (net savings of 3 oscillators = fewer Blackfin cycles!).
  5. Band-limited woody mallet noise tick (1-pole LP at nf Hz, gentle 70 Hz HP so bass hammer
     thump is preserved) + smooth knock onset + realistic hammer contact floor (tc >= 0.40 ms).
  6. Per-key 1-pole tone tilt shelf (900 Hz) + tamed 5.5 kHz EQ resonance for cleaner
     Blackfin IIR fitting and click-free upper-register bell clarity.
"""
import sys, time, json
import numpy as np
import cma
from multiprocessing import Pool
from scipy.signal import lfilter
from scipy.ndimage import uniform_filter1d
from scipy.fft import dct
from demo5 import *
from perceptual import compare_pair, fmt_report, REGISTERS, get_mr_erb

BANKS, SPREAD, FC, _ = get_mr_erb()
FR3 = np.array([45.0, 68.0, 95.0])
FD3 = np.array([28.0, 40.0, 50.0])
rg6 = np.random.default_rng(7)
WN6 = rg6.standard_normal(12000)

# Tame the unphysical +15.8 dB 5.5 kHz EQ spike from fit2.py so attacks don't screech
# and Blackfin 4-bell EQ approximation becomes much tighter.
EQ6 = EQ.copy()
EQ6[9] = 11.4   # 4000 Hz (was 12.98)
EQ6[10] = 11.2  # 5500 Hz (was 15.80)

N6 = int(1.35 * SR)
_EQ_CACHE = {}

def eqfilt_fast(x, E=EQ6):
    n = len(x)
    key = (n, tuple(np.round(E, 5)))
    if key not in _EQ_CACHE:
        Nfft = 1 << int(np.ceil(np.log2(n * 1.1)))
        f = np.fft.rfftfreq(Nfft, 1 / SR)
        g = np.interp(np.log2(np.maximum(f, 10)), KN, E)
        g -= np.maximum(0, np.log2(np.maximum(f, 1) / 8000)) * 24
        g -= np.maximum(0, np.log2(30 / np.maximum(f, 1))) * 24
        m = 10 ** (g / 20)
        L = np.log(np.r_[m, m[-2:0:-1]])
        c = np.fft.ifft(L).real
        w = np.zeros(Nfft); w[0] = 1; w[1:Nfft // 2] = 2; w[Nfft // 2] = 1
        H = np.exp(np.fft.fft(c * w))[:Nfft // 2 + 1]
        _EQ_CACHE[key] = (Nfft, H)
    Nfft, H = _EQ_CACHE[key]
    return np.fft.irfft(np.fft.rfft(x, Nfft) * H, Nfft)[:n]

def fast_coch(x, hop=400, smooth_ms=30.0, peak_ref=None):
    centers = np.arange(0, len(x), hop)
    T = len(centers)
    bp = np.zeros((T, 48), dtype=np.float64)
    for W, (b_idx, fb) in BANKS.items():
        half = W // 2
        xp = np.pad(x, (half, half))
        win = np.hanning(W)
        frames = xp[centers[:, None] + np.arange(W)] * win
        pw = (np.abs(np.fft.rfft(frames, W, axis=1)) * (2.0 / win.sum())) ** 2
        bp[:, b_idx] = pw @ fb.T
    exc = bp @ SPREAD.T
    if smooth_ms > 0:
        kf = max(1, int(round(smooth_ms / 1000.0 * SR / hop)))
        exc = uniform_filter1d(exc, size=kf, axis=0, mode='nearest')
    pk = peak_ref if peak_ref is not None else max(exc.max(), 1e-12)
    fl = pk * 10.0 ** (-5.2)
    ef = exc + fl
    db = 10.0 * np.log10(ef / pk)
    ld = (ef / pk) ** 0.23 - (fl / pk) ** 0.23
    return ld, db, pk

_HB = np.array([-1.0, 0.0, 9.0, 16.0, 9.0, 0.0, -1.0]) / 32.0
_TH64 = np.linspace(0, 2 * np.pi, 64, endpoint=False)
_COS64 = np.cos(_TH64)

def voice6(f0, n, q, v, r, pull, base=0, eq=True, os=2, E=EQ6):
    S = SR * os; Nn = n * os
    t1 = np.arange(n, dtype=np.float64) / SR
    A0 = Aat(q, v); hv = v ** (q['mx'] - 1); fv = v ** (q['fx'] - 1)
    A = swing(A0, q['d0'], q['c'], n)
    A2 = np.repeat(A, os) if os > 1 else A
    ce = np.interp(np.log(np.maximum(A[::64], 0.02)), np.log(HA), Hc(q['y0'])) * pull + base
    ph2 = (2 * np.pi / S) * np.cumsum(np.repeat(f0 * 2.0 ** (ce / 1200.0), 64 * os)[:Nn])
    ph2 -= ph2[0]
    tc_ms = max(0.40, q['tc'])
    c2 = max(4, int(tc_ms * (1.35 - 0.5 * v) / 1000.0 * S))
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
    # Nonlinear magnetic-orbit / cantilever pullback & width warp (clamped safely for Blackfin)
    y_sq = y_rod * y_rod
    y2 = y_rod + (q['c2'] * 0.125) * y_sq + (q['c3'] * 0.015625) * (y_sq * y_rod)

    # Secondary modes at 44.1 kHz
    c1 = max(2, int(tc_ms * (1.35 - 0.5 * v) / 1000.0 * SR))
    u1 = (np.arange(c1) + 0.5) / c1
    P1 = np.sin(np.pi * u1) ** 1.5; P1 /= P1.sum()
    y1 = np.zeros(n, dtype=np.float64)

    def add1(a, f, d):
        if abs(a) < 1e-6 or f <= 5.0 or f >= SR * 0.45: return
        m = min(n, int(100.0 / max(d, 0.5) * SR))
        w = 2.0 * np.pi * f
        dec = d / 8.686
        hm = min(c1, m)
        th = t1[:hm]
        Ch = np.cumsum(P1[:hm] * np.exp((-1j * w + dec) * th))
        Ce = Ch[-1]
        g = (a * A0) / max(abs(Ce), 0.12)
        y1[:hm] += g * np.exp(-dec * th) * (np.sin(w * th) * Ch.real + np.cos(w * th) * Ch.imag)
        if m > hm:
            tm = t1[hm:m]
            y1[hm:m] += (g * abs(Ce)) * np.exp(-dec * tm) * np.sin(w * tm + np.angle(Ce))

    # Coupled 2nd fundamental mode (tonebar-tine beating & two-stage decay)
    if abs(q['cp']) > 1e-4:
        add1(q['cp'], f0 * (2.0 ** (base / 1200.0)) + q['df'], q['cd'])
    add1(q['th'], q['tr'] * f0, q['td'])
    add1(q['bar'] * fv, q['br'] * f0, q['bd'])
    for i in range(3):
        add1(q[f'f{i}'] * fv, FR3[i], FD3[i])
    for m_k, d_k, rat in (('m7', 'd7', r[0]), ('m20', 'd20', r[1]), ('m39', 'd39', r[2])):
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

    # Post-pickup woody mallet noise (70 Hz HP + nf Hz LP) + smoothed knock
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

def late_decay_err(k, p, v, l):
    """Fast analytical check of 0.3s -> 1.2s & 2.4s sustain drop vs meas.json (prevents late decay drift)."""
    if k >= 91:
        return 0.0
    H_meas = D[f'{k}_{l}']['H']  # TS = [.06, .15, .3, .6, 1.2, 2.4, 4.8]
    # Total energy of H1..H4 at t=0.3s (idx 2), t=1.2s (idx 4), t=2.4s (idx 5)
    e03 = np.sqrt(np.sum(np.array(H_meas[2][:4]) ** 2)) + 1e-9
    e12 = np.sqrt(np.sum(np.array(H_meas[4][:4]) ** 2)) + 1e-9
    e24 = np.sqrt(np.sum(np.array(H_meas[5][:4]) ** 2)) + 1e-9
    drop12_ref = 20.0 * np.log10(e12 / e03)
    drop24_ref = 20.0 * np.log10(e24 / e03)
    A0 = Aat(p, v)
    A_long = swing(A0, p['d0'], p['c'], int(2.5 * SR))
    # Predict H1..H4 pickup RMS at 0.3s, 1.2s, 2.4s from field(y0 + A*cos + warp)
    f0 = D[f'{k}_{l}']['f']
    eq4 = 10.0 ** (np.interp(np.log2(f0 * np.arange(1, 5)), KN, EQ6) / 20.0)
    def pred_e(t_s):
        a = A_long[int(t_s * SR)]
        yr = a * _COS64
        yt = yr + (p['c2'] * 0.125) * (yr * yr) + (p['c3'] * 0.015625) * (yr * yr * yr)
        spec = np.abs(np.fft.rfft(field(p['y0'] + yt)))[1:5] * np.arange(1, 5) * eq4
        return np.sqrt(np.sum(spec * spec)) + 1e-9
    p03, p12, p24 = pred_e(0.3), pred_e(1.2), pred_e(2.4)
    d12 = abs(20.0 * np.log10(p12 / p03) - drop12_ref)
    d24 = abs(20.0 * np.log10(p24 / p03) - drop24_ref)
    return 0.5 * (min(d12, 12.0) + min(d24, 12.0))

NM6_LOG = AN + ['y0','d0','c','th','tr','td','bar','br','bd','m7','d7','m20','d20','m39','d39','tc','f0','f1','f2','mx','fx','pull','nz','nd','nf','kn','kf','kd','kx','cd']
NM6_LIN = ['c2','c3','cp','df','tilt']
NM6 = NM6_LOG + NM6_LIN
SC6 = dict(y0=.12,d0=.22,c=.65,th=.8,tr=.15,td=.5,bar=.8,br=.02,bd=.5,m7=.8,d7=.5,m20=.8,d20=.5,m39=.8,d39=.5,tc=.45,mx=.3,fx=.25,pull=.15,nz=.9,nd=.5,nf=.5,kn=.9,kf=.5,kd=.4,kx=.3,cd=.5,c2=.10,c3=.06,cp=.06,df=.8,tilt=.25)
SC6.update({a:.12 for a in AN}); SC6.update({f'f{i}':.7 for i in range(3)})

def job6(args):
    k, sg, maxfev, seed = args
    q5 = dict(P5[k]); fn = 440*2**((k-69)/12); r3 = (R7[k], R20[k], R39[k]); base = q5['base']
    refs_k = []
    for l in range(1, 6):
        if f'{k}_{l}' not in D: continue
        x = rec(k, l, N6); x = x / (np.sqrt(np.mean(x*x)) + 1e-12)
        lr, dbr, pk = fast_coch(x, hop=400, smooth_ms=30.0)
        cr = dct(dbr, type=2, axis=1, norm='ortho')[:, 1:15]
        la, dba, pka = fast_coch(x[:int(0.07*SR)], hop=110, smooth_ms=8.0)
        refs_k.append((l, CEN[l], x, lr, dbr, pk, cr, la, dba, pka))
    q0 = {n: max(q5.get(n, 1e-3), 1e-5) for n in NM6_LOG}
    q0['f0'] = max(q5['f1'], 1e-4); q0['f1'] = max(q5['f4'], 1e-4); q0['f2'] = max(q5['f5'], 1e-4)
    q0['tc'] = max(q5['tc'], 0.55); q0['nf'] = 1800.0; q0['cd'] = 12.0
    q0['c2'] = 0.0; q0['c3'] = 0.0; q0['cp'] = 0.0; q0['df'] = 1.2; q0['tilt'] = 0.0
    c_log = np.log([q0[n] for n in NM6_LOG])
    c_lin = np.array([q0[n] for n in NM6_LIN])
    sc = np.array([SC6[n] for n in NM6])

    def un(z):
        d = dict(zip(NM6_LOG, np.exp(np.clip(c_log + z[:len(NM6_LOG)]*sc[:len(NM6_LOG)], -14, 8.5))))
        d.update(dict(zip(NM6_LIN, np.clip(c_lin + z[len(NM6_LOG):]*sc[len(NM6_LOG):], [-0.45,-0.25,-0.30,-4.0,-0.65], [0.45,0.25,0.30,4.0,1.5]))))
        d['sg'] = sg; d['base'] = base
        d['tc'] = max(d['tc'], 0.40)
        d['nf'] = float(np.clip(d['nf'], 350.0, 5000.0))
        d['d39'] = max(d['d39'], 30.0); d['d20'] = max(d['d20'], 15.0)
        if k >= 76:
            for fi in ('f0','f1','f2'): d[fi] = min(d[fi], 0.25)
        return d

    def loss(z):
        p = un(z)
        errs = []
        for l, v, x, lr, dbr, pk, cr, la, dba, pka in refs_k:
            y = voice6(fn, N6, p, v, r3, -p['pull'] if k<59 else 0, base, os=2)
            y = y / (np.sqrt(np.mean(y*y)) + 1e-12)
            ld, dbd, _ = fast_coch(y, hop=400, smooth_ms=30.0, peak_ref=pk)
            w = (lr + ld) * 0.5
            e_all = np.sqrt(np.sum((np.minimum(np.abs(dbd - dbr), 25.0)**2) * w) / (w.sum() + 1e-12))
            cd = dct(dbd, type=2, axis=1, norm='ortho')[:, 1:15]
            fw = w.sum(1)
            e_mcd = np.sum(np.sqrt(np.sum((cr - cd)**2, axis=1)) * fw) / (fw.sum() + 1e-12)
            la_d, dba_d, _ = fast_coch(y[:int(0.07*SR)], hop=110, smooth_ms=8.0, peak_ref=pka)
            wa = (la + la_d) * 0.5
            e_att = np.sqrt(np.sum((np.minimum(np.abs(dba_d - dba), 25.0)**2) * wa) / (wa.sum() + 1e-12))
            e_late = late_decay_err(k, p, v, l)
            errs.append(e_all + 0.65 * e_att + 0.08 * e_mcd + 0.22 * e_late)
        return float(np.mean(errs) + 0.30 * max(errs)) + 0.005 * float((np.maximum(np.abs(z) - 2.6, 0)**2).sum())

    es = cma.CMAEvolutionStrategy(np.zeros(len(NM6)), 0.5, dict(popsize=18, maxfevals=maxfev, verbose=-9, seed=seed))
    while not es.stop():
        X = es.ask(); es.tell(X, [loss(x) for x in X])
    return k, loss(es.result.xbest), {a: float(b) for a, b in un(es.result.xbest).items()}

if __name__ == "__main__":
    t0 = time.time()
    ablate = '--ablate' in sys.argv
    ks = [29, 35, 45, 55, 65, 71, 76, 96] if ablate else KEYS
    maxfev_lo = 2200 if not ablate else 1200
    maxfev_hi = 1600 if not ablate else 1000
    jobs = [(k, sg, maxfev_lo if k <= 65 else maxfev_hi, 31 + k + (0 if sg > 0 else 200))
            for k in ks
            for sg in ((1.0, -1.0) if k <= 65 else (1.0,))]
    print(f"Launching {len(jobs)} jobs on 12 cores...", flush=True)
    with Pool(12) as pool:
        res = pool.map(job6, jobs, chunksize=1)
    best = {}
    for k, val, p in res:
        if k not in best or val < best[k][0]:
            best[k] = (val, p)
    if not ablate:
        json.dump({str(k): best[k][1] for k in KEYS}, open('v6.json', 'w'))
    print(f"Finished in {time.time()-t0:.1f}s\n")
    s5_all, s6_all = [], []
    for k in ks:
        p = best[k][1]; fn = 440*2**((k-69)/12); r3 = (R7[k], R20[k], R39[k]); base = P5[k]['base']
        ms5, ms6 = [], []
        for l in range(1, 6):
            if f'{k}_{l}' not in D: continue
            v = CEN[l]; xr = rec(k, l, N)
            y5 = voice5(fn, N, P5[k], v, r3, -P5[k]['pull'] if k<59 else 0, base, os=2)
            y6 = voice6(fn, N, p, v, r3, -p['pull'] if k<59 else 0, base, os=2)
            ms5.append(compare_pair(xr, y5, single_note=True))
            ms6.append(compare_pair(xr, y6, single_note=True))
        def avg(ms):
            m = {ky: float(np.mean([x[ky] for x in ms])) for ky in ('score','nsim','nsim_att','err_db','att_db','brk_db','sus_db','mcd','sharp_db','mod_db')}
            m['reg_bias'] = {rk: float(np.mean([x['reg_bias'][rk] for x in ms])) for rk, _, _ in REGISTERS}
            return m
        a5, a6 = avg(ms5), avg(ms6)
        s5_all.append(a5['score']); s6_all.append(a6['score'])
        print(f"Key {k:2d} (sg={p['sg']:+.0f} c2={p['c2']:+.3f} c3={p['c3']:+.3f} cp={p['cp']:+.3f} df={p['df']:+.1f} tilt={p['tilt']:+.2f} tc={p['tc']:.2f} nf={p['nf']:.0f}):")
        print("  " + fmt_report("v5", a5))
        print("  " + fmt_report("v6", a6))
    print(f"\nMean perceptual score ({len(ks)} keys): v5 = {np.mean(s5_all):.1f}  ->  v6 = {np.mean(s6_all):.1f}  ({np.mean(s6_all)-np.mean(s5_all):+.1f} pts)")
