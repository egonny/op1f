from fitv import *
V=json.load(open('vfit.json'))
D0={29:1.3,35:1.5,40:1.7,45:1.8,50:2.6,55:3.2,59:3.6,62:3.4,65:3.7,71:4.4,76:7.5,81:7,86:7.5,91:15,96:40}
def one2(n):
    d=D[n]; k=d['k']; v=d['v']; o=V[n]; x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); f0=d['f']; N=int(.6*SR); x=x[max(0,i-8):][:N]
    if len(x)<N: x=np.pad(x,(0,N-len(x)))
    T=feat(x); l=np.log; hi=k>=76
    ya=(l(.15),l(2.2)) if hi else (l(o['y0'])-.12,l(o['y0'])+.12)
    aa=(l(.03),l(1.6)) if hi else (l(o['A'])-.35,l(o['A'])+.35)
    if k<=35: aa=(l(o['A']*.5),l(o['A']*1.1))
    b=[aa,ya,(l(D0[k])-.5,l(D0[k])+.5),(0,1.6),(l(.004),l(1.2)),(SUB[k]-.07,SUB[k]+.07),(l(25),l(600)),(l(1e-5),l(.08)),(l(25),l(900)),(l(1e-6),l(.02)),(l(30),l(900)),(l(1e-7),l(.01)),(l(50),l(900)),(l(.0003),l(.009)),(-35,30)]
    if k<71: b[3]=(0,1.2)
    E=np.exp
    par=lambda p:(f0,N,E(p[1]),E(p[0]),E(p[2]),p[3],E(p[4]),p[5],E(p[6]),E(p[7]),R7[k],E(p[8]),E(p[9]),R20[k],E(p[10]),E(p[11]),R39[k],E(p[12]),E(p[13]))
    def loss(p):
        X=feat(voice(*par(p),os=1)*10**(p[14]/20)); return sum(np.minimum(abs(a-b_),25).mean() for a,b_ in zip(X,T))
    q=differential_evolution(loss,b,maxiter=150,popsize=6,tol=1e-6,seed=2,polish=False,init='sobol'); p=q.x
    return n,q.fun/2,dict(A=E(p[0]),y0=E(p[1]),d0=E(p[2]),c=p[3],sub=E(p[4]),rs=p[5],ds=E(p[6]),m7=E(p[7]),d7=E(p[8]),m20=E(p[9]),d20=E(p[10]),m39=E(p[11]),d39=E(p[12]),tc=E(p[13])*1000,g=p[14])
if __name__=="__main__":
    with Pool() as P: R=P.map(one2,list(D),chunksize=1)
    json.dump({n:dict(e=e,**{k:float(v) for k,v in d.items()}) for n,e,d in R},open('vfit2.json','w'))
    for n,e,d in R: print(f'{n:5s} err {e:4.1f}',' '.join(f'{k} {v:.2g}' for k,v in d.items()))
