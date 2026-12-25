import v2; from v2 import *
GL={int(k):g for k,g in json.load(open('glide.json')).items()}
th=np.arange(32)/32*2*np.pi; HA=np.geomspace(.02,16,90)
def dF(y): return -.4*y*np.exp(-y*y/2)-1.2*y/(1+y*y)**2
def Hc(y0): return (dF(y0+HA[:,None]*np.cos(th))*np.cos(th)).mean(-1)/HA
PULL=dict(zip(KEYS,[GL[k]['pull'] if k in GL and k<59 else 0 for k in KEYS])); 
def voice3(f0,n,q,v,r,pull,base=0,eq=True,os=1,E=EQ):
    N=n*os; t=np.arange(N,dtype=np.float64)/(SR*os); A0=q['A']*v**q['ex']; hv=v**(q['mx']-1); fv=v**(q['fx']-1)
    A=swing(A0,q['d0'],q['c'],n); A=np.repeat(A,os) if os>1 else A
    ce=np.interp(np.log(np.maximum(A[::64],.02)),np.log(HA),Hc(q['y0']))*pull+base; f=f0*2**(ce/1200); f=np.repeat(f,64)[:N]; y=A*np.sin(2*np.pi*np.cumsum(f)/(SR*os))
    def add(a,f,d):
        m=min(N,int(75/max(d,1)*SR*os)); y[:m]+=a*A0*np.exp(-d/8.686*t[:m])*np.sin(2*np.pi*f*t[:m])
    add(q['th'],q['tr']*f0,q['td']); add(q['bar']*fv,q['br']*f0,q['bd'])
    for i in range(7): add(q[f'f{i}']*fv,FR[i],FD[i])
    for m,d,z in(('m7','d7',r[0]),('m20','d20',r[1]),('m39','d39',r[2])):
        if z*f0<SR*.45: add(q[m]*hv,z*f0,q[d])
    on=np.clip(t/(q['tc']*(1.35-.5*v)/1000),0,1); on=on*on*(3-2*on); F=field(q['y0']+on*y); o=np.diff(F,prepend=F[0])/f0*SR/6*os
    if os>1: o=np.fft.irfft(np.fft.rfft(o)[:n//2+1],n)/os
    return eqfilt(o,E) if eq else o
def job(a):
    k,seed,ev=a; q0=json.load(open('v2.json'))[str(k)]; fn=440*2**((k-69)/12); r=(R7[k],R20[k],R39[k])
    fs=[(CEN[v],feat2(rec(k,v)/rms(rec(k,v)))) for v in range(1,6) if f'{k}_{v}' in D]; base=GL[k]['base'] if k in GL and k<59 else np.median([1200*np.log2(D[f'{k}_{v}']['f']/fn) for v in range(1,6) if f'{k}_{v}' in D])
    q0=dict(q0); q0['c']=max(q0['c'],.05); q0['bar']=max(q0['bar'],.004); q0['pull']=max(-PULL[k],.01); nm=NM+['pull']; c=np.log(np.array([q0[n] for n in nm]))
    sc=np.array([.15,.12,.2,.6,.8,.12,.6,.8,.015,.5,.8,.6,.8,.6,.8,.6,.5]+[.6]*7+[.15,.4,.25,.12]); un=lambda z:dict(zip(nm,np.exp(c+z*sc)))
    def loss(z,each=False):
        p=un(z); o=[]
        for v,F in fs: y=voice3(fn,N,p,v,r,-p['pull'],base+z[-1]*0); o.append(d2(F,feat2(y/rms(y))))
        return o if each else float(np.mean(o)+.3*max(o))+.004*float((np.maximum(abs(z)-2.5,0)**2).sum())
    es=cma.CMAEvolutionStrategy(np.zeros(len(c)),.6,dict(popsize=16,maxfevals=ev,verbose=-9,seed=seed)); e0=loss(np.zeros(len(c)),True)
    while not es.stop(): X=es.ask(); es.tell(X,[loss(x) for x in X])
    z=es.result.xbest; return k,e0,loss(z,True),loss(z),{**{a:float(b) for a,b in un(z).items()},'base':float(base)}
if __name__=="__main__":
    J=[(k,s,3600) for k in KEYS[:9] for s in(1,2,3)]+[(k,1,2200) for k in KEYS[9:]]
    with Pool() as P: R=P.map(job,J,chunksize=1)
    B={}
    for r in R:
        if r[0] not in B or r[3]<B[r[0]][3]: B[r[0]]=r
    json.dump({str(k):b[4] for k,b in B.items()},open('v3.json','w'))
    for k,b in B.items(): print(k,np.round(b[1],1),'->',np.round(b[2],1),' '.join(f'{n} {v:.2g}' for n,v in b[4].items()))
    print('mean %.2f -> %.2f'%(np.mean([z for b in B.values() for z in b[1]]),np.mean([z for b in B.values() for z in b[2]])))
