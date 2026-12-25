import numpy as np, json, sys, glob
import fit as F
from an import load,harm,SR
p=float(sys.argv[1]); shape=sys.argv[2]
D=json.load(open('meas.json')); D={n:d for n,d in D.items() if d['k']<=86 and not (d['k']==76 and d['v']>=4)}
NH=48; T4=[.15,.6,1.6,3.2]
OBS={}
for n,d in D.items():
    x,i=load(glob.glob(f'w/A_{d["k"]:03d}__*_{d["v"]}.wav')[0]); L=int(max(.12,8/d['f'])*SR)
    OBS[n]=20*np.log10(np.array([harm(x,d['f'],i+int(t*SR),L,NH) for t in T4])+1e-9)
N=512; th=np.arange(N)/N*2*np.pi; AG=np.geomspace(.03,9,150)
def field(y):
    if shape=='lor': return (1+y*y)**-p
    if shape=='gau': return np.exp(-np.abs(y)**2/2)*(1-p)+p*(1+y*y)**-1.
    if shape=='sech': return 1/np.cosh(y)**p
def table(_,y0):
    f=np.fft.rfft(field(y0+AG[:,None]*np.cos(th)),axis=1)[:,1:NH+1]/N*2
    return 20*np.log10(abs(f)*np.arange(1,NH+1)+1e-7)
kn=np.log2(np.array([40,80,160,320,640,1000,1500,2200,3000,4000,5500,8000]))
def eqv(E,f): return np.interp(np.log2(f),kn,E)
FL=-88.
def inner(T,o,f0,E,G):
    f=f0*np.arange(1,NH+1); q=eqv(E,f); ok=f<8000; top=o.max(1,keepdims=True)
    use=ok&(o>np.maximum(top-60,FL+6)); w=use*10**(np.maximum(o-top,-60)/50)
    e=np.clip((T+q)[None,:,None,:]+G[:,None,None,None]-o[None,None],-18,18)
    c=(e*e*w).sum(-1); a=c.argmin(1); cc=np.take_along_axis(c,a[:,None],1)[:,0].sum(-1); g=cc.argmin()
    return cc[g]/w.sum(),G[g],a[g],w
K=sorted({d['k'] for d in D.values()}); E=np.zeros(len(kn)); Yk=None; Gk={}
Y0=np.r_[np.arange(.05,2.05,.05)]
for it in range(7):
    out={}; tot=0
    for k in K:
        best=(1e9,)
        for y in (Y0 if Yk is None or it==3 else [Yk[k]+z for z in(-.1,-.05,-.02,0,.02,.05,.1) if Yk[k]+z>0]):
            T=table(p,y); c=0; r=[]
            for n,d in D.items():
                if d['k']!=k: continue
                G=np.arange(-40,40,3.) if n not in Gk else Gk[n]+np.array([-4,-2,-1,0,1,2,4.])
                e,g,a,w=inner(T,OBS[n],d['f'],E,G); c+=e; r.append((n,g,a,e))
            if c<best[0]: best=(c,y,r)
        out[k]=best; tot+=best[0]
        for n,g,a,e in best[2]: Gk[n]=g
    Yk={k:out[k][1] for k in K}
    if it<6:
        S=np.zeros(len(kn)); W=S+.5
        for k,(c,y,r) in out.items():
            T=table(p,y)
            for n,g,a,e in r:
                f=D[n]['f']*np.arange(1,NH+1); o=OBS[n]; top=o.max(1,keepdims=True); w=((f<8000)&(o>np.maximum(top-60,FL+6)))*10**(np.maximum(o-top,-60)/50)
                d=np.clip(o-(T[a]+eqv(E,f)+g),-15,15); B=np.array([np.interp(np.log2(f),kn,np.eye(len(kn))[i]) for i in range(len(kn))])
                S+=(B*(w*d).sum(0)).sum(1); W+=(B*w.sum(0)).sum(1)
        E=E+S/W; E-=E[3]
print(shape,p,'rms %.2f'%np.sqrt(tot/len(D)),'EQ',np.round(E,1).tolist(),'y0',{k:round(float(out[k][1]),2) for k in K},'by key',{k:round(float(np.sqrt(out[k][0]/len(out[k][2]))),1) for k in K})
json.dump(dict(shape=shape,p=p,E=E.tolist(),k={k:dict(y0=float(out[k][1]),r=[(n,float(g),AG[a].tolist(),float(e)) for n,g,a,e in out[k][2]]) for k in K}),open(f'fit2_{shape}{p}.json','w'))
