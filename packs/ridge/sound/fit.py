import numpy as np, json
D=json.load(open('meas.json')); K=sorted({d['k'] for d in D.values()})
NH=10; TS=[.06,.15,.3,.6,1.2,2.4,4.8]
AG=np.geomspace(.01,8,260); Y0=np.r_[np.linspace(.02,1.6,60)]
N=256; th=np.arange(N)/N*2*np.pi
def table(p,y0):
    y=y0+AG[:,None]*np.cos(th); F=np.fft.rfft((1+y*y)**-p,axis=1)[:,1:NH+1]/N*2
    return 20*np.log10(abs(F)*np.arange(1,NH+1)+1e-7)            # per f0: derivative, times h
kn=np.log2(np.array([40,80,160,320,640,1250,2500,5000,10000]))
def eqv(E,f): return np.interp(np.log2(f),kn,E)
FL=-78.
def files(k): return [(n,d) for n,d in D.items() if d['k']==k]
OBS={n:20*np.log10(np.array(d['H'])+1e-9) for n,d in D.items()}
def inner(T,o,f0,E,G=np.arange(-40,60,1.)):
    # o: times x h.  model = T[a]+eq+g ; error with a floor
    q=eqv(E,f0*np.arange(1,NH+1)); ok=(f0*np.arange(1,NH+1)<9000)
    top=o.max(1,keepdims=True); use=(o>top-55)&ok&(o>FL)
    M=(T+q)[None,:,None,:]                       # 1,a,1,h
    best=None
    g=G[:,None,None,None]
    m=np.maximum(M+g,FL); e=np.clip(m[...,:]-np.maximum(o,FL)[None,None],-20,20)
    w=use*10**((np.maximum(o-top,-55))/60)       # the loud ones count for more
    c=(e*e*w).sum(-1); a=c.argmin(1); cc=np.take_along_axis(c,a[:,None],1)[:,0].sum(-1)
    gi=cc.argmin(); return cc[gi]/w.sum(),G[gi],a[gi],w
def run(p,E,Yk=None,verbose=False):
    tot=0; out={}
    for k in K:
        best=(1e9,)
        ys=Y0 if Yk is None else [y for y in Y0 if abs(y-Yk[k])<.12]
        for y in ys:
            T=table(p,y); c=0; r=[]
            for n,d in files(k):
                e,g,a,w=inner(T,OBS[n],d['f'],E,np.arange(-40,60,2.)); c+=e; r.append((n,g,a,e))
            if c<best[0]: best=(c,y,r)
        out[k]=best; tot+=best[0]
    return tot/len(D),out
def eq_step(p,E,out):
    S=np.zeros(len(kn)); W=np.zeros(len(kn))+.3
    for k,(c,y,r) in out.items():
        T=table(p,y)
        for n,g,a,e in r:
            f=D[n]['f']*np.arange(1,NH+1); q=eqv(E,f); o=OBS[n]; top=o.max(1,keepdims=True)
            w=((o>top-45)&(f<9000))*10**((np.maximum(o-top,-55))/60); d=np.clip(o-(T[a]+q+g),-12,12)
            B=np.array([np.interp(np.log2(f),kn,np.eye(len(kn))[i]) for i in range(len(kn))])
            S+=(B*(w*d).sum(0)).sum(1); W+=(B*w.sum(0)).sum(1)
    E=E+S/W; return E-E[3]
if __name__=="__main__":
    import sys
    for p in (.5,1.,1.5,2.5):
        E=np.zeros(len(kn)); Yk=None
        for it in range(6):
            t,o=run(p,E,Yk); Yk={k:o[k][1] for k in K}; 
            if it<5: E=eq_step(p,E,o)
        print(f'p {p}: rms {np.sqrt(t):.2f} dB  EQ',np.round(E,1)); print('   y0',{k:round(o[k][1],2) for k in K}, ' rms by key',{k:round(float(np.sqrt(o[k][0]/len(o[k][2]))),1) for k in K},flush=True)
        json.dump(dict(p=p,E=list(E),k={k:dict(y0=o[k][1],r=[(n,float(g),AG[a].tolist(),float(e)) for n,g,a,e in o[k][2]]) for k in K}),open(f'fit{p}.json','w'))
