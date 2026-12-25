import numpy as np, json
from an import *
F=json.load(open('fit1.0.json')); D=json.load(open('meas.json'))
print('swing A over time (p=1)')
for k,o in F['k'].items():
    print(k,'y0 %.2f'%o['y0'])
    for n,g,a,e in o['r']: print('   ',n,f'g {g:5.0f} rms {e**.5:4.1f} ',' '.join(f'{x:6.2f}' for x in a))
print('attack: partials not at harmonics, 0-60 ms vs 100-160 ms')
for n in ['29_1','29_3','29_5','40_1','40_3','45_2','50_1','50_3','50_5','59_1','59_3','62_2','65_1','65_3','71_1','71_2','76_2','81_2','86_2','91_2']:
    d=D[n]; k=d['k']; import glob
    x,i=load(glob.glob(f'w/A_{k:03d}__*_{d["v"]}.wav')[0]); f0=d['f']; N=1<<17
    def sp(a,b):
        s=x[i+int(a*SR):i+int(b*SR)]; w=np.hanning(len(s)); return 20*np.log10(2*abs(np.fft.rfft(s*w,N))/w.sum()+1e-9)
    f=np.fft.rfftfreq(N,1/SR); A=sp(0,.06); B=sp(.1,.16); pk,_=find_peaks(A,prominence=6,height=A.max()-60)
    r=[]
    for q in pk:
        h=f[q]/f0
        if f[q]<40 or f[q]>14000: continue
        if abs(h-round(h))*f0>max(18,.12*f0) : r.append((A[q],f[q],h,A[q]-B[max(0,q-40):q+40].max()))
    r=sorted(r,reverse=True)[:9]; print(n,f'f0 {f0:.0f} top {A.max():.0f} |',' '.join(f'{h:.2f}({fr:.0f}Hz {a-A.max():.0f} fall{dl:.0f})' for a,fr,h,dl in sorted(r,key=lambda z:z[1])))
