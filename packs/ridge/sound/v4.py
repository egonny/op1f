import v3; from v3 import *
rg=np.random.default_rng(7); NZ=np.diff(rg.standard_normal(20001)); NZ=np.convolve(NZ,[.25,.5,.25],'same'); NZ/=NZ.std()
def voice4(f0,n,q,v,r,pull,base=0,dr=1,eq=True,os=1,E=EQ,parts=None):
    S=SR*os; N=n*os; t=np.arange(N)/S; A0=q['A']*v**q['ex']; hv=v**(q['mx']-1); fv=v**(q['fx']-1); A=swing(A0,q['d0'],q['c'],n); A=np.repeat(A,os) if os>1 else A
    ce=np.interp(np.log(np.maximum(A[::64],.02)),np.log(HA),Hc(q['y0']))*pull+base; ph=2*np.pi*np.cumsum(np.repeat(f0*2**(ce/1200),64)[:N])/S; ph-=ph[0]
    c=max(4,int(q['tc']*(1.35-.5*v)/1000*S)); u=(np.arange(c)+.5)/c; P=np.sin(np.pi*u)**1.5; P/=P.sum()                       # the hammer's push
    y=np.zeros(N)
    def ring(a,w,d,ph=None):
        m=min(N,int(110/max(d,1)*S)); p=ph[:m] if ph is not None else w*t[:m]; C=np.cumsum(P*np.exp(-1j*p[:c]+(d/8.686)*t[:c])); g=a/max(abs(C[-1]),.12); C=np.r_[C,np.full(max(0,m-c),C[-1])][:m]
        return m,g*(np.exp(1j*p-(d/8.686)*t[:m])*C).imag
    _,z=ring(1.,0,0,ph); y+=A*z
    def add(a,f,d): m,z=ring(a*A0,2*np.pi*f,d); y[:m]+=z
    add(q['th'],q['tr']*f0,q['td']); add(q['bar']*fv,q['br']*f0,q['bd'])
    for i in range(7): add(q[f'f{i}']*fv,FR[i],FD[i])
    for m,d,z in(('m7','d7',r[0]),('m20','d20',r[1]),('m39','d39',r[2])):
        if z*f0<SR*.45: add(q[m]*hv,z*f0,q[d])
    F=field(q['y0']+dr*y); o=np.diff(F,prepend=F[0])/f0*SR/6*os
    if os>1: o=np.fft.irfft(np.fft.rfft(o)[:n//2+1],n)/os
    m=min(n,8000); o[:m]+=q['nz']*A0*v*NZ[:m]*np.exp(-t[:m*os:os]/(q['nd']/1000))*np.minimum(1,t[:m*os:os]*2000)
    return eqfilt(o,E) if eq else o
NE=1.25; N4=int(NE*SR); W0=384
def on_f(x):
    s=x[:int(.09*SR)]; k=np.arange(0,len(s)-W0,96); S=abs(np.fft.rfft(s[k[:,None]+np.arange(W0)]*np.hanning(W0),axis=1)*2/W0*2)**2; f=np.fft.rfftfreq(W0,1/SR); S=S*10**(np.maximum(aw(f)*.7,-14)/10); return 10*np.log10(S+S.max()*10**-6.2)[:,:90]
from numpy.fft import rfft,irfft
def lp(x): X=rfft(x,2048); X[int(1800/SR*2048):]=0; return irfft(X)[:900]
def wave(x,y):                                       # how alike the first 16 ms are, whichever way the coil is wound
    a,b=lp(x[:900]),lp(y[:900]); c=irfft(rfft(a[60:800],2048)*np.conj(rfft(b[60:800],2048)))/(np.linalg.norm(a[60:800])*np.linalg.norm(b[60:800])+1e-9); return 1-max(abs(c[:50]).max(),abs(c[-50:]).max())
NM4=NM+['pull','nz','nd']
def job(a):
    k,dr,ev=a; q0=dict(json.load(open('v3.json'))[str(k)]); base=q0['base']; fn=440*2**((k-69)/12); r=(R7[k],R20[k],R39[k])
    fs=[]
    for v in range(1,6):
        if f'{k}_{v}' in D: x=rec(k,v,N4); x=x/rms(x); fs.append((CEN[v],feat2(x),on_f(x),x))
    q0.update(th=.03,td=250,c=min(max(q0['c'],.05),3),bar=min(max(q0['bar'],.004),.1),tc=float(np.interp(k,[29,45,60,76],[4,2.5,1.2,.6])),pull=max(q0['pull'],.01),nz=.01,nd=4.,mx=1.2,fx=1.); q0['A']=float(q0['A'])
    c=np.log(np.array([q0[n] for n in NM4])); sc=np.array([.15,.1,.2,.6,.9,.12,.5,.8,.015,.5,.8,.5,.8,.5,.8,.5,.45]+[.6]*7+[.15,.3,.25,.12,1.,.5]); un=lambda z:dict(zip(NM4,np.exp(c+z*sc)))
    def parts(p):
        o=[]
        for v,F,O,x in fs:
            y=voice4(fn,N4,p,v,r,-p['pull'] if k<59 else 0,base,dr); y=y/(rms(y)+1e-9); o.append((d2(F,feat2(y)),float(np.sqrt((np.minimum(abs(O-on_f(y)),25)**2).mean())),wave(x,y)))
        return np.array(o)
    def loss(z): o=parts(un(z)); s=o[:,0]+.25*o[:,1]+(3 if k<=71 else 0)*o[:,2]; return float(s.mean()+.3*s.max())+.004*float((np.maximum(abs(z)-2.5,0)**2).sum())
    def base3():
        o=[]
        for v,F,O,x in fs: y=voice3(fn,N4,q0b,v,r,-q0b['pull'],base); y/=rms(y); o.append((d2(F,feat2(y)),float(np.sqrt((np.minimum(abs(O-on_f(y)),25)**2).mean())),wave(x,y)))
        return np.array(o)
    q0b=json.load(open('v3.json'))[str(k)]; b=base3(); es=cma.CMAEvolutionStrategy(np.zeros(len(c)),.6,dict(popsize=16,maxfevals=ev,verbose=-9,seed=5))
    while not es.stop(): X=es.ask(); es.tell(X,[loss(x) for x in X])
    z=es.result.xbest; return k,dr,b,parts(un(z)),loss(z),{**{a:float(b) for a,b in un(z).items()},'base':base,'dr':dr}
if __name__=="__main__":
    J=[(k,s,2400) for k in KEYS[:10] for s in(1,-1)]+[(k,1,1200) for k in KEYS[10:]]
    with Pool() as P: R=P.map(job,J,chunksize=1)
    B={}
    for r in R:
        if r[0] not in B or r[4]<B[r[0]][4]: B[r[0]]=r
    json.dump({str(k):b[5] for k,b in B.items()},open('v4.json','w'))
    for k,b in B.items(): print(k,'dir',b[1],[round(r[4],2) for r in R if r[0]==k],'tone/onset/wave',np.round(b[2].mean(0),2),'->',np.round(b[3].mean(0),2),' '.join(f'{n} {b[5][n]:.2g}' for n in('A','y0','th','tr','td','bar','tc','m7','m20','m39','nz','nd','ex','mx')))
    print('mean',np.mean([b[2].mean(0) for b in B.values()],0),np.mean([b[3].mean(0) for b in B.values()],0))
