const fs=require('fs'),assert=require('assert');
(async()=>{const {instance}=await WebAssembly.instantiate(fs.readFileSync(process.argv[2]||'build/web/firmware.wasm'),{}),w=instance.exports;w.web_boot();let notes=[],ev=[];
function render(n=3){while(n--){w.web_render(1024);let m;while((m=w.web_midi_out())!==-1){ev.push(m);if((m&240)===144&&((m>>16)&127))notes.push((m>>8)&127)}}}
const btn=k=>{w.web_buttons(1<<k);render();w.web_buttons(0);render()},enc=(k,d)=>{w.web_encoder(k,d);render()},note=n=>{w.web_midi_in(144,n,90);render();w.web_midi_in(128,n,0);render()};
function check(expected){notes=[];render(100);assert(notes.length>=expected.length);for(let i=0;i<notes.length;i++)assert(expected.includes(notes[i]),`unexpected ${notes[i]} expected ${expected}`);for(let n of expected)assert(notes.includes(n));}
btn(11);btn(13);note(61);note(64);note(66);btn(13);btn(12);check([61,64,66]);enc(1,1);check([60,64,65]);enc(1,1);check([60,63,65]);enc(6,2);check([60,64,65]);enc(1,-2);check([61,64,66]);btn(12);
// Recording while locked retains original notes, which reappear in chromatic.
enc(1,1);btn(13);note(61);note(63);btn(13);btn(12);check([61,62]);enc(1,-1);check([61,63]);btn(12);
console.log('PASS live scale/root changes, original pitches restored, raw recording preserved');
})().catch(e=>{console.error(e);process.exit(1)});
