import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from demo3 import *
fig,ax=plt.subplots(4,5,figsize=(24,14))
for c,(k,v) in enumerate(((40,4),(50,3),(55,4),(59,4),(62,3))):
    x=rec(k,v); y=raw3(k,CEN[v],N); x/=rms(x); y/=rms(y)
    for r,s in enumerate((x,y)):
        ax[r][c].plot(s[:900],lw=.8); ax[r][c].set_title(f'{k} {v} '+('real','ours')[r]); ax[r+2][c].specgram(s[:int(.25*SR)],NFFT=256,Fs=SR,noverlap=224,pad_to=1024,vmin=-110,vmax=-25,cmap='magma'); ax[r+2][c].set_ylim(0,11000)
plt.tight_layout(); plt.savefig('on.png',dpi=55)
