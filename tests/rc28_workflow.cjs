// SPDX-License-Identifier: GPL-3.0-only
// RC28: direct step entry, editing, persistence, filter shortcuts and global library jump.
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
 let a=await boot();a.render(150);a.btn(8);a.frame('HOME');a.btn(4);a.frame('FILTER');a.btn(6);a.btn(11);a.btn(13);
 a.key(0);a.key(4);a.btn(3); // third step is a rest
 a.msg(0x90,72,77);a.msg(0x80,72,0);a.btn(13);let entered=a.on(a.drain());assert.equal(entered.length,2);
 const p1=entered[0][0],p2=entered[1][0];a.frame('STEP');
 // The fourth note retains velocity. An empty armed recording must not erase the pattern.
 a.btn(13);a.btn(13);a.drain();a.btn(12);a.render(125);a.btn(12);let play=a.drain(),on=a.on(play),off=a.off(play);
 assert.deepEqual(on.slice(0,6),[[p1,100],[p2,100],[72,77],[p1,100],[p2,100],[72,77]]);assert.deepEqual(on.map(x=>x[0]),off);console.log('PASS direct physical/MIDI note entry, rest, velocity, looping and balanced MIDI; empty REC preserves pattern');
 // Edit step 2 pitch and velocity, then save and load across reboot.
 a.enc(2,1);a.enc(3,2);a.enc(4,-20);a.btn(9);let saved=a.save();assert(saved.length>0);let b=await boot(saved);b.btn(11);b.drain();b.btn(12);b.render(100);b.btn(12);on=b.on(b.drain());assert.deepEqual(on.slice(0,3),[[p1,100],[p2+2,80],[72,77]]);console.log('PASS step pitch and velocity editing, save/restore across reboot');
 // 32-step capacity and explicit rests, editing length and repeated pattern capture.
 let c=await boot();c.btn(11);c.btn(13);for(let i=0;i<32;i++)c.msg(0x90,48+i%12,80);for(let i=0;i<12;i++)c.msg(0x80,48+i,0);c.drain();c.btn(12);c.render(220);c.btn(12);on=c.on(c.drain());assert(on.length>=32);assert.deepEqual(on.slice(0,32).map(x=>x[0]),Array.from({length:32},(_,i)=>48+i%12));console.log('PASS 32-step record capacity and auto-disarm');
 // Global library jump 1 -> 11, followed by selecting the resulting patch and storing its ID.
 let d=await boot();d.btn(8);d.btn(13);d.enc(4,1);d.frame('LIBRARY');d.btn(3);let store=d.save();assert.equal(store[9],10);console.log('PASS global +10 preset jump, stable ID 011');
 // Actual cutoff response in all six engines, using the same preset and setup on each pair.
 for(let e=0;e<6;e++){let x=await boot(),y=await boot();for(let z of [x,y]){if(e)z.enc(1,e);z.btn(8);}x.enc(2,-127);y.enc(2,127);x.w.web_keys(1);y.w.web_keys(1);let low=x.render(70),high=y.render(70);assert(Math.abs(high-low)>Math.max(low,high)*.05,'cutoff engine '+e);console.log('PASS HOME cutoff audio response',e,low.toFixed(5),high.toFixed(5));}
 // From HOME, ENV opens the common filter directly; K1/K2/K3/K4 correspond to HOME.
 let e=await boot();e.btn(8);e.btn(4);e.enc(2,-30);e.enc(3,40);e.enc(4,27);e.enc(5,2);e.btn(11);e.btn(9);store=e.save();assert.equal(store[8+5],80);assert.equal(store[8+19],40);assert.equal(store[8+34],2);console.log('PASS dedicated FILTER parameter edits and persistence');
})().catch(e=>{console.error(e);process.exit(1)});
