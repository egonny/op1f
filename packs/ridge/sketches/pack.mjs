import fs from 'fs'; import {C,FR,FPS,LOOP,EV,film} from './lib.mjs'; import {hound} from './hound.mjs';
export const D={model:1,bell:.55,sway:.45,bark:.6,fuzz:.3}; const cell=(x,y,s,r=8)=>`<svg x="${x}" y="${y}" width="480" height="224" viewBox="0 0 480 224"><rect width="480" height="224" rx="${r}" fill="${C.bg}"/>${s}</svg>`;
const page=(n,w,h,b,bg='#1a1a1a')=>fs.writeFileSync(`${n}.html`,`<body style="margin:0;background:${bg}"><svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" style="display:block">${b}</svg>`);
const grid=(n,L)=>page(n,996,12+236*Math.ceil(L.length/2),L.map(([p,k],i)=>cell(12+(i%2)*492,12+Math.floor(i/2)*236,film(hound,{...D,...p})[k])).join(''));
const sheets=(n,F)=>{for(let k=0;k*96<F.length;k++)page(n+k,3840,2688,F.slice(k*96,k*96+96).map((s,i)=>cell((i%8)*480,Math.floor(i/8)*224,s,0)).join(''),C.bg);};
// runs with knobs that move; `at(x)` answers them, x in loops; `ev` its notes, in seconds from the start
export function run(n,at,ev,warm=1){ const p={...D,...at(0)},S=hound(p),out=[],SUB=20,dt=1/FPS/SUB; for(let i=-warm*FR;i<n*FR;i++){Object.assign(p,at(Math.max(0,i/FR)));for(let k=0;k<SUB;k++){const t=(i+k/SUB)/FPS;for(const e of ev)if(e[0]>=t-1e-9&&e[0]<t+dt-1e-9)S.hit(e[1],e[2],t);S.step(dt,t+warm*LOOP);}if(i>=0)out.push(S.draw(i/FPS+warm*LOOP));}return out; }
const what=process.argv[2];
if(what=='stills'){ grid('h_breeds',[0,1,2,3].map(m=>[{shift:1,model:m},9])); grid('h_fuzz',[[{fuzz:0},22],[{fuzz:.33},22],[{fuzz:.66},22],[{fuzz:1},22]]); grid('h_bark',[[{bark:.05},4],[{bark:.05},7],[{bark:1},4],[{bark:1},7]]); }
if(what=='seq'){ const F=film(hound,D); page('h_seq',996,956,[1,3,5,8,12,20,55,60].map((k,i)=>cell(12+(i%2)*492,12+Math.floor(i/2)*236,F[k])).join('')); }
if(what=='films'){ sheets('hf_play',film(hound,D));
  const ev=[];for(let l=0;l<4;l++)for(const e of EV)ev.push([e[0]+l*LOOP,e[1],e[2]]); const tri=(x,a,b,c)=>x<.7?a+(b-a)*Math.min(1,x/.6):b+(c-b)*(x-.7)/.3;
  sheets('hf_knobs',run(4,x=>{const s=x>=3.02&&x<3.94;return{fuzz:x<1?tri(x,0,1,.3):x<3.9?.3:.3*(4-x)/.1,bark:x<1?.6:x<2?(x<1.45?.05:x<1.55?.05+(x-1.45)*9.5:1):x<2.1?1-(x-2)*4:.6,sway:x<2?.45*Math.min(1,(4-0)):x<3?tri(x-2,0,1,.45):.45,shift:s,model:s?Math.min(3,Math.floor((x-3.02)/.23)):1};},ev));
  sheets('hf_idle',run(2,x=>({perch:x>.12&&x<1.62,sway:.25}),[[.1,12,.4],[7.0,6,1],[7.02,13,.9],[7.5,17,.7],[8.3,20,.7]])); }

if(what=='faces'){ let b=''; for(let m=0;m<4;m++){const F=run(1,()=>({model:m,shift:1,fuzz:.12,bark:.8}),[[1.5,11,.95]]);[[24,0],[31,1],[33,2]].forEach(([k,c])=>b+=`<svg x="${12+c*332}" y="${12+m*232}" width="320" height="220" viewBox="170 ${[72,30,18,46][m]} 160 110"><rect x="0" y="0" width="480" height="224" fill="${C.bg}"/>${F[k]}</svg>`);} page('h_faces',1008,940,b); }
if(what=='paws'){ const F=run(1,()=>({model:1,bark:.9}),[[.5,11,.95],[1.6,12,.95],[2.7,12,.5]]); page('h_paws',996,956,[11,12,14,17,33,35,38,55].map((k,i)=>cell(12+(i%2)*492,12+Math.floor(i/2)*236,F[k])).join('')); }
if(what=='four') for(let m=0;m<4;m++) sheets('hb'+m+'_',run(1,()=>({model:m,shift:1,bark:.75,fuzz:.15,sway:.4}),[...EV.map(e=>[e[0]-LOOP,e[1],e[2]]),...[[.5,8,.4],[1.1,13,.95],[1.9,16,.5],[2.6,4,.95],[3.3,18,.6]]]));

if(what=='strip'){ let b=''; for(let m=0;m<4;m++){const F=run(1,()=>({model:m,shift:1,fuzz:.1,bark:.8}),[[1.5,11,.95]]);[24,30,31,32,34,37,41].forEach((k,c)=>b+=`<svg x="${8+c*228}" y="${8+m*208}" width="220" height="200" viewBox="185 ${[46,26,16,24][m]} 121 110"><rect width="480" height="224" fill="${C.bg}"/>${F[k]}</svg>`);} page('h_strip',1604,840,b); }
