from demo3 import *; from tex import bl
def near(k,v,n):                                    # ours, made the way the recordings are used: the nearest key's, shifted
    q=min(KEYS,key=lambda z:abs(z-k)); s=2**((k-q)/12); m=int(max(n,.4*SR)*s)+8; y=np.interp(np.arange(max(n,int(.4*SR)))*s,np.arange(m),raw3(q,v,m)); return (y*LV(k,v)/rms(y))[:n]
CH=[([36,55,58,62,63],.47),([41,51,55,57,62],.66),([34,53,57,60,62],.47),([39,50,55,58,65],.66),([39,55,58,63],.81),([43,58,62,67],.94),([48,52,55,59,64],.24)]
for ks,v in CH:
    g=lambda f:sum(f(k,v,N) for k in ks); r=g(real); F=feat2(r/rms(r)); print(ks,v,*['%s %.2f'%(n,d2(F,feat2(g(f)/rms(g(f))))) for n,f in(('old',old),('blended',new),('nearest',near))],'left over 0-.05',np.round(bl(r,0,.05)-bl(g(near),0,.05),0),'.05-.3',np.round(bl(r,.05,.3)-bl(g(near),.05,.3),0))
print('single keys, first 40 ms: level of 2-3.5k, 3.5-6k, 6-11k under the whole, real / ours')
for k in KEYS[:11]:
    for v in (1,2,3,4,5):
        if f'{k}_{v}' not in D: continue
        x=rec(k,v); y=raw3(k,CEN[v],N); f=lambda x:bl(x,0,.04)[5:]-10*np.log10((10**(bl(x,0,.04)/10)).sum()); print(k,v,np.round(f(x)),np.round(f(y)),end='   ')
    print()
