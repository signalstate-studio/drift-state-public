const fs=require('fs'),assert=require('assert');
(async()=>{const {instance}=await WebAssembly.instantiate(fs.readFileSync(process.argv[2]||'build/web/firmware.wasm'),{});const w=instance.exports;w.web_boot();
function render(n=12){let sum=0;for(let i=0;i<n;i++){w.web_render(1024);for(const v of new Float32Array(w.memory.buffer,w.web_out_l(),1024))sum+=v*v;}return sum;}
function snapshot(){return Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),240*240*2));}
function button(n){w.web_buttons(1<<n);render(1);w.web_buttons(0);render(1);}
const before=snapshot();render(15);assert(!before.equals(snapshot()),'idle motion');
w.web_keys(1);assert(render(20)>0.01,'FM sound');w.web_keys(0);render(100);
for(let i=0;i<2;i++){w.web_encoder(1,1);render(5);w.web_keys(1);assert(render(20)>0.01,'engine sound '+i);w.web_keys(0);render(100);}
for(const btn of [4,5,8,6,10,11,2,7]){const old=snapshot();button(btn);render(6);assert(!old.equals(snapshot()),'navigation '+btn);}
button(6);w.web_keys(1);render(20);w.web_keys(0);render(100);let on=false,off=false,m;while((m=w.web_midi_out())!==-1){on||=(m&255)===144;off||=(m&255)===128;}assert(on&&off,'MIDI notes');
// Compare rendered audio after changing FM index, using fresh instances to keep phase/time identical.
async function sample(delta){const {instance}=await WebAssembly.instantiate(fs.readFileSync(process.argv[2]||'build/web/firmware.wasm'),{});const a=instance.exports;a.web_boot();a.web_encoder(3,delta);a.web_keys(1);for(let i=0;i<20;i++)a.web_render(1024);return Buffer.from(new Uint8Array(a.memory.buffer,a.web_out_l(),4096));}
assert(!(await sample(0)).equals(await sample(60)),'index changes audio');console.log('PASS: idle animation, three engines, navigation, MIDI notes, FM index changes audio');})();
