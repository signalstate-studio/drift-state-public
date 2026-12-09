const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync(process.argv[2]||'build/web/firmware.wasm');
const diff=(a,b)=>Math.sqrt(a.reduce((s,v,i)=>s+(v-b[i])**2,0)/a.length);
async function sample({mix=127,edit=[],engine=2}={}){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
const render=(n=4)=>{for(let i=0;i<n;i++)w.web_render(1024)};const enc=(k,v)=>{w.web_encoder(k,v);render()};const btn=(k)=>{w.web_buttons(1<<k);render(2);w.web_buttons(0);render(2)};
enc(1,engine);if(engine===2){enc(3,-1);enc(4,mix);enc(0,1);enc(3,80);enc(0,1);enc(3,80);enc(0,-2);render(16);}else enc(3,80);
for(const x of edit){if(x[0]==='b')btn(x[1]);else enc(...x);}
w.web_keys(1);const data=[];for(let i=0;i<36;i++){render(1);data.push(...new Float32Array(w.memory.buffer,w.web_out_l(),1024));}
assert(data.every(x=>Number.isFinite(x)&&Math.abs(x)<=1));assert(data.some(x=>Math.abs(x)>.0001));return data;}
(async()=>{for(const [name,mix,page,k,val] of [['B env attack',127,8,2,100],['B env sustain',127,8,4,-100],['A env attack',-127,7,2,100],['A env sustain',-127,7,4,-100],['B env isolated',-127,8,4,-100],['A env isolated',127,7,4,-100]]){const a=await sample({mix,edit:[[0,page],[k,0]]}),b=await sample({mix,edit:[[0,page],[k,val]]}),d=diff(a,b);console.log(name,d.toFixed(7));assert(name.includes('isolated')?d===0:d>.0001,name);}
// Button 5 LFO, 3 SEL. Destination zero FM B. LFO 2 amplitude via K2.
for(const [name,mix,dest] of [['LFO2 FM B',127,0],['LFO2 pitch B',127,3],['LFO2 FM B isolated',-127,0],['LFO2 pitch B isolated',-127,3]]){let a=await sample({mix,edit:[['b',5],['b',3],[5,dest],[3,0]]}),b=await sample({mix,edit:[['b',5],['b',3],[5,dest],[3,100]]});let d=diff(a,b);console.log(name,d.toFixed(7));assert(name.includes('isolated')?d===0:d>.0001,name);}
let a=await sample({engine:0,edit:[['b',3],['b',3],[4,0]]}),b=await sample({engine:0,edit:[['b',3],['b',3],[4,127]]});let d=diff(a,b);console.log('soft drive',d.toFixed(7));assert(d>.0001);console.log('PASS: independent modulation envelopes, LFO2, endpoint isolation, soft drive');})().catch(e=>{console.error(e);process.exit(1)});
