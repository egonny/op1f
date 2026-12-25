import demo3; from demo3 import *; from v4 import voice4,wave,on_f,N4
P4={int(k):q for k,q in json.load(open('v4.json')).items()}
def raw4(q,v,n): p=P4[q]; return voice4(440*2**((q-69)/12),n,p,v,(R7[q],R20[q],R39[q]),-p['pull'] if q<59 else 0,0,1,os=2)
def new4(k,v,n):                                    # made as the recordings are used: the nearest key's, shifted
    q=min(KEYS,key=lambda z:abs(z-k)); s=2**((k-q)/12); M=max(n,int(.4*SR)); m=int(M*s)+8; y=np.interp(np.arange(M)*s,np.arange(m),raw4(q,v,m)); return (y*LV(k,v)/rms(y))[:n]
CH=[([36,55,58,62,63],.47),([41,51,55,57,62],.66),([34,53,57,60,62],.47),([39,50,55,58,65],.66),([39,55,58,63],.81),([43,58,62,67],.94),([48,52,55,59,64],.24)]
prev={.24:None,.47:.24,.66:.47,.81:.66,.94:.81}
if __name__=="__main__":
    T=[]
    for ks,v in CH:
        g=lambda f,v=v:sum(f(k,v,N) for k in ks); r=g(real); r=r/rms(r); F=feat2(r); O=on_f(r); z=[]
        for f,vv in((old,v),(new4,v),(real,prev[v])):
            if vv is None: z+=[np.nan]*2; continue
            y=g(f,vv); y=y/rms(y); z+=[d2(F,feat2(y)),float(np.sqrt((np.minimum(abs(O-on_f(y)),25)**2).mean()))]
        T.append(z); print('CH',ks,v,'tone, onset: previous %.2f %.2f | new %.2f %.2f | real, one step softer %.2f %.2f'%tuple(z))
    print('CH mean',np.round(np.nanmean(T,0),2))
    b=60/76; Z=[]
    def ch(t,du,ks,v):
        for i,k in enumerate(ks): Z.append((t*b+i*.012,du*b,k,v))
    ch(0,3.8,[36,55,58,62,63],.47); ch(4,3.8,[41,51,55,57,62],.66); ch(8,3.8,[34,53,57,60,62],.47); ch(12,2.2,[39,50,55,58,65],.66); ch(14.5,.4,[39,55,58,63],.81); ch(15,.35,[41,57,60,65],.94); ch(15.5,.4,[43,58,62,67],.94); ch(16,4.5,[36,55,58,62,67,70],.66)
    for t,du,k,v in [(1.5,.45,74,.47),(2,.45,75,.66),(2.5,.9,79,.66),(3.5,.45,77,.47),(5.5,.3,72,.66),(5.75,.3,74,.66),(6,1.4,69,.81),(9,.3,65,.47),(9.33,.3,69,.66),(9.67,.3,72,.66),(10,1.6,77,.94),(12.75,.2,70,.66),(13,.2,72,.66),(13.25,.2,74,.81),(13.5,.8,79,.94),(17.5,.4,82,.47),(18,2.4,86,.47),(2.5,.4,36,.81),(6.5,.4,41,.81),(10.5,.4,46,.81),(18.5,.4,48,.81)]: Z.append((t*b,du*b,k,v))
    S=[(i*1.35,1.1,k,v) for i,(k,v) in enumerate((k,v) for k in(31,43,55,67,79) for v in(.24,.66,.94))]; B=[(i*1.6,1.4,k,.94) for i,k in enumerate((29,33,38,45))]
    SL=[(i*3.6+j*.006,3.3,k,v) for i,(ks,v) in enumerate(CH[:4]+CH[5:]) for j,k in enumerate(ks)]
    O='listen/'
    import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt; fig,ax=plt.subplots(3,2,figsize=(20,12),gridspec_kw=dict(width_ratios=[2,1]))
    for nm,sc in(('chords',SL),('phrase',Z),('notes',S),('bass',B)):
        Y={n:score(sc,f) for n,f in(('real',real),('new',new4),('old',old))}; pk=max(abs(y).max() for y in Y.values())
        for r,(n,y) in enumerate(Y.items()):
            wavfile.write(f'{O}v2-{nm}-{n}.wav',SR,(y*.88/pk*32767).astype(np.int16)); print('CH',nm,n,'peak %.2f step %.3f'%(abs(y).max()/pk,abs(np.diff(y)).max()/pk))
            if nm=='chords': ax[r][0].specgram(y/pk+1e-9,NFFT=2048,Fs=SR,noverlap=1536,vmin=-125,vmax=-35,cmap='magma'); ax[r][0].set_ylim(0,5000); ax[r][0].set_title({'real':'real','new':'ours, new','old':'ours, before'}[n]); ax[r][1].plot(y[:3500]/pk,lw=.8); ax[r][1].set_title('the first 80 ms')
    plt.tight_layout(); plt.savefig(O+'chords.png',dpi=55)
