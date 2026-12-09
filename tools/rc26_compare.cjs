// RC25 reference and RC26 candidate: factory and long sustained FM regression.
const fs=require('fs'),assert=require('assert'),crypto=require('crypto');
const ref=fs.readFileSync(process.argv[2]),cur=fs.readFileSync('build/web/firmware.wasm');
async function run(bytes,p,long=false,alg=0){const {instance}=await WebAssembly.instantiate(bytes,{}),w=instance.exports;w.web_boot();w.web_encoder(6,p);let h=crypto.createHash('sha256');let n=long?740:80;
for(let i=0;i<n;i++){if(long){if(i===2)w.web_encoder(0,alg);if(i===8)w.web_keys(1);if(i===100)w.web_keys(3);if(i===190)w.web_keys(7);if(i===280)w.web_keys(15);if(i===580)w.web_keys(5);if(i===610)w.web_keys(15);if(i===660)w.web_keys(0);}else{if(i===8)w.web_keys(15);if(i===48)w.web_keys(0);}
w.web_render(1024);for(let ptr of [w.web_out_l(),w.web_out_r()])h.update(Buffer.from(w.memory.buffer,ptr,4096));}return h.digest('hex')}
(async()=>{for(let p=0;p<224;p++)assert.equal(await run(ref,p),await run(cur,p),'preset '+(p+1));console.log('PASS RC25 vs RC26: 224 presets, 80 blocks of 1024 stereo frames each, bit-exact');for(let alg=0;alg<8;alg++)assert.equal(await run(ref,0,true,alg),await run(cur,0,true,alg),'long FM algorithm '+alg);console.log('PASS long FM sequences, eight algorithm settings, 740 blocks each, staggered 1-4 voices and release, bit-exact');})().catch(e=>{console.error(e);process.exit(1)});
