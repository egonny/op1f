import sys,os; sys.path.insert(0,os.getcwd()); sys.argv=['x']
from demo5 import *; from scipy.optimize import least_squares
S2=88200; H=64/SR/8.686; VI=[int(round(v*127))*256 for v in VS]; VG=lambda v:.15+.85*v; LEVEL=.9
w=lambda f:2*np.pi*f
def bell(f,Q,g,T=SR):
    A=10**(g/40); t=np.tan(np.pi*f/T); k=1/(Q*A); a1=1/(1+t*(t+k)); return [a1,t*a1,t*t*a1,1,k*(A*A-1),0]
def low(f,Q,T=SR): t=np.tan(np.pi*f/T); k=1/Q; a1=1/(1+t*(t+k)); return [a1,t*a1,t*t*a1,0,0,1]
def high(f,Q,T=S2): t=np.tan(np.pi*f/T); k=1/Q; a1=1/(1+t*(t+k)); return [a1,t*a1,t*t*a1,1,-k,-1]
def resp(c,f):
    a1,a2,a3,m0,m1,m2=c; t=a2/a1; k=(1/a1-1-t*t)/t; s=1j*np.tan(np.pi*f/SR)/t; D=s*s+k*s+1; return m0+m1*s/D+m2/D
F=np.geomspace(32,15000,240); want=np.interp(np.log2(F),KN,EQ)-np.maximum(0,np.log2(F/8000))*24
BELLS=4
def secs(p): return [bell(np.exp(p[1+3*i]),np.exp(p[2+3*i]),p[3+3*i]) for i in range(4)]+[low(np.exp(p[13]),np.exp(p[14]))]
def rest(p): c=1-np.exp(-2*np.pi*np.exp(p[0])/SR); z=np.exp(-2j*np.pi*F/SR); w_=2*np.pi*F/S2; return (1-c/(1-(1-c)*z))*(16+18*np.cos(w_)-2*np.cos(3*w_))/32*np.cos(np.pi*F/S2)**2
db=lambda p:20*np.log10(abs(np.prod([resp(c,F) for c in secs(p)],0)*rest(p)))+p[15]
lo_=np.r_[np.log(12),np.ravel([[np.log(a),np.log(.25),-14] for a in(35,150,600,2500)]),np.log(5000),np.log(.4),-20]; hi_=np.r_[np.log(45),np.ravel([[np.log(a),np.log(2.5),18] for a in(180,900,3500,11000)]),np.log(16000),np.log(1.6),20]
p0=np.r_[np.log(20),np.ravel([[np.log(f),np.log(.7),0.] for f in(90,350,1500,5000)]),np.log(9500),np.log(.8),0]; fit=least_squares(lambda p:(db(p)-want)*np.where(F>9000,.4,1),p0,bounds=(lo_,hi_)); P=fit.x; print('EQ error dB rms %.2f max %.2f, up to 8k %.2f'%(np.sqrt(((db(P)-want)**2).mean()),abs(db(P)-want).max(),abs(db(P)-want)[F<8000].max()))
C=secs(P); HP=int(round((1-np.exp(-2*np.pi*np.exp(P[0])/SR))*32768)); g0=10**(P[15]/20)/4
o=[]; q15=lambda x:int(np.clip(round(x*32768),-32768,32767)); arr=lambda a:'{'+','.join(str(int(round(x))) for x in a)+'}'
o.append('#pragma once\nnamespace ridge {\nstruct Rod { unsigned ratio[13]; int turn[13][2]; int push[13][5], lose[13], rod[5], swing[5], pace[5], tick[5], gain[5], gain_down, tick_lose, side, lose_still, lose_loud; short bend[18]; };')
o.append(f'enum {{ RODS = 15, EQS = {len(C)}, DAMPED = {int(170*2/8.686/44100*2**20)}, DAMPED_ROD = {int(170*H*2**20)} }};'); o.append(f'enum {{ STILL = {HP} }};'); o.append('static const int EQ[EQS][4] = {'+','.join('{'+','.join(str(q15(x)) for x in c[:3])+','+str(q15(c[4]/8))+'}' for c in C)+'};')
u=(np.arange(256)+.5)/256; o.append('static const short PUSH[256] = '+arr(32767*np.sin(np.pi*u)**1.5)+';')
yy=np.arange(1025)/32-16; D1=(field(yy+1e-4)-field(yy-1e-4))/2e-4/32*2**28; F0=np.r_[0,np.cumsum((D1[1:]+D1[:-1])/2)]; o.append('static const int FIELD[2050] = '+arr(np.c_[F0,D1].ravel())+';')
o.append('static const int STRENGTH[5] = '+arr(VI)+', PER_STRENGTH[4] = '+arr([2**23/(b-a) for a,b in zip(VI,VI[1:])])+';'); o.append('static const int ROD_KEY[RODS] = '+arr(KEYS)+';')
o.append('static const unsigned KEY_ABOVE[12] = {'+','.join(str(int(2**32*440*2**((i+.5-69)/12)/88200))+'u' for i in range(12))+'};'); o.append('static const int SHIFT[25] = '+arr([16384*2**(-i/12) for i in range(-12,13)])+';')
r_=np.random.default_rng(1).uniform(-1,1,200000); d_=(r_[2:]-r_[:-2])/2; TN=((d_[1:]+d_[:-1])/2).std()
rows=[]
for k in KEYS:
    q=P5[k]; f0=440*2**((k-69)/12); fr=[(q['tr']*f0,q['td'],1),(q['br']*f0,q['bd'],1)]+[(FR[i],FD[i],0) for i in range(7)]+[(R7[k]*f0,q['d7'],1),(R20[k]*f0,q['d20'],1),(R39[k]*f0,q['d39'],1)]
    push=np.zeros((13,5)); rod=[];pace=[];sw=[];tick=[];G=[]
    for j,v in enumerate(VS):
        A0=Aat(q,v); hv=v**(q['mx']-1); fv=v**(q['fx']-1); amp=[q['th'],q['bar']*fv]+[q[f'f{i}']*fv for i in range(7)]+[q['m7']*hv,q['m20']*hv,q['m39']*hv]; T=q['tc']*(1.35-.5*v)/1000
        def gain(f,S,d=0):
            c=max(4,T*S); m=np.arange(int(np.ceil(c))); p=np.sin(np.pi*np.minimum(m/c+.5/256,1))**1.5; p[m/c>=1]=0; Z=abs((p*np.exp(-2j*np.pi*f/S*m+(d/8.686)*m/S)).sum()); return np.cos(np.pi*f/S)/max(Z,.12*p.sum())
        rod.append(A0*gain(f0,S2)*2**26); sw.append(A0*2**26); pace.append(65536*256/max(4,T*S2))
        for i,(f,d,_) in enumerate(fr): push[i,j]=amp[i]*A0*gain(f,SR/4 if 2<=i<9 else SR,d)*2**26 if f<SR*.45 and amp[i]>2e-6 else 0
        x=voice5(f0,int(.4*SR),q,v,(R7[k],R20[k],R39[k]),-q['pull'] if k<59 else 0,tune(k),os=2); norm=LV(k,v)/rms(x)/VG(v)*LEVEL*g0; kv=v**q['kx']
        push[12,j]=q['sg']*q['kn']*kv*norm*2**26*np.cos(np.pi*q['kf']/SR); tick.append(q['nz']*kv*norm*2**26/TN); G.append(S2/6/f0*norm/4)
    dn=0
    while max(G)*512*2**(dn+1)<=32767: dn+=1
    if max(G)*512>32767: print('gain too big',k,max(G))
    ce=lambda A:(np.interp(np.log(max(A,.02)),np.log(HA),Hc(q['y0']))*-q['pull']+tune(k)) if k<59 else 0
    ratio=[f/f0*65536 if z else 0 for f,_,z in fr]+[0]; turn=[]
    for f in [0 if z else f*4 for f,_,z in fr]+[q['kf']]:
        e=2*np.sin(np.pi*f/SR); d=0
        while 0<e<1 and d<14: e*=2; d+=1
        turn.append([min(32767,round(e*2**14)),d])
    lose=[min(31000,d*2/8.686/44100*2**20*(4 if 2<=i<9 else 1)) for i,(_,d,_) in enumerate(fr)]+[min(31000,q['kd']*2/8.686/44100*2**20)]
    un=lambda a:'{'+','.join(str(int(round(x)))+'u' for x in a)+'}'
    rows.append('{'+','.join([un(ratio),'{'+','.join(arr(x) for x in turn)+'}','{'+','.join(arr(p) for p in push)+'}',arr(lose),arr(rod),arr(sw),arr(pace),arr(tick),arr(np.array(G)*512*2**dn),str(dn),str(q15(1-np.exp(-1/(q['nd']*44.1)))),str(int(q['y0']*2**26)),str(int(round(q['d0']*H*2**20))),str(int(min(32767,round(q['c']*H*2**22)))) ,arr([(2**(ce(2.**(c-11))/1200)-1)*2**20 for c in range(18)])])+'}')
o.append('static const Rod ROD[RODS] = {\n'+',\n'.join(rows)+'};\n}'); open('dev/ridge_rods.h','w').write('\n'.join(o)); print('baked')
print('EQ gains',np.round(P,2),'bell m1',[round(c[4]/8,3) for c in C])
