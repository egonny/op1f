import {C,lerp,cl,f,TAU,RAD,LOOP,rng,text,pts,path,dot,ring,round} from './lib.mjs';
const YEARS=[65,73,79,84];
const wob=(t,n)=>Math.sin(TAU*n*t/LOOP);      // n times a loop

// ------------------------------------------------ 1. joyride: the road is the tine, a car rides what you play
const CARS=[
  {b:[[-72,-13],[-75,-25,14],[-44,-42,26],[-8,-52,26],[22,-47,20],[36,-33,10],[66,-31,16],[75,-22,10],[73,-13]],w:[[[-40,-35],[-14,-46],[-4,-46],[-4,-33]],[[3,-33],[3,-46],[17,-43],[27,-33]]]},
  {b:[[-76,-13],[-77,-34],[-70,-54],[20,-54],[38,-35],[74,-32],[77,-24],[76,-13]],w:[[[-69,-36],[-64,-48],[-40,-48],[-40,-36]],[[-34,-36],[-34,-48],[-10,-48],[-10,-36]],[[-4,-36],[-4,-48],[16,-48],[28,-36]]],bag:1},
  {b:[[-77,-13],[-77,-34],[-46,-36],[-34,-54],[12,-54],[30,-36],[76,-34],[77,-13]],w:[[[-37,-37],[-29,-48],[-13,-48],[-13,-37]],[[-7,-37],[-7,-48],[9,-48],[21,-37]]]},
  {b:[[-74,-12],[-76,-36],[-46,-39],[-22,-48],[2,-48],[36,-31],[79,-19],[77,-12]],w:[[[-24,-38],[-16,-43],[0,-43],[20,-33],[-6,-34]]]},
];
export function carArt(m,{col=C.blue,z1=0,z2=0,body=0,pitch=0}={}){ const c=CARS[m]; let o='',tr=`translate(0 ${f(body)}) rotate(${f(pitch)})`;
  o+=`<g transform="${tr}">`+path(round(c.b,5),col,2,{fill:C.bg}); for(const w of c.w) o+=path(round(w,2),col,1.5,{fill:C.blueL});
  if(c.bag) o+=path(round([[-46,-57],[-46,-73],[-10,-73],[-10,-57]],3),col,2,{fill:C.bg})+path(round([[-33,-73],[-33,-78],[-23,-78],[-23,-73]],2,false),col,2)+path('M-39 -73V-57M-17 -73V-57',col,1.2);
  o+='</g>'; for(const [x,z] of [[-45,z1],[47,z2]]) o+=`<circle cx="${x}" cy="${f(z-12)}" r="14" fill="${C.bg}"/>`+ring(x,z-11,10,C.grey,2)+dot(x,z-11,3,C.grey); return o; }
export function joyride(p){ const M=109,X0=24,DX=4,u=new Float64Array(M),v=new Float64Array(M),R=rng(5),puff=[]; let bz=0,bv=0,th=0,tv=0,an=0,av=0,bark=0; const CX=226,BY=176, at=x=>{const i=(x-X0)/DX,k=cl(Math.floor(i),0,M-2);return lerp(u[k],u[k+1],i-k);};
  return { hit(k,s){ const x0=48+k/23*384; for(let i=1;i<M-1;i++) v[i]-=430*s*Math.exp(-(((X0+i*DX-x0)/13)**2)); av+=(k%2?-1:1)*150*s; bark=Math.max(bark,s); const n=1+Math.round(p.bark*2.2*s+.2); for(let i=0;i<n;i++) puff.push({x:CX-82-i*7,y:BY-15+R()*4,a:-i*.07,s:s*(.2+p.bark*1.35),vx:-(52+R()*46)*(.6+p.bark*.9),vy:-(8+R()*14)}); },
    step(dt){ const c2=(290/DX)**2; for(let i=1;i<M-1;i++) v[i]+=dt*(c2*(u[i-1]+u[i+1]-2*u[i])-26*u[i]-2.1*v[i]); for(let i=1;i<M-1;i++) u[i]+=dt*v[i];
      const a=at(CX-45),b=at(CX+47),mz=(a+b)/2,mt=Math.atan2(b-a,92)/RAD; bv+=dt*(190*(mz-bz)-5.5*bv);bz+=dt*bv; tv+=dt*(170*(mt-th)-5*tv);th+=dt*tv; av+=dt*(-620*an-3.2*av-tv*.9-bv*2);an+=dt*av; bark*=Math.exp(-dt*3);
      for(const q of puff){q.a+=dt;if(q.a>0){q.x+=q.vx*dt;q.y+=q.vy*dt;q.vx*=Math.exp(-dt*1.1);}} while(puff.length&&puff[0].a>1.5)puff.shift(); },
    draw(t){ let o=''; const W=[]; for(let i=0;i<M;i++) W.push([X0+i*DX,BY+u[i]]);
      for(let i=-1;i<10;i++){ const x=X0+i*48+48-((t/LOOP*10)%1)*48,a=Math.max(x,X0),b=Math.min(x+22,456); if(b>a) o+=path(`M${f(a)} ${f(BY+17+at(a)*.5)}L${f(b)} ${f(BY+17+at(b)*.5)}`,C.slate,2,{cap:'butt'}); }
      for(const q of puff) if(q.a>0){ const k=q.a/1.5; o+=ring(q.x,q.y,2.5+q.s*13*Math.sqrt(k),C.red,2,(1-k)); }
      const roll=p.sway*5.2*wob(t,5), z=bz-p.sway*7;
      // antenna first: behind the car
      const L=14+p.bell*66, ax=CX-58,ay=BY-40+z, sw=an*.55*(.4+p.bell)+Math.sin(roll*RAD)*-L*.5, tip=[ax-L*.2+sw,ay-L]; o+=path(`M${f(ax)} ${f(ay+8)}Q${f(ax-L*.02)} ${f(ay-L*.55)} ${f(tip[0])} ${f(tip[1])}`,C.ochre,2)+dot(tip[0],tip[1],3.6,C.ochre);
      // springs, seen when the car stands high on them
      for(const x of [-45,47]){ const y0=BY+at(CX+x)-14,y1=BY+z-18+Math.sin((th+roll)*RAD)*x,n=5; let s=`M${CX+x} ${f(y0)}`; for(let i=1;i<=n;i++) s+=`L${f(CX+x+(i%2?5:-5))} ${f(lerp(y0,y1,i/(n+1)))}`; o+=path(s+`L${CX+x} ${f(y1)}`,C.greyL,1.6); }
      o+=`<g transform="translate(${CX} ${BY-1})">`+carArt(p.model,{z1:at(CX-45),z2:at(CX+47),body:z,pitch:th+roll})+'</g>';
      o+=path(`M${CX-84} ${f(BY-14+z-Math.sin((th+roll)*RAD)*80)}h9`,C.red,3,{cap:'butt'});
      o+=path(pts(W),C.pale,2);
      o+=text(24,18,'MODEL',C.blue)+text(24,38,String(YEARS[p.model]),C.blue,{u:5,w:2});
      o+=text(Math.min(tip[0]-12,CX-88),Math.max(18,tip[1]-8),'BELL',C.ochre,{a:1});
      o+=text(24,112,'BARK',C.red);
      o+=text(368,118,'SWAY',C.grey)+path(`M361 124H${CX+116}L${CX+62} ${f(BY-16+at(CX+47))}`,C.greyL,2,{cap:'butt'});
      return o; } }; }

// ------------------------------------------------ 2. lamplight: a lit road running off into the night
const HZ=70, Zs=s=>1+4.3*(s-.12*Math.sin(TAU*s)), rx=s=>34+404*s, ry=(s,d=0)=>HZ+132/(Zs(s)+d);
export function lampHead(m,k,x,y,col,fill){ // the lamp's head at the end of its arm, by year
  if(m==0) return `<circle cx="${f(x)}" cy="${f(y+3*k)}" r="${f(6*k+.6)}" fill="${fill}" stroke="${col}" stroke-width="1.6"/>`;
  if(m==1) return path(`M${f(x-8*k)} ${f(y+4*k)}Q${f(x)} ${f(y-6*k)} ${f(x+9*k)} ${f(y+4*k)}Z`,col,1.6,{fill});
  if(m==2) return path(`M${f(x-9*k)} ${f(y-2*k)}H${f(x+10*k)}V${f(y+3*k)}H${f(x-9*k)}Z`,col,1.6,{fill});
  return path(`M${f(x-2*k)} ${f(y-7*k)}L${f(x+11*k)} ${f(y)}L${f(x-2*k)} ${f(y+5*k)}Z`,col,1.6,{fill}); }
export function lamplight(p){ const N=11,lit=new Float64Array(N),sw=new Float64Array(N),sv=new Float64Array(N),cars=[],S=[...Array(N)].map((_,i)=>.055+i/(N-1)*.92);
  return { hit(k,s){ const i=cl(Math.round(k/23*(N-1)),0,N-1); lit[i]=Math.max(lit[i],.45+.55*s); sv[i]+=(k%2?-1:1)*3.2*s; cars.push({s:S[i],a:0,v:s,s0:S[i]}); },
    step(dt){ for(let i=0;i<N;i++){lit[i]*=Math.exp(-dt*1.25);sv[i]+=dt*(-60*sw[i]-2.2*sv[i]);sw[i]+=dt*sv[i];} for(const c of cars){const b=c.s;c.a+=dt;c.s+=dt*(.17+.24*Math.exp(-c.a*1.2));for(let i=0;i<N;i++)if(S[i]>b&&S[i]<=c.s){lit[i]=Math.max(lit[i],.24*c.v*Math.exp(-c.a*.5));}} while(cars.length&&cars[0].a>4.4)cars.shift(); },
    draw(t){ let o=''; const E=d=>{const q=[];for(let i=0;i<=60;i++){const s=lerp(-.06,1.03,i/60);q.push([rx(s),ry(s,d)]);}return q;}; const W=.17;
      const pan=p.sway*wob(t,4);
      // pools of light on the road
      for(let i=0;i<N;i++){ const k=1/Zs(S[i]),x=rx(S[i])+20*k+(pan*26+sw[i]*18)*k,y=ry(S[i],.02),L=lit[i],hx=rx(S[i])+20*k,hy=ry(S[i],.26)-122*k+7*k;
        if(L>.03){ o+=path(`M${f(hx-3*k)} ${f(hy)}L${f(x-42*k)} ${f(y)}L${f(x+42*k)} ${f(y)}L${f(hx+3*k)} ${f(hy)}Z`,'',0,{fill:C.ochre,o:.20*L}); }
        o+=`<ellipse cx="${f(x)}" cy="${f(y)}" rx="${f(42*k)}" ry="${f(14*k)}" fill="${C.ochre}" opacity="${(.09+.62*L).toFixed(3)}"/>`; }
      o+=path(pts(E(-W)),C.slate,2)+path(pts(E(W)),C.slate,2);
      for(let i=0;i<15;i++){ const a=i/15*1.05-.05,q=[];for(let j=0;j<=3;j++){const s=a+j/3*.034;q.push([rx(s),ry(s,.01)]);} o+=path(pts(q),C.greyL,Math.max(1,2/Zs(a)*1.3),{cap:'butt'}); }
      // tail lights, and what they leave behind
      for(const c of cars){ const len=.02+p.bark*.34, fade=cl((4.4-c.a)/1.2)*(.35+.65*c.v); for(const d of [-.075,-.005]){ for(let j=0;j<10;j++){ const a=Math.max(c.s0,c.s-len*(1-j/10)),b=Math.max(c.s0,c.s-len*(1-(j+1)/10)); if(b<=a||a>1.02)continue; o+=path(`M${f(rx(a))} ${f(ry(a,d))}L${f(rx(Math.min(b,1.02)))} ${f(ry(Math.min(b,1.02),d))}`,C.red,Math.max(1,3/Zs(a)),{o:fade*(j+1)/10,cap:'butt'}); } if(c.s<1.02) o+=dot(rx(c.s),ry(c.s,d),Math.max(1.2,3.4/Zs(c.s)),C.red,cl(fade*1.5)); } }
      // the lamps
      for(let i=N-1;i>=0;i--){ const k=1/Zs(S[i]),x=rx(S[i]),y=ry(S[i],.26),h=122*k,L=lit[i],col=L>.3?C.pale:C.blue,a=sw[i]*.5*k*8,hx=x+20*k+a; o+=path(`M${f(x)} ${f(y)}V${f(y-h+12*k)}Q${f(x)} ${f(y-h)} ${f(x+11*k)} ${f(y-h)}L${f(hx)} ${f(y-h+2*k)}`,col,Math.max(1.2,2.2*Math.sqrt(k)));
        o+=lampHead(p.model,Math.max(.3,k),hx,y-h+4*k,L>.3?C.pale:C.ochre,L>.12?C.pale:C.ochreL);
        const B=(3+p.bell*30)*Math.sqrt(k)*L; if(L>.12) for(let j=0;j<8;j++){ const g=j*TAU/8+.2,r0=9*k+3; o+=path(`M${f(hx+Math.cos(g)*r0)} ${f(y-h+6*k+Math.sin(g)*r0)}L${f(hx+Math.cos(g)*(r0+B*(j%2?.55:1)))} ${f(y-h+6*k+Math.sin(g)*(r0+B*(j%2?.55:1)))}`,C.ochre,1.6,{o:cl(L*1.4)}); } }
      o+=text(196,22,'MODEL',C.blue)+text(262,16,String(YEARS[p.model]),C.blue,{u:4,w:2});
      o+=text(24,20,'BELL',C.ochre); o+=text(392,136,'BARK',C.red)+path('M385 142H346V104',C.redL,2,{cap:'butt'});
      o+=text(222,192,'SWAY',C.grey)+path('M190 198h22m-22 0l5 -4m-5 4l5 4M278 198h22m0 0l-5 -4m5 4l-5 4',C.greyL,2);
      return o; } }; }

// ------------------------------------------------ 3. junction: a motorway crossing seen from above, every note a car in it
export function junction(p){ const cars=[],R=74,A=196; const rot=-.46, zb=y=>5*Math.exp(-((y/50)**2));
  const routes=[]; const q2=(a,b,c,z0=0,z1=0)=>s=>[(1-s)**2*a[0]+2*s*(1-s)*b[0]+s*s*c[0],(1-s)**2*a[1]+2*s*(1-s)*b[1]+s*s*c[1],0];
  const Alane=g=>s=>[lerp(-A,A,g>0?s:1-s),7*g,0], Blane=g=>s=>{const y=lerp(-A*.68,A*.68,g>0?1-s:s);return[7*g,y,zb(y)];};
  const M=p.model, loop=(q)=>s=>{const th=(q+s)*Math.PI/2,r=R*1.12*Math.sin(2*(th-q*Math.PI/2));return[r*Math.cos(th),r*Math.sin(th),5*(q%2?1-s:s)*(1-Math.sin(Math.PI*s))];};
  const ramp=(q,b)=>{const a=q*Math.PI/2,c=Math.cos(a),n=Math.sin(a),T=(x,y)=>[x*c-y*n,x*n+y*c];return q2(T(A*(q%2?.62:.74),8),T(b,b),T(8,A*(q%2?.74:.62)));};
  const thru=[Alane(1),Alane(-1)],over=[Blane(1),Blane(-1)],mid=[];
  if(M==0){ mid.push(s=>[52*Math.cos(TAU*s),52*Math.sin(TAU*s),0],s=>[40*Math.cos(TAU*s),40*Math.sin(TAU*s),0]); }
  else if(M==1){ for(let q=0;q<4;q++) mid.push(loop(q)); for(let q=0;q<4;q++) mid.push(ramp(q,40)); }
  else if(M==2){ for(let q=0;q<4;q++) mid.push(ramp(q,70)); }
  else { for(let q=0;q<4;q++) mid.push(ramp(q,18),ramp(q,46)); }
  routes.push(thru[0],over[0],...mid,thru[1],over[1]);
  let tilt=0; const pr=(P)=>{const c=Math.cos(rot),n=Math.sin(rot),x=P[0]*c-P[1]*n,y=P[0]*n+P[1]*c;return[240+x,112+y*.74-P[2]+x*tilt];};
  const line=(g,a=0,b=1,n=40)=>{const q=[];for(let i=0;i<=n;i++)q.push(pr(g(lerp(a,b,i/n))));return q;};
  return { hit(k,s){ cars.push({g:routes[k%routes.length],s:0,a:0,v:s}); }, step(dt){ for(const c of cars){c.a+=dt;c.s+=dt*(.24+.34*Math.exp(-c.a*1.3));} while(cars.length&&cars[0].a>3.6)cars.shift(); },
    draw(t){ let o=''; tilt=p.sway*.13*wob(t,4); for(const g of mid) o+=path(pts(line(g,0,1,60)),C.blueL,2);
      for(const g of thru) o+=path(pts(line(g)),C.blue,2);
      o+=path(pts(line(s=>[0,lerp(-22,22,s),zb(lerp(-22,22,s))])),C.bg,22,{cap:'butt'}); for(const g of over) o+=path(pts(line(g)),C.blue,2);
      for(const c of cars){ const len=.03+p.bark*.36,fd=cl((3.6-c.a)/1)*(.5+.5*c.v),e=Math.min(c.s,1),b0=Math.max(0,c.s-len); if(b0>=1)continue; for(let j=0;j<12;j++){ const a=lerp(b0,e,j/12),b=lerp(b0,e,(j+1)/12); o+=path(pts(line(c.g,a,b,3)),C.red,3,{o:fd*(j+1)/12,cap:'butt'}); }
        if(c.s<1){ const h=pr(c.g(c.s)),n=pr(c.g(Math.min(1,c.s+.012))),g=Math.atan2(n[1]-h[1],n[0]-h[0]),L=6+p.bell*30; o+=path(`M${f(h[0])} ${f(h[1])}L${f(h[0]+Math.cos(g-.24)*L)} ${f(h[1]+Math.sin(g-.24)*L)}L${f(h[0]+Math.cos(g+.24)*L)} ${f(h[1]+Math.sin(g+.24)*L)}Z`,'',0,{fill:C.ochre,o:.55*fd})+dot(h[0],h[1],3.6,C.pale,cl(fd*1.3)); } }
      o+=text(24,18,'MODEL',C.blue)+text(24,38,String(YEARS[M]),C.blue,{u:5,w:2})+text(456,18,'BELL',C.ochre,{a:1})+text(24,194,'BARK',C.red)+text(456,194,'SWAY',C.grey,{a:1}); return o; } }; }

// ------------------------------------------------ 4. rover: the dog
export function rover(p){ let hd=0,hv=0,want=0,jaw=0,bl=0,bv=0,ex=0; const arcs=[];
  return { hit(k,s){ want=lerp(10,-34,k/23); jaw=Math.max(jaw,s); bv+=(k%2?-1:1)*16*s; ex=Math.max(ex,s); if(arcs.some(q=>q.a>=0&&q.a<.09&&!q.w))return; arcs.push({a:0,v:s}); arcs.push({a:-.12,v:s*.9,w:1});if(p.bark>.4)arcs.push({a:-.24,v:s*.8,w:1}); },
    step(dt){ hv+=dt*(130*(want*(.35+.65*Math.min(1,ex*3))-hd)-14*hv);hd+=dt*hv; jaw*=Math.exp(-dt*4.2); ex*=Math.exp(-dt*1.1); bv+=dt*(-150*bl-3*bv-hv*.03);bl+=dt*bv; for(const a of arcs)a.a+=dt; while(arcs.length&&arcs[0].a>1.1)arcs.shift(); },
    draw(t){ let o=''; const B=C.blue,J=4+jaw*(8+p.bark*16);
      o+=path('M96 199H384',C.slate,2);
      // the tail
      const w=(p.sway*46*wob(t,8)+ (1-p.sway)*3*wob(t,2))*RAD, seg=[]; let x=168,y=188,g=-Math.PI*.97; for(let i=0;i<=12;i++){seg.push([x,y]);g+=.115+w/12*(1+i*.12);x+=Math.cos(g)*6.2;y+=Math.sin(g)*6.2;} o+=path(pts(seg),C.grey,3.4);
      // body
      o+=path('M226 84C218 112 184 122 170 156C162 176 164 198 186 198H234C243 198 242 188 233 187L216 186M216 186C226 168 214 146 194 152',B,2);
      o+=path('M236 142C238 160 244 172 246 188C246 194 246 198 252 198H274C282 198 281 189 273 188L266 187C265 168 268 156 273 138C276 124 272 108 263 96',B,2,{});
      for(let i=0;i<7;i++){ const k=i/6,bx=lerp(212,177,k)-Math.sin(k*3.1)*1,by=lerp(108,140,k); o+=path(`M${f(bx)} ${f(by)}l-5 -5`,C.blue,1.6); }   // the ridge
      // head, about the neck
      const tr=`rotate(${f(hd)} 244 88)`; let h='';
      h+=path(`M272 75L${f(296-J*.5)} ${f(75+J*.95)}C${f(297-J*.5)} ${f(80+J)} ${f(290-J*.5)} ${f(83+J)} ${f(284-J*.4)} ${f(82+J*.9)}L264 90`,B,2,{fill:C.bg});
      h+=path(`M272 75L302 71L${f(294-J*.5)} ${f(75+J*.9)}Z`,'',0,{fill:C.red});
      h+=path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75',B,2,{});
      h+=path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75L264 90Z','',0,{fill:C.bg})+path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75',B,2);
      h+=`<ellipse cx="302" cy="63.5" rx="4.6" ry="3.8" fill="${C.pale}"/>`+(jaw>.45?path('M261 58l7 2',C.pale,2):dot(264,58,2.3,C.pale));
      h+=path('M246 47C232 46 219 58 217 78C217 88 226 90 231 83C237 74 246 68 249 58',B,2,{fill:C.blueL});
      o+=`<g transform="${tr}">${h}</g>`;
      // collar and bell
      o+=path('M222 89Q242 104 266 97',C.ochre,4.5); const r=5+p.bell*8,bx=247,by=101; o+=`<g transform="rotate(${f(bl*60)} ${bx} ${by-2})">`+path(`M${bx-r} ${by+r*1.7}C${bx-r*.7} ${by+r} ${bx-r*.8} ${by} ${bx} ${by}C${bx+r*.8} ${by} ${bx+r*.7} ${by+r} ${bx+r} ${by+r*1.7}Z`,C.ochre,2,{fill:C.ochreL})+dot(bx,by+r*1.7+2.4,2.6,C.ochre)+'</g>';
      if(ex>.35) for(const s of [-1,1]) o+=path(`M${bx+s*(r+6)} ${by+r-3}q${s*4} 5 0 10`,C.ochre,1.8,{o:cl((ex-.3)*2)});
      // the bark
      const a0=(hd+14)*RAD,mx=244+Math.cos(hd*RAD)*56-Math.sin(hd*RAD)*-10,my=88+Math.sin(hd*RAD)*56+Math.cos(hd*RAD)*-10; for(const q of arcs) if(q.a>0){ const k=q.a/1.1,R=12+(22+p.bark*110)*Math.sqrt(k),sp=.34+p.bark*.18,Q=[]; for(let i=0;i<=16;i++){const g=a0+lerp(-sp,sp,i/16),z=R;Q.push([mx+Math.cos(g)*z,my+Math.sin(g)*z]);} o+=path(pts(Q),C.red,2+q.v*1.4,{o:(1-k)}); }
      o+=text(24,18,'BREED',C.blue)+text(24,38,String(YEARS[p.model]),C.blue,{u:5,w:2}); o+=text(456,18,'BARK',C.red,{a:1}); o+=text(56,150,'WAG',C.grey); o+=text(318,136,'BELL',C.ochre)+path(`M311 142H${f(bx+r+16)}V${f(by+r+9)}`,C.ochreL,2,{cap:'butt'});
      return o; } }; }

// ------------------------------------------------ 5. wax: a lava lamp
const LAMPS=[ {t:26,g:[[12,40],[20,66],[36,122],[30,160]],b:[[30,160],[17,182],[34,206]]}, {t:26,g:[[15,40],[27,70],[41,120],[31,160]],b:[[31,160],[20,180],[44,206]]}, {t:26,g:[[24,40],[30,70],[36,120],[38,160]],b:[[38,160],[42,182],[46,206]]}, {t:26,g:[[30,40],[36,70],[36,120],[30,160]],b:[[30,160],[36,170],[50,206]]} ];
const spline=(k,y)=>{for(let i=0;i<k.length-1;i++)if(y<=k[i+1][1]){const s=cl((y-k[i][1])/(k[i+1][1]-k[i][1])),a=k[Math.max(0,i-1)][0],b=k[i][0],c=k[i+1][0],d=k[Math.min(k.length-1,i+2)][0];return .5*((2*b)+(-a+c)*s+(2*a-5*b+4*c-d)*s*s+(-a+3*b-3*c+d)*s*s*s);}return k[k.length-1][0];};
export function wax(p){ const K=LAMPS[p.model],R=rng(3),bl=[],W=y=>spline(K.g,y); let heat=0,slosh=0,sv=0; const gl=[...Array(34)].map(()=>({x:R()*2-1,y:R(),p:R(),n:1+Math.floor(R()*3)}));
  return { hit(k,s){ heat=Math.max(heat,s); sv+=(k-11.5)*.5*s; if(bl.some(q=>q.a<.09))return; const n=p.bark>.5?2:1; for(let i=0;i<n;i++) bl.push({x:(k/23*2-1)*22+(i?(R()-.5)*14:0),y:152,r:(4+7.5*s)*(i?.55:1)*(.8+p.bark*.4),T:1+.25*s+i*.12,vy:-20*s,a:0}); },
    step(dt,t){ heat*=Math.exp(-dt*1.6); sv+=dt*(-40*slosh-2.4*sv);slosh+=dt*sv; const pull=-p.sway*9*wob(t,2); for(const b of bl){ b.a+=dt; b.T-=dt*lerp(.36,.30,p.bark); b.vy+=dt*(-(b.T-.55)*(75+p.bark*95)-1.3*b.vy); b.y+=b.vy*dt; b.x+=dt*(pull*1.1-b.x*.25); const w=W(cl(b.y,42,158))-b.r-1; b.x=cl(b.x,-Math.max(2,w),Math.max(2,w)); if(b.y<44+b.r){b.y=44+b.r;b.vy*=-.1;} for(const c of bl)if(c!==b){const dx=b.x-c.x,dy=b.y-c.y,d=Math.hypot(dx,dy)||1,m=(b.r+c.r)*.9;if(d<m){b.x+=dx/d*(m-d)*dt*2;b.y+=dy/d*(m-d)*dt*2;}} } for(let i=bl.length-1;i>=0;i--)if(bl[i].y>156&&bl[i].a>1)bl.splice(i,1); },
    draw(t){ let o='',g=''; const ang=p.sway*7*wob(t,2),CX=240;
      const side=(s,k,y0,y1)=>{const q=[];for(let i=0;i<=24;i++){const y=lerp(y0,y1,i/24);q.push([s*spline(k,y),y]);}return q;};
      const glass=[...side(-1,K.g,40,160),...side(1,K.g,40,160).reverse()],base=[...side(-1,K.b,160,206),...side(1,K.b,160,206).reverse()];
      g+=path(pts(glass,true),'',0,{fill:C.redL,o:.16+.34*heat});
      // wax: where the sum of the blobs is over one
      const F=(x,y)=>{let s=0;for(const b of bl){const q=1-((x-b.x)**2+((y-b.y)*(b.vy<-8?.84:1))**2)/(b.r*b.r*3.4);if(q>0)s+=q*q*2.05;}const py=151+slosh*x*.02+1.5*Math.sin(x*.16+TAU*t/LOOP*2);s+=y>py?1.2:Math.exp((y-py)/4);return s-1;}; const H=2.5; let d=''; const V=(a,b)=>a/(a-b);
      for(let y=42;y<158;y+=H){ const w=W(y+H/2)-2.5; for(let x=-w;x<w-.01;x+=H){ const x1=Math.min(x+H,w),a=F(x,y),b=F(x1,y),c=F(x1,y+H),e=F(x,y+H),q=[]; if(a<0&&b<0&&c<0&&e<0)continue; const P=[[x,y,a],[x1,y,b],[x1,y+H,c],[x,y+H,e]]; for(let i=0;i<4;i++){const A=P[i],B=P[(i+1)%4];if(A[2]>=0)q.push(A);if((A[2]>=0)!=(B[2]>=0)){const s=V(A[2],B[2]);q.push([lerp(A[0],B[0],s),lerp(A[1],B[1],s)]);}} d+=pts(q,true); } }
      const cnt=Math.round(4+p.bell*30); for(let i=0;i<cnt;i++){ const q=gl[i],y=44+((q.y-t/LOOP*q.n*.5*2/2+4)%1)*108,x=q.x*(W(y)-6)*.92,s=.5+.5*Math.sin(TAU*(q.p+t/LOOP*(3+q.n*2))),r=(1+s*1.6)*(.8+heat*.9); g+=s>.72||heat>.6?path(`M${f(x-r*1.4)} ${f(y)}h${f(r*2.8)}M${f(x)} ${f(y-r*1.4)}v${f(r*2.8)}`,C.ochre,1.4):dot(x,y,1,C.ochre,.4+.5*s); }
      g+=path(d,C.red,.5,{fill:C.red});
      g+=path(pts(glass,true),C.blue,2)+path(pts(base,true),C.blue,2,{fill:C.bg})+path(`M${-K.b[1][0]} ${K.b[1][1]}H${K.b[1][0]}`,C.blueL,2)+path(round([[-K.g[0][0]-1,40],[-K.g[0][0]+4,K.t-2],[K.g[0][0]-4,K.t-2],[K.g[0][0]+1,40]],3),C.blue,2,{fill:C.blueL});
      const arc=[];for(let i=-20;i<=20;i++){const a=i/20*(4+p.sway*14)*RAD;arc.push([CX+Math.sin(a)*190,206-Math.cos(a)*190]);} o+=path(pts(arc),C.greyL,2,{dash:'5 5',cap:'butt'})+dot(arc[0][0],arc[0][1],3,C.grey)+dot(arc[40][0],arc[40][1],3,C.grey);
      o+=`<g transform="rotate(${f(ang)} ${CX} 206) translate(${CX} 0)">${g}</g>`+path('M150 208H330',C.slate,2);
      o+=text(24,18,'MODEL',C.blue)+text(24,38,String(YEARS[p.model]),C.blue,{u:5,w:2})+text(arc[40][0]+14,arc[40][1]-4,'SWAY',C.grey)+text(344,96,'BELL',C.ochre)+path('M337 102H292',C.ochreL,2,{cap:'butt'})+text(136,140,'BARK',C.red,{a:1})+path('M144 146H200',C.redL,2,{cap:'butt'}); return o; } }; }

// ------------------------------------------------ 6. colossus: the giant of the island of Rhodes
export function colossus(p){ const M=121,u=new Float64Array(M),v=new Float64Array(M);let fl=0,cr=0,sb=0; const at=x=>u[cl(Math.round(x/4),0,M-1)];
  return { hit(k,s){ const x0=40+k/23*400; for(let i=1;i<M-1;i++)v[i]-=230*s*Math.exp(-(((i*4-x0)/12)**2)); fl=Math.max(fl,s); cr=Math.max(cr,s); },
    step(dt){ for(let i=1;i<M-1;i++)v[i]+=dt*(2600*(u[i-1]+u[i+1]-2*u[i])-22*u[i]-1.7*v[i]);for(let i=1;i<M-1;i++)u[i]+=dt*v[i]; fl*=Math.exp(-dt*2);cr*=Math.exp(-dt*1.5); sb+=dt*(at(240)-sb)*6; },
    draw(t){ let o=''; const FX=194,FY=30; // the fire he holds
      const ph=TAU*2*t/LOOP; for(const s of [0,Math.PI]){ const c=Math.cos(ph+s-.9),front=Math.sin(ph+s-.9)>0, L=c*(40+p.sway*230),w=5+p.sway*16*(1-.4*Math.abs(c)); if(p.sway>.03) o+=path(`M${FX} ${FY-7}L${f(FX+L)} ${f(FY-w-8)}V${f(FY+w-4)}L${FX} ${FY-1}Z`,C.greyL,1.2,{fill:C.grey,o:(front?.42:.16)}); }
      for(let r=0;r<4;r++){ const Q=[],y=190+r*8,a=1-r*.2; for(let x=20;x<=460;x+=6)Q.push([x,y+at(x+r*5)*a+1.1*Math.sin(x*.07+r*2+TAU*t/LOOP*(r%2?1:-1))]); o+=path(pts(Q),r?C.blueL:C.blue,r?1.6:2,{o:r==3?.6:1}); }
      // ship, sailing in between his feet
      const sx=240+16*wob(t,1),sy=189+sb*.8,ti=(at(250)-at(230))*1.3; o+=`<g transform="translate(${f(sx)} ${f(sy)}) rotate(${f(ti)})">`+path('M-20 -8L-14 1H13L20 -9Z',C.blue,2,{fill:C.bg})+path('M0 -9V-33M-11 -29H12Q17 -20 11 -13H-10Q-5 -21 -11 -29',C.blue,2)+'</g>';
      for(const s of [-1,1]) o+=path(round([[240+s*50,200],[240+s*52,181],[240+s*80,181],[240+s*84,200]],2,false),C.slate,2,{fill:C.bg});
      const G=C.pale,bd='M240 122C250 128 262 150 291 178H309C310 173 302 171 299 168C288 148 280 128 264 104C260 94 259 86 262 76C262 70 262 70 264 71L277 86L262 103L268 110L292 88C294 84 292 80 288 76L272 58C266 53 258 53 254 53C248 52 247 49 247 46';
      const bl='M240 122C230 128 218 150 189 178H171C170 173 178 171 181 168C192 148 200 128 216 104C220 94 221 86 218 76C208 72 196 62 190 44L198 41C204 52 214 55 226 53C232 52 233 49 233 46';
      o+=path(bd+'L233 46'+'M240 122','',0,{fill:C.bg})+path(bd,C.slate,2)+path(bl,C.slate,2)+path('M222 104Q240 112 260 104M220 104L228 122L240 124L254 121L262 104',C.slate,1.6)+path('M240 60V84M226 74Q234 80 240 74Q248 80 256 74',C.dark,1.6);
      o+=`<ellipse cx="240" cy="36" rx="8" ry="10.5" fill="${C.bg}" stroke="${C.slate}" stroke-width="2"/>`;
      for(let i=0;i<7;i++){ const g=(-90+(i-3)*24)*RAD,r0=13,L=(3+p.bell*17)*(1+cr*.5)*(i%2?.8:1); o+=path(`M${f(240+Math.cos(g)*r0)} ${f(36+Math.sin(g)*r0)}L${f(240+Math.cos(g)*(r0+L))} ${f(36+Math.sin(g)*(r0+L))}`,C.ochre,2.2); }
      o+=path('M184 36H204L199 43H189Z',C.slate,2,{fill:C.bg}); const h=(8+p.bark*17)*(1+fl*.55),k=1.6*Math.sin(TAU*t/LOOP*9); o+=path(`M186 34C182 ${f(34-h*.4)} ${f(190+k)} ${f(34-h*.5)} ${f(193+k*1.6)} ${f(34-h)}C${f(196+k)} ${f(34-h*.6)} 207 ${f(34-h*.45)} 202 34Z`,'',0,{fill:C.red});
      o+=text(24,56,'BARK',C.red)+path(`M72 62H150L184 42`,C.redL,2,{cap:'butt'}); o+=text(318,56,'BELL',C.ochre)+path('M311 62H292L262 40',C.ochreL,2,{cap:'butt'}); o+=text(456,56,'SWAY',C.grey,{a:1})+path('M432 50V36',C.greyL,2,{cap:'butt'}); o+=text(24,138,'MODEL',C.blue)+text(92,132,String(YEARS[p.model]),C.blue,{u:4,w:2}); return o; } }; }

// ------------------------------------------------ 4b. the dog, drive on blue and breed behind shift
export function hound(p){ const kind=p.kind||'ridge'; let M=p.model,shift=!!p.shift,DR=p.drive,sp=0,wp=0; const clods=[],R=rng(9); let hd=0,hv=0,want=0,jaw=0,bl=0,bv=0,ex=0; const arcs=[];
  return { hit(k,s){ sp=Math.max(sp,s); if(kind=='dirt') for(let i=0;i<1+DR*7*s;i++) clods.push({x:286+R()*10,y:194,vx:30+R()*70*(.5+DR),vy:-(50+R()*95*(.4+DR)),r:1.2+R()*2.2,a:0}); want=lerp(10,-34,k/23); jaw=Math.max(jaw,s); bv+=(k%2?-1:1)*16*s; ex=Math.max(ex,s); if(arcs.some(q=>q.a>=0&&q.a<.09&&!q.w))return; arcs.push({a:0,v:s}); arcs.push({a:-.12,v:s*.9,w:1});if(p.bark>.4)arcs.push({a:-.24,v:s*.8,w:1}); },
    step(dt){ hv+=dt*(130*(want*(.35+.65*Math.min(1,ex*3))-hd)-14*hv);hd+=dt*hv; jaw*=Math.exp(-dt*4.2); ex*=Math.exp(-dt*1.1); sp*=Math.exp(-dt*2.2); DR=p.drive; if(p.sway>.02) wp+=dt*(1.25+3.3*p.sway); for(const c of clods){c.a+=dt;c.vy+=dt*260;c.x+=c.vx*dt;c.y+=c.vy*dt;} for(let i=clods.length-1;i>=0;i--)if(clods[i].y>197)clods.splice(i,1); bv+=dt*(-150*bl-3*bv-hv*.03);bl+=dt*bv; for(const a of arcs)a.a+=dt; while(arcs.length&&arcs[0].a>1.1)arcs.shift(); },
    draw(t){ let o=''; M=p.model; shift=!!p.shift; const B=shift?C.blue:'#76838a',J=4+jaw*(8+p.bark*16);
      o+=path('M96 199H384',C.slate,2);
      // the tail
      const w=(50*Math.min(1,p.sway*2.2)*Math.sin(TAU*wp))*RAD, seg=[]; let x=168,y=188,g=-Math.PI*.97; for(let i=0;i<=12;i++){seg.push([x,y]);g+=.115+w/12*(1+i*.12);x+=Math.cos(g)*6.2;y+=Math.sin(g)*6.2;} o+=path(pts(seg),C.grey,3.4);
      // body
      o+=path('M226 84C218 112 184 122 170 156C162 176 164 198 186 198H234C243 198 242 188 233 187L216 186M216 186C226 168 214 146 194 152',B,2);
      o+=path('M236 142C238 160 244 172 246 188C246 194 246 198 252 198H274C282 198 281 189 273 188L266 187C265 168 268 156 273 138C276 124 272 108 263 96',B,2,{});
      if(kind=='ridge'){ const n=13, P=u=>{const q=[[222,97],[211,113],[197,125],[182,137],[171,153],[166,170]],z=u*5,i=Math.min(4,Math.floor(z)),f0=z-i;return[lerp(q[i][0],q[i+1][0],f0),lerp(q[i][1],q[i+1][1],f0)];}; const Z=[];
        for(let i=0;i<=n;i++){ const u=i/n,a=P(Math.max(0,u-.03)),b=P(Math.min(1,u+.03)),L=Math.hypot(b[0]-a[0],b[1]-a[1]),nx=(b[1]-a[1])/L*-1,ny=(b[0]-a[0])/L, h=(3+DR*15)*(.55+.45*Math.sin(Math.PI*(.12+u*.8)))*(1+sp*.35*DR)*(.78+.44*rng(i*7+3)()), c=P(u), lean=.55-DR*.35, tx=(b[0]-a[0])/L,ty=(b[1]-a[1])/L;
          const sx=nx>0?-nx:nx, sy=nx>0?-ny:ny; const tip=[c[0]+sx*h+tx*h*lean,c[1]+sy*h+ty*h*lean]; Z.push([c,tip]); }
        if(DR>.02) for(let i=0;i<n;i++){ const [c,tp]=Z[i],[e]=Z[i+1]; o+=path(`M${f(c[0])} ${f(c[1])}L${f(tp[0])} ${f(tp[1])}L${f(e[0])} ${f(e[1])}`,C.blue,2,{fill:DR>.4?C.blueL:'none'}); } else for(const [c,tp] of Z) o+=path(`M${f(c[0])} ${f(c[1])}L${f(tp[0])} ${f(tp[1])}`,C.blue,1.6); }
      if(kind=='dirt'){ const w=16+DR*44,h=3+DR*26; o+=path(`M${f(302-w*.3)} 198C${f(302)} ${f(198-h)} ${f(304+w*.3)} ${f(196-h*1.1)} ${f(304+w)} 198Z`,C.blue,2,{fill:C.blueL}); for(const c of clods) o+=dot(c.x,c.y,c.r,C.blue); for(let i=0;i<Math.round(DR*16);i++){ const g=rng(i+40),x=[250,254,262,268,226,214,200,190][i%8]+g()*6-3,y=[186,172,180,166,190,192,190,180][i%8]+g()*6-3; o+=dot(x,y,1+g()*1.8,C.blue,.9); } }
      // head, about the neck
      const tr=`rotate(${f(hd)} 244 88)`; let h='';
      h+=path(`M272 75L${f(296-J*.5)} ${f(75+J*.95)}C${f(297-J*.5)} ${f(80+J)} ${f(290-J*.5)} ${f(83+J)} ${f(284-J*.4)} ${f(82+J*.9)}L264 90`,B,2,{fill:C.bg});
      h+=path(`M272 75L302 71L${f(294-J*.5)} ${f(75+J*.9)}Z`,'',0,{fill:C.red});
      if(M==1){
      h+=path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75',B,2,{});
      h+=path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75L264 90Z','',0,{fill:C.bg})+path('M225 90C220 62 230 43 251 42C260 42 266 47 270 55L297 60C306 62 307 69 302 71L272 75',B,2);
      h+=`<ellipse cx="302" cy="63.5" rx="4.6" ry="3.8" fill="${C.pale}"/>`+(jaw>.45?path('M261 58l7 2',C.pale,2):dot(264,58,2.3,C.pale));
      h+=path('M246 47C232 46 219 58 217 78C217 88 226 90 231 83C237 74 246 68 249 58',B,2,{fill:shift?C.blueL:C.dark});
      } else { const HD=['M225 90C220 62 230 45 250 44C260 44 265 50 269 57L294 61C305 63 307 72 300 75L272 78','','M225 90C221 62 232 45 250 43C259 43 265 48 270 54L299 61C306 63 306 69 301 71L272 75','M225 90C218 58 236 40 256 42C274 44 292 54 303 62C307 66 306 71 301 72L272 76'][M];
        h+=path(HD+'L264 90Z','',0,{fill:C.bg})+path(HD,B,2)+`<ellipse cx="302" cy="${M==0?66:M==3?65:64}" rx="4.6" ry="3.8" fill="${C.pale}"/>`;
        if(M==3) h+=`<ellipse cx="266" cy="57" rx="8" ry="7" fill="${shift?C.blueL:C.dark}"/>`;
        h+=jaw>.45?path('M261 58l7 2',C.pale,2):dot(264,58,2.3,C.pale);
        const EF=shift?C.blueL:C.dark; if(M==0) h+=path('M245 50C230 48 214 66 208 94C206 108 218 112 226 102C234 90 244 74 249 60',B,2,{fill:EF});
        if(M==2) h+=path('M246 45L236 14C228 20 224 38 228 56Z',B,2,{fill:EF})+path('M252 43L250 18',B,2);
        if(M==3) h+=path('M243 46L240 22C232 26 228 38 230 53Z',B,2,{fill:EF}); }
      o+=`<g transform="${tr}">${h}</g>`;
      // collar and bell
      o+=path('M222 89Q242 104 266 97',C.ochre,4.5); const r=5+p.bell*8,bx=247,by=101; o+=`<g transform="rotate(${f(bl*60)} ${bx} ${by-2})">`+path(`M${bx-r} ${by+r*1.7}C${bx-r*.7} ${by+r} ${bx-r*.8} ${by} ${bx} ${by}C${bx+r*.8} ${by} ${bx+r*.7} ${by+r} ${bx+r} ${by+r*1.7}Z`,C.ochre,2,{fill:C.ochreL})+dot(bx,by+r*1.7+2.4,2.6,C.ochre)+'</g>';
      if(ex>.35) for(const s of [-1,1]) o+=path(`M${bx+s*(r+6)} ${by+r-3}q${s*4} 5 0 10`,C.ochre,1.8,{o:cl((ex-.3)*2)});
      // the bark
      const a0=(hd+14)*RAD,mx=244+Math.cos(hd*RAD)*56-Math.sin(hd*RAD)*-10,my=88+Math.sin(hd*RAD)*56+Math.cos(hd*RAD)*-10; for(const q of arcs) if(q.a>0){ const k=q.a/1.1,R=12+(22+p.bark*110)*Math.sqrt(k),sp=.34+p.bark*.18,Q=[]; for(let i=0;i<=16;i++){const g=a0+lerp(-sp,sp,i/16),z=R;Q.push([mx+Math.cos(g)*z,my+Math.sin(g)*z]);} o+=path(pts(Q),C.red,2+q.v*1.4,{o:(1-k)}); }
      if(shift) o+=text(24,18,'BREED',C.blue)+text(24,38,String(YEARS[M]),C.blue,{u:5,w:2}); else if(kind=='ridge') o+=text(94,84,'RIDGE',C.blue)+path('M147 90H172L186 118',C.blueL,2,{cap:'butt'}); else o+=text(372,150,'DIRT',C.blue)+path('M366 156H346V180',C.blueL,2,{cap:'butt'}); o+=text(456,18,'BARK',C.red,{a:1}); o+=text(56,150,'WAG',C.grey); o+=text(318,136,'BELL',C.ochre)+path(`M311 142H${f(bx+r+16)}V${f(by+r+9)}`,C.ochreL,2,{cap:'butt'});
      return o; } }; }

