from an import *; from voice import D,KEYS
f=None
for k in (35,40,45,50,55,59,62,65,71):
    for v in (4,3,1):
        n=f'{k}_{v}'
        if n not in D: continue
        x,i=load(glob.glob(f'w/A_{k:03d}__*_{v}.wav')[0]); f0=D[n]['f']; M=1<<18; q=np.fft.rfftfreq(M,1/SR)
        def sp(a,b):
            s=x[i+int(a*SR):i+int(b*SR)]; w=np.blackman(len(s)); return 20*np.log10(2*abs(np.fft.rfft(s*w,M))/w.sum()+1e-9)
        A=sp(.12,.72);B=sp(.7,1.3);C=sp(1.8,2.4); top=A.max(); pk,_=find_peaks(A,prominence=9,height=top-72); r=[]
        for p in pk:
            h=q[p]/f0
            if q[p]<25 or q[p]>12000 or abs(h-round(h))*f0<max(6,.04*f0): continue
            lo=slice(max(0,p-6),p+7); r.append((A[p]-top,h,q[p],(A[p]-B[lo].max())/.58,C[lo].max()-top))
        r=sorted(r,reverse=True)[:12]
        med=lambda S,a,b:np.median(S[(q>a)&(q<b)])-top
        print(n,f'f0 {f0:.0f}',' '.join(f'{h:.2f}[{hz:.0f}Hz {a:.0f} -{d:.0f}/s {c:.0f}]' for a,h,hz,d,c in sorted(r,key=lambda z:z[1])),f'| floor .5k {med(A,300,700):.0f} 2k {med(A,1500,2500):.0f} 5k {med(A,4500,5500):.0f}; late {med(C,300,700):.0f} {med(C,1500,2500):.0f} {med(C,4500,5500):.0f}')
