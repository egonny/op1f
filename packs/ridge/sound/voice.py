import numpy as np, json, glob
from an import SR,load
P2=json.load(open('fit2_gau0.6.json')); D=json.load(open('meas.json'))
KN=np.log2(np.array([40,80,160,320,640,1000,1500,2200,3000,4000,5500,8000])); EQ=np.array(P2['E'])
KEYS=[29,35,40,45,50,55,59,62,65,71,76,81,86,91,96]
R7=dict(zip(KEYS,[7.18,7.02,7.1,7.14,7.30,7.26,7.35,7.34,7.41,7.16,7.38,7.02,6.52,6.31,6.2]))
R20=dict(zip(KEYS,[20.5,20.57,20.64,20.63,20.26,19.93,19.02,18.84,19.35,17.1,17,17,17,17,17]))
R39=dict(zip(KEYS,[38.7,38.4,39.7,38.2,38.6,36.2,36,36,36,36,36,36,36,36,36]))
SUB=dict(zip(KEYS,[.48,.48,.5,.66,.61,.53,.49,.51,.47,.42,.41,.4,.36,.37,.35]))
def field(y): return .4*np.exp(-y*y/2)+.6/(1+y*y)
def swing(A0,d0,c,n):
    B=64; m=n//B+2; a=np.empty(m); a[0]=A0; h=B/SR/8.686
    for i in range(1,m): a[i]=a[i-1]*(1-h*(d0+c*a[i-1]))
    return np.interp(np.arange(n)/B,np.arange(m),a)
def eqfilt(x,E=EQ,n=None):
    N=1<<int(np.ceil(np.log2(len(x)*1.2))); f=np.fft.rfftfreq(N,1/SR); g=np.interp(np.log2(np.maximum(f,10)),KN,E); g-=np.maximum(0,np.log2(np.maximum(f,1)/8000))*24; g-=np.maximum(0,np.log2(30/np.maximum(f,1)))*24
    m=10**(g/20)                       # minimum phase
    L=np.log(np.r_[m,m[-2:0:-1]]); c=np.fft.ifft(L).real; w=np.zeros(N); w[0]=1; w[1:N//2]=2; w[N//2]=1
    H=np.exp(np.fft.fft(c*w))[:N//2+1]; return np.fft.irfft(np.fft.rfft(x,N)*H,N)[:len(x)]
def voice(f0,n,y0,A0,d0,c,sub,rs,ds,m7,r7,d7,m20,r20,d20,m39,r39,d39,tc,os=2,eq=True):
    N=n*os; t=np.arange(N)/(SR*os); w=2*np.pi*f0*t
    A=np.repeat(swing(A0,d0,c,n),os); e=lambda d:10**(-d*t/20)
    on=np.clip(t/tc,0,1); on=on*on*(3-2*on)
    y=A*np.sin(w)
    if sub: y=y+A0*sub*e(ds)*np.sin(rs*w)
    for m,r,d in((m7,r7,d7),(m20,r20,d20),(m39,r39,d39)):
        if m and r*f0<SR*.45: y=y+A0*m*e(d)*np.sin(r*w)
    F=field(y0+on*y); v=np.diff(F,prepend=F[0])/f0*SR/6*os
    if os==2:
        X=np.fft.rfft(v); X=X[:n//1+1] if False else X[:n//2+1]; v=np.fft.irfft(X,n)/os
    return eqfilt(v) if eq else v
