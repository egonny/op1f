import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt, numpy as np
from scipy.io import wavfile
fig,ax=plt.subplots(3,1,figsize=(18,12))
for a,n in zip(ax,('real','model','fm')):
    s,x=wavfile.read(f'phrase-{n}.wav'); x=x/32768; print(n,'peak %.2f rms %.3f biggest step %.3f'%(abs(x).max(),x.std(),abs(np.diff(x)).max())); a.specgram(x,NFFT=2048,Fs=s,noverlap=1536,vmin=-130,vmax=-35,cmap='magma'); a.set_ylim(0,6000); a.set_title(n)
plt.tight_layout(); plt.savefig('phrase.png',dpi=60)
