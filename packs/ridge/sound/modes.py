import numpy as np, json, glob
from an import *
D=json.load(open('meas.json')); N=1<<18; f=np.fft.rfftfreq(N,1/SR)
for k in sorted({d['k'] for d in D.values()}):
    for v in (5,4,3,2):
        n=f'{k}_{v}'
        if n not in D: continue
        x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); f0=D[n]['f']; o=[]
        def sp(a,b):
            s=x[i+int(a*SR):i+int(b*SR)]; w=np.hanning(len(s)); return 20*np.log10(2*abs(np.fft.rfft(s*w,N))/w.sum()+1e-9)
        A=sp(.004,.074); B=sp(.054,.124); C=sp(.5,.57)
        for lo,hi in ((.2,.8),(6.1,8.4),(17,23),(36,43),(58,66)):
            if hi*f0>16000: o.append('-'); continue
            m=(f>lo*f0)&(f<hi*f0); m&=(A-C>8)|(A-B>4); e=np.where(m,A,-200)
            q=e.argmax(); 
            o.append(f'{f[q]/f0:6.2f} ({A[q]-A.max():4.0f}, {(A[q]-B[q])/.05:4.0f}dB/s)' if e[q]>-85 else '-')
        print(n,f'{f0:6.1f}',' | '.join(o))
