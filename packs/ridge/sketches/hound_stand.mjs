import {C,lerp,cl,f,TAU,RAD,FPS,FR,LOOP,EV,rng,text,pts,path,dot,ring} from './lib.mjs';
export const YEARS=[65,73,79,84], GY=192, GREEN='#5a826c', GREENL='#35503f';
// a dog is a few round bones; its outline is one line drawn round all of them
export const BREEDS=[
  {hip:[118,143,20],chest:[204,140,23],neck:[229,111],nr:14,skull:[8,-14,20],snout:[47,-1,11.5],eye:[21,-20],ear:{at:[-2,-24],len:54,w:13,rest:8,soft:1},leg:8.5,thigh:14,lid:1,tail:46},
  {hip:[134,117,19],chest:[202,111,25],neck:[230,75],nr:13.5,skull:[8,-14,20],snout:[47,-5,9.5],eye:[21,-20],ear:{at:[-2,-27],len:35,w:11.5,rest:14,soft:1},leg:7.5,thigh:17,tail:52},
  {hip:[130,127,19],chest:[202,110,24],neck:[229,70],nr:15,skull:[7,-13,18.5],snout:[53,-3,7],eye:[20,-18],ear:{at:[-4,-26],len:30,w:9,rest:172,soft:0},leg:7,thigh:18,tail:50,bush:1},
  {hip:[136,126,21],chest:[200,120,29],neck:[227,86],nr:18,skull:[9,-14,21],snout:[47,-2,13.5],eye:[24,-19],ear:{at:[-3,-29],len:19,w:8,rest:160,soft:0},leg:9,thigh:18,patch:1,tail:36},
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

export function hound(p){ let up=0,uv=0,hd=4,hv=0,jaw=0,bl=0,bv=0,ex=0,ea=0,ev=0,wp=0,gust=0,sx=0,sv=0,blink=0,look=0; const waves=[],HOME=[392,GY-8],bird={x:392,y:GY-8,vx:0,vy:0,fl:0,puff:0,face:-1}, grass=[]; const R=rng(21); for(let i=0;i<26;i++){const x=34+i*16.6+R()*9;grass.push({x,h:4+R()*6,b:0,v:0});}
  const mouth=()=>{const B=BREEDS[p.model],a=hd*RAD,c=Math.cos(a),s=Math.sin(a),q=[B.snout[0]+4,B.snout[1]+9];return[B.neck[0]+sx+q[0]*c-q[1]*s,B.neck[1]-up+q[0]*s+q[1]*c];};
  return { hit(k,s){ const e=s*(.35+.65*p.bark); jaw=Math.max(jaw,.35+.65*s); ex=Math.max(ex,s); uv+=(40+190*p.bark)*s; sv-=(20+70*p.bark)*s; ev+=(500+900*p.bark)*s; bv+=(k%2?-1:1)*15*s; look=lerp(8,-26,k/23); if(!waves.some(w=>w.a<.09)) waves.push({a:0,v:s,k,e,hit:0}); },
    step(dt,t){ const P=!!p.perch; jaw*=Math.exp(-dt*3.8); ex*=Math.exp(-dt*1.3); blink=(t%2.4)<.11?1:0;
      uv+=dt*(-240*up-11*uv);up+=dt*uv; sv+=dt*(-200*sx-12*sv);sx+=dt*sv; const m=mouth();
      const by=cl((bird.y-HOME[1])/90,-1,0); let want=P?-13:lerp(9+by*34,look,Math.min(.6,ex)); hv+=dt*(120*(want-hd)-13*hv);hd+=dt*hv;
      ev+=dt*(-170*ea-7*ev-hv*4-uv*1.5);ea+=dt*ev; ea=cl(ea,-40,150); bv+=dt*(-150*bl-2.8*bv-hv*.04-uv*.02);bl+=dt*bv; if(p.sway>.02)wp+=dt*(1.25+3.3*p.sway);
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
  function H(q){const B=BREEDS[p.model],a=hd*RAD,c=Math.cos(a),s=Math.sin(a);return[B.neck[0]+sx+q[0]*c-q[1]*s,B.neck[1]-up+q[0]*s+q[1]*c];}
  function headTop(){const B=BREEDS[p.model],q=H([B.skull[0]+3,B.skull[1]-B.skull[2]-8-(p.fuzz>.4?(p.fuzz-.4)*8:0)]);return q;}
  function draw(t){ let o=''; const B=BREEDS[p.model],Z=p.fuzz,col=C.blue,dim=C.blueL; const wg=Math.min(1,p.sway*2.2)*Math.sin(TAU*wp), hipx=B.hip[0]+wg*2.6*p.sway,hipy=B.hip[1]-Math.abs(wg)*2*p.sway+Math.sin(TAU*t/LOOP*2)*.5, cx=B.chest[0]+sx*.7,cy=B.chest[1]-up*.8+Math.sin(TAU*t/LOOP*2+.6)*.7;
    // grass, and the ground
    o+=path(`M34 ${GY}H446`,GREENL,2); for(const g of grass){const x=g.x;for(const s of [-1,1])o+=path(`M${f(x+s)} ${GY}Q${f(x+s*1.5+g.b*.4)} ${f(GY-g.h*.6)} ${f(x+s*3+g.b*1.5)} ${f(GY-g.h*(1-Math.min(.6,Math.abs(g.b)*.03))-(s>0?2:0))}`,GREEN,1.4);}
    const lf=Math.max(0,up*1.05), foot=GY-B.leg*.8, fy=foot-lf, reach=up>0?up*.7:0;
    const leg=(dx,far)=>[[[cx+3+dx,cy+8,B.leg+3],[cx+6+dx+reach*.5,(cy+fy)/2+8,B.leg]],[[cx+6+dx+reach*.5,(cy+fy)/2+8,B.leg],[cx+5+dx+reach,fy,B.leg*.8]],[[cx+5+dx+reach,fy,B.leg*.8],[cx+12+dx+reach,fy+.5,B.leg*.75]]];
    const hy=(hipy+foot)/2, back=(dx)=>[[[hipx+dx,hipy+4,B.thigh],[hipx+8+dx,hy+4,B.leg+2]],[[hipx+8+dx,hy+4,B.leg+2],[hipx-4+dx,foot-(foot-hipy)*.2,B.leg*.8]],[[hipx-4+dx,foot-(foot-hipy)*.2,B.leg*.8],[hipx-2+dx,foot,B.leg*.8]],[[hipx-2+dx,foot,B.leg*.8],[hipx+6+dx,foot+.5,B.leg*.75]]];
    for(const [x0,y0,x1,y1] of [[cx+19,cy,cx+19+reach,fy],[hipx+17,hipy,hipx+15,foot]])for(const [c,w] of [[dim,B.leg*1.6+2],[C.bg,B.leg*1.6-2]])o+=path(`M${f(x0)} ${f(y0)}L${f(x1)} ${f(y1)}h6`,c,w);
    // the tail
    const tl=[];let x=hipx-B.hip[2]*.72,y=hipy-B.hip[2]*.55,g=-Math.PI*.80;const n=12; for(let i=0;i<=n;i++){tl.push([x,y]);g+=.075+wg*58*RAD/n*(1+i*.12);x+=Math.cos(g)*B.tail/n;y+=Math.sin(g)*B.tail/n;} if(B.bush)o+=path(pts(tl.slice(2)),C.greyL,11)+path(pts(tl.slice(2)),C.bg,7); o+=path(pts(tl),C.grey,B.bush?2.6:4.4); if(p.sway>.5&&Math.abs(wg)>.75){const e=tl[n],sg=Math.sign(wg);o+=path(`M${f(e[0]-sg*5)} ${f(e[1]-9)}q${f(-sg*5)} 3 ${f(-sg*7)} 9`,C.grey,1.6,{o:.6});}
    if(Z>.3){const e=tl[n],Y=(Z-.3)/.7;o+=path(pom(e[0],e[1],2.4+Y*6,7,wg*.8,.4+Y*3),C.blue,2,{fill:C.bg})+path(pom(e[0],e[1],2.4+Y*6,7,wg*.8,.4+Y*3),'',0,{fill:C.blueL,o:.5*Z});}
    // mouth: under the head
    const J=(6+jaw*(20+p.bark*20))*RAD, hj=H([B.skull[0]+11,B.skull[1]+15]), jl=B.snout[0]-B.skull[0]-14, ja=hd*RAD+J, jt=[hj[0]+Math.cos(ja)*jl,hj[1]+Math.sin(ja)*jl], jr=Math.min(6,B.snout[2]*.55), up1=H([B.snout[0]+2,B.snout[1]+B.snout[2]*.7]);
    o+=path(pts([hj,jt]),col,jr*2+4)+path(pts([hj,jt]),C.bg,jr*2); o+=path(pts([hj,up1,[jt[0]+Math.sin(ja)*jr*.4,jt[1]-Math.cos(ja)*jr*.4]],true),C.red,3,{fill:C.red}); if(jaw>.3){const tx=lerp(hj[0],jt[0],.62),ty=lerp(hj[1],jt[1],.62);o+=path(`M${f(hj[0])} ${f(hj[1])}L${f(tx)} ${f(ty-3)}`,'#ff8f80',4);}
    // body
    const nk=[B.neck[0]+sx,B.neck[1]-up,B.nr],sk=H(B.skull),sn=H(B.snout),fat=Z*(8+Math.min(3,Math.abs(uv)*.02)),bones=[[[hipx,hipy,B.hip[2]+fat],[cx,cy,B.chest[2]+fat],10],[[cx+6,cy-6,B.chest[2]*.74+fat],[nk[0],nk[1],nk[2]+fat*.6],12],...(Z>.02?[[[...H([B.skull[0]-3,B.skull[1]-7]),B.skull[2]*(.6+.42*Z)],[...H([B.skull[0]+3,B.skull[1]-8]),B.skull[2]*(.6+.42*Z)],6]]:[]),[nk,[...sk,B.skull[2]*.86],10],[[...sk,B.skull[2]],[...sk,B.skull[2]],8],[[...H([B.skull[0]+4,B.skull[1]+4]),B.skull[2]*.72],[...sn,B.snout[2]],12],...leg(0).map(b=>[...b,7]),...back(0).map(b=>[...b,7])];
    const q=even(outline(bones,60,4,320,204),330,H([B.snout[0]+B.snout[2],B.snout[1]]));
    const amp=(mx,my)=>Z*6.5*cl((Math.hypot(mx-sn[0],my-sn[1])-B.snout[2]-14)/12)*cl((GY-30-lf*.6-my)/14);
    const dd=Z<.02?smooth(q):puffs(q,34,amp); o+=path(dd,'',0,{fill:C.bg}); if(Z>.02)o+=path(dd,'',0,{fill:C.blueL,o:.5*Z}); o+=path(dd,col,2);
    // a line or two inside: shoulder, thigh, and locks once there are any
    o+=path(`M${f(cx-10)} ${f(cy+B.chest[2]*.55)}q-3 5 -1 ${f(B.chest[2]*.36)}`,col,1.8,{o:1-Z*.8})+path(`M${f(hipx+B.thigh*.95)} ${f(hipy+2)}q5 ${f(B.thigh*.7)} -2 ${f(B.thigh*1.25)}`,col,1.8,{o:1-Z*.8});
    if(Z>.25){const k=cl((Z-.25)/.3);for(const [u,v] of [[.12,-.25],[.42,.15],[.72,-.3],[.9,.45]]){const lx=lerp(hipx,cx,u),ly=lerp(hipy,cy,u)+v*22;o+=path(`M${f(lx-6)} ${f(ly)}q6 7 12 0`,col,1.8,{o:.75*k});}}
    // face
    if(B.patch){const e=H(B.eye);o+=`<ellipse cx="${f(e[0]-1)}" cy="${f(e[1]+1)}" rx="9.5" ry="8.5" fill="${C.blueL}"/>`;}
    const e=H(B.eye),shut=blink||jaw>.72; o+=shut?path(pts([H([B.eye[0]-3.5,B.eye[1]+.5]),H([B.eye[0],B.eye[1]-1.5]),H([B.eye[0]+3.5,B.eye[1]+.5])]),C.pale,2):dot(e[0],e[1],3,C.pale)+(B.lid?path(pts([H([B.eye[0]-5,B.eye[1]-1]),H([B.eye[0]+4,B.eye[1]-3.4])]),col,2.4):'');
    const ns=H([B.snout[0]+B.snout[2]*.62,B.snout[1]-B.snout[2]*.62]); o+=`<ellipse cx="${f(ns[0])}" cy="${f(ns[1])}" rx="6" ry="4.8" fill="${C.pale}" transform="rotate(${f(hd+18)} ${f(ns[0])} ${f(ns[1])})"/>`;
    // ear: hangs from the head and flies up with a bark
    const E=B.ear,er=H(E.at),swing=E.soft?ea:cl(ea*.25,-10,16),A=(E.rest+swing+(E.soft?0:hd))*RAD,l=E.len*(1+(E.soft?Math.abs(ev)*.0002:0)),w=E.w; const ep=(a,b)=>[er[0]-Math.sin(A)*a+Math.cos(A)*b,er[1]+Math.cos(A)*a+Math.sin(A)*b],P=(a,b)=>ep(a,b).map(f).join(' ');
    const earD=E.soft?`M${P(-1,-w*.35)}C${P(l*.3,-w*1.05)} ${P(l*.95,-w*1.15)} ${P(l,0)}C${P(l*.98,w*.95)} ${P(l*.4,w*.8)} ${P(-1,w*.7)}`:`M${P(-4,-w)}Q${P(l*.5,-w*.95)} ${P(l,0)}Q${P(l*.5,w*.9)} ${P(-4,w)}`; if(!E.soft)o+=path(earD,dim,2,{fill:C.bg,tr:'translate(9 2)'}); o+=path(earD,col,2,{fill:C.blueL});
    // collar and bell, as they were
    const na=[lerp(nk[0],cx+6,.42),lerp(nk[1],cy-6,.42)],nx=B.nr+3.5; o+=path(`M${f(na[0]-nx)} ${f(na[1]-6)}Q${f(na[0]+2)} ${f(na[1]+9)} ${f(na[0]+nx+1)} ${f(na[1]+4)}`,C.ochre,4.5);
    const r=5+p.bell*8,bx=na[0]+4,byy=na[1]+6; o+=`<g transform="rotate(${f(bl*60)} ${f(bx)} ${f(byy-2)}) translate(${f(bx)} ${f(byy)})">`+path(`M${-r} ${f(r*1.7)}C${f(-r*.7)} ${r} ${f(-r*.8)} 0 0 0C${f(r*.8)} 0 ${f(r*.7)} ${r} ${r} ${f(r*1.7)}Z`,C.ochre,2,{fill:C.ochreL})+dot(0,r*1.7+2.4,2.6,C.ochre)+'</g>';
    if(ex>.35)for(const s of [-1,1])o+=path(`M${f(bx+s*(r+6))} ${f(byy+r-3)}q${s*4} 5 0 10`,C.ochre,1.8,{o:cl((ex-.3)*2)});
    // the bark: crescents, one small one when gentle, three big ones when not
    const m=mouth(); for(const w of waves){const u=w.a/(w.life||1);if(u>=1)continue; const cnt=p.bark<.25?1:p.bark<.6?2:3; for(let c=0;c<cnt;c++){const rr=w.r-c*(10+p.bark*7);if(rr<13)continue; const sp=.34+p.bark*.16,a0=(hd+10)*RAD,th=(2+7.5*p.bark*w.v)*(1-c*.25)*(1-u*.75),I=[],O=[];
      for(let i=0;i<=20;i++){const v=i/10-1,g=a0+v*sp,z=th*(1-v*v);O.push([m[0]+Math.cos(g)*(rr+z*.5),m[1]+Math.sin(g)*(rr+z*.5)]);I.unshift([m[0]+Math.cos(g)*(rr-z*.5),m[1]+Math.sin(g)*(rr-z*.5)]);} o+=path(pts([...O,...I],true),C.red,1.6,{fill:C.red,o:Math.min(1,(1-u)*1.7)*(1-c*.2)});}}
    // the bird
    {const {x,y,face:s}=bird,pf=bird.puff*2.6,flap=bird.fl?Math.sin(t*46)*9:0,rb=7.5+pf*.6;o+=`<g transform="translate(${f(x)} ${f(y)}) scale(${s} 1)">`; if(!bird.fl)o+=path(`M-1 ${f(6)}V9M3 ${f(6)}V9`,C.pale,1.4); o+=path(`M-6 1L-15 ${bird.fl?4:-3}`,C.pale,3)+dot(0,0,rb,C.pale)+dot(5,-6-(bird.puff*1.5),5,C.pale)+path(`M9 ${f(-6-bird.puff*1.5)}l5 1.5`,C.ochre,2.4)+dot(6.5,-7.2-bird.puff*1.5,1.2,C.bg); o+=bird.fl?path(`M-1 -1L-7 ${f(-6-flap)}L-12 ${f(-3-flap*1.3)}`,C.pale,3):path('M-4 -1q4 5 7 0',C.bg,1.4); if(bird.puff>.35&&!bird.fl)for(const a of [-2.3,-1.6,2.6])o+=path(`M${f(Math.cos(a)*(rb+2))} ${f(Math.sin(a)*(rb+2))}l${f(Math.cos(a)*4)} ${f(Math.sin(a)*4)}`,C.pale,1.4);o+='</g>';}
    if(p.names!==0){ const top=[lerp(hipx,cx,.35),lerp(hipy-B.hip[2],cy-B.chest[2],.35)]; if(p.shift)o+=text(24,18,'BREED',C.blue)+text(24,38,String(YEARS[p.model]),C.blue,{u:5,w:2}); else o+=text(92,34,'FUZZ',C.blue)+path(`M143 40H${f(top[0])}V${f(Math.max(46,top[1]-6-Z*17))}`,C.blueL,2,{cap:'butt'});
      o+=text(28,146,'WAG',C.grey)+text(456,18,'BARK',C.red,{a:1})+text(290,154,'BELL',C.ochre)+path(`M283 160H${f(Math.min(272,bx+r+9))}V${f(byy+r+10)}`,C.ochreL,2,{cap:'butt'}); }
    return o; } }
