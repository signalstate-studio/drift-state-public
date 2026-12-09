const fs=require('fs'),assert=require('assert');
const header=fs.readFileSync('src/terrain_hd.h','utf8');
const rows=header.split('wt_hd_cycles[WT_HD_SOURCES][WT_HD_STRIDE]')[1].split('};')[0].match(/\{[^{}]+\}/g).map(s=>s.match(/-?\d+/g).map(Number));
assert.equal(rows.length,35);const sizes=[256,128,64,32,16,8,8],limits=[64,32,16,8,4,2,1];
for(const row of rows){assert.equal(row.length,512);let offset=0;for(let b=0;b<7;b++){const a=row.slice(offset,offset+sizes[b]);offset+=sizes[b];for(let k=limits[b]+1;k<=a.length/2;k++){let re=0,im=0;for(let j=0;j<a.length;j++){let p=2*Math.PI*k*j/a.length;re+=a[j]*Math.cos(p);im+=a[j]*Math.sin(p);}assert(Math.hypot(re,im)/a.length<1.1,'unexpected harmonic '+k+' band '+b);}}}
const frames=header.split('wt_hd_frames[124][5]')[1].match(/\{[^{}]+\}/g).map(s=>s.match(/\d+/g).map(Number));assert.equal(frames.length,124);assert.equal(new Set(frames.map(x=>x.join(','))).size,124);assert(frames.every(x=>x.length===5&&x.every(v=>v>=0&&v<35)));assert.equal(new Set(frames.map(x=>x[1]+','+x[2])).size,124);
console.log('PASS 35 sources, seven harmonic-limited levels, 124 distinct five-anchor banks and unique middle interpolation pairs');
