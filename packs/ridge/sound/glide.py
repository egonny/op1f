from v2 import *; from res import track
Q=json.load(open('v2.json')); th=np.arange(64)/64*2*np.pi
def dF(y): return -.4*y*np.exp(-y*y/2)-1.2*y/(1+y*y)**2
def H(A,y0): A=np.maximum(np.asarray(A,float),.02); return (dF(y0+A[...,None]*np.cos(th))*np.cos(th)).mean(-1)/A
G={}
for k in KEYS[:9]:
    q=Q[str(k)]; X=[];Y=[]
    for v in range(1,6):
        if f'{k}_{v}' not in D: continue
        c=track(rec(k,v,int(6*SR)),440*2**((k-69)/12),(1,2,3)); s=swing(q['A']*CEN[v]**q['ex'],q['d0'],q['c'],int(5.5*SR)); X+=list(s[[int(t*SR) for t in(.1,.3,.6,1.,1.8,3.,5.)]]); Y+=c
    X=np.array(X);Y=np.array(Y); best=(1e9,)
    for sy in np.linspace(.4,1.4,41):                 # the pull is felt nearer or further than the coil hears it
      for sa in (.6,.8,1,1.25,1.5):
        h=H(X*sa,q['y0']*sy); M=np.c_[h,np.ones(len(h))]; b,*_=np.linalg.lstsq(M,Y,rcond=None); e=np.sqrt(((M@b-Y)**2).mean())
        if e<best[0]: best=(e,sy,sa,b)
    h=H(X,q['y0']); M=np.c_[h,np.ones(len(h))]; b,*_=np.linalg.lstsq(M,Y,rcond=None)
    print(k,'spread %.1f'%Y.std(),'left, same curve %.1f'%np.sqrt(((M@b-Y)**2).mean()),'left, own distance %.1f'%best[0],'y %.2f a %.2f pull %.0f base %.1f'%(best[1],best[2],*best[3])); G[k]=dict(sy=best[1],sa=best[2],pull=float(best[3][0]),base=float(best[3][1]))
json.dump(G,open('glide.json','w'))
