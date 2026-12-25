import sys; import demo4; from demo4 import *; from v5 import voice5,AN,VS,Aat,on_f as onf
from c3 import B as BB, E as ED
P5={int(k):q for k,q in json.load(open(sys.argv[1] if len(sys.argv)>1 and sys.argv[1].endswith('json') else 'v5.json')).items()}
def lay(q,v):
    l=piano.layer(v); return l if f'{q}_{l}' in D else {3:4,1:2}[l]
for k,q in P5.items():                              # strengths without a recording: from their neighbours, not from where the fit left them
    have=[v for l,v in zip((5,4,3,2,1),VS) if f'{k}_{l}' in D]; a=[np.log(q[AN[VS.index(v)]]) for v in have]
    for n,v in zip(AN,VS):
        if v not in have:
            q[n]=float(np.exp(np.interp(v,have,a) if have[0]<v<have[-1] else (a[-1]+1.4*np.log(v/have[-1]) if v>have[-1] else a[0]+1.4*np.log(v/have[0]))))
def late(q,v):
    A=swing(Aat(q,v),q['d0'],q['c'],int(1.2*SR))[int(.8*SR)]; return float(np.interp(np.log(max(A,.02)),np.log(HA),Hc(q['y0'])))
def tune(k):
    q=P5[k]; return q['pull']*np.mean([late(q,v) for v in VS]) if k<59 else 0.   # the pull's own offset, taken out again
def raw5(q,v,n): p=P5[q]; return voice5(440*2**((q-69)/12),n,p,v,(R7[q],R20[q],R39[q]),-p['pull'] if q<59 else 0,tune(q),os=2)
def new5(k,v,n):
    q=min(KEYS,key=lambda z:abs(z-k)); ve=CEN[lay(q,v)]; s=2**((k-q)/12); M=max(n,int(.4*SR)); m=int(M*s)+8; y=np.interp(np.arange(M)*s,np.arange(m),raw5(q,ve,m)); return (y*LV(k,v)/rms(y))[:n]
def segs(x,y): return float(np.mean([d2(feat2(x[a:a+N]/s),feat2(y[a:a+N]/s)) for a in range(0,len(x)-N,N) for s in [max(rms(x[a:a+N]),1e-3)]]))
