from fitv import feat; from piano import *; import piano
from scipy.optimize import differential_evolution
from multiprocessing import Pool
N=int(.6*SR); LN=['A','y0','d0','c','sub','rs','ds','m7','d7','m20','d20','m39','d39','tc']
def key(j):
    k=KEYS[j]; fs=[]
    for v in range(1,6):
        if f'{k}_{v}' in D:
            x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); x=x[max(0,i-8):][:N]; x=np.pad(x,(0,N-len(x))); fs.append((CEN[v],D[f'{k}_{v}']['f'],feat(x),rms(x)))
    c0=np.array([max(T[n][j],1e-6) for n in LN]); wid=np.array([.45,.35,.3,.7,1.2,.12,.8,1.6,.8,1.6,.8,1.6,.6,.9]); 
    lo=np.r_[np.log(c0)-wid,1.15,.5]; hi=np.r_[np.log(c0)+wid,2.0,2.2]
    r7,r20,r39=R7[k],R20[k],R39[k]
    def loss(p,each=False):
        q=np.exp(p[:14]); s=[]
        for v,f0,F,rx in fs:
            y=voice(f0,N,q[1],q[0]*v**p[14],q[2],q[3],q[4],q[5],q[6],q[7]*v**(p[15]-1),r7,q[8],q[9]*v**(p[15]-1),r20,q[10],q[11]*v**(p[15]-1),r39,q[12],q[13]*(1.35-.5*v)/1000,os=1)
            y=y*rx/rms(y); s.append(sum(np.minimum(abs(a-b),25).mean() for a,b in zip(F,feat(y)))/2)
        return s if each else float(np.mean(s))
    n=16; rng=np.random.default_rng(j); P=lo+(hi-lo)*rng.random((96,n)); P[0]=np.r_[np.log(c0),1.5,1.0]
    q=differential_evolution(loss,list(zip(lo,hi)),init=P,maxiter=75,tol=1e-6,seed=1,polish=False); p=q.x
    return k,loss(P[0]),q.fun,loss(p,True),dict(zip(LN,np.exp(p[:14]).tolist())),float(p[14]),float(p[15])
if __name__=="__main__":
    with Pool() as P: R=P.map(key,range(15),chunksize=1)
    json.dump(R,open('joint.json','w'))
    for k,a,b,s,q,ex,mx in R: print(k,f'{a:.2f} -> {b:.2f}',[round(z,1) for z in s],f'ex {ex:.2f} mx {mx:.2f}',' '.join(f'{n} {v:.2g}' for n,v in q.items()))
    print('mean',np.mean([z for r in R for z in r[3]]))
