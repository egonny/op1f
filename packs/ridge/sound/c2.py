from demo4 import *
B=[40,90,180,350,700,1400,2800,5600,11000]
def bands(z,a,b):
    s=z[int(a*SR):int(b*SR)]; X=abs(np.fft.rfft(s*np.hanning(len(s)),4096))**2; f=np.fft.rfftfreq(4096,1/SR); return np.array([10*np.log10(X[(f>=l)&(f<h)].sum()+1e-12) for l,h in zip(B,B[1:])])
W=[(0,.006),(.004,.012),(.01,.025),(.025,.06),(.06,.12)]
for g,ks in(('low',KEYS[:4]),('mid',KEYS[4:9]),('high',KEYS[9:])):
  for v in(.47,.66,.94):
    print('CH',g,v)
    for a,b in W:
      d=[];lv=[]
      for k in ks:
        r=real(k,v,N); y=new4(k,v,N); q=20*np.log10(rms(r)); d.append(bands(y,a,b)-bands(r,a,b)); lv.append(bands(r,a,b)-bands(r,.01,.025).max())
      print('CH   %3d-%3dms'%(a*1e3,b*1e3),'new-real',np.round(np.mean(d,0)).astype(int),'spread',np.round(np.std(d,0)).astype(int),'real level',np.round(np.mean(lv,0)).astype(int))
