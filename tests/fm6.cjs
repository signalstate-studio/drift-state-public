const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync(process.argv[2]||'build/web/firmware.wasm');
async function sample({ratio=0,index=70,feedback=0,drift=0,algo=0,op=false}={}){
 const {instance}=await WebAssembly.instantiate(bytes,{}); const w=instance.exports; w.web_boot();
 function render(n){for(let i=0;i<n;i++)w.web_render(1024)}
 for(const [id,d] of [[2,ratio],[3,index],[4,feedback],[5,drift],[0,algo]]){w.web_encoder(id,d);render(3)}
 if(op){w.web_buttons(1<<3);render(2);w.web_buttons(0);render(2);w.web_encoder(4,-100);render(3)}
 w.web_keys(1);render(35);let x=Array.from(new Float32Array(w.memory.buffer,w.web_out_l(),1024));assert(x.every(Number.isFinite));assert(x.some(v=>Math.abs(v)>.001));return x;
}
function diff(a,b){return Math.sqrt(a.reduce((s,v,i)=>s+(v-b[i])**2,0)/a.length)}
function roughness(a){return a.slice(1).reduce((s,v,i)=>s+(v-a[i])**2,0)/a.reduce((s,v)=>s+v*v,0)}
(async()=>{let base=await sample();for(const [name,opts] of Object.entries({ratio:{ratio:4},index:{index:0},feedback:{feedback:100},drift:{drift:100},parallel:{algo:1},pyramid:{algo:2},cluster:{algo:3},operator:{op:true}})){let d=diff(base,await sample(opts)); console.log(name,d.toFixed(5));assert(d>.001,name+' changes audio');} let pure=await sample({index:0}),complex=await sample({index:100});console.log('normalized first-difference energy, pure vs modulated',roughness(pure),roughness(complex));assert(roughness(complex)>roughness(pure)*2); console.log('PASS FM6 controls and spectral complexity proxy');})().catch(e=>{console.error(e);process.exit(1)});
