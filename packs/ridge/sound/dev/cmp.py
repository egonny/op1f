import sys; A_=sys.argv[:]; exec(open('dev/bake.py').read().split("C=secs(P)")[0]); import ctypes
so=ctypes.CDLL('./dev/host.so')
def raw(k,v,n,off=10**6):
    b=int(np.ceil(n/64))+1; o=np.zeros(b*128,np.int32); so.note(int(440*2**((k-69)/12)*2**32/88200),int(round(v*127)),b,off,o.ctypes.data_as(ctypes.POINTER(ctypes.c_int))); return o/2**31
from scipy.signal import resample_poly
def dev(k,v,n): return (resample_poly(raw(k,v,n+64),1,2)[:n])*VG(v)/LEVEL
if __name__=="__main__":
    a=[];pk=0
    for k in KEYS:
        z=[]
        for l in range(1,6):
            if f'{k}_{l}' not in D: continue
            v=CEN[l]; y=dev(k,v,N); x=new5(k,v,N); r=real(k,v,N); pk=max(pk,abs(raw(k,v,N)).max()); F=feat2(r/rms(r)); z.append((d2(feat2(x/rms(x)),feat2(y/rms(y))),d2(F,feat2(x/rms(x))),d2(F,feat2(y/rms(y))),20*np.log10(rms(y)/rms(x))))
        a.append(np.mean(z,0)); print('DV',k,'unit-model %.2f | model-real %.2f | unit-real %.2f | level %.1f dB'%tuple(a[-1]))
    print('DV mean',np.round(np.mean(a,0),2),'loudest',round(pk,2))
