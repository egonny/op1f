import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt, glob
from an import *
fig,ax=plt.subplots(3,4,figsize=(20,13))
for c,k in enumerate((29,45,62,76)):
    for r,v in enumerate((1,2,5)):
        x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); s=x[i:i+int(.6*SR)]
        ax[r][c].specgram(s,NFFT=1024,Fs=SR,noverlap=960,pad_to=4096,vmin=-140,vmax=-35,cmap='magma'); ax[r][c].set_ylim(0,9000); ax[r][c].set_title(f'{k} layer {v}')
plt.tight_layout(); plt.savefig('sg.png',dpi=60)
fig,ax=plt.subplots(4,4,figsize=(20,13))
for c,k in enumerate((29,45,62,76)):
    for r,v in enumerate((1,2,4,5)):
        x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); s=x[i-40 if i>40 else 0:i+int(.04*SR)]; ax[r][c].plot(s,lw=.8); ax[r][c].set_title(f'{k} layer {v}')
plt.tight_layout(); plt.savefig('wv.png',dpi=60)
