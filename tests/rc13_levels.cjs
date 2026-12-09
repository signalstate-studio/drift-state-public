const fs=require('fs'),assert=require('assert');
const read=p=>fs.readFileSync(p,'utf8').trim().split('\n').slice(1).map(s=>s.split(',').map(Number));
const a=read('PRESET_LEVELS_RC12.csv'),b=read('PRESET_LEVELS_RC13.csv');
assert.equal(a.length,224);assert.equal(b.length,224);const changed=new Set([4,46,73,93,137,139,163,168,171]);
for(let i=0;i<224;i++){assert.equal(a[i][0],b[i][0]);assert(b[i].every(Number.isFinite));if(changed.has(i+1)){assert(b[i][1]>a[i][1]+2);assert(b[i][2]<-12)}else assert.deepEqual(a[i],b[i]);}
console.log('PASS RC13 measured level report: 9 improved, 215 unchanged, headroom preserved');
