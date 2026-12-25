from fitv import feat; import piano; from piano import *
R=json.load(open('joint.json'))
for j,(k,a,b,s,q,ex,mx) in enumerate(R):
    for n in q: piano.T[n][j]=q[n]
piano.LOGS|={'c','m20','m39'}
def params(k,v):
    q={n:at(n,k) for n in T}; q.update(r7=float(np.interp(k,KEYS,list(R7.values()))),r20=float(np.interp(k,KEYS,list(R20.values()))),r39=float(np.interp(k,KEYS,list(R39.values()))))
    q['A']*=v**1.65; q['tc']*=1.35-.5*v
    for m in('m7','m20','m39'): q[m]*=v**.2
    return q
piano.params=params; piano.TR=None
N=int(.6*SR); dist=lambda F,G:sum(np.minimum(abs(a-b),25).mean() for a,b in zip(F,G))/2
def fm(k,v,n):                                     # the well-known FM electric piano: a 1:1 pair and a 14:1 pair
    f=440*2**((k-69)/12); t=np.arange(n)/SR; w=2*np.pi*f*t
    return np.exp(-t*1.2)*np.sin(w+1.1*v*np.exp(-t*1.6)*np.sin(w))+.35*v*np.exp(-t*1.4)*np.sin(w+.9*v*np.exp(-t*14)*np.sin(14*w))
def main():
    FE={}; o=[];l=[];g=[]
    for n,d in D.items():
        x,i=load(glob.glob(f'w/A_{d["k"]:03d}__*_{d["v"]}.wav')[0]); x=x[max(0,i-8):][:N]; x=np.pad(x,(0,N-len(x))); x=x/rms(x)*.1; FE[n]=feat(x)
        y=raw(d['k'],CEN[d['v']],N,d['f']); o.append(dist(FE[n],feat(y/rms(y)*.1)))
        y=fm(d['k'],CEN[d['v']],N); y=eqfilt(y); g.append(dist(FE[n],feat(y/rms(y)*.1)))
    for n in FE:
        m=f'{n[:-1]}{int(n[-1])+1}'
        if m in FE: l.append(dist(FE[n],FE[m]))
    print('ours %.2f  classic FM %.2f  the real one, one strength to the next %.2f'%(np.mean(o),np.mean(g),np.mean(l)))
    def score(notes,f,rel=170):
        L=int((max(a+b for a,b,_,_ in notes)+1.2)*SR); y=np.zeros(L)
        for t,du,k,v in notes:
            n=min(int((du+.5)*SR),L-int(t*SR)); s=f(k,v,n).copy(); h=int(du*SR); e=np.ones(n); m=np.arange(n-h)/SR; e[h:]=10**(-(170 if k<60 else 230)*np.maximum(m-.004,0)/20); a=int(t*SR); y[a:a+n]+=s*e
        return y
    b=60/76; Z=[]
    def ch(t,du,ks,v,roll=.012): 
        for i,k in enumerate(ks): Z.append((t*b+i*roll,du*b,k,v*(1+.03*(i-1))))
    ch(0,3.8,[36,55,58,62,63],.55); ch(4,3.8,[41,51,55,57,62],.62); ch(8,3.8,[34,53,57,60,62],.5); ch(12,2.2,[39,50,55,58,65],.7); ch(14.5,.4,[39,55,58,63],.88); ch(15,.35,[41,57,60,65],.92); ch(15.5,.4,[43,58,62,67],.97); ch(16,4.5,[36,55,58,62,67,70],.6)
    for t,du,k,v in [(1.5,.45,74,.55),(2,.45,75,.6),(2.5,.9,79,.72),(3.5,.45,77,.5),(5.5,.3,72,.6),(5.75,.3,74,.65),(6,1.4,69,.8),(9,.3,65,.55),(9.33,.3,69,.6),(9.67,.3,72,.7),(10,1.6,77,.9),(12.75,.2,70,.6),(13,.2,72,.7),(13.25,.2,74,.8),(13.5,.8,79,.95),(17.5,.4,82,.5),(18,2.4,86,.45)]: Z.append((t*b,du*b,k,v))
    for i,k in enumerate([24+12,48,43,48]): Z.append(((2.5 if i==0 else 6.5 if i==1 else 10.5 if i==2 else 18.5)*b,.4*b,[36,41,46,48][i],.75))
    r=score(Z,real); m=score(Z,model); g=score(Z,lambda k,v,n:(lambda y:y*rms(model(k,v,int(.4*SR)))/rms(y))(fm(k,v,n)))
    pk=max(abs(q).max() for q in(r,m)); print('peak',pk)
    from scipy.io import wavfile
    def w(n,y): wavfile.write(n,SR,(np.clip(y*.85/pk,-1,1)*32767).astype(np.int16))
    w('phrase-real.wav',r); w('phrase-model.wav',m); w('phrase-fm.wav',g)
    S=[];t=0
    for k in (31,43,55,67,79):
        for v in (.3,.6,.95): S.append((t,1.1,k,v)); t+=1.35
    w('notes-real.wav',score(S,real)); w('notes-model.wav',score(S,model))
    B=[(i*1.6,1.4,k,v) for i,(k,v) in enumerate([(29,.95),(33,.95),(38,.95),(45,.95)])]; w('bass-real.wav',score(B,real)); w('bass-model.wav',score(B,model))
