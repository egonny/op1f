exec(open('dev/cmp.py').read().split('if __name__')[0])
import inspect
from perceptual import compare_pair
src = inspect.getsource(demo4); i = src.index("    b=60/76; Z=[]"); j = src.index("    O='")
ns = dict(globals()); exec("\n".join(l[4:] for l in src[i:j].splitlines()), ns)
SETS = (('chords', ns['SL']), ('phrase', ns['Z']), ('notes', ns['S']), ('bass', ns['B']))

def unit(k, v, n):
    q = min(KEYS, key=lambda z: abs(z - k)); ve = CEN[lay(q, v)]
    return dev(k, ve, n) * LV(k, v) / LV(k, ve)

O = 'listen/'
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
fig, ax = plt.subplots(3, 1, figsize=(18, 12))
for nm, sc in SETS:
    onsets = sorted(set(round(t, 2) for t, _, _, _ in sc))
    Y = {n: score(sc, f) for n, f in (('real', real), ('unit', unit), ('new', new6), ('before', new5))}
    pk = max(abs(y).max() for y in Y.values())
    for r, (n, y) in enumerate(Y.items()):
        wavfile.write(f'{O}v6-{nm}-{n}.wav', SR, (y * 0.88 / pk * 32767).astype(np.int16))
        pm = compare_pair(Y['real'], y, align_rms=True, single_note=False, onsets=onsets)
        print('OUT', nm, n, 'perceptual %.1f (NSIM %.3f att %.2fdB) | d2 %.2f peak %.2f step %.3f' %
              (pm['score'], pm['nsim'], pm['att_db'], segs(Y['real'], y), abs(y).max() / pk, abs(np.diff(y)).max() / pk),
              np.round(BB(y) - BB(Y['real']), 1))
        if nm == 'phrase' and r < 3:
            ax[r].specgram(y / pk + 1e-9, NFFT=2048, Fs=SR, noverlap=1536, vmin=-125, vmax=-35, cmap='magma')
            ax[r].set_ylim(0, 5000)
            ax[r].set_title({'real': 'A phrase: real', 'unit': 'v6 Blackfin engine', 'new': 'v6 full model'}[n])
plt.tight_layout(); plt.savefig(O + 'phrase-v6.png', dpi=50)
