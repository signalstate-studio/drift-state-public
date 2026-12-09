// SPDX-License-Identifier: GPL-3.0-only
// Combined audio, MIDI, FX and UI stress in WASM; not a native CPU benchmark.
const fs=require('fs'),assert=require('assert');
const bytes=fs.readFileSync('build/web/firmware.wasm');
(async()=>{for(let engine=0;engine<6;engine++){
 const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();
 let peak=0,sum=0,count=0,frames=0,events=0;
 function render(n=3){while(n--){w.web_render(1024);frames+=1024;for(let p of [w.web_out_l(),w.web_out_r()])for(let x of new Float32Array(w.memory.buffer,p,1024)){assert(Number.isFinite(x)&&Math.abs(x)<=1,'invalid sample engine '+engine);peak=Math.max(peak,Math.abs(x));sum+=x*x;count++;}while(w.web_midi_out()!==-1)events++;}}
 function btn(k){w.web_buttons(1<<k);render();w.web_buttons(0);render()}
 function enc(k,d){w.web_encoder(k,d);render()}
 render(110);btn(7);for(let i=0;i<4;i++)btn(3);enc(2,25);btn(8);enc(6,200+4*engine);btn(2);
 for(let page=0;page<7;page++){for(let k=2;k<6;k++){if(page===4&&k===4)continue;enc(k,127)}if(page<6)btn(3)}
 w.web_keys(15);render(80);w.web_keys(0);btn(10);btn(12);
 for(let i=0;i<1300;i++){if(i%100===0){w.web_midi_in(0x90,48+i/100,100);w.web_midi_in(0xe0,0,96);w.web_midi_in(0xb0,1,100)}if(i%100===50){w.web_midi_in(0x80,48+Math.floor(i/100),0);w.web_midi_in(0xe0,0,64)}if(i%200===0)btn(2);if(i%200===100)btn(3);render(1)}
 btn(12);w.web_keys(0);w.web_midi_in(0xb0,123,0);render(200);
 assert(sum/count>1e-10,'silent scenario');let b=new DataView(w.memory.buffer,w.web_fb(),115200);for(let i=0;i<57600;i++){let c=b.getUint16(i*2,false),r=(c>>11)*255/31,g=((c>>5)&63)*255/63,bl=(c&31)*255/31;assert(Math.max(r,g,bl)-Math.min(r,g,bl)<13,'non-neutral pixel')}
 console.log(JSON.stringify({scenario:engine+1,frames,peak,rms:Math.sqrt(sum/count),midi_events:events}));
 }console.log('PASS six combined stress scenarios')})().catch(e=>{console.error(e);process.exit(1)});
