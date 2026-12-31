#!/usr/bin/env python3
"""The engine against V8's chords, which nothing is fitted to, beside an older build if one is given. Writes listen/v21_<era>.wav: V8, (old,) new, equally loud.

    v/bin/python chords_eras.py [old.so]
"""
import sys
from score_eras import *
from capture_v8 import CHORDS
from scipy.io import wavfile
def play(so,e,fuzz=0,bell=55,bark=60,human=1,wag=0):
    L=lib(so); ev=[(t+.05,h,k,v) for t,h,ks,v in CHORDS for k in ks]; n=len(ev); I=ctypes.c_int*n; U=ctypes.c_uint*n; nb=int(11*SR/64)
    o=(ctypes.c_int*(nb*128))()
    L.render_poly(n,I(*[round(a*SR/64) for a,*_ in ev]),I(*[round((a+h)*SR/64) for a,h,*_ in ev]),U(*[round(hz(k)*2**32/88200) for *_,k,_ in ev]),I(*[v for *_,v in ev]),nb,ERAS.index(e),fuzz,bell,wag,bark,human,o,None)
    return np.frombuffer(o,np.int32)[1::2].astype(float)/2**31
if __name__=='__main__':
    from perceptual import compare_pair
    N={**({'old':sys.argv[1]} if len(sys.argv)>1 else {}),'new':'dev/host.so'}
    for e in ERAS:
        r=sf.read(f'{FOLDER[e]}/chords.flac',always_2d=True)[0].mean(1); row=[]
        out=[r]
        for n,so in N.items():
            x=play(so,e); m=min(len(x),len(r)); out.append(x)
            seg=[(0,2.6),(3,5.6),(6,6.6),(7,9.5)]
            s=[mr_stft_loss(r[int((a+.05)*SR):int((b+.05)*SR)],x[int((a+.05)*SR):int((b+.05)*SR)])[0] for a,b in seg]
            lr=np.array([db(rms(r[int((a+.05)*SR):int(b*SR)])) for a,b in seg]); lx=np.array([db(rms(x[int((a+.05)*SR):int(b*SR)])) for a,b in seg])
            f=np.fft.rfftfreq(2*SR,1/SR); P=lambda y:abs(np.fft.rfft(y[int(.1*SR):int(2.1*SR)]*np.hanning(2*SR)))**2
            bands=[(40,150),(150,500),(500,1500),(1500,4000),(4000,10000)]
            PR,PX=P(r),P(x); b=np.array([10*np.log10(PX[(f>=a)&(f<c)].sum()/PR[(f>=a)&(f<c)].sum()) for a,c in bands]); b-=10*np.log10(PX.sum()/PR.sum())
            row.append(f"{n}: stft {np.mean(s):.2f} chord balance off {abs((lx-lx.mean())-(lr-lr.mean())).mean():.1f} dB, bands {np.round(b,1).tolist()}")
        print(e,' | '.join(row))
        silence=np.zeros(int(.6*SR)); y=np.concatenate([np.r_[x[:int(9.6*SR)]/rms(x[:int(9.6*SR)])*.06,silence] for x in out])
        wavfile.write(f'listen/v21_{e}.wav',SR,(y.clip(-1,1)*32767).astype(np.int16))
    print('knobs, level against neutral dB: ')
    for n,so in N.items():
        for e in ('65','73','79','84'):
            z=rms(play(so,e)); print(' ',n,e,{k:round(float(db(rms(play(so,e,**a))/z)),1) for k,a in dict(fuzz30=dict(fuzz=30),fuzz100=dict(fuzz=100),bell0=dict(bell=0),bell100=dict(bell=100),bark0=dict(bark=0),bark100=dict(bark=100)).items()}, 'peak fuzz100 %.2f'%abs(play(so,e,fuzz=100)).max())
    # tone jump between neighbouring keys, H1..H6 dB
    for n,so in N.items():
        for e in ERAS:
            H=np.array([harmonics_db(engine(so,e,k,90,.5),hz(k),.06,.3)[:6] for k in range(33,90)]); H=np.maximum(H,-40); d=abs(np.diff(H,axis=0)).mean(1); print(n,e,'neighbouring keys: mean %.1f worst %.1f at %d'%(d.mean(),d.max(),33+d.argmax()))
