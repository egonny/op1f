import sys; from voice import *
from scipy.optimize import differential_evolution, minimize
from multiprocessing import Pool
def st(x,W):
    H=W//4; k=np.arange(0,len(x)-W,H); w=np.hanning(W); return abs(np.fft.rfft(x[k[:,None]+np.arange(W)]*w,axis=1))*2/w.sum()
WS=(256,2048)
def bank(W):
    f=np.fft.rfftfreq(W,1/SR); e=np.geomspace(50,11000,40 if W<1000 else 90); B=np.array([np.clip(1-abs(np.log(np.maximum(f,1)/c))/np.log(e[1]/e[0]),0,1) for c in e]); s=B.sum(1)>0; return B[s]
BK={W:bank(W) for W in WS}
def feat(x): return [10*np.log10((st(x,W)**2)@BK[W].T+1e-8) for W in WS]
def one(n):
    d=D[n]; k=d['k']; v=d['v']; x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); f0=d['f']; N=int(.55*SR); x=x[max(0,i-8):][:N]; T=feat(x)
    s=str(k); y0=P2['k'][s]['y0'] if s in P2['k'] else .8
    if k==71: y0=.42
    if k==76: y0=.9
    r=[q for q in P2['k'].get(s,dict(r=[]))['r'] if q[0]==n]; a0=r[0][2][0]*1.05 if r else .5
    if k==76 and v>3: a0={4:.3,5:.15}[v]
    par=lambda p:(f0,N,y0,a0*np.exp(p[0]),2 if k<50 else 4 if k<70 else 9,1.0,np.exp(p[1]),SUB[k]+p[12],np.exp(p[2]),np.exp(p[3]),R7[k],np.exp(p[4]),np.exp(p[5]),R20[k],np.exp(p[6]),np.exp(p[7]),R39[k],np.exp(p[8]),np.exp(p[9]))
    def loss(p):
        X=feat(voice(*par(p),os=1)*10**(p[10]/20)); return sum(np.minimum(abs(a-b),25).mean() for a,b in zip(X,T))
    l=np.log
    b=[(-.35,.35),(l(.005),l(.8)),(l(20),l(500)),(l(.001),l(.3)),(l(20),l(800)),(l(.0003),l(.1)),(l(20),l(900)),(l(.0001),l(.03)),(l(50),l(900)),(l(.0004),l(.008)),(-30,30),(0,1),(-.06,.06)]
    q=differential_evolution(loss,b,maxiter=130,popsize=6,tol=1e-6,seed=1,polish=False,init='sobol'); 
    p=q.x; return n,q.fun/2,dict(A=a0*np.exp(p[0]),y0=y0,sub=np.exp(p[1]),rs=SUB[k]+p[12],ds=np.exp(p[2]),m7=np.exp(p[3]),d7=np.exp(p[4]),m20=np.exp(p[5]),d20=np.exp(p[6]),m39=np.exp(p[7]),d39=np.exp(p[8]),tc=np.exp(p[9])*1000,g=p[10])
if __name__=="__main__":
    with Pool() as P: R=P.map(one,list(D),chunksize=1)
    json.dump({n:dict(e=e,**{k:float(v) for k,v in d.items()}) for n,e,d in R},open('vfit.json','w'))
    for n,e,d in R: print(f'{n:5s} err {e:4.1f}',' '.join(f'{k} {v:.3g}' for k,v in d.items()))
