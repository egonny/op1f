from demo import *
from scipy.signal import find_peaks
N=int(2.6*SR)
bands=[(40,120),(120,250),(250,500),(500,1000),(1000,2000),(2000,3500),(3500,6000),(6000,11000)]
def bl(x,a,b):
    s=x[int(a*SR):int(b*SR)]; S=abs(np.fft.rfft(s*np.hanning(len(s))))**2; f=np.fft.rfftfreq(len(s),1/SR); return np.array([10*np.log10(S[(f>=l)&(f<h)].sum()+1e-9) for l,h in bands])
print('chords: real minus model by band (dB)  ',bands)
CH=[([36,55,58,62,63],.55),([41,51,55,57,62],.62),([34,53,57,60,62],.5),([39,50,55,58,65],.7),([39,55,58,63],.88)]
for ks,v in CH:
    r=sum(real(k,v,N) for k in ks); m=sum(model(k,v,N) for k in ks)
    for a,b in((0,.05),(.05,.3),(.3,1),(1,2.5)): print(ks,v,f'{a}-{b}s',np.round(bl(r,a,b)-bl(m,a,b),1))
print('single notes: harmonics level real-model at .4 s and 1.5 s; harmonic wobble (dB, detrended) real / model; energy between harmonics rel. to total real/model')
def envs(x,f,h):
    t=np.arange(len(x))/SR; z=x*np.exp(-2j*np.pi*f*h*t); L=int(max(.05,3/f)*SR); w=np.hanning(L); w/=w.sum(); from scipy.signal import fftconvolve
    return 20*np.log10(2*abs(fftconvolve(z,w,'same'))[int(.15*SR):int(2.2*SR):400]+1e-7)
for k in (34,36,39,41,50,51,53,55,57,58,60,62,63,65):
    for v in (.55,.7):
        f=440*2**((k-69)/12); r=real(k,v,N); m=model(k,v,N); o=[];w=[];
        for h in range(1,9):
            a,b=envs(r,f,h),envs(m,f,h); o.append((a[40]-b[40])); x=np.arange(len(a)); w.append((np.std(a-np.polyval(np.polyfit(x,a,2),x)),np.std(b-np.polyval(np.polyfit(x,b,2),x))))
        def between(x,a,b):
            s=x[int(a*SR):int(b*SR)]; S=abs(np.fft.rfft(s*np.blackman(len(s))))**2; q=np.fft.rfftfreq(len(s),1/SR); d=abs(q/f-np.round(q/f))*f; c=(q>30)&(q<9000); return 10*np.log10(S[c&(d>min(.3*f,18))].sum()/S[c].sum())
        print(k,v,'src',min(KEYS,key=lambda z:abs(z-k)),'lay',layer(v),'dH',' '.join(f'{z:5.1f}' for z in o),'| wob',' '.join(f'{a:.1f}/{b:.1f}' for a,b in w[:6]),'| btw .2-1 %.0f/%.0f  1-2.5 %.0f/%.0f'%(between(r,.2,1),between(m,.2,1),between(r,1,2.5),between(m,1,2.5)))
