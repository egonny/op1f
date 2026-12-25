from demo5 import *
import re,inspect
src=inspect.getsource(demo4); i=src.index("    b=60/76; Z=[]"); j=src.index("    O='"); ns=dict(globals()); exec("\n".join(l[4:] for l in src[i:j].splitlines()),ns); Z,S,B_,SL=ns['Z'],ns['S'],ns['B'],ns['SL']
def cents(y,f,a=.6,b=1.2):
    s=y[int(a*SR):int(b*SR)]; s=s*np.hanning(len(s)); t=np.arange(len(s))/SR; g=np.arange(-40,41); return int(g[np.argmax([abs(np.dot(s,np.exp(-2j*np.pi*f*2**(c/1200)*t))) for c in g])])
print('CH second chord, cents real/new',[(k,cents(real(k,.66,N),440*2**((k-69)/12)),cents(new5(k,.66,N),440*2**((k-69)/12))) for k in(41,51,55,57,62)])
T=[]
for ks,v in CH:
    g=lambda f:sum(f(k,v,N) for k in ks); r=g(real); r/=rms(r); F=feat2(r); Q=on_f(r); z=[]
    for f in(old,new4,new5): y=g(f); y=y/rms(y); z+=[d2(F,feat2(y)),float(np.sqrt((np.minimum(abs(Q-on_f(y)),25)**2).mean()))]
    T.append(z); print('CH',ks,v,'tone,onset first/second/now',np.round(z,2))
print('CH mean',np.round(np.mean(T,0),2))
for nm,sc in(('chords',SL),('phrase',Z),('notes',S),('bass',B_)):
    Y={n:score(sc,f) for n,f in(('real',real),('new',new5),('v4',new4),('old',old))}
    for n in('old','v4','new'): print('CH',nm,n,'distance %.2f'%segs(Y['real'],Y[n]),'bands',np.round(BB(Y[n])-BB(Y['real']),1))
    pk=max(abs(y).max() for y in Y.values())
    for n,y in Y.items(): wavfile.write(f'listen/v5-{nm}-{n}.wav',SR,(y*.88/pk*32767).astype(np.int16))
B1=[40,90,180,350,700,1400]
