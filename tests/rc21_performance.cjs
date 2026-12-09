// RC21: dry/bypass workload gating, exact sine table, sustained 1-4 voice and viewport checks.
const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync('build/web/firmware.wasm');
const dir=process.env.FRAME_DIR;
(async()=>{
 let {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
 const snap=()=>Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),115200));
 const image=name=>{if(dir)fs.writeFileSync(`${dir}/${name}.rgb`,snap())};
 function render(n=3){let power=0,peak=0;while(n--){w.web_render(1024);for(let ptr of [w.web_out_l(),w.web_out_r()])for(let x of new Float32Array(w.memory.buffer,ptr,1024)){assert(Number.isFinite(x)&&Math.abs(x)<=.5);power+=x*x;peak=Math.max(peak,Math.abs(x));}}return {power,peak}}
 const btn=k=>{w.web_buttons(1<<k);render();w.web_buttons(0);render()};
 const enc=(k,d)=>{w.web_encoder(k,d);render()};
 assert.equal(w.web_ds_sine_errors(),0);console.log('PASS exact sine lookup for all 65536 high-phase values');
 render(15);image('BOOT');render(140);btn(6);
 assert.equal(w.web_ds_fx(),0);let r0=w.web_ds_room_blocks();
 for(let n=1;n<=4;n++){w.web_keys((1<<n)-1);let a=render(150);assert.equal(w.web_ds_voices(),n);assert(a.power>0);assert.equal(w.web_ds_fx(),0);assert.equal(w.web_ds_room_blocks(),r0);console.log('PASS dry sustained voices',n,a.peak);}
 image('ORBIT-4VOICES');
 // Active animation may not alter header, page indicator, label or value rows.
 let before=snap();render(15);let after=snap();assert(before.subarray(176*480).equals(after.subarray(176*480)),'orbit parameter band overwritten');
 // Exercise all 50 editors with 4 notes held; after a knob update, UI outside graph remains intact.
 for(let e=0;e<6;e++){let pages=[8,7,17,6,6,6][e];for(let p=0;p<pages;p++){enc(5,1);render(4);let a=snap();render(8);let b=snap();assert(a.subarray(176*480).equals(b.subarray(176*480)),`engine ${e} page ${p} changed parameter pixels during animation`);if(p<pages-1)btn(3);}if(e<5)enc(1,1)}
 console.log('PASS stable parameter region on all 50 editors after knob edits');
 // Fresh dry patch, then all effects. Keep a held four-note chord for >10 s.
 enc(6,-1);enc(6,1);btn(2); // preset 0 resets all controls
 enc(2,127);enc(4,127);enc(5,127);btn(3);enc(2,127);btn(3);enc(2,127);enc(5,127);btn(3);enc(2,127);btn(3);enc(2,127);enc(5,127);btn(3);enc(2,127);btn(3);enc(2,127);
 btn(8);btn(5);btn(3);btn(9);btn(6);let wet=render(500);assert(wet.power>0);assert.equal(w.web_ds_fx(),255,'all eight DSP stages active');assert(w.web_ds_room_blocks()>r0);assert.equal(w.web_ds_voices(),4);
 assert(w.web_ds_clip()>0,'stress should reach overrange');assert(w.web_ds_min_gain()<1024,'headroom never engaged');console.log('PASS all eight FX stages and 4 sustained voices >11.6s',wet.peak,'pre-headroom overload samples',w.web_ds_clip(),'minimum gain',w.web_ds_min_gain()/1024);
 btn(2);btn(9);render(120);let stopped=w.web_ds_room_blocks(),b0=w.web_ds_bypass_blocks();assert.equal(w.web_ds_fx(),0);let dry=render(100);assert(dry.power>0);assert.equal(w.web_ds_room_blocks(),stopped);assert(w.web_ds_bypass_blocks()>b0);console.log('PASS fully bypassed heavy DSP stops with all controls still enabled');
 btn(9);render(120);assert.equal(w.web_ds_fx(),255);assert(w.web_ds_room_blocks()>stopped);console.log('PASS reenable effects after bypass');
 w.web_keys(0);render(80);
 // MATRIX must not be erased by the background animation loop.
 btn(5);btn(3);btn(3);render(8);let a=snap();render(8);assert(a.equals(snap()),'matrix rows erased');
 // HOME -> LFO (About) -> SEL (Performance), REC toggles graphics, SAVE resets stats.
 btn(8);btn(5);btn(3);image('PERFORMANCE');btn(13);assert.equal(w.web_ds_graphics_paused(),1);btn(9);assert.equal(w.web_ds_clip(),0);btn(6);render(10);let b=snap();render(12);assert(b.equals(snap()),'paused synth screen not static');image('GRAPHICS-OFF');
 btn(8);btn(5);btn(3);btn(13);assert.equal(w.web_ds_graphics_paused(),0);btn(6);render(10);b=snap();render(12);assert(!b.equals(snap()),'animation not restored');console.log('PASS diagnostic navigation, reset and graphics off/on');
})().catch(e=>{console.error(e);process.exit(1)});
