from voice import *
import cma, sys
from multiprocessing import Pool
FR=np.array([38,45,51,59.5,68,91,100.]); FD=np.array([16,32,38,28,42,47,52.])
BAR=dict(zip(KEYS,[.70,.70,.68,.625,.625,.51,.50,.515,.46,.42,.41,.4,.36,.37,.35])); BD=dict(zip(KEYS,[14,15,17,32,48,50,36,70,60,80,90,90,90,90,90]))
CEN={5:.24,4:.47,3:.66,2:.81,1:.94}
NM=['A','y0','d0','c','th','tr','td','bar','br','bd','m7','d7','m20','d20','m39','d39','tc']+[f'f{i}' for i in range(7)]+['ex','mx','fx']
def voice2(f0,n,q,v,eq=True,os=1,r=None,E=EQ):
    N=n*os; t=np.arange(N,dtype=np.float32)/(SR*os); w=2*np.pi*f0; A0=q['A']*v**q['ex']; hv=v**(q['mx']-1); fv=v**(q['fx']-1)
    A=swing(A0,q['d0'],q['c'],n); A=np.repeat(A,os) if os>1 else A
    y=A*np.sin(w*t)
    def add(a,f,d):
        nonlocal y
        m=min(N,int(75/max(d,1)*SR*os)); y[:m]+=a*A0*np.exp(-d/8.686*t[:m])*np.sin(2*np.pi*f*t[:m])
    add(q['th'],q['tr']*f0,q['td']); add(q['bar']*fv,q['br']*f0,q['bd'])
    for i in range(7): add(q[f'f{i}']*fv,FR[i],FD[i])
    for m,d,z in(('m7','d7',r[0]),('m20','d20',r[1]),('m39','d39',r[2])):
        if z*f0<SR*.45: add(q[m]*hv,z*f0,q[d])
    on=np.clip(t/(q['tc']*(1.35-.5*v)/1000),0,1); on=on*on*(3-2*on)
    F=field(q['y0']+on*y); o=np.diff(F,prepend=F[0])/f0*SR/6*os
    if os>1: o=np.fft.irfft(np.fft.rfft(o)[:n//2+1],n)/os
    return eqfilt(o,E) if eq else o
# ---- how it is judged: three window lengths, weighted as ears are, what is 62 dB under the loudest does not count
WS=(512,2048,12288); N=int(1.5*SR)
def aw(f): f2=np.maximum(f,1)**2; return 20*np.log10(12194**2*f2**2/((f2+20.6**2)*np.sqrt((f2+107.7**2)*(f2+737.9**2))*(f2+12194**2)))+2
def mk(W):
    f=np.fft.rfftfreq(W,1/SR); g=[30.]
    while g[-1]<9500: g.append(g[-1]+max(g[-1]*(.028 if W>9000 else .07),SR/W*(1 if W>9000 else 1.)))
    c=np.array(g); a=np.searchsorted(f,(c[:-1]*c[1:])**.5); B=np.r_[a]; return B,10**(np.maximum(aw(f)*.7,-14)/10)
BK={W:mk(W) for W in WS}
def spec(x):
    o=[]
    for W in WS:
        H=W//3; k=np.arange(0,len(x)-W,H); w=np.hanning(W); S=abs(np.fft.rfft(x[k[:,None]+np.arange(W)]*w,axis=1)*2/w.sum())**2*BK[W][1]; o.append(np.add.reduceat(S,BK[W][0],axis=1))
    return o
def feat2(x):
    S=spec(x); return [10*np.log10(s+s.max()*10**-6.2) for s in S]
def d2(F,G): return float(np.mean([np.sqrt((np.minimum(abs(a-b),25)**2).mean(1)).mean() for a,b in zip(F,G)]))
rms=lambda x:np.sqrt((x[:int(.35*SR)]**2).mean())
def rec(k,v,n=N):
    x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); x=x[max(0,i-8):][:n]; return np.pad(x,(0,n-len(x)))
def fitkey(k):
    j=KEYS.index(k); J=json.load(open('joint.json'))[j]; q=J[4]; fs=[(CEN[v],D[f'{k}_{v}']['f'],feat2(rec(k,v)/rms(rec(k,v))),v) for v in range(1,6) if f'{k}_{v}' in D]; r=(R7[k],R20[k],R39[k])
    # first guess of the frame's levels, read off the recordings
    f0=fs[0][1]; lv=np.zeros(7)+1e-4; Z=[rec(k,v)[int(.1*SR):int(.8*SR)] for *_,v in fs][-3:]
    def line(x,f): t=np.arange(len(x))/SR; w=np.blackman(len(x)); return abs((x*w*np.exp(-2j*np.pi*f*t)).sum())/w.sum()*10**(-np.interp(np.log2(f),KN,EQ)/20)/f
    for i in range(7):
        if FR[i]<.93*f0: lv[i]=np.clip(np.median([line(x,FR[i])/line(x,f0) for x in Z])*10**(FD[i]*.4/20),1e-4,.25)
    c=[q['A'],q['y0'],q['d0'],q['c'],max(q['sub'],.02),q['rs'],max(q['ds'],150),.03,BAR[k],BD[k],q['m7'],q['d7'],max(q['m20'],1e-5),q['d20'],max(q['m39'],3e-6),q['d39'],q['tc']]+lv.tolist()
    c=np.log(np.r_[c,J[5],1.1,1.]); sc=np.array([.2,.12,.2,.4,.7,.08,.4,.8,.015,.35,.8,.4,.8,.4,.8,.4,.4]+[.5]*7+[.12,.3,.15])
    un=lambda z:dict(zip(NM,np.exp(c+z*sc)))
    def loss(z,each=False):
        p=un(z); o=[]
        for v,f,F,_ in fs:
            y=voice2(f,N,p,v,r=r); o.append(d2(F,feat2(y/rms(y))))
        return o if each else float(np.mean(o)+.3*max(o))+.004*float((np.maximum(abs(z)-2.5,0)**2).sum())
    e0=loss(np.zeros(len(c)),True); es=cma.CMAEvolutionStrategy(np.zeros(len(c)),.6,dict(popsize=16,maxfevals=int(sys.argv[1]),verbose=-9,seed=k))
    while not es.stop(): X=es.ask(); es.tell(X,[loss(x) for x in X])
    z=es.result.xbest; return k,e0,loss(z,True),{a:float(b) for a,b in un(z).items()}
if __name__=="__main__":
    # the same yardstick for the version just heard
    import time; t=time.time()
    with Pool() as P: R=P.map(fitkey,KEYS,chunksize=1)
    json.dump({str(k):q for k,_,_,q in R},open('v2.json','w'))
    for k,a,b,q in R: print(k,np.round(a,1),'->',np.round(b,1),' '.join(f'{n} {v:.2g}' for n,v in q.items()))
    print('mean %.2f -> %.2f'%(np.mean([z for r in R for z in r[1]]),np.mean([z for r in R for z in r[2]])),time.time()-t)
