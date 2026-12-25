import sys; exec(open('dev/cmp.py').read().split('if __name__')[0])
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
fig,ax=plt.subplots(3,3,figsize=(20,11))
for r,(k,v) in enumerate(((35,.81),(45,.66),(59,.94))):
    x,y=new5(k,v,N),dev(k,v,N)
    for c,(a,b) in enumerate(((0,1500),(20000,21200))): ax[r][c].plot(x[a:b],lw=.9); ax[r][c].plot(y[a:b],lw=.9)
    for z in(x,y): ax[r][2].semilogx(np.fft.rfftfreq(N,1/SR)[20:],20*np.log10(abs(np.fft.rfft(z*np.hanning(N)))+1e-5)[20:],lw=.6)
    ax[r][0].set_title(f'{k} {v}')
plt.tight_layout(); plt.savefig('dev/dbg.png',dpi=50)
