import v4; from v4 import *
VS=[.24,.47,.66,.81,.94]; AN=['a5','a4','a3','a2','a1']
def Aat(q,v): return float(np.exp(np.interp(v,VS,np.log([q[a] for a in AN]))))
def voice5(f0,n,q,v,r,pull,base=0,eq=True,os=1,E=EQ):
    S=SR*os; Nn=n*os; t=np.arange(Nn)/S; A0=Aat(q,v); hv=v**(q['mx']-1); fv=v**(q['fx']-1); A=swing(A0,q['d0'],q['c'],n); A=np.repeat(A,os) if os>1 else A
    ce=np.interp(np.log(np.maximum(A[::64],.02)),np.log(HA),Hc(q['y0']))*pull+base; ph=2*np.pi*np.cumsum(np.repeat(f0*2**(ce/1200),64)[:Nn])/S; ph-=ph[0]
    c=max(4,int(q['tc']*(1.35-.5*v)/1000*S)); u=(np.arange(c)+.5)/c; P=np.sin(np.pi*u)**1.5; P/=P.sum(); y=np.zeros(Nn)
    def ring(a,w,d,ph=None):
        m=min(Nn,int(110/max(d,1)*S)); p=ph[:m] if ph is not None else w*t[:m]; C=np.cumsum(P*np.exp(-1j*p[:c]+(d/8.686)*t[:c]))[:m]; g=a/max(abs(C[-1]),.12); C=np.r_[C,np.full(max(0,m-len(C)),C[-1])][:m]
        return m,g*(np.exp(1j*p-(d/8.686)*t[:m])*C).imag
    _,z=ring(1.,0,0,ph); y+=A*z
    def add(a,f,d): m,z=ring(a*A0,2*np.pi*f,d); y[:m]+=z
    add(q['th'],q['tr']*f0,q['td']); add(q['bar']*fv,q['br']*f0,q['bd'])
    for i in range(7): add(q[f'f{i}']*fv,FR[i],FD[i])
    for m,d,z in(('m7','d7',r[0]),('m20','d20',r[1]),('m39','d39',r[2])):
        if z*f0<SR*.45: add(q[m]*hv,z*f0,q[d])
    F=field(q['y0']+y); o=np.diff(F,prepend=F[0])/f0*SR/6*os
    if os>1: o=np.fft.irfft(np.fft.rfft(o)[:n//2+1],n)/os
    m=min(n,8000); T=t[:m*os:os]; kv=v**q['kx']
    o[:m]+=q['nz']*kv*NZ[:m]*np.exp(-T/(q['nd']/1000))*np.minimum(1,T*2000)+q['sg']*q['kn']*kv*np.sin(2*np.pi*q['kf']*T)*np.exp(-q['kd']/8.686*T)
    return eqfilt(o,E) if eq else o
NM5=AN+[n for n in NM if n not in('A','ex')]+['pull','nz','nd','kn','kf','kd','kx']
SC=dict(y0=.1,d0=.2,c=.6,th=.9,tr=.12,td=.5,bar=.8,br=.015,bd=.5,m7=.8,d7=.5,m20=.8,d20=.5,m39=.8,d39=.5,tc=.45,mx=.3,fx=.25,pull=.12,nz=1.,nd=.5,kn=1.,kf=.5,kd=.4,kx=.3); SC.update({a:.12 for a in AN}); SC.update({f'f{i}':.6 for i in range(7)})
EDG=[30,60,120,250,500,1000,2000]; 
def bal(x):
    o=[]
    for a,b in((0,.25),(.25,1.2)):
        s=x[int(a*SR):int(b*SR)]; X=abs(np.fft.rfft(s))**2/len(s); f=np.fft.rfftfreq(len(s),1/SR); X=X/1; o+=[X[(f>=l)&(f<h)].sum() for l,h in zip(EDG,EDG[1:])]
    o=np.array(o); return 10*np.log10(o+o.max()*10**-3.2)
def err(x,F,O,B,y): y=y/(rms(y)+1e-9); return d2(F,feat2(y)),float(np.sqrt((np.minimum(abs(O-on_f(y)),25)**2).mean())),wave(x,y),float(np.sqrt(((B-bal(y))**2).mean()))
def refs(k):
    o=[]
    for l in range(1,6):
        if f'{k}_{l}' in D: x=rec(k,l,N4); x=x/rms(x); o.append((CEN[l],x,feat2(x),on_f(x),bal(x)))
    return o
def job5(a):
    k,sg,seed,ev=a; q0=dict(json.load(open('v4.json'))[str(k)]); fn=440*2**((k-69)/12); r=(R7[k],R20[k],R39[k]); fs=refs(k); base=q0['base']
    for a,v in zip(AN,VS): q0[a]=q0['A']*v**q0['ex']
    q0.update(kn=.03,kf=float(np.interp(k,[29,60,96],[110,250,700])),kd=500.,kx=1.2,nz=max(q0['nz']*q0['A'],.0005)); q0={n:max(q0[n],1e-6) for n in NM5}; c=np.log([q0[n] for n in NM5]); sc=np.array([SC[n] for n in NM5]); un=lambda z:{**dict(zip(NM5,np.exp(np.clip(c+z*sc,-16,9)))),'sg':sg}
    mk=lambda p,v:voice5(fn,N4,p,v,r,-p['pull'] if k<59 else 0,base)
    def loss(z):
        p=un(z); o=np.array([err(x,F,O,B,mk(p,v)) for v,x,F,O,B in fs]); s=o[:,0]+.4*o[:,1]+(3 if k<=71 else 0)*o[:,2]+.45*o[:,3]; return float(s.mean()+.3*s.max())+.004*float((np.maximum(abs(z)-3,0)**2).sum())
    es=cma.CMAEvolutionStrategy(np.zeros(len(c)),.5,dict(popsize=18,maxfevals=ev,verbose=-9,seed=seed))
    while not es.stop(): X=es.ask(); es.tell(X,[loss(x) for x in X])
    z=es.result.xbest; p=un(z); p['base']=base; q4=json.load(open('v4.json'))[str(k)]
    b=np.array([err(x,F,O,B,voice4(fn,N4,q4,v,r,-q4['pull'] if k<59 else 0,base,1)) for v,x,F,O,B in fs]).mean(0); e=np.array([err(x,F,O,B,mk(p,v)) for v,x,F,O,B in fs]).mean(0); return k,sg,loss(z),b,e,{a:float(b) for a,b in p.items()}
if __name__=="__main__":
    J=[(k,s,3,4200) for k in KEYS[:9] for s in(1,-1)]+[(k,1,3,2400) for k in KEYS[9:]]
    with Pool() as Po: R=Po.map(job5,J,chunksize=1)
    B={}
    for r in R:
        if r[0] not in B or r[2]<B[r[0]][2]: B[r[0]]=r
    json.dump({str(k):b[5] for k,b in B.items()},open('v5.json','w'))
    for k,b in B.items(): q=b[5]; print('V5',k,'tone/onset/wave/balance',np.round(b[3],2),'->',np.round(b[4],2),' '.join(f'{n} {q[n]:.2g}' for n in AN+['y0','c','tc','kn','kf','kd','nz','nd','sg']))
    print('V5 mean',np.round(np.mean([b[3] for b in B.values()],0),3),np.round(np.mean([b[4] for b in B.values()],0),3))
