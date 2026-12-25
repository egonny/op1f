from voice import *
import sys
T=dict(  #     29   35   40   45   50   55   59   62   65   71   76   81   86   91   96
 A =[7.0, 6.2, 4.4, 3.4, 2.8, 2.5, 1.9, 1.4, .92, .63, .42, .28, .19, .11, .11],
 y0=[1.7, 1.9, .80, .63, .38, 1.05,.63, .52, .60, .41, .60, .60, .90, .80, .90],
 d0=[1.0, 1.2, 1.5, 1.7, 3.3, 2.6, 4.9, 4.3, 4.8, 6.0, 9.5, 8.5, 8.7, 17., 35.],
 c =[.3,  .3,  .5,  .6,  1.0, .7,  .8,  1.0, 1.0, 1.1, 1.0, 1.0, 1.2, 1.4, 1.2],
 sub=[.03,.05, .05, .09, .051,.075,.13, .18, .19, .5,  .53, 1.0, .8,  .9,  1.2],
 rs=[.50, .50, .52, .66, .62, .48, .47, .46, .43, .39, .37, .35, .35, .365,.29],
 ds=[300, 200, 160, 140, 47,  50,  120, 150, 175, 320, 380, 420, 480, 480, 380],
 m7=[.012,.010,.008,.006,.0012,.0012,.0009,.0008,.0004,.0048,.0007,.0014,.018,.008,.05],
 d7=[90,  90,  140, 140, 110, 45,  45,  60,  25,  110, 200, 800, 450, 500, 100],
 m20=[.0012,.0004,.0002,.0001,.0001,.00013,.00007,.0001,.00012,.0003,0,0,0,0,0],
 d20=[45, 35,  30,  40,  45,  54,  210, 700, 600, 760, 700, 700, 700, 700, 700],
 m39=[2e-5,4e-5,3e-5,2e-5,2e-5,4e-5,1.5e-5,1e-5,0,0,0,0,0,0,0],
 d39=[80, 58,  125, 75,  140, 130, 60,  50,  50,  50,  50,  50,  50,  50,  50],
 tc=[6.5, 3.5, 3.5, 3.5, 4.0, 3.5, 3.0, 1.5, .8,  1.2, .8,  1.0, 1.5, 2.0, 2.0])
LOGS={'A','y0','d0','sub','ds','m7','d7','d20','d39','tc'}
def at(n,k):
    v=np.array(T[n],float); return float(np.exp(np.interp(k,KEYS,np.log(v)))) if n in LOGS else float(np.interp(k,KEYS,v))
def params(k,v):
    q={n:at(n,k) for n in T}; q['r7']=float(np.interp(k,KEYS,list(R7.values()))); q['r20']=float(np.interp(k,KEYS,list(R20.values()))); q['r39']=float(np.interp(k,KEYS,list(R39.values())))
    q['A']*=v**1.5; q['tc']*=1.35-.5*v; return q
def raw(k,v,n,f0=None):
    q=params(k,v); f0=f0 or 440*2**((k-69)/12)
    return voice(f0,n,q['y0'],q['A'],q['d0'],q['c'],q['sub'],q['rs'],q['ds'],q['m7'],q['r7'],q['d7'],q['m20'],q['r20'],q['d20'],q['m39'],q['r39'],q['d39'],q['tc']/1000)
rms=lambda x:np.sqrt((x[:int(.35*SR)]**2).mean())
TR=None
def trim(k):
    global TR
    if TR is None: TR=[ .12*10**(-max(0,q-72)*.25/20)/rms(raw(q,.72,int(.4*SR))) for q in KEYS]
    return float(np.exp(np.interp(k,KEYS,np.log(TR))))
def model(k,v,n): return raw(k,v,n)*trim(k)
CEN={5:.24,4:.47,3:.66,2:.81,1:.94}
def layer(v): m=v*127; return 5 if m<48 else 4 if m<73 else 3 if m<96 else 2 if m<112 else 1
_c={}
def real(k,v,n):
    q=min(KEYS,key=lambda z:abs(z-k)); l=layer(v)
    if f'{q}_{l}' not in D: l={3:4,1:2}[l]
    x,i=_c.setdefault((q,l),load(glob.glob(f'w/A_{q:03d}__*_{l}.wav')[0])); s=2**((k-69)/12)*440/D[f'{q}_{l}']['f']
    p=max(0,i-8)+np.arange(n)*s; y=np.interp(p,np.arange(len(x)),x,right=0); return y*rms(model(k,v,int(.4*SR)))/rms(y)      # as loud as ours: only the tone differs
if __name__=="__main__":
    from fitv import feat
    e={}
    for n,d in D.items():
        if n[-1]=='1' and 0: continue
        x,i=load(glob.glob(f'w/A_{d["k"]:03d}__*_{d["v"]}.wav')[0]); N=int(.6*SR); x=x[max(0,i-8):][:N]; x=np.pad(x,(0,N-len(x)))
        y=raw(d['k'],CEN[d['v']],N,d['f']); y*=rms(x)/rms(y); e[n]=sum(np.minimum(abs(a-b),25).mean() for a,b in zip(feat(x),feat(y)))/2
    print('one instrument against the recordings, dB'); 
    for k in KEYS: print(k,' '.join(f'{v}:{e[f"{k}_{v}"]:.1f}' for v in range(1,6) if f'{k}_{v}' in e))
    print('mean %.2f'%np.mean(list(e.values())))
