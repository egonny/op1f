"""
Fit compact BreedSpec modifiers for Ridgeback's 4 Rhodes eras ('65, '73, '79, '84)
on top of the real-jRhodes3d-calibrated v8 '73 base, matching the combined perceptual
era deltas extracted from ToneWerk (sparkletop/mark1/mark2/mark5) and Arturia Stage-73 V2,
including decoupled pickup proximity (pw_mul, matching Stage-73 pickup_distance) and
passive tone-circuit tilt (<=73' vs 74'=>).
"""
import os, sys, json, time, pickle, pathlib
import numpy as np
import cma
from multiprocessing import Pool

sys.path.insert(0, os.getcwd())
from demo6 import *
from v6 import EQ6, fast_coch
from v8 import voice8
from perceptual import compare_pair, REGISTERS

SCRATCH = pathlib.Path(os.environ.get('RIDGE_SCRATCH', 'scratch'))
P8 = {int(k): q for k, q in json.load(open('v9.json')).items()}
EQ_BASE = np.zeros_like(EQ6)

EQ_FREQS = np.log2([70.0, 200.0, 550.0, 1400.0, 3500.0, 7000.0])
EQ_FREQS_7 = np.log2([70.0, 200.0, 550.0, 1400.0, 3200.0, 6500.0, 11000.0])
NB = int(1.0 * SR)

def interp_zone(k, lo, mid, hi):
    if k <= 55:
        t = np.clip((k - 31.0) / (55.0 - 31.0), 0.0, 1.0)
        return lo + t * (mid - lo)
    t = np.clip((k - 55.0) / (81.0 - 55.0), 0.0, 1.0)
    return mid + t * (hi - mid)

def breed_eq(spec):
    eq_d = spec['eq_d']
    ef = EQ_FREQS_7 if len(eq_d) == 7 else EQ_FREQS
    delta = np.interp(KN, ef, eq_d)
    return EQ_BASE + delta

def apply_breed(q_base, k, spec):
    """Apply BreedSpec modifier to an anchor-key parameter dict (1:1 with Blackfin strike())."""
    q = dict(q_base)
    drv = interp_zone(k, spec['drv_lo'], spec['drv_mid'], spec['drv_hi'])
    for an in AN:
        q[an] = q[an] * drv
    q['pw'] = float(np.clip(q.get('pw', 1.0) * spec.get('pw_mul', 1.0), 0.45, 2.2))
    q['y0'] = float(np.clip(q['y0'] * spec['y0_mul'], 0.06, 2.2))
    q['c2'] = float(np.clip(q['c2'] * spec['c2_mul'], -0.45, 0.45))
    q['c3'] = float(np.clip(q['c3'] * spec.get('c3_mul', 1.0), -0.45, 0.45))
    q['tc'] = float(np.clip(q['tc'] * spec['tc_mul'], 0.35, 10.0))
    q['hc'] = float(np.clip(q.get('hc', 0.0) + spec['hc_add'], 0.0, 5.0))
    m7_m = interp_zone(k, spec['m7_lo'], 0.5 * (spec['m7_lo'] + spec['m7_hi']), spec['m7_hi'])
    q['m7'] = q['m7'] * m7_m
    q['m7f'] = float(np.clip(q.get('m7f', 0.0) * spec['m7f_mul'], 0.0, 6.0))
    q['m20'] = q['m20'] * spec['m20_mul']
    q['m39'] = q['m39'] * spec['m20_mul']
    bd_m = spec.get('bell_d_mul', 1.0)
    for dk in ('d7', 'd20', 'd39', 'd7f'):
        if dk in q: q[dk] = q[dk] * bd_m
    for bk in ('th', 'bar', 'cp', 'f0', 'f1', 'f2'):
        q[bk] = q[bk] * spec['body_mul']
    q['d0'] = q['d0'] * spec['d0_mul']
    q['nz'] = q['nz'] * spec['nz_mul']
    q['nf'] = float(np.clip(q['nf'] * spec['nf_mul'], 350.0, 5200.0))
    q['kn'] = q['kn'] * spec['kn_mul']
    return q

def render_key_breed(k, v, spec, n=NB):
    q_anc = min(KEYS, key=lambda z: abs(z - k))
    p = apply_breed(P8[q_anc], k, spec)
    vc = spec.get('vel_curve', 0.0)
    if vc != 0.0:
        vm = float(np.clip(1.0 + vc * (v - 1.0), 1200.0 / 4096.0, 6500.0 / 4096.0))
        for an in AN:
            p[an] = p[an] * vm
    fn = 440.0 * 2 ** ((k - 69) / 12.0)
    det = spec.get('m7_detune', 1.0)
    r3 = (min(7.25, R7[q_anc]) * det, R20[q_anc] * det, R39[q_anc] * det)
    E = breed_eq(spec)
    return voice8(fn, n, p, v, r3, -p['pull'] if q_anc < 59 else 0.0, 0.0, eq=True, os=2, E=E)

NEUTRAL_SPEC = dict(
    drv_lo=1.0, drv_mid=1.0, drv_hi=1.0, pw_mul=1.0, y0_mul=1.0, c2_mul=1.0, c3_mul=1.0,
    tc_mul=1.0, hc_add=0.0, m7_lo=1.0, m7_hi=1.0, m7f_mul=1.0, m20_mul=1.0,
    bell_d_mul=1.0, m7_detune=1.0, body_mul=1.0, d0_mul=1.0, nz_mul=1.0, nf_mul=1.0,
    kn_mul=1.0, vel_curve=0.0, dry_warm=0,
    eq_d=[0.0, 0.0, 0.0, 0.0, 0.0, 0.0],
)

ERA_CFG = {
    '65': dict(
        w_all=(0.60, 0.40), w_att=(0.25, 0.75),
        prior=dict(drv_lo=0.80, drv_mid=0.88, drv_hi=0.92, pw_mul=0.92, y0_mul=0.85, c2_mul=0.60,
                   tc_mul=1.35, hc_add=-0.4, m7_lo=0.65, m7_hi=0.72, m7f_mul=0.55, m20_mul=0.62,
                   body_mul=1.18, d0_mul=0.88, nz_mul=0.82, nf_mul=0.70, kn_mul=1.10,
                   eq_d=[2.0, 0.4, -0.8, -1.6, -2.5, -3.5]),
        hi_drv_hi=1.15,
    ),
    '79': dict(
        w_all=(0.15, 0.85), w_att=(0.15, 0.85),
        prior=dict(drv_lo=1.18, drv_mid=1.15, drv_hi=1.10, pw_mul=1.15, y0_mul=1.10, c2_mul=1.20,
                   tc_mul=0.76, hc_add=0.7, m7_lo=1.30, m7_hi=1.45, m7f_mul=1.60, m20_mul=1.35,
                   body_mul=0.85, d0_mul=1.08, nz_mul=1.15, nf_mul=1.35, kn_mul=0.82,
                   eq_d=[-1.2, -1.2, 0.4, 2.0, 3.8, 3.4]),
        hi_drv_hi=1.35,
    ),
    '84': dict(
        w_all=(0.60, 0.40), w_att=(0.65, 0.35),
        prior=dict(drv_lo=0.74, drv_mid=0.80, drv_hi=0.92, pw_mul=0.85, y0_mul=0.72, c2_mul=0.55,
                   tc_mul=0.82, hc_add=0.2, m7_lo=1.35, m7_hi=1.55, m7f_mul=1.75, m20_mul=1.60,
                   body_mul=0.60, d0_mul=0.92, nz_mul=0.52, nf_mul=1.40, kn_mul=0.50,
                   eq_d=[0.8, -0.6, 0.0, 1.2, 2.4, 2.0]),
        hi_drv_hi=1.08,  # Keep Mark V treble chords crystalline/glassy instead of barking
    ),
}

LOG_KEYS = ['drv_lo','drv_mid','drv_hi','pw_mul','y0_mul','c2_mul','tc_mul','m7_lo','m7_hi','m7f_mul','m20_mul','body_mul','d0_mul','nz_mul','nf_mul','kn_mul']

def fit_one(era):
    data = pickle.load(open(SCRATCH / 'breed_targets.pkl', 'rb'))
    BKEYS, BVELS = data['keys'], data['vels']
    cfg = ERA_CFG[era]
    w_tw_a, w_s7_a = cfg['w_all']
    w_tw_t, w_s7_t = cfg['w_att']

    lo_log = np.log([0.55, 0.55, 0.65, 0.65, 0.60, 0.30, 0.55, 0.40, 0.40, 0.25, 0.35, 0.40, 0.72, 0.30, 0.55, 0.25])
    hi_log = np.log([1.50, 1.50, cfg['hi_drv_hi'], 1.45, 1.45, 1.75, 1.75, 2.40, 2.60, 2.80, 2.50, 1.50, 1.25, 1.50, 1.65, 1.50])

    targets = []
    for k in BKEYS:
        for v in BVELS:
            y73 = render_key_breed(k, v, NEUTRAL_SPEC, NB)
            y73 = y73 / (np.sqrt(np.mean(y73 * y73)) + 1e-12)
            l73, db73, pk73 = fast_coch(y73, hop=400, smooth_ms=30.0)
            la73, dba73, pka73 = fast_coch(y73[:int(0.06 * SR)], hop=100, smooth_ms=8.0)

            d_all = (w_tw_a * (data['tw'][era][(k, v)]['db'] - data['tw']['73'][(k, v)]['db']) +
                     w_s7_a * (data['s73'][era][(k, v)]['db'] - data['s73']['73'][(k, v)]['db']))
            d_att = (w_tw_t * (data['tw'][era][(k, v)]['dba'] - data['tw']['73'][(k, v)]['dba']) +
                     w_s7_t * (data['s73'][era][(k, v)]['dba'] - data['s73']['73'][(k, v)]['dba']))
            t_db  = np.clip(db73 + np.clip(d_all, -10.0, 10.0), -52.0, 0.0)
            t_dba = np.clip(dba73 + np.clip(d_att, -10.0, 10.0), -52.0, 0.0)
            targets.append((k, v, l73, t_db, pk73, la73, t_dba, pka73))

    pr = cfg['prior']
    c_log = np.log([pr[n] for n in LOG_KEYS])
    c_hc = pr['hc_add']
    c_eq = np.array(pr['eq_d'], dtype=np.float64)
    sc = np.r_[np.full(len(LOG_KEYS), 0.22), 0.5, np.full(6, 1.5)]

    def un(z):
        lv = np.clip(c_log + z[:len(LOG_KEYS)] * sc[:len(LOG_KEYS)], lo_log, hi_log)
        sp = {n: float(np.exp(v)) for n, v in zip(LOG_KEYS, lv)}
        sp['hc_add'] = float(np.clip(c_hc + z[len(LOG_KEYS)] * sc[len(LOG_KEYS)], -1.2, 2.0))
        sp['eq_d'] = [float(x) for x in np.clip(c_eq + z[len(LOG_KEYS)+1:] * sc[len(LOG_KEYS)+1:], -6.5, 6.5)]
        return sp

    def loss(z):
        sp = un(z)
        errs = []
        for k, v, l73, t_db, pk73, la73, t_dba, pka73 in targets:
            y = render_key_breed(k, v, sp, NB)
            y = y / (np.sqrt(np.mean(y * y)) + 1e-12)
            ld, dbd, _ = fast_coch(y, hop=400, smooth_ms=30.0, peak_ref=pk73)
            w = (l73 + ld) * 0.5
            e_all = np.sqrt(np.sum((np.minimum(np.abs(dbd - t_db), 20.0) ** 2) * w) / (w.sum() + 1e-12))
            la, dba, _ = fast_coch(y[:int(0.06 * SR)], hop=100, smooth_ms=8.0, peak_ref=pka73)
            wa = (la73 + la) * 0.5
            e_att = np.sqrt(np.sum((np.minimum(np.abs(dba - t_dba), 20.0) ** 2) * wa) / (wa.sum() + 1e-12))
            errs.append(e_all + 0.65 * e_att)
        eq = np.array(sp['eq_d'])
        reg = 0.02 * float(np.sum(np.diff(eq) ** 2)) + 0.03 * float(np.mean(z * z))
        return float(np.mean(errs)) + reg

    es = cma.CMAEvolutionStrategy(np.zeros(len(sc)), 0.45, dict(popsize=14, maxfevals=520, verbose=-9, seed=201 + int(era)))
    while not es.stop():
        X = es.ask()
        es.tell(X, [loss(x) for x in X])
    best_sp = un(es.result.xbest)
    return era, float(loss(np.zeros(len(sc)))), float(es.result.fbest), best_sp

if __name__ == "__main__":
    t0 = time.time()
    print("Fitting v8 '65, '79, '84 breeds in parallel...", flush=True)
    with Pool(3) as pool:
        res = pool.map(fit_one, ['65', '79', '84'])
    breeds = {'73': NEUTRAL_SPEC}
    for era, l0, l1, sp in res:
        breeds[era] = sp
        print(f"\nBreed '{era}: loss {l0:.3f} -> {l1:.3f}")
        print(f"  drv=({sp['drv_lo']:.2f},{sp['drv_mid']:.2f},{sp['drv_hi']:.2f}) pw={sp['pw_mul']:.2f} y0={sp['y0_mul']:.2f} c2={sp['c2_mul']:.2f} "
              f"tc={sp['tc_mul']:.2f} hc+={sp['hc_add']:+.2f}")
        print(f"  m7=({sp['m7_lo']:.2f},{sp['m7_hi']:.2f}) m7f={sp['m7f_mul']:.2f} m20={sp['m20_mul']:.2f} "
              f"body={sp['body_mul']:.2f} d0={sp['d0_mul']:.2f} nz={sp['nz_mul']:.2f} nf={sp['nf_mul']:.2f} kn={sp['kn_mul']:.2f}")
        print(f"  eq_d={[round(x, 2) for x in sp['eq_d']]}")
    json.dump(breeds, open('breeds_v8.json', 'w'), indent=2)
    print(f"\nSaved breeds_v8.json in {time.time()-t0:.1f}s")
