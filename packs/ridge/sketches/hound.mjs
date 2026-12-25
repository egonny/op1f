import {C,lerp,cl,f,TAU,RAD,FPS,FR,LOOP,EV,rng,text,pts,path,dot,ring} from './lib.mjs';
export const YEARS=[65,73,79,84], GY=192, GREEN='#5a826c', GREENL='#35503f';
// a dog is a few round bones; its outline is one line drawn round all of them
export const BREEDS=[
  {hip:[147,164,26],chest:[204,132,25],kn:1.2,waist:[.5,-4.2,20.5,-2.4],tg:.97,neck:[227,93],nr:15,skull:[8,-15,20],snout:[43,-4,10.5],eye:[22,-18],ear:{at:[-9,-20],len:29,w:10,rest:14,soft:1},leg:11,thigh:15,tail:40,fringe:1},
  {hip:[150,167,23],chest:[206,121,22],waist:[.5,-3.7,17.5,-3.1],neck:[227,80],nr:13.5,skull:[8,-14,20],snout:[47,-5,9.5],eye:[21,-20],ear:{at:[-2,-27],len:35,w:11.5,rest:14,soft:1},leg:7.5,thigh:17,tail:52},
  {hip:[155,170,20],chest:[208,113,22],waist:[.45,-3.2,16,-3.4],ruff:[219,108,15],neck:[228,72],nr:15,skull:[7,-13,18.5],snout:[52,-4,7],eye:[20,-18],ear:{at:[-4,-26],len:30,w:9,rest:172,soft:0},leg:7,thigh:18,tail:50,bush:1},
  {hip:[156,168,21],chest:[206,118,23],kn:1.4,waist:[.5,-3.6,17.5,-2.9],cuff:2,tg:.86,neck:[226,80],nr:12.5,skull:[4,-16,14.5],snout:[46,-4,9],eye:[22,-15.5],ear:{at:[-9,-30]},leg:7.5,thigh:17,tail:35,brick:1},
];
// temperament. tilt: how the head is carried. up: how far a bark throws it back, out: how far it lunges. gap: jaw. hold, rel: how long the mouth stays open, how fast it shuts
export const MOOD=[
  {tilt:-1,up:26,out:1,gap:31,hold:.2,rel:6},    // '65 a mop-top: you only see its eyes when it barks
  {tilt:-2,up:15,out:3,gap:33,hold:.11,rel:8},   // '73 is happy to see you
  {tilt:0,up:9,out:9,gap:33,hold:.06,rel:13},    // '79 stands guard: one clean snap
  {tilt:0,up:17,out:6,gap:35,hold:.1,rel:10},   // '84 a schnauzer: a gruff little gentleman
];
// the mouth at rest: corner, sag, front. rest: how far ajar. A bark draws the corner forward and rounds it, as a dog does
export const LIPS=[
  {k:[26,1],q:[35,9],f:[50,2],rest:0},
  {k:[24,-1],q:[34,9],f:[53,0],rest:9},
  {k:[33,3],q:[44,3],f:[56,0],rest:0},
  {k:[25,5],q:[40,0],f:[54,3],rest:0},
];
const seg=(x,y,a,b)=>{const dx=b[0]-a[0],dy=b[1]-a[1],L=dx*dx+dy*dy||1,h=cl(((x-a[0])*dx+(y-a[1])*dy)/L);return Math.hypot(x-a[0]-dx*h,y-a[1]-dy*h)-lerp(a[2],b[2],h);};
const smin=(a,b,k)=>{const h=Math.max(k-Math.abs(a-b),0)/k;return Math.min(a,b)-h*h*k*.25;};
function outline(bones,x0,y0,x1,y1,H=3){ const W=Math.ceil((x1-x0)/H)+1,N=Math.ceil((y1-y0)/H)+1,v=new Float64Array(W*N); for(let j=0;j<N;j++)for(let i=0;i<W;i++){let d=99;for(const b of bones)d=smin(d,seg(x0+i*H,y0+j*H,b[0],b[1]),b[2]||9);v[j*W+i]=d;}
  const next=new Map(),P=new Map(); const ed=(i,j,h)=>{const a=v[j*W+i],b=h?v[j*W+i+1]:v[(j+1)*W+i],t=a/(a-b),k=(j*W+i)*2+h;P.set(k,h?[x0+(i+t)*H,y0+j*H]:[x0+i*H,y0+(j+t)*H]);return k;};
  for(let j=0;j<N-1;j++)for(let i=0;i<W-1;i++){const a=v[j*W+i]<0,b=v[j*W+i+1]<0,c=v[(j+1)*W+i+1]<0,d=v[(j+1)*W+i]<0,m=a|b<<1|c<<2|d<<3;if(!m||m==15)continue;const T=()=>ed(i,j,1),R=()=>ed(i+1,j,0),B=()=>ed(i,j+1,1),L=()=>ed(i,j,0);
    const go=(p,q)=>next.set(p,q); ({1:()=>go(L(),T()),2:()=>go(T(),R()),3:()=>go(L(),R()),4:()=>go(R(),B()),5:()=>{go(L(),T());go(R(),B());},6:()=>go(T(),B()),7:()=>go(L(),B()),8:()=>go(B(),L()),9:()=>go(B(),T()),10:()=>{go(T(),R());go(B(),L());},11:()=>go(B(),R()),12:()=>go(R(),L()),13:()=>go(R(),T()),14:()=>go(T(),L())})[m]();}
  let best=[]; const seen=new Set(); for(const s of next.keys()){if(seen.has(s))continue;const q=[];let k=s;while(k!==undefined&&!seen.has(k)){seen.add(k);q.push(P.get(k));k=next.get(k);}if(q.length>best.length)best=q;} return best; }
function even(q,n,from){ let bi=0,bd=1e9;q.forEach((p,i)=>{const d=Math.hypot(p[0]-from[0],p[1]-from[1]);if(d<bd){bd=d;bi=i;}});q=[...q.slice(bi),...q.slice(0,bi),q[bi]];const L=[0];for(let i=1;i<q.length;i++)L.push(L[i-1]+Math.hypot(q[i][0]-q[i-1][0],q[i][1]-q[i-1][1]));const o=[];let j=0;for(let i=0;i<n;i++){const t=L[L.length-1]*i/n;while(L[j+1]<t)j++;const h=(t-L[j])/(L[j+1]-L[j]||1);o.push([lerp(q[j][0],q[j+1][0],h),lerp(q[j][1],q[j+1][1],h)]);}return o; }
const smooth=q=>{const m=(a,b)=>[(a[0]+b[0])/2,(a[1]+b[1])/2],n=q.length;let s=m(q[n-1],q[0]),d=`M${f(s[0])} ${f(s[1])}`;for(let i=0;i<n;i++){const e=m(q[i],q[(i+1)%n]);d+=`Q${f(q[i][0])} ${f(q[i][1])} ${f(e[0])} ${f(e[1])}`;}return d+'Z';};
// fuzz: the outline swells into round puffs, like a cloud's
function puffs(q,n,amp,ph=0){ const M=q.length,N=q.map((c,i)=>{const a=q[(i+M-5)%M],b=q[(i+5)%M],L=Math.hypot(b[0]-a[0],b[1]-a[1])||1;return[(b[1]-a[1])/L,-(b[0]-a[0])/L];}); let A=0;for(let i=0;i<M;i++){const a=q[i],b=q[(i+1)%M];A+=a[0]*b[1]-b[0]*a[1];} const sg=A>0?1:-1;
  return pts(q.map((c,i)=>{const h=amp(c[0],c[1])*Math.pow(Math.abs(Math.sin(Math.PI*(i*n/M+ph))),.7)*sg;return[c[0]+N[i][0]*h,c[1]+N[i][1]*h];}),true); }
const pom=(x,y,r,n,a,h)=>{const q=[];for(let i=0;i<=72;i++){const g=i/72*TAU,z=r+h*Math.pow(Math.abs(Math.sin(g*n/2)),.7);q.push([x+Math.cos(g+a)*z,y+Math.sin(g+a)*z]);}return pts(q,true);};

// where the curls sit, worked out once per breed: inside the body, clear of the haunch line, the bell and each other
const CURL={};
function curls(m,h,a,b,bell){ if(CURL[m])return CURL[m]; const arc=Array.from({length:21},(_,i)=>{const t=i/20,u=1-t;return[0,1].map(n=>u*u*u*h[0][n]+3*u*u*t*h[1][n]+3*u*t*t*h[2][n]+t*t*t*h[3][n]);}),out=[];
  for(const [u,v] of [[.5,-.45],[.78,-.3],[.68,.25],[.95,.3],[.32,-.6],[.9,-.1],[.6,-.1],[1.05,.65],[.45,-.2],[.8,.55]]){ if(out.length>3)break; const R=lerp(a[2],b[2],Math.min(1,u)),x=lerp(a[0],b[0],u),y=lerp(a[1],b[1],u)+v*R*1.1; const Q=[[x-5.5,y],[x,y+3.5],[x+5.5,y]];
    if(Q.some(q=>seg(q[0],q[1],[...a],[...b])>-4||arc.some(c=>Math.hypot(c[0]-q[0],c[1]-q[1])<7||(Math.abs(c[0]-q[0])<4&&q[1]>c[1]-7))||Math.hypot(q[0]-bell[0],q[1]-bell[1])<17))continue; if(out.some(o=>Math.hypot(lerp(a[0],b[0],o[0])-x,lerp(a[1],b[1],o[0])+o[1]-y)<15))continue; out.push([u,v*R*1.1]); }
  return CURL[m]=out; }

export function hound(p){ let la=0,lva=0,lb=0,lvb=0,late=0,lateV=0,turn=0; const HOP=[.55,1,.8,1.1]; let up=0,uv=0,hd=4,hb=4,hv=0,th=0,tv=0,hx=0,op=0,hold=0,jaw=0,bl=0,bv=0,ex=0,ea=0,ev=0,wp=0,gust=0,sx=0,sv=0,blink=0,look=0; const waves=[],HOME=[392,GY-8],bird={x:392,y:GY-8,vx:0,vy:0,fl:0,puff:0,face:-1}, grass=[]; const R=rng(21); for(let i=0;i<26;i++){const x=34+i*16.6+R()*9;grass.push({x,h:4+R()*6,b:0,v:0});}
  const mouth=()=>{const B=BREEDS[p.model],a=hd*RAD,c=Math.cos(a),s=Math.sin(a),q=[B.snout[0]+4,B.snout[1]+9];return[B.neck[0]+sx+hx+q[0]*c-q[1]*s,B.neck[1]-up+q[0]*s+q[1]*c];};
  return { hit(k,s){ const e=s*(.35+.65*p.bark); {const z=(.35+.65*s)*(.62+.38*p.bark);if(z>=jaw){jaw=z;hold=MOOD[p.model].hold*(.5+.5*s);}} ex=Math.max(ex,s); const hop=HOP[p.model]; uv+=(36+120*p.bark)*s*hop; {const z=(30+250*p.bark)*s*hop; if(la<2.5&&lb<2.5){turn=1-turn; if(turn)lva+=z;else lvb+=z; if(z>150){late=.13;lateV=z*.55;}}} sv-=(20+70*p.bark)*s; ev+=(500+900*p.bark)*s; bv+=(k%2?-1:1)*15*s; look=lerp(9,-9,k/23); if(!waves.some(w=>w.a<.09)) waves.push({a:0,v:s,k,e,hit:0}); },
    step(dt,t){ const P=!!p.perch; const Q=MOOD[p.model]; if(hold>0)hold-=dt;else jaw*=Math.exp(-dt*Q.rel); op+=(jaw-op)*(1-Math.exp(-dt*(jaw>op?42:30))); tv+=dt*(520*(-Q.up*op-th)-34*tv);th+=dt*tv; hx=Q.out*Math.max(0,-th/Q.up); ex*=Math.exp(-dt*1.3); blink=(t%2.4)<.11?1:0;
      uv+=dt*(-240*up-11*uv);up+=dt*uv; if(late>0&&(late-=dt)<=0){if(turn)lvb+=lateV;else lva+=lateV;} lva+=dt*(-150*la-12*lva);la+=dt*lva;lvb+=dt*(-150*lb-12*lvb);lb+=dt*lvb; if(la<0){la=0;lva=0;} if(lb<0){lb=0;lvb=0;} sv+=dt*(-200*sx-12*sv);sx+=dt*sv; const m=mouth();
      const by=cl((bird.y-HOME[1])/90,-1,0); let want=(P?-13:lerp(9+by*34,look,Math.min(.6,ex)))+Q.tilt; hv+=dt*(120*(want-hb)-13*hv);hb+=dt*hv;hd=hb+th;
      ev+=dt*(-170*ea-7*ev-hv*4-tv*1.6-uv*1.5);ea+=dt*ev; ea=cl(ea,-40,150); bv+=dt*(-150*bl-2.8*bv-hv*.04-uv*.02);bl+=dt*bv; if(p.sway>.02)wp+=dt*(1.25+3.3*p.sway);
      gust*=Math.exp(-dt*5);
      for(const w of waves){const r0=w.r||0;w.a+=dt;w.r=12+(38+p.bark*76)*(1-Math.exp(-w.a*2.6));const L=w.life=.55+p.bark*.6,str=w.v*(.12+p.bark)*Math.max(0,1-w.a/L*.4);
        for(const g of grass){const d=g.x-m[0];if(d>0&&d>r0&&d<=w.r)g.v+=str*26;} const d=Math.hypot(bird.x-m[0],bird.y-m[1]);
        if(!w.hit&&(P?w.a>.02:w.r>=Math.min(d-48,34+p.bark*60))&&str>.05){w.hit=1;bird.puff=1;if(str>.3||P){bird.vy=-(50+110*(.35+.65*w.k/23))*(.45+str);bird.vx+=60*str+(P?150:0);bird.fl=1;}}}
      while(waves.length&&waves[0].a>1.2)waves.shift();
      for(const g of grass){g.v+=dt*(-90*g.b-4.5*g.v);g.b+=dt*g.v;}
      bird.puff*=Math.exp(-dt*3.5); const T=P&&!waves.length?headTop():HOME; const far=Math.hypot(T[0]-bird.x,T[1]-bird.y); if(P&&far>4&&!waves.length)bird.fl=1;
      if(bird.fl){ if(P&&!waves.length){bird.vx+=dt*((T[0]-bird.x)*9-bird.vx*4.2);bird.vy+=dt*((T[1]-26*cl(far/80)-bird.y)*11-bird.vy*4.6);bird.face=T[0]<bird.x?-1:1;if(far<3){bird.fl=0;bird.face=1;}}
        else{bird.vx+=dt*((HOME[0]-bird.x)*5-bird.vx*2.6);bird.vy+=dt*(bird.vy<0?260:190-bird.vy*1.3);bird.face=-1;} if(bird.y<84&&bird.vy<0&&!(P&&!waves.length))bird.vy*=Math.exp(-dt*16);if(bird.x>418&&bird.vx>0)bird.vx*=Math.exp(-dt*14);bird.x+=bird.vx*dt;bird.y+=bird.vy*dt;if(!P&&bird.y>=HOME[1]){bird.y=HOME[1];bird.vy=0;bird.fl=0;} }
      else if(P){[bird.x,bird.y]=T;bird.vx=bird.vy=0;} else bird.x+=(HOME[0]-bird.x)*dt*2; },
    draw(t){ return draw(t); } };
  function H(q){const B=BREEDS[p.model],a=hd*RAD,c=Math.cos(a),s=Math.sin(a);return[B.neck[0]+sx+hx+q[0]*c-q[1]*s,B.neck[1]-up+q[0]*s+q[1]*c];}
  function headTop(){const B=BREEDS[p.model],q=H([B.skull[0]+3,B.skull[1]-B.skull[2]-8-(p.fuzz>.4?(p.fuzz-.4)*8:0)]);return q;}
  function draw(t){ let o=''; const B=BREEDS[p.model],Z=p.fuzz,col=C.blue,dim=C.blueL; const wg=Math.min(1,p.sway*2.2)*Math.sin(TAU*wp), hipx=B.hip[0]+wg*2.2*p.sway,hipy=GY-B.hip[2]-1-Z*5.5, cx=B.chest[0]+sx*.7,cy=B.chest[1]-up*.8+Math.sin(TAU*t/LOOP*2+.6)*.7;
    // grass, and the ground
    o+=path(`M34 ${GY}H446`,GREENL,2); for(const g of grass){const x=g.x;for(const s of [-1,1])o+=path(`M${f(x+s)} ${GY}Q${f(x+s*1.5+g.b*.4)} ${f(GY-g.h*.6)} ${f(x+s*3+g.b*1.5)} ${f(GY-g.h*(1-Math.min(.6,Math.abs(g.b)*.03))-(s>0?2:0))}`,GREEN,1.4);}
    const foot=GY-B.leg*.8, lf=la*1.5, lg=lb*1.5; // a lifted paw folds: the knee comes forward, the paw hangs under it
    const joints=(dx,z)=>{const fy=foot-z,ky=(cy+8+foot)/2+6-z*.75;return[[cx+3+dx,cy+8],[cx+6+dx+z*.75,ky],[cx+5+dx+z*.42,fy],[cx+12+dx+z*.36,fy+.5+z*.22]];};
    const leg=()=>{const q=joints(0,lf);return[[[...q[0],B.leg+3],[...q[1],B.leg]],[[...q[1],B.leg],[...q[2],B.leg*.8+(B.cuff||0)]],[[...q[2],B.leg*.8+(B.cuff||0)*.6],[...q[3],B.leg*.75]]];};
    const pr=B.leg*.5+1.8,px=B.chest[0]+6-B.leg-(B.cuff||0)-9-pr,kr=B.hip[2]*.5,kx=px-1-kr,ky=GY-B.hip[2]*(B.kn||1.52),hx0=px-23,kR=kr+Z*2.5, back=()=>[[[hipx,hipy,B.hip[2]*.95],[kx,ky,kR]],[[kx-kr*.25,ky+kr*.3,kr*.8],[hx0+2,GY-B.leg*.85-1,B.leg*.85]],[[hx0,GY-pr,pr],[px,GY-pr,pr]]];
    for(const [c,e] of [[dim,1],[C.bg,-1]])o+=path(pts([[kx+7,ky+2],[hx0+13,GY-9]]),c,kr*1.6+e*2)+path(pts([[hx0+12,GY-pr-1],[px+10,GY-pr-1]]),c,pr*2-1+e*2);
    {const q=joints(14,lg);q[0][1]+=6;for(const [c,w] of [[dim,B.leg*1.6+2],[C.bg,B.leg*1.6-2]])o+=path(pts(q),c,w);}
    // the tail
    const tl=[];let x=hipx-B.hip[2]*(B.brick?1:.8)-Z*5.5,y=GY-B.hip[2]*.6,g=-Math.PI*(B.tg||.91);const n=12; for(let i=0;i<=n;i++){tl.push([x,y]);g+=(.035+wg*.04)*(1+i*.12);x+=Math.cos(g)*B.tail/n;y+=Math.sin(g)*B.tail/n;} if(B.bush)o+=path(pts(tl.slice(2)),C.greyL,11)+path(pts(tl.slice(2)),C.bg,7); o+=path(pts(tl),C.grey,B.bush?2.6:4.4); if(p.sway>.5&&Math.abs(wg)>.75){const e=tl[n],sg=Math.sign(wg);o+=path(`M${f(e[0]-sg*5)} ${f(e[1]-9)}q${f(-sg*5)} 3 ${f(-sg*7)} 9`,C.grey,1.6,{o:.6});}
    if(Z>.3){const e=tl[n],Y=(Z-.3)/.7;o+=path(pom(e[0],e[1],2.4+Y*6,7,wg*.8,.4+Y*1.9),C.blue,2,{fill:C.bg})+path(pom(e[0],e[1],2.4+Y*6,7,wg*.8,.4+Y*1.9),'',0,{fill:C.blueL,o:.5*Z});}
    // mouth: worked out here, drawn on the face
    const Lp=LIPS[p.model],M4=MOOD[p.model],hg=[12,B.snout[1]+2],J=(Lp.rest*(1-Math.min(1,op*2))+op*M4.gap)*RAD, turnBy=([x,y],g)=>{const a=x-hg[0],b=y-hg[1],c=Math.cos(g),n=Math.sin(g);return[hg[0]+a*c-b*n,hg[1]+a*n+b*c];}, sw=q=>H(turnBy(q,J));
    const jr=B.snout[2]*.36+1.2,fx=Lp.f[0]-3,jawB=[[...sw([Math.min(24,Lp.k[0]+3),Lp.k[1]*.4+Lp.f[1]*.6+jr*.4]),jr],[...sw([fx-jr,Lp.f[1]+jr]),jr],9];
    // body
    const nk=[B.neck[0]+sx+hx,B.neck[1]-up,B.nr],sk=H(B.skull),sn=H(B.snout),fat=Z*(5.1+Math.min(2,Math.abs(uv)*.02)),bones=[...(B.waist?(()=>{const w=[lerp(hipx,cx,B.waist[0])+B.waist[3],lerp(hipy,cy,B.waist[0])+B.waist[1],B.waist[2]+fat];return[[[hipx,hipy,B.hip[2]+fat],w,2],[w,[cx,cy,B.chest[2]+fat],2]];})():[[[hipx,hipy,B.hip[2]+fat],[cx,cy,B.chest[2]+fat],10]]),...(B.ruff?[[[cx,cy,B.chest[2]*.8+fat],[B.ruff[0]+sx,B.ruff[1]-up*.8,B.ruff[2]+fat],12]]:[]),[[cx+6,cy-6,B.chest[2]*.74+fat],[nk[0],nk[1],nk[2]+fat*.6],12],...(Z>.02?[[[...H([B.skull[0]-3,B.skull[1]-7]),B.skull[2]*(.6+.36*Z)],[...H([B.skull[0]+3,B.skull[1]-8]),B.skull[2]*(.6+.36*Z)],6]]:[]),...(B.brick?[[nk,[...H([-1,-14]),12.5],9],[[...H([-3,-17]),13.5],[...H([15,-18]),12.5],6],[[...H([12,-8]),11],[...H([46,-5]),8],5]]:[[nk,[...sk,B.skull[2]*.86],10],[[...sk,B.skull[2]],[...sk,B.skull[2]],8],[[...H([B.skull[0]+4,B.skull[1]+4]),B.skull[2]*.72],[...H([B.snout[0],B.snout[1]-B.snout[2]*.12]),B.snout[2]*.88],B.egg?16:12]]),...(B.egg?[[[...H(B.skull),B.skull[2]*.95],[...H(B.egg),B.egg[2]],10],[[...H(B.egg),B.egg[2]],[...H([B.snout[0],B.snout[1]-1]),B.snout[2]*.9],10]]:[]),...(B.flew?[[[...H([B.flew[0]-6,B.flew[1]-1]),B.flew[2]],[...H(B.flew),B.flew[2]],6]]:[]),...leg(0).map(b=>[...b,7]),...back(0).map((b,i)=>[...b,[7,4,2.5][i]]),jawB,...[0,.5].map(u=>[[...H(turnBy([Lp.k[0]*.5+Lp.f[0]*.5-13,Lp.f[1]-2],J*u)),7],[...H(turnBy([Lp.k[0]*.5+Lp.f[0]*.5-13,Lp.f[1]+1],J*(u+.5))),7],6])];
    const q=even(outline(bones,60,4,320,204),330,H([B.snout[0]+B.snout[2],B.snout[1]]));
    const amp=(mx,my)=>Z*3.7*cl((Math.hypot(mx-sn[0],my-sn[1])-B.snout[2]-14)/12)*cl(((mx<hipx+B.hip[2]*.6?GY-6:GY-34-lf*.6)-my)/14);
    const dd=Z<.02?smooth(q):puffs(q,34,amp); o+=path(dd,'',0,{fill:C.bg}); if(Z>.02)o+=path(dd,'',0,{fill:C.blueL,o:.5*Z}); o+=path(dd,col,2);
    // a line or two inside: shoulder, thigh, and locks once there are any
    const hq=[[kx-kr*2.05,ky+kr*.1],[kx-kr*1.45,ky-kr*1.15],[kx+kr*.45,ky-kr*1.75],[kx+kR*.95,ky-kR*.22]]; o+=path(`M${pts([hq[0]]).slice(1)}C${hq.slice(1).map(q=>q.map(f).join(' ')).join(' ')}`,col,1.9);
    // curls: only on the flank and shoulder, never on the haunch
    if(Z>.25){const k=cl((Z-.25)/.3);for(const [x,y] of curls(p.model,hq,[hipx,hipy,B.hip[2]],[cx,cy,B.chest[2]],[lerp(nk[0],cx+6,.42)+4,lerp(nk[1],cy-6,.42)+14]))o+=path(`M${f(lerp(hipx,cx,x)-5.5)} ${f(lerp(hipy,cy,x)+y)}q5.5 6.5 11 0`,col,1.8,{o:.75*k});}
    // face
    if(B.patch){const e=H(B.eye);o+=`<ellipse cx="${f(e[0]-1)}" cy="${f(e[1]+1)}" rx="11" ry="9" fill="${C.blueL}" transform="rotate(${f(hd-20)} ${f(e[0])} ${f(e[1])})"/>`;}
    // the eye answers the bark: '65 wakes up, '73 squeezes shut, '79 narrows, '84 goes wide
    {const M=p.model,e=H(B.eye),g=hd*RAD,arc=b=>{const q=[[-4.5,-b*.25],[0,b],[4.5,-b*.25]].map(([x,y])=>H([B.eye[0]+x,B.eye[1]+y]).map(f).join(' '));return path(`M${q[0]}Q${q[1]} ${q[2]}`,C.pale,2.2);};
      if(M==0)o+=dot(e[0],e[1],3.4,C.pale); else if(M==1)o+=blink||op>.5?arc(-5):dot(e[0],e[1],3.2,C.pale);
      else if(M==2)o+=blink?arc(1):`<ellipse cx="${f(e[0])}" cy="${f(e[1])}" rx="3.8" ry="${f(lerp(2.9,1.6,cl(op*1.5)))}" fill="${C.pale}" transform="rotate(${f(hd+14)} ${f(e[0])} ${f(e[1])})"/>`; else o+=blink?arc(1):dot(e[0],e[1],3.2,C.pale);}
    if(B.brick){ const lag=cl(ea*.1,-5,10)*RAD,qa=(x,y)=>H([x,y]).map(f).join(' '),qb=(x,y)=>H(turnBy([x,y],J+lag*Math.min(1,Math.max(0,y)/14))).map(f).join(' ');
      if(J>.03)o+=path(`M${qa(27,2)}L${qa(53,2)}L${qb(52,4)}L${qb(27,6)}Z`,'',0,{fill:'#4a1812'})+path(`M${qb(29,6)}C${qb(30,-8)} ${qb(44,-7)} ${qb(48,6)}Z`,'',0,{fill:C.red});
      // one mass of hair: both halves are lined first and filled after, so there is no seam until the mouth opens
      const hair=[`M${qb(27,2)}L${qb(51,4)}Q${qb(55,8)} ${qb(52,13)}Q${qb(49,19)} ${qb(42,16)}Q${qb(36,17)} ${qb(33,12)}Q${qb(27,10)} ${qb(27,2)}Z`,`M${qa(29,-10)}Q${qa(41,-12)} ${qa(52,-7)}Q${qa(58,-2)} ${qa(54,4)}Q${qa(41,2)} ${qa(30,5)}Q${qa(24,4)} ${qa(25,-2)}Q${qa(25,-8)} ${qa(29,-10)}Z`];
      for(const h of hair)o+=path(h,col,4); for(const h of hair)o+=path(h,'',0,{fill:C.bg})+path(h,'',0,{fill:C.blueL}); if(op<.1)o+=path(`M${qa(54,4)}Q${qa(45,2)} ${qa(35,4)}`,col,2);
    } else {const quad=(a,b,c)=>Array.from({length:15},(_,i)=>{const t=i/14,u=1-t;return[0,1].map(n=>u*u*a[n]+2*u*t*b[n]+t*t*c[n]);}),m=cl(op*1.6),e=m*m*(3-2*m), mix=(A,B)=>A.map((a,i)=>[lerp(a[0],B[i][0],e),lerp(a[1],B[i][1],e)]);
      const K=[lerp(Lp.k[0],Lp.f[0],p.model==2?-.05:.1)+1,Lp.f[1]+3],S=H(turnBy([K[0]-2,K[1]],J*.5)),F2=[Lp.f[0]-3,Lp.f[1]+1], rest=quad(Lp.k,Lp.q,Lp.f),restD=quad(Lp.k,Lp.q,[fx-1,Lp.f[1]+.5]);
      const U=mix(rest.map(H),quad(S,H([K[0]+1,K[1]-1]),H(F2))),D=mix(restD.map(q=>H(turnBy([lerp(Lp.k[0],q[0],1),q[1]],J*cl((q[0]-Lp.k[0])/14)))),quad(S,sw([K[0]+2,K[1]+1]),sw([fx-2.5,Lp.f[1]+1.5])));
      if(J>.03){ o+=path(pts([...U,...D.slice().reverse()],true),'',0,{fill:'#4a1812'});
        const T=[];for(let i=1;i<=13;i++){const v=(i-1)/12,h=lerp(.95,.56,e)*Math.pow(Math.sin(Math.PI*Math.min(1,.12+v*.88)),.55);T.push([lerp(D[i][0],U[i][0],h),lerp(D[i][1],U[i][1],h)]);} o+=path(pts([...T,...D.slice(1,14).reverse()],true),'',0,{fill:C.red}); }
      o+=path(pts(U),col,2)+(J>.03?path(pts(D),col,2):'');}
    const ns=H([B.snout[0]+B.snout[2]*.62,B.snout[1]-B.snout[2]*.62]); o+=`<ellipse cx="${f(ns[0])}" cy="${f(ns[1])}" rx="6" ry="4.8" fill="${C.pale}" transform="rotate(${f(hd+18)} ${f(ns[0])} ${f(ns[1])})"/>`;
    if(B.fringe){const w=cl(ea*.4+op*24,-5,46),pv=[0,-32],g=-w*RAD,c=Math.cos(g),n=Math.sin(g),q=(x,y)=>H([pv[0]+(x-pv[0])*c-(y-pv[1])*n,pv[1]+(x-pv[0])*n+(y-pv[1])*c]).map(f).join(' ');
      o+=path(`M${q(-7,-31)}C${q(2,-46)} ${q(30,-42)} ${q(35,-19)}Q${q(38,-6)} ${q(27,-9)}Q${q(20,-3)} ${q(13,-11)}Q${q(4,-10)} ${q(3,-20)}Q${q(-4,-22)} ${q(-7,-31)}Z`,col,2,{fill:C.blueL})+path(`M${q(27,-9)}Q${q(27,-20)} ${q(19,-27)}`,col,1.8);}
    if(B.brick){const w=cl(op*9,0,9)*RAD,c=Math.cos(-w),n=Math.sin(-w),q=(x,y)=>H([13+(x-13)*c-(y+29)*n,-29+(x-13)*n+(y+29)*c]).map(f).join(' '); o+=path(`M${q(12,-30.5)}Q${q(25,-32.5)} ${q(33,-27)}Q${q(38,-23)} ${q(36,-19)}Q${q(29,-25)} ${q(21,-25)}Q${q(15,-26)} ${q(12,-30.5)}Z`,col,2,{fill:C.blueL});}
    // collar and bell, as they were
    const na=[lerp(nk[0],cx+6,.42),lerp(nk[1],cy-6,.42)],nx=B.nr+3.5; o+=path(`M${f(na[0]-nx)} ${f(na[1]-6)}Q${f(na[0]+2)} ${f(na[1]+9)} ${f(na[0]+nx+1)} ${f(na[1]+4)}`,C.ochre,4.5);
    const r=5+p.bell*8,bx=na[0]+4,byy=na[1]+6; o+=`<g transform="rotate(${f(bl*60)} ${f(bx)} ${f(byy-2)}) translate(${f(bx)} ${f(byy)})">`+path(`M${-r} ${f(r*1.7)}C${f(-r*.7)} ${r} ${f(-r*.8)} 0 0 0C${f(r*.8)} 0 ${f(r*.7)} ${r} ${r} ${f(r*1.7)}Z`,C.ochre,2,{fill:C.ochreL})+dot(0,r*1.7+2.4,2.6,C.ochre)+'</g>';
    if(ex>.35)for(const s of [-1,1])o+=path(`M${f(bx+s*(r+6))} ${f(byy+r-3)}q${s*4} 5 0 10`,C.ochre,1.8,{o:cl((ex-.3)*2)});
    if(B.brick){const w=cl(ea*.45,-7,42)*RAD,c=Math.cos(w),n=Math.sin(w),q=(x,y)=>H([-4+(x+4)*c-(y+31)*n,-31+(x+4)*n+(y+31)*c]).map(f).join(' '); o+=path(`M${q(-13,-28)}Q${q(-3,-36)} ${q(8,-31)}Q${q(10,-18)} ${q(4,-7)}Q${q(1,-4)} ${q(-2,-8)}Q${q(-11,-17)} ${q(-13,-28)}Z`,col,2,{fill:C.blueL});}
    else {
    // ear: hangs from the head and flies up with a bark
    const E=B.ear,er=H(E.at),swing=E.fold?cl(ea*.55,-7,60):E.soft?ea:cl(ea*.25,-10,16),A=(E.rest+swing+(E.soft?0:hd))*RAD,l=E.len*(1+(E.soft?Math.abs(ev)*.0002:0)),w=E.w; const ep=(a,b)=>[er[0]-Math.sin(A)*a+Math.cos(A)*b,er[1]+Math.cos(A)*a+Math.sin(A)*b],P=(a,b)=>ep(a,b).map(f).join(' ');
    const earD=E.soft?`M${P(-1,-w*.35)}C${P(l*.3,-w*1.05)} ${P(l*.95,-w*1.15)} ${P(l,0)}C${P(l*.98,w*.95)} ${P(l*.4,w*.8)} ${P(-1,w*.7)}`:`M${P(-4,-w)}Q${P(l*.5,-w*.95)} ${P(l,0)}Q${P(l*.5,w*.9)} ${P(-4,w)}`; if(!E.soft)o+=path(earD,dim,2,{fill:C.bg,tr:'translate(9 -1.5)'});
    o+=path(earD,col,2,{fill:C.blueL});
    }
    // the bark: crescents, one small one when gentle, three big ones when not
    const m=mouth(); for(const w of waves){const u=w.a/(w.life||1);if(u>=1)continue; const cnt=p.bark<.25?1:p.bark<.6?2:3; for(let c=0;c<cnt;c++){const rr=w.r-c*(10+p.bark*7);if(rr<13)continue; const sp=.34+p.bark*.16,a0=(hd+10)*RAD,th=(2+7.5*p.bark*w.v)*(1-c*.25)*(1-u*.75),I=[],O=[];
      for(let i=0;i<=20;i++){const v=i/10-1,g=a0+v*sp,z=th*(1-v*v);O.push([m[0]+Math.cos(g)*(rr+z*.5),m[1]+Math.sin(g)*(rr+z*.5)]);I.unshift([m[0]+Math.cos(g)*(rr-z*.5),m[1]+Math.sin(g)*(rr-z*.5)]);} o+=path(pts([...O,...I],true),C.red,1.6,{fill:C.red,o:Math.min(1,(1-u)*1.7)*(1-c*.2)});}}
    // the bird
    {const {x,y,face:s}=bird,pf=bird.puff*2.6,flap=bird.fl?Math.sin(t*46)*9:0,rb=7.5+pf*.6;o+=`<g transform="translate(${f(x)} ${f(y)}) scale(${s} 1)">`; if(!bird.fl)o+=path(`M-1 ${f(6)}V9M3 ${f(6)}V9`,C.pale,1.4); o+=path(`M-6 1L-15 ${bird.fl?4:-3}`,C.pale,3)+dot(0,0,rb,C.pale)+dot(5,-6-(bird.puff*1.5),5,C.pale)+path(`M9 ${f(-6-bird.puff*1.5)}l5 1.5`,C.ochre,2.4)+dot(6.5,-7.2-bird.puff*1.5,1.2,C.bg); o+=bird.fl?path(`M-1 -1L-7 ${f(-6-flap)}L-12 ${f(-3-flap*1.3)}`,C.pale,3):path('M-4 -1q4 5 7 0',C.bg,1.4); if(bird.puff>.35&&!bird.fl)for(const a of [-2.3,-1.6,2.6])o+=path(`M${f(Math.cos(a)*(rb+2))} ${f(Math.sin(a)*(rb+2))}l${f(Math.cos(a)*4)} ${f(Math.sin(a)*4)}`,C.pale,1.4);o+='</g>';}
    if(p.names!==0){ const top=[lerp(hipx,cx,.35),lerp(hipy-B.hip[2],cy-B.chest[2],.35)]; if(p.shift)o+=text(24,18,'BREED',C.blue)+text(24,38,String(YEARS[p.model]),C.blue,{u:5,w:2}); else o+=text(76,72,'FUZZ',C.blue)+path(`M127 78H${f(top[0])}V${f(Math.max(84,top[1]-6-Z*13))}`,C.blueL,2,{cap:'butt'});
      o+=text(28,146,'WAG',C.grey)+text(456,18,'BARK',C.red,{a:1})+text(290,154,'BELL',C.ochre)+path(`M283 160H${f(Math.min(272,bx+r+9))}V${f(byy+r+10)}`,C.ochreL,2,{cap:'butt'}); }
    return o; } }
