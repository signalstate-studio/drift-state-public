const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync('build/web/firmware.wasm');
async function run(a,b,eco){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
const r=(n=3)=>{let energy=0;while(n--){w.web_render(1024);for(let ptr of [w.web_out_l(),w.web_out_r()])for(const x of new Float32Array(w.memory.buffer,ptr,1024)){assert(Number.isFinite(x)&&Math.abs(x)<=1);energy+=x*x}}return energy};
const btn=k=>{w.web_buttons(1<<k);r();w.web_buttons(0);r()},enc=(k,d)=>{w.web_encoder(k,d);r()};
r(110);btn(6);enc(1,2);enc(2,a);enc(3,b);enc(4,0); // both sources contribute
if(eco){btn(8);btn(5);btn(3);enc(2,1);assert.equal(w.web_ds_fusion_eco(),1);btn(6)}
// cross PM/AM, then staggered voices and steal; sustain > 1 s
enc(0,-1);enc(2,40);enc(3,30);enc(4,35);enc(5,45);
for(const note of [48,55,60,64]){w.web_midi_in(0x90,note,100);r()}
assert.equal(w.web_ds_voices(),4);assert(r(60)>0.001);w.web_midi_in(0x90,67,100);r();assert.equal(w.web_ds_voices(),4);assert(w.web_ds_voice_steals()>0);w.web_midi_in(0x80,48,0);r();assert.equal(w.web_ds_voices(),4);w.web_midi_in(0xb0,120,0);r();assert.equal(w.web_ds_voices(),0);
}
(async()=>{for(const eco of [0,1])for(let a=0;a<7;a++)for(let b=0;b<7;b++)await run(a,b,eco);console.log('PASS 49 source pairs x FULL/ECO, four voices, cross modulation, voice steal and panic')})().catch(e=>{console.error(e);process.exit(1)});
