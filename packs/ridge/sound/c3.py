from demo4 import *
O='listen/'
E=[30,60,120,250,500,1000,2000,4000,8000]
def B(x): X=abs(np.fft.rfft(x))**2; f=np.fft.rfftfreq(len(x),1/SR); return np.array([10*np.log10(X[(f>=l)&(f<h)].sum()+1e-9) for l,h in zip(E,E[1:])])
if __name__=='__main__':
  for nm in('phrase','chords'):
      W={n:wavfile.read(f'{O}v2-{nm}-{n}.wav')[1]/32768. for n in('real','new','old')}
      for n,x in W.items(): print('CH',nm,n,'shape',x.shape,'rms dB %.1f'%(20*np.log10(np.sqrt((x**2).mean()))))
      for n in('new','old'): print('CH',nm,n,'minus real',E[:-1],np.round(B(W[n])-B(W['real']),1))
if __name__=='__main__': print('CH melody and hard notes, minus real, first .5 s; bands',E[:-1])
if __name__=='__main__':
  for k,v in [(74,.47),(75,.66),(79,.66),(77,.47),(72,.66),(69,.81),(65,.47),(69,.66),(77,.94),(70,.66),(74,.81),(79,.94),(82,.47),(86,.47),(36,.81),(41,.81),(46,.81),(48,.81),(57,.94),(60,.94),(65,.94),(67,.94),(67,.66),(70,.66)]:
    n=int(.5*SR); r=real(k,v,n); print('CH',k,v,'new',np.round(B(new4(k,v,n))-B(r)).astype(int),'old',np.round(B(old(k,v,n))-B(r)).astype(int),'cents',pk0(new4(k,v,n),k) if 0 else '')
