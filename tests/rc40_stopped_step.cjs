const fs=require('fs'),assert=require('assert');
(async()=>{const {instance}=await WebAssembly.instantiate(fs.readFileSync(process.argv[2]||'build/web/firmware.wasm'),{}),w=instance.exports;w.web_boot();let notes=[];
function render(n=3){while(n--){w.web_render(1024);let m;while((m=w.web_midi_out())!==-1)if((m&240)===144&&((m>>16)&127))notes.push((m>>8)&127)}}
const btn=k=>{w.web_buttons(1<<k);render();w.web_buttons(0);render()},enc=(k,d)=>{w.web_encoder(k,d);render()};
btn(11);btn(11);enc(3,1);btn(11);enc(2,1);enc(3,7);btn(3);enc(2,-1);enc(3,2);btn(3); // fresh slot, edit step 2 then step 1 while stopped
btn(12);notes=[];render(300);btn(12);assert.deepEqual(notes.slice(0,4),[62,67,62,67]);
enc(5,16);enc(2,31);enc(3,12);btn(3); // step 32, stopped
btn(12);notes=[];render(450);btn(12);assert(notes.includes(72));
console.log('PASS empty slot, stopped step 1/2/32 pitch edits and playback');
})().catch(e=>{console.error(e);process.exit(1)});
