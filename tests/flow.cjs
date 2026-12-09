const fs=require('fs'),assert=require('assert');const bytes=fs.readFileSync(process.argv[2]||'build/web/firmware.wasm');
async function boot(){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();let events=[];function render(n=3){for(let i=0;i<n;i++){w.web_render(1024);let m;while((m=w.web_midi_out())!==-1)if((m&255)===144||(m&255)===128)events.push([m&255,(m>>8)&127]);}}function btn(k){w.web_buttons(1<<k);render();w.web_buttons(0);render()}function enc(k,d){w.web_encoder(k,d);render()}function capture(){let e=events;events=[];return e}function snap(){return Buffer.from(new Uint8Array(w.memory.buffer,w.web_fb(),240*240*2))}return {w,render,btn,enc,capture,snap};}
(async()=>{let a=await boot();a.btn(10);a.enc(4,100);a.enc(0,1);a.enc(3,-1);a.enc(0,1); // eight steps, dense, C
 a.btn(11);a.btn(13); // capture A01
 a.enc(4,1); // repeat 2
 a.enc(5,1); // length 2
 a.enc(2,1);a.enc(3,1); // position 2, A02 empty
 a.btn(12);a.render(20);assert.equal(a.capture().length,0,'empty chain cannot start');
 a.btn(10);a.enc(2,1);a.btn(11);a.btn(13); // capture A02 one semitone up
 a.btn(10);a.enc(2,3);a.btn(3); // change live generator, snapshots must stay intact
 a.btn(11);a.btn(12);let b=a.snap();a.render(170);assert(!b.equals(a.snap()),'chain playhead');a.btn(6);a.render(50);a.btn(12);
 let ev=a.capture(),on=ev.filter(x=>x[0]===144).map(x=>x[1]),off=ev.filter(x=>x[0]===128).map(x=>x[1]);console.log('FLOW notes',on.join(','));assert(on.length>=25,'enough notes');assert.deepEqual(on,off,'balanced notes');assert.equal(on[0],48);assert.deepEqual(on.slice(0,8),on.slice(8,16),'repeat first pattern');assert.equal(on[16],49,'second pattern transposed');assert.equal(on[24],48,'loop returns first');a.render(100);assert.equal(a.capture().length,0,'stop silent MIDI');console.log('PASS: capture, empty guard, snapshots, repeats, progression, loop, screen change, balanced MIDI and stop');})().catch(e=>{console.error(e);process.exit(1)});
