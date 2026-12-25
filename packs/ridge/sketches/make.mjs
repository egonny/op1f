import fs from 'fs';
import {C,FR,film,text} from './lib.mjs';
import * as S from './scenes.mjs';
export const D={model:1,bell:.55,sway:.45,bark:.55};
const ALL=['joyride','lamplight','junction','rover','wax','colossus'];
const cell=(x,y,s,r=8)=>`<svg x="${x}" y="${y}" width="480" height="224" viewBox="0 0 480 224"><rect width="480" height="224" rx="${r}" fill="${C.bg}"/>${s}</svg>`;
const page=(n,w,h,b,bg='#1a1a1a')=>fs.writeFileSync(`${n}.html`,`<body style="margin:0;background:${bg}"><svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${h}" style="display:block">${b}</svg>`);
const what=process.argv[2]||'stills', AT={joyride:55,lamplight:57,junction:58,rover:55,wax:70,colossus:55};
if(what=='stills'){ let b=''; ALL.forEach((n,i)=>{ b+=cell(12+(i%2)*492,12+Math.floor(i/2)*236,film(S[n],D)[AT[n]]); }); page('stills',996,720,b); }
if(what=='films') for(const n of process.argv.slice(3)){ const F=film(S[n],D); page('film_'+n,3840,2688,F.map((s,i)=>cell((i%8)*480,Math.floor(i/8)*224,s,0)).join(''),C.bg); }
if(what=='seq') { let b=''; const n=process.argv[3],F=film(S[n],D); [2,6,14,24,54,58,66,80].forEach((k,i)=>b+=cell(12+(i%2)*492,12+Math.floor(i/2)*236,F[k])); page('seq',996,956,b); }
if(what=='knobs'){ const n=process.argv[3],at=AT[n]; let b='',rows=['bell','sway','bark']; rows.forEach((k,r)=>[0.02,1].forEach((v,c)=>b+=cell(12+c*492,12+r*236,film(S[n],{...D,[k]:v})[k=='sway'?43:at]))); [0,1,2,3].forEach((m,i)=>b+=cell(12+(i%2)*492,12+(3+Math.floor(i/2))*236,film(S[n],{...D,model:m})[at])); page('knobs_'+n,996,1192,b); }
if(what=='single') for(const n of ALL) page('one_'+n,480,224,cell(0,0,film(S[n],D)[AT[n]],0),C.bg);
