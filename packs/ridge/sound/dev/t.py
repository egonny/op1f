exec(open('dev/cmp.py').read().split('if __name__')[0]); I=ctypes.POINTER(ctypes.c_int); p=lambda a:a.ctypes.data_as(I)
y=np.linspace(-9,9,200001); a=(y*2**26).astype(np.int32); o=np.zeros_like(a); so.fld(p(a),len(a),p(o)); e=o/2**28-(field(y)-field(np.array([-16.]))[0]); e-=e.mean(); print('DV field err',abs(e).max(),'step err',abs(np.diff(e)).max())
for f in(43.6,440,3000,9000):
    o=np.zeros(44100,np.int32); so.rod(int(f/88200*2**32),44100,2**27,p(o)); x=o/2**27; t=np.arange(1,44101)/88200; b=np.sin(2*np.pi*f*(t))/np.cos(np.pi*f/88200); s=abs(np.fft.rfft(x*np.hanning(44100))); i=s.argmax(); print('DV rod',f,'max',abs(x).max(),'err first 2000',abs(x-b)[:2000].max(),'end',abs(x-b)[-2000:].max())
t=np.arange(128*300)/88200
for f in(60,300,1000,4000,9000): b=(.1*np.sin(2*np.pi*f*t)*2**26).astype(np.int32); so.eqs(p(b),300); g=np.abs(b[20000:]).max()/2**26/.1; print('DV eq',f,'gain dB %.2f want %.2f'%(20*np.log10(g*g0 if 'g0' in globals() else g),np.interp(np.log2(f),KN,EQ)-max(0,np.log2(f/8000))*24-(P[15] if 0 else 0)),P[15])
