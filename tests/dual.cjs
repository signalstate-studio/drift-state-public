const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync(process.argv[2]||'build/web/firmware.wasm');
async function sample(mix,edit){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
const render=(n=4)=>{for(let i=0;i<n;i++)w.web_render(1024)};const enc=(k,v)=>{w.web_encoder(k,v);render()};
enc(1,2);enc(3,-1);enc(4,mix);enc(0,1);enc(3,80);enc(0,1);enc(3,80);enc(0,-2);render(16);
let page=edit?.[0]??0;enc(0,page);enc(edit?.[1]??2,edit?.[2]??0);render(8);w.web_keys(1);render(32);let data=new Float32Array(w.memory.buffer,w.web_out_l(),1024);assert(data.every(Number.isFinite));assert(data.some(v=>Math.abs(v)>.0001));return Array.from(data);}
const diff=(a,b)=>Math.sqrt(a.reduce((s,v,i)=>s+(v-b[i])**2,0)/a.length);
(async()=>{for(const [label,mix,page,k,val] of [['B algorithm',127,4,2,2],['B feedback',127,4,3,100],['B harmonics',127,4,4,90],['B operator level',127,6,4,-80],['B tone',127,2,4,-110],['B drift',127,2,5,120],['A algorithm',-127,3,2,2],['A tone',-127,1,4,-110]]){let a=await sample(mix,[page,k,0]),b=await sample(mix,[page,k,val]),d=diff(a,b);console.log(label,d.toFixed(7));assert(d>.00001,label+' affects audio');}
for(const [label,mix,page,k,val] of [['B algorithm isolated',-127,4,2,2],['B tone isolated',-127,2,4,-110],['A algorithm isolated',127,3,2,2],['A tone isolated',127,1,4,-110]]){let a=await sample(mix,[page,k,0]),b=await sample(mix,[page,k,val]),d=diff(a,b);console.log(label,d.toFixed(7));assert(d===0,label);}
console.log('PASS: independent FM parameters, tone, drift and endpoint isolation');})().catch(e=>{console.error(e);process.exit(1)});
