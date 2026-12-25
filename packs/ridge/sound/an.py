import numpy as np, glob, re, json
from scipy.io import wavfile
from scipy.signal import find_peaks
SR=44100
def load(p):
    _,x=wavfile.read(p); x=x.astype(float); pk=abs(x).max()
    i=int(np.argmax(abs(x)>pk*.02)); return x,i
def harm(x,f0,c,L,n=10):
    a=max(0,c-L//2); s=x[a:a+L]
    if len(s)<L: return np.full(n,1e-9)
    w=np.hanning(L); t=np.arange(L)/SR
    return np.array([2*abs((s*w*np.exp(-2j*np.pi*f0*h*t)).sum())/w.sum() if f0*h<20000 else 1e-9 for h in range(1,n+1)])
def pitch(x,i,nom):
    L=int(SR*1.0); s=x[i+int(.2*SR):][:L]; s=s*np.hanning(len(s)); N=1<<19
    S=abs(np.fft.rfft(s,N)); f=np.fft.rfftfreq(N,1/SR); m=(f>nom*.96)&(f<nom*1.04); return f[m][S[m].argmax()]
TS=[.06,.15,.3,.6,1.2,2.4,4.8]
if __name__=="__main__":
    D={}
    for p in sorted(glob.glob('w/*.wav')):
        k=int(re.search(r'A_(\d+)',p)[1]); v=int(p[-5]); x,i=load(p); nom=440*2**((k-69)/12); f=pitch(x,i,nom)
        L=int(max(.05,6/f)*SR)
        H=[harm(x,f,i+int(t*SR),L) for t in TS]
        D[f'{k}_{v}']=dict(k=k,v=v,f=f,on=i,H=[h.tolist() for h in H],peak=float(abs(x).max()),n=len(x))
        if v in(1,2,3,5):
            print(p[2:-4],f'cents {1200*np.log2(f/nom):5.1f} on {i/SR*1000:.1f}ms pk {abs(x).max():.2f} len {len(x)/SR:.1f}')
            for t,h in zip(TS,H):
                if t in(.06,.3,1.2,4.8): print(f'   {t:4}s  H1 {20*np.log10(h[0]+1e-9):6.1f} | '+' '.join(f'{20*np.log10(a/h[0]+1e-9):5.0f}' for a in h[1:]))
    json.dump(D,open('meas.json','w'))
