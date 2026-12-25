from demo4 import *
def pk(y,f,a,b):
    s=y[int(a*SR):int(b*SR)]; s=s*np.hanning(len(s)); t=np.arange(len(s))/SR
    c=1200*np.log2(1); g=f*2**(np.arange(-60,61,1)/1200); m=[abs(np.dot(s,np.exp(-2j*np.pi*x*t))) for x in g]; i=int(np.argmax(m)); return i-60,20*np.log10(m[i]/len(s)+1e-9)
print('CH second chord: cents (real/new) at .1-.5, .6-1.2, 1.5-2.5 for partials 1,2,3')
for k in [41,51,55,57,62]:
    r=real(k,.66,N); y=new4(k,.66,N); f=440*2**((k-69)/12)
    print('CH',k,[tuple(pk(z,f*h,a,b)[0] for z in(r,y)) for h in(1,2,3) for a,b in((.1,.5),(.6,1.2),(1.5,2.5))])
print('CH bass levels: new minus real, dB, bands')
B=[(20,60),(60,120),(120,250),(250,500),(500,1000),(1000,2500),(2500,6000)]
for k in (29,31,33,35,36,38,41,43,45,48):
  for v in(.47,.81,.94):
    r=real(k,v,N); y=new4(k,v,N); o=[]
    for a,b in((0,.3),(.3,1.5)):
        R=[abs(np.fft.rfft(z[int(a*SR):int(b*SR)]))**2 for z in(r,y)]; f=np.fft.rfftfreq(int(b*SR)-int(a*SR),1/SR)
        o+=[round(10*np.log10(R[1][(f>=l)&(f<h)].sum()/R[0][(f>=l)&(f<h)].sum()),1) for l,h in B]
    print('CH',k,v,o[:7],o[7:],'rms %.1f'%(20*np.log10(rms(y)/rms(r))))
