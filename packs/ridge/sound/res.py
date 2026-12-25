from v2 import *
Q=json.load(open('v2.json'))
def track(x,f,hs):
    o=[]
    for t in (.1,.3,.6,1.,1.8,3.,5.):
        L=int(.35*SR); a=int(t*SR)-L//2; a=max(a,0); H=int(.12*SR); w=np.hanning(L); tt=np.arange(L)/SR; z=[]; ws=[]
        for h in hs:
            e=np.exp(-2j*np.pi*f*h*tt); p=(x[a:a+L]*w*e).sum(); q=(x[a+H:a+H+L]*w*e).sum()*np.exp(-2j*np.pi*f*h*H/SR); z.append(np.angle(q/p)/(2*np.pi*H/SR)/h); ws.append(abs(p)*h)
        o.append(1200*np.log2(1+np.average(z,weights=ws)/f))
    return o
for k in (29,35,40,45,50,59,65):
    for v in (1,2,3,4,5): 
        if f'{k}_{v}' in D: x=rec(k,v,int(6*SR)); print(k,v,'cents from equal, over time',np.round(track(x,440*2**((k-69)/12),(1,2,3)),1))
for k,v in ((29,1),(35,1),(40,1),(40,3),(45,1),(55,2)):
    q=Q[str(k)]; f=D[f'{k}_{v}']['f']; x=rec(k,v); y=voice2(f,N,q,CEN[v],r=(R7[k],R20[k],R39[k])); x/=rms(x); y/=rms(y); print(k,v,'A',round(q['A']*CEN[v]**q['ex'],2))
    for t in(.06,.4,1.1):
        L=int(max(.12,6/f)*SR); a=int(t*SR); g=lambda s:np.array([20*np.log10(2*abs((s[a:a+L]*np.hanning(L)*np.exp(-2j*np.pi*f*h*np.arange(L)/SR)).sum())/L*2+1e-6) for h in range(1,41)]); X,Y=g(x),g(y); print('  t',t,'real',' '.join(f'{z:.0f}' for z in X)); print('       ours',' '.join(f'{z:.0f}' for z in Y))
