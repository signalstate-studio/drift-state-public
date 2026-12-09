// SPDX-License-Identifier: GPL-3.0-only
// RC29: non-destructive length and cycle boundary regression.
const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync('build/web/firmware.wasm');
async function boot(saved){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;if(saved){new Uint8Array(w.memory.buffer,w.web_store(),saved.length).set(saved);w.web_store_set_len(saved.length)}w.web_boot();let ev=[];
 function render(n=3){let power=0;while(n--){w.web_render(1024);for(let x of new Float32Array(w.memory.buffer,w.web_out_l(),1024)){assert(Number.isFinite(x)&&Math.abs(x)<=1);power+=x*x;}let m;while((m=w.web_midi_out())!==-1)ev.push(m);}return power;}
 const btn=k=>{w.web_buttons(1<<k);render();w.web_buttons(0);render()},enc=(k,d)=>{w.web_encoder(k,d);render()},key=k=>{w.web_keys(1<<k);render();w.web_keys(0);render()},msg=(s,a,b=0)=>{w.web_midi_in(s,a,b);render()};
 const drain=()=>{let a=ev;ev=[];return a},on=a=>a.filter(m=>(m&240)===144).map(m=>[(m>>8)&127,(m>>16)&127]),off=a=>a.filter(m=>(m&240)===128).map(m=>(m>>8)&127);
 const save=()=>{render(230);return Buffer.from(new Uint8Array(w.memory.buffer,w.web_store(),w.web_store_len()))};
 const frame=n=>{if(process.env.FRAME_DIR)fs.writeFileSync(process.env.FRAME_DIR+'/'+n+'.rgb',Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),115200)))};
 return {w,render,btn,enc,key,msg,drain,on,off,save,frame};}
(async()=>{
 let a=await boot();a.btn(11);a.btn(13);for(let i=0;i<7;i++){a.msg(0x90,60+i,90);a.msg(0x80,60+i)}a.btn(13);a.drain();
 a.enc(5,-4);a.enc(5,4);a.enc(5,4); // 7 -> 3 -> 7 -> 11, four silent steps
 a.btn(12);a.render(200);a.btn(12);let notes=a.on(a.drain()).map(x=>x[0]);assert.deepEqual(notes.slice(0,14),[60,61,62,63,64,65,66,60,61,62,63,64,65,66]);
 a.enc(5,-4);a.btn(9);let saved=a.save(),b=await boot(saved);b.btn(11);b.drain();b.btn(12);let seen=[];while(!seen.length){b.render(1);seen.push(...b.on(b.drain()).map(x=>x[0]));}assert.equal(seen[0],60);b.enc(5,-4); // 7 -> 3 during playback
 for(let i=0;i<100;i++){b.render(1);seen.push(...b.on(b.drain()).map(x=>x[0]));}b.btn(12);assert.deepEqual(seen.slice(0,10),[60,61,62,63,64,65,66,60,61,62]);
 b.enc(5,4);b.drain();b.btn(12);b.render(100);b.btn(12);assert.deepEqual(b.on(b.drain()).slice(0,7).map(x=>x[0]),[60,61,62,63,64,65,66]);
 console.log('PASS odd lengths, hidden note retention, silent extension, persistence and next-cycle resize');
})().catch(e=>{console.error(e);process.exit(1)});
