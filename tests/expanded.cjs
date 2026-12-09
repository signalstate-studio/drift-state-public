const fs=require('fs'), assert=require('assert');
const bytes=fs.readFileSync(process.argv[2]||'build/web/firmware.wasm');
async function session({engine=0,setup=[],keys=1,blocks=24}={}){
 const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
 function render(n=4){for(let i=0;i<n;i++)w.web_render(1024)}
 function enc(id,d){w.web_encoder(id,d);render(4)}
 function sel(){w.web_buttons(1<<3);render(2);w.web_buttons(0);render(2)}
 if(engine)enc(1,engine);for(const x of setup){if(x==='sel')sel();else enc(...x);}
 let fb=Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),240*240*2));render(8);assert(!fb.equals(Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),240*240*2))),'idle motion');
 w.web_keys(keys);let out=[];for(let i=0;i<blocks;i++){render(1);out.push(...new Float32Array(w.memory.buffer,w.web_out_l(),1024));}
 assert(out.every(Number.isFinite));let rms=Math.sqrt(out.reduce((s,x)=>s+x*x,0)/out.length);assert(rms>.0005,'nonzero signal');assert(out.every(x=>Math.abs(x)<=1),'bounded audio');return out;
}
function diff(a,b){return Math.sqrt(a.reduce((s,v,i)=>s+(v-b[i])**2,0)/a.length)}
async function compare(label,base,variant){let d=diff(base,await session(variant));console.log(label,d.toFixed(5));assert(d>.0004,label+' audible signal differs');}
(async()=>{
 let fm=await session({setup:[[3,70]]});for(let alg=1;alg<8;alg++)await compare('FM algorithm '+alg,fm,{setup:[[3,70],[0,alg]]});
 let table=await session({engine:3});await compare('table bank',table,{engine:3,setup:[[2,1]]});await compare('table position',table,{engine:3,setup:[[3,70]]});
 let fold=await session({engine:4});await compare('fold amount',fold,{engine:4,setup:[[2,70]]});await compare('fold bias',fold,{engine:4,setup:[[3,55]]});
 let noise=await session({engine:5});await compare('noise type',noise,{engine:5,setup:[[2,1]]});await compare('noise color',noise,{engine:5,setup:[[3,-55]]});
 let va=await session({engine:1,setup:[[2,2]]});await compare('PWM',va,{engine:1,setup:[[2,2],[4,50]]});await compare('sub oscillator',va,{engine:1,setup:[[2,2],[5,100]]});
 let base=await session({engine:2,setup:[[4,127]]});for(let src=4;src<7;src++)await compare('Fusion B source '+src,base,{engine:2,setup:[[3,src-1],[4,127]]});
 let fm2=await session({setup:[[3,70],'sel','sel','sel']});await compare('mod envelope sustain',fm2,{setup:[[3,70],'sel','sel','sel',[4,-100]]});
 await compare('filter cutoff',fm,{setup:[[3,70],'sel','sel',[2,-100]]});
 for(let e=0;e<6;e++)await session({engine:e,keys:15});console.log('PASS: expanded engines, controls, six engine four-key render, idle animation');
})().catch(e=>{console.error(e);process.exit(1)});
