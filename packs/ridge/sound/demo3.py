import demo, piano; from demo import model as old; from v3 import *; from scipy.io import wavfile
P={int(k):q for k,q in json.load(open('v3.json')).items()}; NMS=list(P[29])
def par(k):
    o={}
    for n in NMS:
        a=[P[q][n] for q in KEYS]; o[n]=float(np.interp(k,KEYS,a)) if n in('base','br','tr','ex','mx','fx') else float(np.exp(np.interp(k,KEYS,np.log(np.maximum(a,1e-9)))))
    o['pull']=float(np.interp(k,KEYS,[P[q]['pull'] if q<59 else 0 for q in KEYS])); return o
def raw3(k,v,n):
    q=par(k); r=[float(np.interp(k,KEYS,[R[z] for z in KEYS])) for R in(R7,R20,R39)]; return voice3(440*2**((k-69)/12),n,q,v,r,-q['pull'],0,os=2)
LV=lambda k,v:rms(old(k,v,int(.4*SR)))
def new(k,v,n): m=max(n,int(.4*SR)); y=raw3(k,v,m); return (y*LV(k,v)/rms(y))[:n]
real=piano.real
snap=lambda v:min(CEN.values(),key=lambda c:abs(c-v))
def score(notes,f):
    L=int((max(a+b for a,b,_,_ in notes)+1.2)*SR); y=np.zeros(L)
    for t,du,k,v in notes:
        v=snap(v); n=min(int((du+.5)*SR),L-int(t*SR)); s=f(k,v,n).copy(); h=int(du*SR); m=np.arange(n-h)/SR; e=np.ones(n); e[h:]=10**(-(170 if k<60 else 230)*np.maximum(m-.004,0)/20); a=int(t*SR); y[a:a+n]+=s*e
    return y
if __name__=="__main__":
    CH=[([36,55,58,62,63],.47),([41,51,55,57,62],.66),([34,53,57,60,62],.47),([39,50,55,58,65],.66),([39,55,58,63],.81),([43,58,62,67],.94),([48,52,55,59,64],.24)]
    prev={.24:None,.47:.24,.66:.47,.81:.66,.94:.81}; T=[]
    for ks,v in CH:
        g=lambda f,v=v:sum(f(k,v,N) for k in ks); r=g(real); F=feat2(r/rms(r)); z=[]
        for f in(old,new): y=g(f); z.append(d2(F,feat2(y/rms(y))))
        if prev[v]: y=g(real,prev[v]); z.append(d2(F,feat2(y/rms(y))))
        T.append(z[:2]+[z[2] if len(z)>2 else np.nan]); print(ks,v,'old %.2f new %.2f real one step softer %.2f'%tuple(T[-1]))
        from tex import bl
        for a,b in((0,.05),(.05,.3),(.3,1)): print('     ',f'{a}-{b}','old',np.round(bl(r,a,b)-bl(g(old),a,b),0),'new',np.round(bl(r,a,b)-bl(g(new),a,b),0))
    print('mean',np.nanmean(T,axis=0))
    b=60/76; Z=[]
    def ch(t,du,ks,v): 
        for i,k in enumerate(ks): Z.append((t*b+i*.012,du*b,k,v))
    ch(0,3.8,[36,55,58,62,63],.47); ch(4,3.8,[41,51,55,57,62],.66); ch(8,3.8,[34,53,57,60,62],.47); ch(12,2.2,[39,50,55,58,65],.66); ch(14.5,.4,[39,55,58,63],.81); ch(15,.35,[41,57,60,65],.94); ch(15.5,.4,[43,58,62,67],.94); ch(16,4.5,[36,55,58,62,67,70],.66)
    CO=list(Z)
    for t,du,k,v in [(1.5,.45,74,.47),(2,.45,75,.66),(2.5,.9,79,.66),(3.5,.45,77,.47),(5.5,.3,72,.66),(5.75,.3,74,.66),(6,1.4,69,.81),(9,.3,65,.47),(9.33,.3,69,.66),(9.67,.3,72,.66),(10,1.6,77,.94),(12.75,.2,70,.66),(13,.2,72,.66),(13.25,.2,74,.81),(13.5,.8,79,.94),(17.5,.4,82,.47),(18,2.4,86,.47),(2.5,.4,36,.81),(6.5,.4,41,.81),(10.5,.4,46,.81),(18.5,.4,48,.81)]: Z.append((t*b,du*b,k,v))
    S=[(i*1.35,1.1,k,v) for i,(k,v) in enumerate((k,v) for k in(31,43,55,67,79) for v in(.24,.66,.94))]; B=[(i*1.6,1.4,k,.94) for i,k in enumerate((29,33,38,45))]
    SL=[(i*4.2,4.0,k,v) for i,(ks,v) in enumerate(CH[:4]+CH[5:]) for k in ks]
    O='listen/'
    for nm,sc in(('chords',SL),('phrase',Z),('notes',S),('bass',B)):
        Y={n:score(sc,f) for n,f in(('real',real),('new',new),('old',old))}; pk=max(abs(y).max() for y in Y.values())
        for n,y in Y.items(): wavfile.write(f'{O}v2-{nm}-{n}.wav',SR,(y*.88/pk*32767).astype(np.int16)); print(nm,n,'peak %.2f step %.3f'%(abs(y).max()/pk,abs(np.diff(y)).max()/pk))
