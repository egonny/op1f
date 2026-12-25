import fs from 'fs'; import {C,FR,film} from './lib.mjs'; import {hound} from './scenes.mjs';
const D={model:1,bell:.55,sway:.45,bark:.55,drive:.45}, cell=(x,y,s,r=8)=>`<svg x="${x}" y="${y}" width="480" height="224" viewBox="0 0 480 224"><rect width="480" height="224" rx="${r}" fill="${C.bg}"/>${s}</svg>`;
const page=(n,w,h,b,bg='#1a1a1a')=>fs.writeFileSync(`${n}.html`,`<body style="margin:0;background:${bg}"><svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" style="display:block">${b}</svg>`);
const grid=(n,L)=>page(n,996,12+236*Math.ceil(L.length/2),L.map(([p,k],i)=>cell(12+(i%2)*492,12+Math.floor(i/2)*236,film(hound,{...D,...p})[k])).join(''));
grid('dog_drive',[[{drive:0},55],[{drive:1},55],[{kind:'dirt',drive:.05},55],[{kind:'dirt',drive:1},55]]);
grid('dog_breeds',[0,1,2,3].map(m=>[{shift:1,model:m},58]));
page('film_dog',3840,2688,film(hound,D).map((s,i)=>cell((i%8)*480,Math.floor(i/8)*224,s,0)).join(''),C.bg);
// the wag knob swept: two loops' worth side by side, low and high
page('film_wag',3840,2688,film(hound,{...D,sway:1,drive:.8,bark:.9}).map((s,i)=>cell((i%8)*480,Math.floor(i/8)*224,s,0)).join(''),C.bg);
import {EV,LOOP,FPS} from './lib.mjs';
grid('dog_wag',[[{sway:0},55],[{sway:1},57]]);
const p={...D,drive:0,sway:.45}, S=hound(p), out=[], SUB=20, dt=1/FPS/SUB, tri=(x,a,b,c)=>x<.7?a+(b-a)*Math.min(1,x/.6):b+(c-b)*(x-.7)/.3;
for(let n=-FR;n<FR*3;n++){ const x=n/FR; p.drive=x<0?0:x<1?tri(x,0,1,.45):x<2.9?.45:.45*(3-x)/.1; p.sway=x<1?.45*(1-Math.max(0,x-.85)/.15):x<2?tri(x-1,0,1,.45):.45; p.shift=x>=2.02&&x<2.94; p.model=p.shift?[0,1,2,3][Math.min(3,Math.floor((x-2.02)/.23))]:1;
  for(let k=0;k<SUB;k++){ const t=(n+FR+k/SUB)/FPS, l=t%LOOP; for(const e of EV) if(e[0]>=l-1e-9&&e[0]<l+dt-1e-9) S.hit(e[1],e[2],t); S.step(dt,t); } if(n>=0) out.push(S.draw(t0(n))); }
function t0(n){return n/FPS;}
for(let k=0;k<3;k++) page('demo'+k,3840,2688,out.slice(k*96,k*96+96).map((s,i)=>cell((i%8)*480,Math.floor(i/8)*224,s,0)).join(''),C.bg);
